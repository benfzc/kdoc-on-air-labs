# 第一季第 1 集：while 迴圈為什麼卡死

對應節目的「第一站：次數」。迴圈一直看 `stop`，等別的 CPU 把它改成 1。寫法看起來沒錯，卻永遠停不下來。

程式：[once.c](once.c)

## 看重點

兩個函式只差一個地方：

```c
while (!stop)             /* 普通讀取 */
	;

while (!READ_ONCE(stop))  /* 每一圈都真的去讀 */
	;
```

`once.ko` 載入後，會在 CPU 1 開一個執行緒跑其中一個迴圈。0.1 秒後，CPU 0 把 `stop` 設成 1，再等 1 秒，看迴圈有沒有停。

## 跑跑看

還沒有環境的話，先做 [環境教學](../../docs/setup-wsl.md)。

**1. 編範例，放進小系統，重新打包**

> kernel 不是放在 `~/kdoc-lab/linux` 的話，先把 `Makefile` 裡的 `KDIR` 改成你的路徑，下面指令的 `~/kdoc-lab` 也要跟著換。

```bash
cd ~/kdoc-lab/labs/s1-memory-barriers/ep01
make
cp once.ko ~/kdoc-lab/rootfs/
cd ~/kdoc-lab/rootfs
find . | cpio -o -H newc | gzip > ../initramfs.gz
```

**2. 開機**

```bash
cd ~/kdoc-lab
qemu-system-x86_64 -smp 2 -m 1G -nographic -kernel linux/arch/x86/boot/bzImage -initrd initramfs.gz -append "console=ttyS0 quiet"
```

**3. 在虛擬機裡，先跑正確的版本**

```bash
insmod /once.ko once=1
rmmod once
```

```text
once: loading out-of-tree module taints kernel.
once: [READ_ONCE] CPU 0 sets stop = 1
once: reader saw it and stopped
```

這裡的輸出省略了每行前面的時間。`taints kernel` 只是提醒你載入了不是 kernel 內附的 module；如果夾雜幾行 `clocksource`、`tsc` 的訊息，那是虛擬機的時鐘不夠準。兩種都可以忽略。

**4. 再跑有問題的版本**

```bash
insmod /once.ko once=0
top -b -n 1 | head -8
```

```text
once: [plain read] CPU 0 sets stop = 1
once: 1 second later, reader is STILL looping: it never looked at stop again

CPU:   0% usr  56% sys   0% nic  43% idle   0% io   0% irq   0% sirq
  PID  PPID USER     STAT   VSZ %VSZ %CPU COMMAND
   70     2 0        RW       0   0%  48% [once_reader]
```

`stop` 早就是 1 了，`once_reader` 還在空轉。虛擬機有兩顆 CPU，50% 左右就等於吃滿一整顆。它停不下來，所以這時 `rmmod once` 會失敗。

按 `Ctrl+A`，放開，再按 `X` 離開虛擬機。

## 為什麼：看 compiler 做了什麼

不用開虛擬機，在 WSL 裡看編出來的組合語言：

```bash
cd ~/kdoc-lab/labs/s1-memory-barriers/ep01
objdump -d --no-show-raw-insn --disassemble=wait_plain once.ko
objdump -d --no-show-raw-insn --disassemble=wait_once once.ko
```

普通讀取的版本：

```text
0000000000000010 <wait_plain>:
  10:   mov    0x0(%rip),%eax      ← 讀 stop，只有這一次
  16:   test   %eax,%eax
  18:   jne    1c <wait_plain+0xc> ← 不是 0，離開
  1a:   jmp    1a <wait_plain+0xa> ← 自己跳回自己
  1c:   jmp    21 <wait_plain+0x11>
```

`stop` 只在開頭讀一次。是 0 的話，就走到 `1a: jmp 1a`，**自己跳回自己**，迴圈裡面根本沒有讀取。這就是節目裡說的：助理只看了白板一眼，之後都看便利貼。

`READ_ONCE` 的版本：

```text
0000000000000040 <wait_once>:
  40:   mov    0x0(%rip),%eax      ← 讀 stop
  46:   test   %eax,%eax
  48:   je     40 <wait_once>      ← 是 0，回去重讀
  4a:   jmp    4f <wait_once+0xf>
```

沒讀到 1 就跳回 `40`，那一行正是讀 `stop` 的指令，所以每一圈都重讀。

`mov 0x0(%rip)` 的 `0x0` 是暫時的，載入 module 時才會填上 `stop` 真正的位置。你的 compiler 版本不同，位址和寫法可能不一樣，看「有沒有跳回讀取的那一行」就好。

## 自己改改看

每次改完重跑 `make`，先用 `objdump` 看 `wait_plain`，猜猜會不會卡住，再開虛擬機驗證。

1. 在 `wait_plain` 的迴圈裡放一行 `barrier();`。這是節目最後說的「大鎚」。
2. 換成 `cpu_relax();`。kernel 裡空轉等待時，常會看到它。為什麼它也有用？去 `arch/x86/include/asm/vdso/processor.h` 找答案。

<details>
<summary>答案</summary>

兩個都會停。`barrier()` 要 compiler 丟掉手上所有的便利貼，下一圈只好重讀 `stop`。x86 的 `cpu_relax()` 裡面也有同樣的效果（`"memory"` 那個字）。

不過 kernel 的習慣，還是在讀取的地方寫 `READ_ONCE`，清楚告訴讀程式的人：這個變數別人會改。

</details>

## 這個範例沒有示範的

`READ_ONCE` 主要管 compiler。兩個不同變數之間，CPU 看到的先後順序，是第 2 集之後的主題。
