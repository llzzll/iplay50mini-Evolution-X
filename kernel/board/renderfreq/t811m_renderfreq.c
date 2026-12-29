// SPDX-License-Identifier: GPL-2.0
// T811M / MT6789: transient schedutil hint for a busy HWUI RenderThread.
// No changes to task affinities, OPPs, or thermal/power limits.
#include <linux/module.h>
#include <linux/cpufreq.h>
#include <linux/sched.h>
#include <linux/sched/cpufreq.h>
#include <linux/jiffies.h>
#include <trace/hooks/sched.h>

#define LITTLE_CPUS 6
#define FRAME_KHZ 1300000UL
#define WINDOW msecs_to_jiffies(24)
/* On this board the launch HAL raises policy0's minimum to >= 1.9 GHz.
 * Only bridge its release while the compositor is actually drawing. */
#define COMPOSE_KHZ 1600000UL
#define LAUNCH_TAIL msecs_to_jiffies(84)
#define COMPOSE_WINDOW msecs_to_jiffies(16)
static unsigned long launch_until;
static unsigned long compose_until;
static unsigned long last_sample;
static unsigned long expires;
static bool active;
module_param(active, bool, 0444);

static void sample(void *data, struct rq *rq)
{
 unsigned long now;
 if (raw_smp_processor_id() >= LITTLE_CPUS || !current->mm ||
     task_nice(current) >= 0)
  return;
 now = jiffies;
 if (!memcmp(current->comm, "RenderEngine", sizeof("RenderEngine"))) {
  if (time_before(now, READ_ONCE(launch_until)))
   WRITE_ONCE(compose_until, now + COMPOSE_WINDOW);
  return;
 }
 if (memcmp(current->comm, "RenderThread", sizeof("RenderThread")))
  return;
 // Two tick samples within the window avoid boosting isolated short draws.
 if (time_before(now, READ_ONCE(last_sample) + WINDOW))
  WRITE_ONCE(expires, now + WINDOW);
 WRITE_ONCE(last_sample, now);
}

static void map_freq(void *data, unsigned long util, unsigned long freq,
                     unsigned long cap, unsigned long *next,
                     struct cpufreq_policy *policy, bool *need_update)
{
 unsigned long now, floor = 0;
 if (*next || !cap || policy->cpu >= LITTLE_CPUS)
  return;
 now = jiffies;
 if (READ_ONCE(policy->min) >= 1900000U) {
  WRITE_ONCE(launch_until, now + LAUNCH_TAIL);
  return;
 }
 if (!util)
  return;
 if (time_before(now, READ_ONCE(expires)))
  floor = FRAME_KHZ;
 if (time_before(now, READ_ONCE(launch_until)) &&
     time_before(now, READ_ONCE(compose_until)))
  floor = COMPOSE_KHZ;
 // No timer, affinity change or persistent floor. schedutil resolves
 // the result against the current policy including thermal constraints.
 if (floor && map_util_freq(util, freq, cap) < floor)
  *next = min_t(unsigned long, READ_ONCE(policy->max), floor);
}

/* Wakeup only. SD_BALANCE_WAKE == WF_TTWU on android17-6.18. */
#define T811M_WAKE 0x08
#define NAMED(p, s) (!memcmp((p)->comm, (s), sizeof(s)))
extern unsigned long uclamp_eff_value(struct task_struct *p, enum uclamp_id id);

static void idle_on(struct task_struct *p, int start, int end, int *dest)
{
 int cpu;

 for (cpu = start; cpu < end && cpu < nr_cpu_ids; ++cpu)
  if (cpumask_test_cpu(cpu, p->cpus_ptr) && cpu_active(cpu) &&
      available_idle_cpu(cpu)) {
   *dest = cpu;
   return;
  }
}

extern bool cpu_busy_with_softirqs(int cpu);

/* During a LAUNCH clamp only, avoid queuing the app's serial path on
 * a low-capacity CPU. Keep an idle previous big core for cache locality.
 * Under contention reuse the previous big core, or distribute the first
 * wake of the two threads across the pair. No affinity or priority change. */
static void fair_wake(void *data, struct task_struct *p, int prev, int sd,
                      int flags, int *dest)
{
 unsigned long demand;
 int cpu;

 if (*dest >= 0 || !(flags & T811M_WAKE) || (flags & 0x40) ||
     prev < 0 || prev >= 8)
  return;
 /* On a UI-thread synchronous Binder transaction the receiving WM
  * worker inherits the caller priority before its wake. Do not raise
  * priority. Use only a free permitted performance CPU in the launch
  * window. A busy performance cluster keeps the normal scheduler path. */
 if (p->mm && !memcmp(p->comm, "binder:", 7)) {
  if (p->prio <= 110 && NAMED(p->group_leader, "system_server") &&
      time_before(jiffies, READ_ONCE(launch_until)) &&
      uclamp_eff_value(p, UCLAMP_MAX) > 348) {
   idle_on(p, LITTLE_CPUS, 8, dest);
   return;
  }
  /* SF completion callbacks take the same BLAST lock as RenderThread.
   * Avoid queuing the receiver on an already occupied little CPU. */
  if (prev < LITTLE_CPUS && current->mm &&
      NAMED(current, "BckgrndExec HP") &&
      NAMED(current->group_leader, "surfaceflinger") &&
      !available_idle_cpu(prev)) {
   idle_on(p, 0, LITTLE_CPUS, dest);
   return;
  }
 }
 /* JPEG snapshot persistence is asynchronous. Keep this background work
  * on a permitted idle efficiency CPU when possible. Never force affinity. */
 if (p->mm && task_nice(p) >= 10 && NAMED(p, "TaskSnapshotPer") &&
     NAMED(p->group_leader, "system_server")) {
  if (prev < LITTLE_CPUS && cpu_active(prev) &&
      cpumask_test_cpu(prev, p->cpus_ptr) && available_idle_cpu(prev))
   *dest = prev;
  else
   idle_on(p, 0, LITTLE_CPUS, dest);
  return;
 }
 if (!time_before(jiffies, READ_ONCE(launch_until)) ||
     !p->mm || task_nice(p) > 0 ||
     (p->pid != p->tgid && !NAMED(p, "RenderThread")))
  return;
 demand = uclamp_eff_value(p, UCLAMP_MIN);
 if (demand != 307 || uclamp_eff_value(p, UCLAMP_MAX) <= 348)
  return;
 if (prev >= LITTLE_CPUS && cpumask_test_cpu(prev, p->cpus_ptr) &&
     cpu_active(prev) && available_idle_cpu(prev)) {
  *dest = prev;
  return;
 }
 idle_on(p, LITTLE_CPUS, 8, dest);
 if (*dest >= 0)
  return;
 cpu = prev >= LITTLE_CPUS ? prev :
       LITTLE_CPUS + ((p->tgid & 1) ^ (p->pid != p->tgid));
 if (cpu < nr_cpu_ids && cpumask_test_cpu(cpu, p->cpus_ptr) &&
     cpu_active(cpu) && !cpu_busy_with_softirqs(cpu))
  *dest = cpu;
}

/* FIFO normally retains the last CPU even after a short launch. Preserve
 * the stock SF main thread and only redirect a wake to a permitted idle
 * CPU. Leave the stock choice in place when there is contention. */
static void rt_wake(void *data, struct task_struct *p, int prev, int sd,
                    int flags, int *dest)
{
 bool render;

 if (*dest >= 0 || !(flags & T811M_WAKE) || prev < 0 || prev >= 8 ||
     p->prio != 97 || p->policy != SCHED_FIFO || !p->mm)
  return;
 /* Break previous-CPU stickiness after launch, never during the boost. */
 if (prev >= LITTLE_CPUS && !(flags & 0x40) &&
     NAMED(p, "InputDispatcher") && NAMED(p->group_leader, "system_server") &&
     !time_before(jiffies, READ_ONCE(launch_until)) &&
     uclamp_eff_value(p, UCLAMP_MIN) <= 300) {
  idle_on(p, 0, LITTLE_CPUS, dest);
  return;
 }
 if (!NAMED(p->group_leader, "surfaceflinger"))
  return;
 render = NAMED(p, "RenderEngine");
 if (render && time_before(jiffies, READ_ONCE(launch_until))) {
  if (prev < LITTLE_CPUS && uclamp_eff_value(p, UCLAMP_MAX) > 348)
   idle_on(p, LITTLE_CPUS, 8, dest);
  return;
 }
 /* Avoid preempting a callback holding the app buffer queue mutex.
  * Reuse the existing selection if no idle efficiency CPU is available. */
 if (render && prev < LITTLE_CPUS && !(flags & 0x40) &&
     !available_idle_cpu(prev) && uclamp_eff_value(p, UCLAMP_MIN) <= 300) {
  idle_on(p, 0, LITTLE_CPUS, dest);
  return;
 }
 if (prev >= LITTLE_CPUS && (render || NAMED(p, "TimerDispatch") ||
     NAMED(p, "app") || NAMED(p, "BckgrndExec WL") ||
     NAMED(p, "BckgrndExec HP")) && uclamp_eff_value(p, UCLAMP_MIN) <= 300)
  idle_on(p, 0, LITTLE_CPUS, dest);
}

static int __init renderfreq_init(void)
{
 int r;
 last_sample = jiffies - WINDOW;
 expires = jiffies;
 launch_until = compose_until = jiffies;
 r = register_trace_android_vh_map_util_freq(map_freq, NULL);
 if (!r) {
  r = register_trace_android_vh_scheduler_tick(sample, NULL);
  if (r)
   unregister_trace_android_vh_map_util_freq(map_freq, NULL);
 }
 active = !r;
 if (r)
  pr_warn("t811m_renderfreq: optional hint unavailable (%d)\n", r);
 if (!r) {
  /* Restricted hooks are permanent. No failure path after registration. */
  int rt = register_trace_android_rvh_select_task_rq_rt(rt_wake, NULL);
  int fair = register_trace_android_rvh_select_task_rq_fair(fair_wake, NULL);
  pr_info("t811m_renderfreq: wake selection rt=%d fair=%d\n", rt, fair);
 }
 return 0;
}
module_init(renderfreq_init);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("T811M short HWUI little-cluster schedutil hint");
