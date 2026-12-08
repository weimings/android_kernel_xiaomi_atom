// SPDX-License-Identifier: GPL-2.0-only
/* MT6873 WMT platform services which must call built-in MMC internals. */
#include <linux/export.h>
#include <linux/mmc/card.h>
#include <linux/printk.h>
#include <linux/rcupdate.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/signal.h>
#include <linux/string.h>
#include <linux/stacktrace.h>
#include "../../mmc/core/sdio_ops.h"

int connectivity_export_mmc_io_rw_direct(struct mmc_card *card, int write,
		unsigned int fn, unsigned int addr, u8 in, u8 *out)
{
	return mmc_io_rw_direct(card, write, fn, addr, in, out);
}
EXPORT_SYMBOL(connectivity_export_mmc_io_rw_direct);

void connectivity_export_show_stack(struct task_struct *task, unsigned long *sp)
{
	show_stack(task, sp, KERN_DEFAULT);
}
EXPORT_SYMBOL(connectivity_export_show_stack);

void connectivity_export_dump_thread_state(const char *name)
{
	struct task_struct *task, *found = NULL;

	if (!name)
		return;
	rcu_read_lock();
	for_each_process(task) {
		if (!strncmp(task->comm, name, TASK_COMM_LEN)) {
			get_task_struct(task);
			found = task;
			break;
		}
	}
	rcu_read_unlock();
	if (found) {
		sched_show_task(found);
		put_task_struct(found);
	}
}
EXPORT_SYMBOL(connectivity_export_dump_thread_state);

void connectivity_export_dump_gpio_info(int start, int end)
{
	pr_warn_ratelimited("WMT GPIO register dump unavailable for pins %d-%d\n", start, end);
}
EXPORT_SYMBOL(connectivity_export_dump_gpio_info);
