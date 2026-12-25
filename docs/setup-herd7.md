# 工具教學：用 herd7 列出所有可能的結果

有些順序問題，在你的電腦上怎麼跑都不會出錯，換到手機或開發板的 ARM 晶片才會。所以「跑了一百萬次都沒事」不代表程式是對的。

herd7 換一個做法：它不執行程式，而是照 Linux kernel 的記憶體模型，**把所有可能的結果都列出來**。kernel 開發者也用它檢查 barrier 放得對不對。

先完成 [環境教學](setup-wsl.md) 的第 1、2 步，因為會用到 kernel 原始碼裡的模型檔。kernel 不用先編好。

| | 在測試的電腦上（16 執行緒） |
|---|---|
| 時間 | 約 4 分鐘 |
| 硬碟空間 | 約 1.7 GB |

## herd7 和 kernel 的關係

herd7 不是 kernel 專用的，它是研究記憶體順序的通用工具。可以把它想成**裁判**，比賽規則要另外給：

| | 是什麼 | 在哪裡 |
|---|---|---|
| herd7 | 裁判，照規則列出所有可能的結果 | 等一下要安裝 |
| LKMM（Linux Kernel Memory Model） | 規則，寫著 `READ_ONCE`、`smp_mb()`、RCU 這些保證了什麼 | kernel 原始碼的 `tools/memory-model` |

換一份規則，同一個 herd7 也能檢查 x86、ARM 或 C 語言。

LKMM 不是某一顆 CPU 的規則，而是 kernel 對**所有**支援的 CPU 的共同約定。規則沒有禁止的結果，就算可能發生。所以：

- herd7 說**不可能**：照這份規則，每一種 CPU 上都不會發生。前提是輸出裡沒有出現 `Flag data-race`，有的話要先修好，答案才算數。
- herd7 說**可能**：不能依賴它不會發生，但你手上這顆 CPU 不一定看得到。

## 1. 安裝

herd7 是用 OCaml 語言寫的，要用它的套件工具 opam 來裝。

```bash
sudo apt install -y opam libgmp-dev pkg-config
```

```bash
opam init -n -y --compiler=4.14.2
eval $(opam env)
opam install -y herdtools7
```

- `opam init`：準備一份 OCaml 編譯器，放在 `~/.opam`，不影響系統。`-n` 表示不要改你的 shell 設定。
- `eval $(opam env)`：安裝時的訊息可能會多寫 `--switch=4.14.2`，在這裡效果一樣。它讓目前的終端機找得到 `herd7`。**每次開新的終端機，都要再執行一次。**

確認裝好了：

```bash
herd7 -version
```

kernel 6.18 的說明要求 7.58 以上，測試時裝到的是 7.59。

## 2. 看懂測試檔

副檔名是 `.litmus`，長得像 C：

```c
C mp-once

{}

P0(int *msg, int *flag)
{
	WRITE_ONCE(*msg, 1);
	WRITE_ONCE(*flag, 1);
}

P1(int *msg, int *flag)
{
	int r0;
	int r1;

	r0 = READ_ONCE(*flag);
	r1 = READ_ONCE(*msg);
}

exists (1:r0=1 /\ 1:r1=0)
```

- `P0`、`P1`：兩顆 CPU，同時執行。
- `{}`：變數的初始值，沒寫就是 0。
- `exists`：我要問的結果。`1:r0=1` 是 P1 的 `r0` 等於 1，`/\` 是「而且」。

這題在問：P1 看到旗子舉起來了，拿到的卻是舊貨，**可能嗎？**

## 3. 跑跑看

`-conf linux-kernel.cfg` 就是告訴 herd7：用 LKMM 這份規則來判斷。

一定要先進到模型檔所在的資料夾。它在環境教學第 2 步下載的 kernel 原始碼裡面，不用另外下載。原始碼不是放在 `~/kdoc-lab/linux` 的話，請換成你的路徑：

```bash
cd ~/kdoc-lab/linux/tools/memory-model
herd7 -conf linux-kernel.cfg ~/kdoc-lab/labs/s1-memory-barriers/ep03/mp-once.litmus
```

```text
Test mp-once Allowed
States 4
1:r0=0; 1:r1=0;
1:r0=0; 1:r1=1;
1:r0=1; 1:r1=0;
1:r0=1; 1:r1=1;
Ok
Witnesses
Positive: 1 Negative: 3
Condition exists (1:r0=1 /\ 1:r1=0)
Observation mp-once Sometimes 1 3
```

- `States` 下面是所有可能的結果，這裡有 4 種。
- **看 `Observation` 那一行就好**：
  - `Sometimes`：問的結果可能發生
  - `Never`：不可能發生
  - `Always`：一定會發生

第一行的 `Allowed` 是題目的種類，不是答案，不用管它。

## 常見問題

- **`herd7: command not found`**：這個終端機還沒執行 `eval $(opam env)`。
- **找不到 `linux-kernel.cfg`**：沒有先 `cd` 到 `tools/memory-model`。
- **不想留了**：刪掉 `~/.opam`。如果你本來就有用 opam 裝別的東西，請不要整個刪。
