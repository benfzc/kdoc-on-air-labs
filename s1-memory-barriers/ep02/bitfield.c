// SPDX-License-Identifier: GPL-2.0
/*
 * kdoc on air 第一季第 2 集：鎖了個寂寞
 *
 * a 和 b 是相鄰的 bitfield，擠在同一個 byte 裡。改其中一個，
 * 其實是「整塊讀出來、改幾個 bit、整塊寫回去」。
 * CPU 0 只改 a，CPU 1 只改 b，各做一百萬次。
 *
 *   insmod bitfield.ko same_lock=0   各用各的鎖
 *   insmod bitfield.ko same_lock=1   用同一把鎖
 */
#include <linux/completion.h>
#include <linux/cpumask.h>
#include <linux/err.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/sched/task.h>
#include <linux/spinlock.h>

#define TIMES 1000000

static bool same_lock;
module_param(same_lock, bool, 0444);
MODULE_PARM_DESC(same_lock, "1: both fields share one lock");

static struct {
	unsigned int a : 4;
	unsigned int b : 4;
} s;

static DEFINE_SPINLOCK(lock_a);
static DEFINE_SPINLOCK(lock_b);
static int lost_a, lost_b;
static DECLARE_COMPLETION(b_done);

static void change_a(void)
{
	int i;

	for (i = 0; i < TIMES; i++) {
		spin_lock(&lock_a);
		/* 只有我會改 a，上次寫的值怎麼可能不見？ */
		if (s.a != (i & 0xf))
			lost_a++;
		s.a = i + 1;
		spin_unlock(&lock_a);
	}
}

static void change_b(void)
{
	spinlock_t *lock = same_lock ? &lock_a : &lock_b;
	int i;

	for (i = 0; i < TIMES; i++) {
		spin_lock(lock);
		if (s.b != (i & 0xf))
			lost_b++;
		s.b = i + 1;
		spin_unlock(lock);
	}
}

static int thread_b(void *unused)
{
	change_b();
	complete(&b_done);
	return 0;
}

static int __init bitfield_init(void)
{
	struct task_struct *t;

	if (!cpu_online(1)) {
		pr_err("bitfield: need 2 CPUs, start QEMU with -smp 2\n");
		return -EINVAL;
	}

	/* CPU 1 改 b，我自己在這裡改 a。 */
	t = kthread_create_on_cpu(thread_b, NULL, 1, "bitfield_b/%u");
	if (IS_ERR(t))
		return PTR_ERR(t);
	get_task_struct(t);
	wake_up_process(t);
	change_a();

	wait_for_completion(&b_done);
	kthread_stop(t);	/* 等執行緒真的結束，之後才能安全卸載 */
	put_task_struct(t);

	pr_info("bitfield: [%s] a was overwritten %d times, b %d times\n",
		same_lock ? "same lock" : "two locks", lost_a, lost_b);
	return 0;
}

static void __exit bitfield_exit(void)
{
}

module_init(bitfield_init);
module_exit(bitfield_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("kdoc on air S1E2: neighbouring bitfields need the same lock");
