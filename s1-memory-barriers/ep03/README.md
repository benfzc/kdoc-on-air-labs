# 第一季第 3 集：barrier 有哪幾種，又不能保證什麼

五個小題目，對應節目的「單方下屏障沒有用」和「單向旋轉門不是全屏障」。

| 題目 | 在問什麼 |
|---|---|
| [mp-once](mp-once.litmus) | 放貨、舉旗子，兩邊都沒有 barrier |
| [mp-wmb-only](mp-wmb-only.litmus) | 只有寫的一方放 `smp_wmb()` |
| [mp-acqrel](mp-acqrel.litmus) | `smp_store_release()` 配 `smp_load_acquire()` |
| [sb-acqrel](sb-acqrel.litmus) | 「先寫後讀」，用 release 和 acquire |
| [sb-mb](sb-mb.litmus) | 「先寫後讀」，用 `smp_mb()` |

`mp` 是 message passing，傳訊息；`sb` 是 store buffering，也就是上一集的實驗一。

## 先猜猜看

- 前三題問：看到旗子，卻拿到舊貨，可能嗎？
- 後兩題問：兩邊都讀到 0，可能嗎？

## 跑跑看

還沒裝 herd7 的話，先做 [herd7 教學](../../docs/setup-herd7.md)。這部分**不用開虛擬機**。新開的終端機，要先執行一次 `eval $(opam env)`。

> kernel 原始碼不是放在 `~/kdoc-lab/linux` 的話，第一行要換成你的路徑。

```bash
cd ~/kdoc-lab/linux/tools/memory-model
herd7 -conf linux-kernel.cfg ~/kdoc-lab/labs/s1-memory-barriers/ep03/mp-once.litmus
herd7 -conf linux-kernel.cfg ~/kdoc-lab/labs/s1-memory-barriers/ep03/mp-wmb-only.litmus
herd7 -conf linux-kernel.cfg ~/kdoc-lab/labs/s1-memory-barriers/ep03/mp-acqrel.litmus
herd7 -conf linux-kernel.cfg ~/kdoc-lab/labs/s1-memory-barriers/ep03/sb-acqrel.litmus
herd7 -conf linux-kernel.cfg ~/kdoc-lab/labs/s1-memory-barriers/ep03/sb-mb.litmus
```

每題只看 `Observation` 那一行：

```text
Observation mp-once Sometimes 1 3
Observation mp-wmb-only Sometimes 1 3
Observation mp-acqrel Never 0 3
Observation sb-acqrel Sometimes 1 3
Observation sb-mb Never 0 3
```

`Sometimes` 是可能發生，`Never` 是不可能。

## 為什麼

**mp-once 都用 ONCE 了，為什麼還會出事？** 因為會對調順序的有兩個：compiler 和 CPU。看寫的這一邊：

```c
msg = 1;
flag = 1;
```

compiler 只看得到這一段，覺得 `msg` 和 `flag` 沒有關係，誰先寫都一樣。它不知道另一顆 CPU 正在看 `flag`。

| 寫法 | compiler 會不會對調 | CPU 會不會對調 |
|---|---|---|
| 兩個都不用 ONCE | 可能 | 可能 |
| 只有 `flag` 用 `WRITE_ONCE` | **還是可能** | 可能 |
| 兩個都用 `WRITE_ONCE`（mp-once） | 不會 | 可能 |
| 兩個都用 `WRITE_ONCE`，中間再加 `smp_wmb()` | 不會 | 不會 |

- 第二列最容易誤會：ONCE 只跟 ONCE 排順序，沒有標記的普通寫入，還是可以搬到它的另一邊。
- CPU 那一欄要看是哪一種。這種連續兩個寫入，ARM 可能對調，x86 不會。kernel 要在各種 CPU 上跑，所以要當作會對調來寫。
- 最後一列也只顧好**寫的這一邊**，讀的那一邊還是會出事，就是下面的 mp-wmb-only。

其他四題：

- **mp-wmb-only 還是會出事**：`smp_wmb()` 只管自己這邊寫出去的順序。讀的那一方還是可能先偷看了貨，再去看旗子。這就是節目說的「單方下屏障，對別人沒有直接強制力」。
- **mp-acqrel 沒事**：release 保證貨先放好，acquire 保證看到旗子之後才拿貨，兩邊剛好配成一對。
- **sb-acqrel 還是會出事**：release 擋的是「前面的不能拖到後面」，acquire 擋的是「後面的不能提早」。程式是先 release 寫入、再 acquire 讀取，兩扇門都沒有擋住這兩件事對調。所以單向旋轉門加起來，**不等於全屏障**。
- **sb-mb 沒事**：先寫後讀，要靠 `smp_mb()`。

## 自己改改看

1. 把 `mp-acqrel.litmus` 的 `smp_load_acquire(flag)` 改成 `READ_ONCE(*flag)`，只留 release。結果會變嗎？
2. 把 `sb-mb.litmus` 其中一邊的 `smp_mb();` 刪掉，另一邊留著。還安全嗎？

<details>
<summary>答案</summary>

兩題都會變成 `Sometimes`。屏障要兩邊都有才有用，這就是下一集的主題。

</details>
