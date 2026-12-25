// SPDX-License-Identifier: GPL-2.0
/*
 * kdoc on air 第一季第 2 集：CPU 真的會重排
 *
 *	CPU 0			CPU 1
 *	x = 1			y = 1
 *	r0 = y			r1 = x
 *
 * 照程式的順序，至少有一邊會看到對方寫的 1。
 * 但寫入先放在公文箱，讀取卻偷跑，兩邊就可能都讀到 0。
 *
 *   insmod reorder.ko mb=0   只用 WRITE_ONCE / READ_ONCE
 *   insmod reorder.ko mb=1   中間加上 smp_mb()
 */
#include <linux/atomic.h>
#include <linux/cpumask.h>
#include <linux/module.h>
#include <linux/smp.h>

#define ROUNDS 200000

static bool mb;
module_param(mb, bool, 0444);
MODULE_PARM_DESC(mb, "1: put smp_mb() between the write and the read");

/* 各佔一條 cache line，免得兩個變數黏在一起。 */
static int x ____cacheline_aligned_in_smp;
static int y ____cacheline_aligned_in_smp;
static int r[2];
static atomic_t arrived;

/* 兩顆 CPU 都到了才一起走，並且互相看得到對方前面做的事。 */
static void meet(int target)
{
	atomic_inc(&arrived);
	while (atomic_read(&arrived) < target)
		;
	smp_mb();
}

static void run(void *unused)
{
	int me = smp_processor_id();
	int *mine = me ? &y : &x;
	int *other = me ? &x : &y;
	int i, both_zero = 0;

	for (i = 0; i < ROUNDS; i++) {
		meet(i * 4 + 2);

		WRITE_ONCE(*mine, 1);
		if (mb)
			smp_mb();
		r[me] = READ_ONCE(*other);

		meet(i * 4 + 4);

		/* 兩邊都做完了，由 CPU 0 看結果，順便歸零。 */
		if (me == 0) {
			if (r[0] == 0 && r[1] == 0)
				both_zero++;
			x = 0;
			y = 0;
		}
	}

	if (me == 0)
		pr_info("reorder: [%s] both read 0: %d of %d rounds\n",
			mb ? "smp_mb" : "no barrier", both_zero, ROUNDS);
}

static int __init reorder_init(void)
{
	if (num_online_cpus() != 2) {
		pr_err("reorder: need exactly 2 CPUs, start QEMU with -smp 2\n");
		return -EINVAL;
	}
	on_each_cpu(run, NULL, 1);
	return 0;
}

static void __exit reorder_exit(void)
{
}

module_init(reorder_init);
module_exit(reorder_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("kdoc on air S1E2: the CPU lets a read pass an earlier write");
