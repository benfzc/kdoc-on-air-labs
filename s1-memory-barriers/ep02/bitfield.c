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
#include <linux/atomic.h>
#include <linux/cpumask.h>
#include <linux/module.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>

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
static atomic_t arrived;

/* 兩邊都到了才開始，才會真的同時改。 */
static void meet(void)
{
	atomic_inc(&arrived);
	while (atomic_read(&arrived) < 2)
		cpu_relax();
}

static void change_a(struct work_struct *work)
{
	int i;

	meet();
	for (i = 0; i < TIMES; i++) {
		spin_lock(&lock_a);
		/* 只有我會改 a，上次寫的值怎麼可能不見？ */
		if (s.a != (i & 0xf))
			lost_a++;
		s.a = i + 1;
		spin_unlock(&lock_a);
	}
}
static DECLARE_WORK(on_cpu0, change_a);

static void change_b(struct work_struct *work)
{
	spinlock_t *lock = same_lock ? &lock_a : &lock_b;
	int i;

	meet();
	for (i = 0; i < TIMES; i++) {
		spin_lock(lock);
		if (s.b != (i & 0xf))
			lost_b++;
		s.b = i + 1;
		spin_unlock(lock);
	}
}
static DECLARE_WORK(on_cpu1, change_b);

static int __init bitfield_init(void)
{
	if (!cpu_online(1)) {
		pr_err("bitfield: need 2 CPUs, start QEMU with -smp 2\n");
		return -EINVAL;
	}

	/* CPU 0 改 a，CPU 1 改 b，等兩邊都做完。 */
	schedule_work_on(0, &on_cpu0);
	schedule_work_on(1, &on_cpu1);
	flush_work(&on_cpu0);
	flush_work(&on_cpu1);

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
