# 第一季第 2 集：CPU 真的會重排

兩個小實驗，都對應節目的內容：

1. [reorder.c](reorder.c)：寫入還在公文箱，讀取就偷跑
2. [bitfield.c](bitfield.c)：相鄰的 bitfield 各用各的鎖，鎖了個寂寞

## 看重點

**實驗一**，兩顆 CPU 同時做：

```text
CPU 0           CPU 1
x = 1           y = 1
r0 = y          r1 = x
```

不管誰先誰後，照程式的順序，至少有一邊會看到對方寫的 1。所以 `r0` 和 `r1` 不可能都是 0……才對。

這裡已經用了 `WRITE_ONCE` 和 `READ_ONCE`，compiler 不會亂動。如果還是出現兩個 0，兇手就是 CPU。

**實驗二**，`a` 和 `b` 各佔 4 個 bit，擠在同一個 byte。CPU 0 只改 `a`，CPU 1 只改 `b`，各有各的鎖。看起來沒有人搶，結果呢？

## 跑跑看

還沒有環境的話，先做 [環境教學](../../docs/setup-wsl.md)。

**1. 編範例，放進小系統，重新打包**

> kernel 不是放在 `~/kdoc-lab/linux` 的話，先把 `Makefile` 裡的 `KDIR` 改成你的路徑，下面指令的 `~/kdoc-lab` 也要跟著換。

```bash
cd ~/kdoc-lab/labs/s1-memory-barriers/ep02
make
cp reorder.ko bitfield.ko ~/kdoc-lab/rootfs/
cd ~/kdoc-lab/rootfs
find . | cpio -o -H newc | gzip > ../initramfs.gz
```

**2. 開機**

```bash
cd ~/kdoc-lab
qemu-system-x86_64 -smp 2 -m 1G -nographic -kernel linux/arch/x86/boot/bzImage -initrd initramfs.gz -append "console=ttyS0 quiet"
```

**3. 在虛擬機裡，跑實驗一**

```bash
insmod /reorder.ko mb=0
rmmod reorder
insmod /reorder.ko mb=1
rmmod reorder
```

```text
reorder: [no barrier] both read 0: 43931 of 200000 rounds
reorder: [smp_mb] both read 0: 0 of 200000 rounds
```

「不可能」的結果，20 萬次裡出現了 4 萬多次。中間加一個 `smp_mb()`，就完全消失。數字每次都不一樣，重點是有沒有。

**4. 跑實驗二**

```bash
insmod /bitfield.ko same_lock=0
rmmod bitfield
insmod /bitfield.ko same_lock=1
rmmod bitfield
```

```text
bitfield: [two locks] a was overwritten 16453 times, b 16225 times
bitfield: [same lock] a was overwritten 0 times, b 0 times
```

`a` 明明只有 CPU 0 會改，卻有一萬多次發現值不對。改用同一把鎖就沒事。

這裡省略了每行前面的時間。如果夾雜 `taints kernel`、`clocksource`、`tsc` 的訊息，都可以忽略。

離開虛擬機：按 `Ctrl+A`，放開，再按 `X`。

## 為什麼

**實驗一**：CPU 寫入時，先把資料丟進公文箱（store buffer）就往下走，等一下才真的送出去。接著的讀取沒有等它。兩邊都這樣做，就都看不到對方的新資料。

`smp_mb()` 只管自己這顆 CPU 的順序：**自己**前面的寫入先讓大家看得到，**自己**後面的讀取才能做。它不會叫別顆 CPU 等。所以程式裡，兩邊各有一個：

```text
CPU 0           CPU 1
x = 1           y = 1
smp_mb()        smp_mb()
r0 = y          r1 = x
```

為什麼這樣就不會兩邊都是 0？假設 CPU 0 讀 y 讀到 0，也就是 CPU 1 的 `y = 1` 還沒送到：

1. CPU 0 是先把 `x = 1` 送出去，才去讀 y 的，所以這時候大家已經看得到 `x = 1`。
2. CPU 1 的 `y = 1` 比這更晚才送到，而它要等 y 送到之後，才會去讀 x。
3. 所以 CPU 1 讀 x 的時候，一定讀到 1。

反過來也一樣。**最慢送到的那一邊，一定看得到對方的 1。**

不過，`smp_mb()` 不保證兩邊都讀到 1，還是可能一邊讀到 0、另一邊讀到 1。例如 CPU 0 兩行都做完了，CPU 1 才開始寫 y，那 CPU 0 讀到的 y 當然是 0。這不是錯，它只保證不會**兩邊都是 0**。

如果你要的是「CPU 0 寫完，CPU 1 才准讀」，那要讓 CPU 1 停下來等，得用鎖或 completion 這類工具。

**換一種 CPU，結果會一樣嗎？** 看是哪一種重排：

- 這個實驗：程式是先寫、再讀，結果讀的先做了。x86 和 ARM 都會這樣，所以在你的電腦上就看得到。
- 節目裡的「先放貨、再舉旗子」：兩個都是寫，別人卻先看到旗子，才看到貨。ARM 會這樣，x86 不會，所以在這台虛擬機裡跑不出來。第 3、4 集會用別的工具來看。

**實驗二**：改 4 個 bit，其實是「整個 byte 讀出來、改掉其中 4 個 bit、整個寫回去」。寫回去的時候，把隔壁剛改好的值也一起蓋掉了。

## 自己改改看

1. 把 `reorder.c` 裡的 `smp_mb()` 換成 `smp_wmb()`，再跑 `mb=1`。還擋得住嗎？
2. 只有一邊加 `smp_mb()`，夠不夠？把 `reorder.c` 的 `if (mb)` 改成 `if (mb && me == 0)`，再跑 `mb=1`。
3. 把 `bitfield.c` 的 `a : 4`、`b : 4` 都改成 `: 8`，兩個檢查的 `0xf` 改成 `0xff`，再跑 `same_lock=0`。猜猜看會怎樣？

<details>
<summary>答案</summary>

1. 擋不住，又會出現好幾萬次。`smp_wmb()` 只管「寫和寫」的順序，這裡需要擋的是「先寫後讀」，只有 `smp_mb()` 做得到。
2. 不夠，兩個 0 又出現了，只是次數可能變少。測試時從兩百多次到三萬多次都有。CPU 0 乖乖照順序，但 CPU 1 的讀取還是會偷跑。
3. 測試的 compiler 編出來的程式，沒有再互相蓋掉，因為 8 個 bit 剛好是一個 byte，可以分開寫。但這只是剛好，C 語言沒有保證 bitfield 會這樣做，文件也要求同一組相鄰的 bitfield 用同一把鎖。

</details>
