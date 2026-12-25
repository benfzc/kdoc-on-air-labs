// SPDX-License-Identifier: GPL-2.0
/*
 * kdoc on air 第一季第 1 集：while 迴圈為什麼卡死？
 *
 * CPU 1 的執行緒一直看 stop，等它變成 1。
 * 0.1 秒後，CPU 0 把 stop 設成 1，再給它 1 秒，看它有沒有停下來。
 *
 *   insmod once.ko once=1   用 READ_ONCE 讀 stop
 *   insmod once.ko once=0   普通讀取（會卡住一顆 CPU，只在虛擬機裡跑！）
 */
#include <linux/completion.h>
#include <linux/cpumask.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/sched/task.h>

static bool once = true;
module_param(once, bool, 0444);
MODULE_PARM_DESC(once, "1: use READ_ONCE, 0: plain read");

static int stop;
static DECLARE_COMPLETION(reader_done);

/* noinline：讓兩個函式各自獨立，之後比較容易看組合語言。 */
static noinline void wait_plain(void)
{
	while (!stop)
		;
}

static noinline void wait_once(void)
{
	while (!READ_ONCE(stop))
		;
}

static int reader(void *unused)
{
	if (once)
		wait_once();
	else
		wait_plain();

	complete(&reader_done);
	return 0;
}

static int __init once_init(void)
{
	struct task_struct *t;

	if (!cpu_online(1)) {
		pr_err("once: need 2 CPUs, start QEMU with -smp 2\n");
		return -EINVAL;
	}

	t = kthread_create(reader, NULL, "once_reader");
	if (IS_ERR(t))
		return PTR_ERR(t);
	kthread_bind(t, 1);
	get_task_struct(t);	/* 留著 t，下面的 kthread_stop 還要用 */
	wake_up_process(t);

	msleep(100);
	pr_info("once: [%s] CPU 0 sets stop = 1\n", once ? "READ_ONCE" : "plain read");
	WRITE_ONCE(stop, 1);

	if (wait_for_completion_timeout(&reader_done, HZ)) {
		pr_info("once: reader saw it and stopped\n");
		kthread_stop(t);	/* 等執行緒真的結束，之後才能安全卸載 */
		put_task_struct(t);
		return 0;
	}

	/* 執行緒還在跑這個 module 的程式碼，不能讓人卸載。 */
	__module_get(THIS_MODULE);
	pr_err("once: 1 second later, reader is STILL looping: it never looked at stop again\n");
	return 0;
}

static void __exit once_exit(void)
{
}

module_init(once_init);
module_exit(once_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("kdoc on air S1E1: a loop that never re-reads its flag");
