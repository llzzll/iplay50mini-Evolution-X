// SPDX-License-Identifier: GPL-2.0
// T811M MT6789. Uses the MediaTek DVFSRC firmware ABI and the existing
// controller driver. Export the table and the userspace devfreq interface
// used by the device Power HAL. No direct register or voltage writes.
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/devfreq.h>
#include <linux/pm_opp.h>
#include <linux/of.h>
#include <linux/arm-smccc.h>
#include <linux/workqueue.h>
#include <linux/soc/mediatek/mtk_dvfsrc.h>
#include "mtk_sip_svc_ext.h"

#define DDR_LEVELS 7
#define GET_FREQ_COUNT 0x7
#define GET_FREQ_INFO 0x5
#define REQUEST_TIMEOUT_MS 400
struct bridge {
 struct device *ctrl;
 struct devfreq_dev_profile profile;
 unsigned long hz[DDR_LEVELS];
 struct mutex lock;
 struct delayed_work expire;
 unsigned long until;
 unsigned int level;
 unsigned int requests, releases, timeouts;
};

static const u8 dram[] = {0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,4,4,4,5,5,6};
/* Only while explicitly tracing. Freezable, no wake lock or background poll. */
static int monitor_enable(void);
static void monitor_disable(void);
#define CREATE_TRACE_POINTS
#include "t811m_trace.h"

static DEFINE_MUTEX(observer_lock);
static struct bridge *observed;
static bool observing;
static void observe(struct work_struct *work);
static DECLARE_DELAYED_WORK(observer, observe);
static void observe(struct work_struct *work)
{
 struct bridge *b;
 int level = -1;
 mutex_lock(&observer_lock);
 b = observed;
 if (b && observing) {
  mutex_lock(&b->lock);
  if (!mtk_dvfsrc_query_info(b->ctrl, MTK_DVFSRC_CMD_CURR_LEVEL_QUERY, &level)
      && (unsigned int)level < ARRAY_SIZE(dram))
   trace_memory_sample(b->hz[dram[level]] / 1000, b->level, level, b->requests, b->timeouts);
  mutex_unlock(&b->lock);
  queue_delayed_work(system_freezable_power_efficient_wq, &observer, msecs_to_jiffies(20));
 }
 mutex_unlock(&observer_lock);
}
static int monitor_enable(void)
{
 mutex_lock(&observer_lock);
 observing = true;
 if (observed)
  queue_delayed_work(system_freezable_power_efficient_wq, &observer, 0);
 mutex_unlock(&observer_lock);
 return 0;
}
static void monitor_disable(void)
{
 mutex_lock(&observer_lock);
 observing = false;
 mutex_unlock(&observer_lock);
 cancel_delayed_work_sync(&observer);
}

static void release_vote(struct bridge *b)
{
 if (b->level) {
  mtk_dvfsrc_send_request(b->ctrl, MTK_DVFSRC_CMD_DRAM_REQUEST, 0);
  b->level = 0;
  b->releases++;
 }
}
static void expire_vote(struct work_struct *w)
{
 struct bridge *b = container_of(to_delayed_work(w), struct bridge, expire);
 mutex_lock(&b->lock);
 if (b->level && time_after_eq(jiffies, b->until)) {
  b->timeouts++;
  release_vote(b);
 }
 mutex_unlock(&b->lock);
}
static int target(struct device *dev, unsigned long *freq, u32 flags)
{
 struct bridge *b = dev_get_drvdata(dev);
 struct dev_pm_opp *opp;
 unsigned int level;
 unsigned long timeout = msecs_to_jiffies(REQUEST_TIMEOUT_MS);

 opp = devfreq_recommended_opp(dev, freq, flags);
 if (IS_ERR(opp))
  return PTR_ERR(opp);
 *freq = dev_pm_opp_get_freq(opp);
 dev_pm_opp_put(opp);
 for (level = 0; level < DDR_LEVELS; level++)
  if (b->hz[level] == *freq)
   break;
 if (level == DDR_LEVELS)
  return -EINVAL;
 mutex_lock(&b->lock);
 if (level) {
  b->requests++;
  if (level != b->level)
   mtk_dvfsrc_send_request(b->ctrl, MTK_DVFSRC_CMD_DRAM_REQUEST, level);
  b->level = level;
  b->until = jiffies + timeout;
  mod_delayed_work(system_wq, &b->expire, timeout);
 } else {
  cancel_delayed_work(&b->expire);
  release_vote(b);
 }
 mutex_unlock(&b->lock);
 return 0;
}

/* Same combined VCORE/DRAM OPP order as mt6873_data in the MT6789 parent.
 * The SW_REQ field alone only describes an individual software vote. */
static int actual(struct device *dev, unsigned long *hz)
{
 struct bridge *b = dev_get_drvdata(dev);
 int level = -1;
 if (mtk_dvfsrc_query_info(b->ctrl, MTK_DVFSRC_CMD_CURR_LEVEL_QUERY, &level)
     || (unsigned int)level >= ARRAY_SIZE(dram)) {
  *hz = b->hz[0];
  return -EIO;
 }
 *hz = b->hz[dram[level]];
 return 0;
}
static ssize_t dvfsrc_ddr_opp_table_show(struct device *dev,
            struct device_attribute *attr, char *buf)
{
 struct bridge *b = dev_get_drvdata(dev);
 int n = 0, i;
 for (i = 0; i < DDR_LEVELS; i++)
  n += sysfs_emit_at(buf, n, "%lu ", b->hz[i]);
 return n + sysfs_emit_at(buf, n, "\n");
}
static DEVICE_ATTR_RO(dvfsrc_ddr_opp_table);
static ssize_t vote_stats_show(struct device *dev,
            struct device_attribute *attr, char *buf)
{
 struct bridge *b = dev_get_drvdata(dev);
 int n;
 mutex_lock(&b->lock);
 n = sysfs_emit(buf, "level=%u requests=%u releases=%u expirations=%u\n",
   b->level, b->requests, b->releases, b->timeouts);
 mutex_unlock(&b->lock);
 return n;
}
static DEVICE_ATTR_RO(vote_stats);
static struct attribute *attrs[] = {
 &dev_attr_dvfsrc_ddr_opp_table.attr, &dev_attr_vote_stats.attr, NULL
};
static const struct attribute_group group = { .attrs = attrs };

static void clear_vote(struct bridge *b)
{
 cancel_delayed_work_sync(&b->expire);
 mutex_lock(&b->lock);
 release_vote(b);
 mutex_unlock(&b->lock);
}
static int sleep_vote(struct device *dev)
{
 clear_vote(dev_get_drvdata(dev));
 return 0;
}
static const struct dev_pm_ops bridge_pm = { .suspend = sleep_vote };
static void cleanup(void *arg)
{
 struct device *dev = arg;
 mutex_lock(&observer_lock);
 if (observed == dev_get_drvdata(dev))
  observed = NULL;
 mutex_unlock(&observer_lock);
 cancel_delayed_work_sync(&observer);
 clear_vote(dev_get_drvdata(dev));
 dev_pm_opp_remove_all_dynamic(dev);
}
static void unlink_table(void *arg)
{
 sysfs_remove_link(kernel_kobj, "helio-dvfsrc");
}
static int bridge_probe(struct platform_device *pdev)
{
 struct device *dev = &pdev->dev;
 struct devfreq *df;
 struct bridge *b;
 struct arm_smccc_res res;
 int i, err;
 if (!dev->parent || !dev_get_drvdata(dev->parent) ||
     !of_device_is_compatible(dev->parent->of_node, "mediatek,mt6789-dvfsrc"))
  return -ENODEV;
 arm_smccc_smc(MTK_SIP_VCOREFS_CONTROL, GET_FREQ_COUNT, 0, 0, 0, 0, 0, 0, &res);
 if (res.a0 || res.a1 != DDR_LEVELS)
  return -ENODEV;
 b = devm_kzalloc(dev, sizeof(*b), GFP_KERNEL);
 if (!b)
  return -ENOMEM;
 b->ctrl = dev->parent;
 mutex_init(&b->lock);
 INIT_DELAYED_WORK(&b->expire, expire_vote);
 dev_set_drvdata(dev, b);
 for (i = 0; i < DDR_LEVELS; i++) {
  arm_smccc_smc(MTK_SIP_VCOREFS_CONTROL, GET_FREQ_INFO, i, 0, 0, 0, 0, 0, &res);
  if (res.a0 || !res.a1 || res.a1 > ULONG_MAX / 1000)
   return -EINVAL;
  b->hz[i] = res.a1 * 1000;
  if (i && b->hz[i] <= b->hz[i-1])
   return -EINVAL;
 }
 err = devm_add_action_or_reset(dev, cleanup, dev);
 if (err)
  return err;
 for (i = 0; i < DDR_LEVELS; i++) {
  err = dev_pm_opp_add(dev, b->hz[i], 0);
  if (err)
   return err;
 }
 b->profile.target = target;
 b->profile.get_cur_freq = actual;
 b->profile.initial_freq = b->hz[0];
 err = devm_device_add_group(dev, &group);
 if (err)
  return err;
 err = sysfs_create_link(kernel_kobj, &dev->kobj, "helio-dvfsrc");
 if (err)
  return err;
 err = devm_add_action_or_reset(dev, unlink_table, NULL);
 if (err)
  return err;
 df = devm_devfreq_add_device(dev, &b->profile, DEVFREQ_GOV_USERSPACE, NULL);
 if (IS_ERR(df))
  return PTR_ERR(df);
 mutex_lock(&observer_lock);
 observed = b;
 if (observing)
  queue_delayed_work(system_freezable_power_efficient_wq, &observer, 0);
 mutex_unlock(&observer_lock);
 return 0;
}
static struct platform_driver bridge_driver = {
 .probe = bridge_probe,
 .driver = { .name = "mtk-dvfsrc-devfreq", .pm = &bridge_pm },
};
module_platform_driver(bridge_driver);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("T811M MT6789 bounded DDR launch requests");
