/* SPDX-License-Identifier: GPL-2.0 */
#undef TRACE_SYSTEM
#define TRACE_SYSTEM t811m
#if !defined(T811M_MEMORY_H) || defined(TRACE_HEADER_MULTI_READ)
#define T811M_MEMORY_H
#include <linux/tracepoint.h>
TRACE_EVENT_FN(memory_sample,
 TP_PROTO(unsigned long khz, unsigned int vote, int level, unsigned int requests, unsigned int timeouts),
 TP_ARGS(khz, vote, level, requests, timeouts),
 TP_STRUCT__entry(
  __field(unsigned long, khz)
  __field(unsigned int, vote)
  __field(int, level)
  __field(unsigned int, requests)
  __field(unsigned int, timeouts)
 ),
 TP_fast_assign(
  __entry->khz = khz;
  __entry->vote = vote;
  __entry->level = level;
  __entry->requests = requests;
  __entry->timeouts = timeouts;
 ),
 TP_printk("khz=%lu vote=%u level=%d requests=%u timeouts=%u",
   __entry->khz, __entry->vote, __entry->level, __entry->requests, __entry->timeouts),
 monitor_enable, monitor_disable
);
#endif
#undef TRACE_INCLUDE_PATH
#define TRACE_INCLUDE_PATH .
#undef TRACE_INCLUDE_FILE
#define TRACE_INCLUDE_FILE t811m_trace
#include <trace/define_trace.h>
