// SPDX-License-Identifier: GPL-2.0
// T811M has two alternative Type-C controllers described on one interrupt.
// Use the measured HUSB311. Use sink-only TCPM with the two fixed board PDOs.
#include <linux/module.h>
#include <linux/interrupt.h>
#include <linux/usb/tcpci.h>
#include <linux/i2c.h>
#include <linux/of.h>
#include <linux/extcon-provider.h>
#include <linux/workqueue.h>
#include <linux/platform_device.h>
#include <linux/property.h>
#include <linux/regmap.h>
#include <linux/of_gpio.h>
#include <linux/gpio.h>
#include <linux/usb/pd.h>
#include <linux/usb/role.h>
#include <linux/pm_wakeirq.h>

/* Use a child with its own fwnode: the stock controller only has MTK pd-data. */
static const u32 sink[] = {
	PDO_FIXED(5000, 2000, PDO_FIXED_USB_COMM),
	PDO_FIXED(9000, 2000, 0),
};
static const struct property_entry conn_props[] = {
	PROPERTY_ENTRY_STRING("power-role", "sink"),
	PROPERTY_ENTRY_STRING("data-role", "device"),
	PROPERTY_ENTRY_U32_ARRAY("sink-pdos", sink),
	PROPERTY_ENTRY_U32("op-sink-microwatt", 2500000),
	{}
};
static const struct software_node nodes[] = {
	{ .name = "t811m-pd" },
	{ .name = "connector", .parent = &nodes[0], .properties = conn_props },
	{}
};
static const struct regmap_config config = {
	.reg_bits = 8, .val_bits = 8, .max_register = 0xff,
};
static int no_source(struct tcpci *tc, struct tcpci_data *data, bool source, bool sinking)
{
	/* Charging path belongs to the independent SC8989x. */
	return source ? -EPERM : 1;
}
static int no_vconn(struct tcpci *tc, struct tcpci_data *data, bool enable)
{
	return enable ? -EPERM : 0;
}
struct port {
	struct i2c_client *client;
	struct extcon_dev *ext;
	struct delayed_work work;
	struct tcpci *tcpc;
	struct usb_role_switch *sw;
	int applied;
	bool wake;
	int irq;
};
static irqreturn_t process_alert(int irq, void *arg)
{
	struct port *p = arg;
	irqreturn_t result;

	/* Let the debounced VBUS notification reach MUSB after resume. */
	pm_wakeup_event(&p->client->dev, 1200);
	result = tcpci_irq(p->tcpc);

	/* The controller masks in both CC and VBUS changes. Coalesce
	 * negotiation bursts, and only touch the bus while thawed. */
	if (result == IRQ_HANDLED)
		mod_delayed_work(system_freezable_wq, &p->work, msecs_to_jiffies(60));
	return result;
}
/* GKI exports the device-bound software-node API. Tie each node to
 * a platform device, so connector has the PD fwnode as its parent.
 * Teardown unwinds TCPM, connector, then PD, in reverse registration order. */
static void remove_child(void *arg)
{
	struct platform_device *pdev = arg;

	device_remove_software_node(&pdev->dev);
	platform_device_unregister(pdev);
}
static struct platform_device *new_child(struct device *owner,
	struct device *parent, const char *name, const struct software_node *node)
{
	struct platform_device_info info = {
		.name = name, .id = PLATFORM_DEVID_NONE, .parent = parent,
	};
	struct platform_device *pdev = platform_device_register_full(&info);
	int err;

	if (IS_ERR(pdev))
		return pdev;
	err = device_add_software_node(&pdev->dev, node);
	if (err) {
		platform_device_unregister(pdev);
		return ERR_PTR(err);
	}
	err = devm_add_action_or_reset(owner, remove_child, pdev);
	return err ? ERR_PTR(err) : pdev;
}
static void remove_tcpc(void *arg)
{
	tcpci_unregister_port(arg);
}
static int start_pd(struct i2c_client *c)
{
	struct device *dev = &c->dev;
	struct platform_device *child, *connector;
	struct tcpci_data *data;
	struct tcpci *tcpc;
	struct device_node *pd;
	u32 pdo[2];
	int gpio, irq, err;
	struct port *p = i2c_get_clientdata(c);
	pd = of_get_child_by_name(dev->of_node, "pd-data");
	if (!pd) return -ENODEV;
	err = of_property_read_u32_array(pd, "pd,sink-pdo-data", pdo, 2);
	of_node_put(pd);
	if (err || pdo[0] != PDO_FIXED(5000, 2000, 0) || pdo[1] != sink[1])
		return -EINVAL;
	gpio = of_get_named_gpio(dev->of_node, "husb311pd,intr_gpio", 0);
	if (gpio < 0) return gpio;
	err = devm_gpio_request_one(dev, gpio, GPIOF_IN, "husb311-irq");
	if (err) return err;
	irq = gpio_to_irq(gpio);
	if (irq < 0) return irq;
	data = devm_kzalloc(dev, sizeof(*data), GFP_KERNEL);
	if (!data) return -ENOMEM;
	data->regmap = devm_regmap_init_i2c(c, &config);
	if (IS_ERR(data->regmap)) return PTR_ERR(data->regmap);
	data->TX_BUF_BYTE_x_hidden = true;
	data->set_vbus = no_source;
	data->set_vconn = no_vconn;
	child = new_child(dev, dev, "t811m-pd", &nodes[0]);
	if (IS_ERR(child)) return PTR_ERR(child);
	connector = new_child(dev, &child->dev, "t811m-pd-connector", &nodes[1]);
	if (IS_ERR(connector)) return PTR_ERR(connector);
	tcpc = tcpci_register_port(&child->dev, data);
	if (IS_ERR(tcpc)) return PTR_ERR(tcpc);
	err = devm_add_action_or_reset(dev, remove_tcpc, tcpc);
	if (err) return err;
	dev_info(dev, "T811M HUSB311 sink-only TCPM irq %d\n", irq);
	p->tcpc = tcpc;
	err = devm_request_threaded_irq(dev, irq, NULL, process_alert,
		IRQF_ONESHOT | IRQF_TRIGGER_LOW, "husb311", p);
	if (!err)
		WRITE_ONCE(p->irq, irq);
	return err;
}
static const unsigned int cables[]={EXTCON_USB, EXTCON_NONE};
/* Stock DT has usb-role-switch on usb0 and an endpoint to the
 * original MTK extcon driver. Our HUSB311 extcon is a different
 * provider, so notify the role switch of the actual controller too.
 * MUSB get_role maps both NONE and DEVICE to DEVICE; cache only
 * successful set_role operations. Never request HOST or source VBUS.
 */
static int apply_vbus(struct port *p, bool present)
{
	enum usb_role role = present ? USB_ROLE_DEVICE : USB_ROLE_NONE;
	int ret;

	if (!p->sw) {
		struct device_node *np = of_find_compatible_node(NULL, NULL,
						"mediatek,mt6789-usb20");
		if (!np)
			return -ENODEV;
		p->sw = usb_role_switch_find_by_fwnode(of_fwnode_handle(np));
		of_node_put(np);
		if (!p->sw)
			return -EPROBE_DEFER;
	}
	if (p->applied == role)
		return 0;
	ret = usb_role_switch_set_role(p->sw, role);
	if (!ret)
		p->applied = role;
	return ret;
}

static void status_work(struct work_struct *w)
{
	struct port *p=container_of(to_delayed_work(w),struct port,work);
	int value = i2c_smbus_read_byte_data(p->client, TCPC_POWER_STATUS);
	unsigned long retry = 3 * HZ;

	if (value >= 0) {
		bool present = !!(value & TCPC_POWER_STATUS_VBUS_PRES);
		int ret = apply_vbus(p, present);

		if (ret)
			dev_err_ratelimited(&p->client->dev, "USB role failed %d\n", ret);
		else if (!present && READ_ONCE(p->irq) > 0)
			retry = 30 * HZ;
		if (extcon_get_state(p->ext, EXTCON_USB) != present)
			extcon_set_state_sync(p->ext, EXTCON_USB, present);
	}
	queue_delayed_work(system_freezable_wq, &p->work, retry);
}
static int resume_port(struct device *dev)
{
	struct port *p = dev_get_drvdata(dev);

	mod_delayed_work(system_freezable_wq, &p->work, 0);
	return 0;
}
static DEFINE_SIMPLE_DEV_PM_OPS(port_pm, NULL, resume_port);

static int identify(struct i2c_client *c)
{
	struct port *p;
	int id,ret;
	if (c->adapter->nr!=6) return -ENODEV;
	if (c->addr!=0x4e) return -ENODEV;
	id=i2c_smbus_read_word_data(c,TCPC_VENDOR_ID);
	if (id!=0x2e99 || i2c_smbus_read_word_data(c,TCPC_PRODUCT_ID)!=0x0311) return -ENODEV;
	dev_info(&c->dev,"T811M HUSB311 VBUS monitor active\n");
	p=devm_kzalloc(&c->dev,sizeof(*p),GFP_KERNEL);
	if (!p)return -ENOMEM;
	p->client=c;
	p->applied = -1;
	p->ext=devm_extcon_dev_allocate(&c->dev,cables);
	if (IS_ERR(p->ext))return PTR_ERR(p->ext);
	ret=devm_extcon_dev_register(&c->dev,p->ext);
	if (ret)return ret;
	i2c_set_clientdata(c,p);
	INIT_DELAYED_WORK(&p->work,status_work);
	ret=start_pd(c);
	if(ret)dev_err(&c->dev,"T811M TCPM unavailable %d, VBUS monitor only\n",ret);
	if (!ret && p->irq > 0) {
		ret = device_init_wakeup(&c->dev, true);
		if (!ret) {
			ret = dev_pm_set_wake_irq(&c->dev, p->irq);
			if (!ret)
				p->wake = true;
			else
				device_init_wakeup(&c->dev, false);
		}
		if (ret)
			dev_warn(&c->dev, "USB wake IRQ unavailable %d\n", ret);
	}
	mod_delayed_work(system_freezable_wq, &p->work, 0);
	return 0;
}
static void stop(struct i2c_client *c)
{
	struct port *p=i2c_get_clientdata(c);
	if (p->wake) {
		dev_pm_clear_wake_irq(&c->dev);
		device_init_wakeup(&c->dev, false);
	}
	if (p->irq > 0)
		devm_free_irq(&c->dev, p->irq, p);
	cancel_delayed_work_sync(&p->work);
	usb_role_switch_put(p->sw);
}
static const struct of_device_id ids[]={
	{.compatible="hynetek,husb311"},{}
};
static struct i2c_driver port_driver={
	.driver={.name="t811m-port",.of_match_table=ids,.pm=pm_sleep_ptr(&port_pm)},.probe=identify,.remove=stop,
};
module_i2c_driver(port_driver);
MODULE_LICENSE("GPL");
