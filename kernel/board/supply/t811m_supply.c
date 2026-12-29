// SPDX-License-Identifier: GPL-2.0
// SC8989x monitoring for T811M. Default to 500 mA except on validated fixed 9V PD. Never enable OTG or charging.
// Register fields from Southchip sc8989x_charger.c (see SOURCES.md).
#include <linux/i2c.h>
#include <linux/power_supply.h>
#include <linux/module.h>
#include <linux/workqueue.h>
#include <linux/of.h>
struct monitor {
	struct mutex thermal_lock;
	int ichg_cap, ichg_saved, ichg_ours;
	struct i2c_client *client;
	struct power_supply *supply;
	struct delayed_work update;
	int last, mv, pd, taper_ma;
	bool sampled, paused;
	struct notifier_block changed;
	spinlock_t lock;
};
static enum power_supply_property props[]={
	POWER_SUPPLY_PROP_MANUFACTURER,POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_VOLTAGE_NOW, POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT,
	POWER_SUPPLY_PROP_STATUS,POWER_SUPPLY_PROP_USB_TYPE, POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE,
	POWER_SUPPLY_PROP_CURRENT_MAX,POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,POWER_SUPPLY_PROP_VOLTAGE_MAX
};
static enum power_supply_usb_type types[]={
	POWER_SUPPLY_USB_TYPE_UNKNOWN, POWER_SUPPLY_USB_TYPE_SDP,
	POWER_SUPPLY_USB_TYPE_CDP, POWER_SUPPLY_USB_TYPE_DCP, POWER_SUPPLY_USB_TYPE_PD,
};
static int read_property(struct power_supply *s, enum power_supply_property prop,
			 union power_supply_propval *val)
{
	struct monitor *m=power_supply_get_drvdata(s);
	int reg,src,chg;
	if (prop==POWER_SUPPLY_PROP_MANUFACTURER) { val->strval="SouthChip"; return 0; }
	if (prop == POWER_SUPPLY_PROP_CURRENT_MAX && READ_ONCE(m->pd)) {
		val->intval = READ_ONCE(m->pd) * 1000;
		return 0;
	}
	if (prop==POWER_SUPPLY_PROP_CURRENT_MAX || prop==POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT) {
		reg=i2c_smbus_read_byte_data(m->client,0);
		if (reg<0) return reg;
		val->intval=(100+50*(reg&63))*1000;
		return 0;
	}
	if(prop==POWER_SUPPLY_PROP_VOLTAGE_MAX){val->intval=READ_ONCE(m->pd)?9000000:5000000;return 0;}
	if(prop==POWER_SUPPLY_PROP_VOLTAGE_NOW){val->intval=READ_ONCE(m->mv)*1000;return 0;}
	if(prop==POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT){
		reg=i2c_smbus_read_byte_data(m->client,4);
		if(reg<0)return reg;
		val->intval=(reg&127)*60000;
		return 0;
	}
	if (prop==POWER_SUPPLY_PROP_CONSTANT_CHARGE_VOLTAGE) {
		reg=i2c_smbus_read_byte_data(m->client,0x06);
		if(reg<0)return reg;
		val->intval=(3840+16*(reg>>2))*1000;
		return 0;
	}
	reg=i2c_smbus_read_byte_data(m->client,0x0b);
	if (reg<0) return reg;
	src=reg>>5;
	chg=(reg>>3)&3;
	switch(prop){
	case POWER_SUPPLY_PROP_ONLINE:
		val->intval=!!(reg&4) && src!=7;
		break;
	case POWER_SUPPLY_PROP_USB_TYPE:
		val->intval = (reg & 4) && src != 7 && READ_ONCE(m->pd) ?
			POWER_SUPPLY_USB_TYPE_PD : (src<=3?types[src]:POWER_SUPPLY_USB_TYPE_UNKNOWN);
		break;
	case POWER_SUPPLY_PROP_STATUS:
		if (!(reg&4)||src==7) val->intval=POWER_SUPPLY_STATUS_DISCHARGING;
		else if (!chg) val->intval=POWER_SUPPLY_STATUS_NOT_CHARGING;
		else if (chg==3) val->intval=POWER_SUPPLY_STATUS_FULL;
		else val->intval=POWER_SUPPLY_STATUS_CHARGING;
		break;
	default: return -EINVAL;
	}
	return 0;
}
static int set_thermal_limit(struct power_supply *psy, enum power_supply_property prop,
			     const union power_supply_propval *value);
static const struct power_supply_desc desc={
	.set_property=set_thermal_limit,
	.name="5-006a",.type=POWER_SUPPLY_TYPE_USB,
	.properties=props,.num_properties=ARRAY_SIZE(props),
	.usb_types=BIT(POWER_SUPPLY_USB_TYPE_UNKNOWN) | BIT(POWER_SUPPLY_USB_TYPE_SDP) |
		BIT(POWER_SUPPLY_USB_TYPE_CDP) | BIT(POWER_SUPPLY_USB_TYPE_DCP) |
		BIT(POWER_SUPPLY_USB_TYPE_PD),
	.get_property=read_property,
};
/* Never raise either value. Do not change the charge enable, watchdog, JEITA,
 * OTG, BC1.2 or protection bits. Input detection can reset IINDPM. */
static int cap_field(struct i2c_client *c,u8 reg,u8 mask,u8 max_code)
{
	int v=i2c_smbus_read_byte_data(c,reg),err;
	if(v<0)return v;
	if((v&mask)<=max_code)return 0;
	err=i2c_smbus_write_byte_data(c,reg,(v&~mask)|max_code);
	if(err<0)return err;
	v=i2c_smbus_read_byte_data(c,reg);
	if(v<0)return v;
	return (v&mask)<=max_code?0:-EIO;
}
static int usb_limits(struct i2c_client *c)
{
	int ret=cap_field(c,0x00,0x3f,(500-100)/50);
	if(ret)return ret;
	return cap_field(c,0x06,0xfc,((4352-3840)/16)<<2);
}
/* Read the contract from TCPM, never infer it just from DCP or "PD" (which
 * can be set before PS_RDY). For this fixed sink, supply_voltage only
 * becomes 9000 after PS_RDY. Check the independent charger ADC as well. */
static int value(struct power_supply *s, enum power_supply_property p)
{
	union power_supply_propval v;
	if (!s || power_supply_get_property(s, p, &v))
		return -ENODATA;
	return v.intval;
}
static int contract(void)
{
	struct power_supply *pd = power_supply_get_by_name("tcpm-source-psy-t811m-pd");
	int ma = 0, type;

	if (!pd) return 0;
	/* tcpm_pd_select_pdo marks a PPS-capable source PD_PPS even
	 * for a fixed contract. Exclude programmable mode (ONLINE=2). */
	type = value(pd, POWER_SUPPLY_PROP_USB_TYPE);
	if (value(pd, POWER_SUPPLY_PROP_ONLINE) == 1 &&
	    (type == POWER_SUPPLY_USB_TYPE_PD || type == POWER_SUPPLY_USB_TYPE_PD_PPS) &&
	    value(pd, POWER_SUPPLY_PROP_VOLTAGE_MIN) == 9000000 &&
	    value(pd, POWER_SUPPLY_PROP_VOLTAGE_MAX) == 9000000 &&
	    value(pd, POWER_SUPPLY_PROP_VOLTAGE_NOW) == 9000000)
		ma = clamp(value(pd, POWER_SUPPLY_PROP_CURRENT_NOW) / 1000, 0, 2000);
	power_supply_put(pd);
	return ma;
}
/* Report source capabilities separately from actual input current limits. */
static ssize_t pd_contract_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct power_supply *pd = power_supply_get_by_name("tcpm-source-psy-t811m-pd");
	int n;
	if (!pd) return -ENODEV;
	n = sysfs_emit(buf, "online=%d type=%d pps_source=%d uV=%d uA=%d fixed9_ma=%d\n",
		value(pd, POWER_SUPPLY_PROP_ONLINE), value(pd, POWER_SUPPLY_PROP_USB_TYPE),
		value(pd, POWER_SUPPLY_PROP_USB_TYPE) == POWER_SUPPLY_USB_TYPE_PD_PPS,
		value(pd, POWER_SUPPLY_PROP_VOLTAGE_NOW), value(pd, POWER_SUPPLY_PROP_CURRENT_NOW), contract());
	power_supply_put(pd);
	return n;
}
static DEVICE_ATTR_RO(pd_contract);
static struct attribute *contract_attrs[] = { &dev_attr_pd_contract.attr, NULL };
static const struct attribute_group contract_group = { .attrs = contract_attrs };
static const struct attribute_group *contract_groups[] = { &contract_group, NULL };
/* Don't wait for the next periodic poll after TCPM reports a change. */
static int pd_changed(struct notifier_block *nb, unsigned long event, void *arg)
{
	struct monitor *m = container_of(nb, struct monitor, changed);
	struct power_supply *pd = arg;
	unsigned long flags;
	if (event != PSY_EVENT_PROP_CHANGED || strcmp(pd->desc->name, "tcpm-source-psy-t811m-pd"))
		return NOTIFY_DONE;
	spin_lock_irqsave(&m->lock, flags);
	if (!m->paused)
		mod_delayed_work(system_wq, &m->update, 0);
	spin_unlock_irqrestore(&m->lock, flags);
	return NOTIFY_OK;
}
static void pause_updates(struct monitor *m, bool paused)
{
	unsigned long flags;
	spin_lock_irqsave(&m->lock, flags);
	m->paused = paused;
	spin_unlock_irqrestore(&m->lock, flags);
}
static bool normal_battery(int *battery_uv)
{
	struct power_supply *bat = power_supply_get_by_name("battery");
	int soc, temp, uv, good;

	if (!bat) return false;
	soc = value(bat, POWER_SUPPLY_PROP_CAPACITY);
	temp = value(bat, POWER_SUPPLY_PROP_TEMP);
	uv = value(bat, POWER_SUPPLY_PROP_VOLTAGE_NOW);
	good = value(bat, POWER_SUPPLY_PROP_HEALTH);
	power_supply_put(bat);
	if (battery_uv)
		*battery_uv = uv;
	return soc >= 1 && soc < 80 && temp >= 160 && temp < 390 &&
		uv >= 3300000 && uv < 4300000 && good == POWER_SUPPLY_HEALTH_GOOD;
}
/* ICC is REG04[6:0], in 60 mA steps. No user-writable property. The
 * cooler may reduce the limit. Only undo our own reduction, never override
 * a changed register, and never exceed the observed LK cap (0x21). */
static int update_ichg_locked(struct monitor *m, bool allow_restore)
{
	struct i2c_client *c = m->client;
	int raw, target, ret;
	if (m->ichg_cap < 0 && m->ichg_saved < 0)
		return 0;
	raw = i2c_smbus_read_byte_data(c, 4);
	if (raw < 0)
		return raw;
	if (raw != m->ichg_ours) {
		m->ichg_saved = -1;
		m->ichg_ours = -1;
	}
	target = m->ichg_cap < 0 ? 0x7f : m->ichg_cap;
	if (target < (raw & 0x7f)) {
		if (m->ichg_saved < 0)
			m->ichg_saved = min(raw & 0x7f, 0x21);
	} else {
		int timer, ctrl, status, faults;
		if (m->ichg_saved < 0 || !allow_restore || (raw & 0x80))
			return 0;
		target = min(target, m->ichg_saved);
		if (target <= raw)
			return 0;
		timer = i2c_smbus_read_byte_data(c, 7);
		ctrl = i2c_smbus_read_byte_data(c, 3);
		status = i2c_smbus_read_byte_data(c, 0x0b);
		faults = i2c_smbus_read_byte_data(c, 0x0c);
		if (timer < 0 || !(timer & 8) || ctrl < 0 || (ctrl & 0x30) != 0x10 ||
		    status < 0 || !(status & 4) || (status >> 5) == 7 || faults != 0)
			return 0;
	}
	target |= raw & 0x80;
	if (i2c_smbus_read_byte_data(c, 4) != raw)
		return -EAGAIN;
	ret = i2c_smbus_write_byte_data(c, 4, target);
	if (ret < 0)
		return ret;
	if (i2c_smbus_read_byte_data(c, 4) != target)
		return -EIO;
	m->ichg_ours = target;
	if ((target & 0x7f) == m->ichg_saved)
		m->ichg_saved = m->ichg_ours = -1;
	return 0;
}

static int set_thermal_limit(struct power_supply *psy, enum power_supply_property prop,
			     const union power_supply_propval *value)
{
	struct monitor *m = power_supply_get_drvdata(psy);
	int ret;
	if (prop != POWER_SUPPLY_PROP_CONSTANT_CHARGE_CURRENT_MAX ||
	    value->intval < -1 || value->intval > 2600000)
		return -EINVAL;
	mutex_lock(&m->thermal_lock);
	m->ichg_cap = value->intval == -1 ? -1 : value->intval / 60000;
	ret = update_ichg_locked(m, false);
	/* Match the existing restricted-mode limit immediately. Never
	 * raise a lower limit and never restore from the cooling callback. */
	if (m->ichg_cap >= 0) {
		int err = cap_field(m->client, 0, 0x3f, (500 - 100) / 50);
		if (!ret)
			ret = err;
	}
	mutex_unlock(&m->thermal_lock);
	return ret;
}

static int apply_limit(struct i2c_client *c, int ma)
{
	int v, code, err;
	if (ma <= 500) return usb_limits(c);
	if (cap_field(c,0x06,0xfc,((4352-3840)/16)<<2)) return -EIO;
	v = i2c_smbus_read_byte_data(c, 0);
	if (v < 0) return v;
	code = (ma - 100) / 50;
	if ((v & 0x80) || contract() < ma) return usb_limits(c);
	if ((v & 63) == code) return 0;
	err = i2c_smbus_write_byte_data(c, 0, (v & ~63) | code);
	if (err < 0) return err;
	v = i2c_smbus_read_byte_data(c, 0);
	return v >= 0 && (v & 63) == code ? 0 : -EIO;
}
/* Fixed-9 V only. The original fast-charge gate remains authoritative.
 * At the old 4.30 V trip, reducing IIN to 500 mA dropped terminal voltage
 * by ~50 mV, allowing a jump straight back to 2 A. Ratchet down while
 * approaching that threshold and retain the tighter bound across suspend.
 * Only a confirmed detach or a much lower valid cell voltage releases it.
 * Called by the single update work item, never from thermal callbacks. */
static int taper_limit(struct monitor *m, int ma, int uv)
{
	int cap = m->taper_ma;

	if (ma > 500 && uv >= 3300000 && uv < 4150000)
		cap = 0;
	if (uv >= 4300000 && uv <= 4500000) {
		if (!cap || cap > 700)
			cap = 700;
		else if (cap > 500)
			cap -= 100;
		if (cap < 500)
			cap = 500;
		ma = 500;
	} else if (ma > 500 && uv >= 4275000) {
		if (!cap || cap > 900)
			cap = 900;
		else if (uv >= 4290000 && cap > 600)
			cap -= 50;
	}
	m->taper_ma = cap;
	return cap ? min(ma, cap) : ma;
}
static void update(struct work_struct *w)
{
	struct monitor *m = container_of(to_delayed_work(w),struct monitor,update);
	struct i2c_client *c = m->client;
	int reg = i2c_smbus_read_byte_data(c, 0x0b);
	int battery_uv = 0;
	int ma = 500, bus, cfg, adc, ichg, timer, key, pd = 0;
	bool online = reg >= 0 && (reg & 4) && (reg >> 5) != 7;

	if (online) {
		cfg = i2c_smbus_read_byte_data(c, 2);
		adc = i2c_smbus_read_byte_data(c, 0x11);
		bus = adc >= 0 && (adc & 128) ? 2600 + (adc & 127) * 100 : 0;
		/* Only trust a completed conversion. Leave BC1.2 and HV bits alone. */
		if (cfg >= 0 && !(cfg & 0x80) && m->sampled) {
			WRITE_ONCE(m->mv, bus);
			if (bus >= 8500 && bus <= 9500) pd = contract();
		} else WRITE_ONCE(m->mv, 0);
		m->sampled = cfg >= 0 && ((cfg & 0x40) ||
			(!(cfg & 0x82) && !i2c_smbus_write_byte_data(c, 2, cfg | 0x80)));
		/* Never increase ICHG or CV. Require fast-charge state, non-host,
		 * active safety timer, normal battery and two consecutive samples. */
		if (pd > 500 && m->pd && (reg >> 5) >= 3 && (reg & 0x18) == 0x10 &&
		    normal_battery(&battery_uv)) {
			ichg = i2c_smbus_read_byte_data(c, 4);
			timer = i2c_smbus_read_byte_data(c, 7);
			if (ichg > 0 && ichg <= 50 && timer >= 0 && (timer & 8))
				ma = min(pd, m->pd);
		}
		if (battery_uv > 0)
			ma = taper_limit(m, ma, battery_uv);
	} else {
		if (reg >= 0 && !(reg & 4))
			m->taper_ma = 0;
		m->sampled = false;
		WRITE_ONCE(m->mv, 0);
	}
	WRITE_ONCE(m->pd, pd);
	{
		bool ok = online && READ_ONCE(m->ichg_saved) >= 0 && normal_battery(NULL);
		mutex_lock(&m->thermal_lock);
		if (update_ichg_locked(m, ok))
			dev_err_ratelimited(&c->dev, "charger thermal readback failed\n");
		if (m->ichg_cap >= 0 || m->ichg_saved >= 0)
			ma = 500;
		/* Serialize the decision AND input register write against cooling.
		 * A thermal request must not race an old high-current decision. */
		if (apply_limit(c, ma)) {
			ma = 500;
			usb_limits(c);
			dev_err_ratelimited(&c->dev, "SC8989x limits readback failed\n");
		}
		mutex_unlock(&m->thermal_lock);
	}
	key = (reg & 0xfc) | (ma << 8) | (pd << 20);
	if (reg >= 0 && key != m->last) {
		m->last = key;
		power_supply_changed(m->supply);
	}
	schedule_delayed_work(&m->update, online ? 2*HZ : 4*HZ);
}
static int pause_monitor(struct device *dev)
{
	struct monitor *m = dev_get_drvdata(dev);
	pause_updates(m, true);
	cancel_delayed_work_sync(&m->update);
	m->sampled = false;
	WRITE_ONCE(m->mv, 0);
	WRITE_ONCE(m->pd, 0);
	if (usb_limits(m->client)) { pause_updates(m, false); schedule_delayed_work(&m->update, HZ); return -EIO; }
	return 0;
}
static int resume_monitor(struct device *dev)
{
	struct monitor *m = dev_get_drvdata(dev);
	pause_updates(m, false);
	schedule_delayed_work(&m->update, 0);
	return 0;
}
static DEFINE_SIMPLE_DEV_PM_OPS(pm_ops, pause_monitor, resume_monitor);
static int probe(struct i2c_client *c)
{
	struct monitor *m;
	/* The gauge uses a vendor "charger" reference instead of the core
	 * power-supplies property. Route cable changes to its registered
	 * external_power_changed callback, without changing any limits. */
	static char *consumers[] = { "battery" };
	struct power_supply_config cfg = {
		.fwnode = dev_fwnode(&c->dev),
		.supplied_to = consumers,
		.num_supplicants = ARRAY_SIZE(consumers),
	};
	int id;
	if (c->addr!=0x6a || c->adapter->nr!=5) return -ENODEV;
	id=i2c_smbus_read_byte_data(c,0x14);
	if (id<0) return id;
	dev_info(&c->dev,"T811M SouthChip ID %#x, status %#x\n",id,i2c_smbus_read_byte_data(c,0x0b));
	dev_info(&c->dev,"T811M limits iin=%#x adc=%#x ctrl=%#x ichg=%#x cv=%#x timer=%#x vbus=%#x\n",i2c_smbus_read_byte_data(c,0),i2c_smbus_read_byte_data(c,2),i2c_smbus_read_byte_data(c,3),i2c_smbus_read_byte_data(c,4),i2c_smbus_read_byte_data(c,6),i2c_smbus_read_byte_data(c,7),i2c_smbus_read_byte_data(c,0x11));
	if ((id&~0x40)!=0x24) return -ENODEV;
	if (usb_limits(c))return -EIO;
	m=devm_kzalloc(&c->dev,sizeof(*m),GFP_KERNEL);
	if(!m) return -ENOMEM;
	mutex_init(&m->thermal_lock);
	m->ichg_saved=m->ichg_ours=m->ichg_cap=-1;
	m->client=c;
	m->last=-1;
	cfg.drv_data=m;
	cfg.attr_grp=contract_groups;
	spin_lock_init(&m->lock);
	m->changed.notifier_call=pd_changed;
	i2c_set_clientdata(c,m);
	INIT_DELAYED_WORK(&m->update,update);
	m->supply=devm_power_supply_register(&c->dev,&desc,&cfg);
	if(IS_ERR(m->supply)) return PTR_ERR(m->supply);
	id=power_supply_reg_notifier(&m->changed);
	if (id) return id;
	schedule_delayed_work(&m->update,HZ);
	return 0;
}
static void detach(struct i2c_client *c)
{
	struct monitor *m=i2c_get_clientdata(c);
	power_supply_unreg_notifier(&m->changed);
	cancel_delayed_work_sync(&m->update);
	usb_limits(c);
}
static const struct of_device_id ids[]={{.compatible="sc,sc8989x_charger"},{}};
MODULE_DEVICE_TABLE(of,ids);
static struct i2c_driver monitor_driver={
	.driver={.name="t811m-sc8989x",.of_match_table=ids,.pm=pm_sleep_ptr(&pm_ops)},
	.probe=probe,.remove=detach,
};
module_i2c_driver(monitor_driver);
MODULE_LICENSE("GPL");
