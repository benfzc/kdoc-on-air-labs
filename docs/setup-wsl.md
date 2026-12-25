# 環境教學：在 WSL 裡編 kernel，用 QEMU 開機

做完你會有：一個自己編的 Linux kernel、一個只有幾 MB 的小系統，還有一台幾秒就能開機、弄壞也沒關係的虛擬機。

**為什麼要這麼做？** 範例是 kernel module，會跑在 kernel 裡面，寫錯可能讓整個系統卡住。放進 QEMU，壞掉的只有那台虛擬機。自己編 kernel，則是為了打開平常沒開的檢查功能。

| | 在測試的電腦上（16 執行緒） |
|---|---|
| 安裝套件 | 不到 1 分鐘 |
| 下載原始碼 | 約 1 分鐘 |
| 編譯 kernel | 約 2 分半 |
| 硬碟空間 | 約 3 GB |

執行緒少的電腦，編譯會久很多。測試環境：Windows 11、WSL2、Ubuntu 22.04、gcc 11.4、QEMU 6.2、Linux 6.18。

## 0. 準備 WSL

已經有 WSL2 的 Ubuntu，直接看下面的版本檢查。沒有的話，用系統管理員身分打開 PowerShell，執行後重新開機：

```powershell
wsl --install
```

**接下來的指令都在 Ubuntu 裡執行。** 本來就用 Linux 的人，也可以從這裡開始。

先看 Ubuntu 的版本，建議 **22.04 以上**：

```text
lsb_release -d
```

如果版本太舊，不用升級舊的，在 PowerShell 另外裝一個就好，兩個可以並存：

```powershell
wsl --install -d Ubuntu-22.04
```

裝好後，用 `wsl -d Ubuntu-22.04` 進入新的這個，再往下做。

## 1. 安裝工具

```bash
sudo apt update
sudo apt install -y build-essential flex bison bc libelf-dev libssl-dev git qemu-system-x86 busybox-static cpio
```

- `build-essential`、`flex`、`bison`、`bc`、`libelf-dev`、`libssl-dev`：編 kernel 需要的
- `qemu-system-x86`：模擬一台 x86 電腦
- `busybox-static`：把 `sh`、`ls`、`insmod` 等指令包成一個檔案，做小系統用
- `cpio`：把小系統打包成 kernel 開機時讀得懂的格式

## 2. 下載 kernel 原始碼

```bash
mkdir -p ~/kdoc-lab
cd ~/kdoc-lab
git clone --depth 1 --branch v6.18 https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git
```

- `--depth 1` 只抓這一版，不抓歷史紀錄，省下大量空間。
- 教學都用 `~/kdoc-lab`。想放別的地方也可以，但後面指令的路徑，和每個範例 `Makefile` 裡的 `KDIR`，都要跟著改。
- 不要放 `/mnt/c`。那是 Windows 的硬碟，編譯很慢，也不分檔名大小寫，kernel 裡剛好有只差大小寫的檔案。

## 3. 設定 kernel

```bash
cd ~/kdoc-lab/linux
make x86_64_defconfig
./scripts/config -e PROVE_LOCKING -e DEBUG_ATOMIC_SLEEP
make olddefconfig
```

- `x86_64_defconfig`：從官方的預設值開始，設定存在 `.config`。
- `scripts/config -e`：再打開兩項檢查。`PROVE_LOCKING` 就是 lockdep，會抓可能的死鎖；`DEBUG_ATOMIC_SLEEP` 會抓「不能睡的地方跑去睡」。
- `olddefconfig`：把相關的選項補齊。

確認有打開：

```bash
grep -E "^CONFIG_(PROVE_LOCKING|DEBUG_ATOMIC_SLEEP)=" .config
```

應該看到兩行，結尾都是 `=y`。

## 4. 編譯 kernel

```bash
make -j$(nproc) bzImage modules
```

- `bzImage` 是可以開機的 kernel，放在 `arch/x86/boot/bzImage`。
- `modules` 不能省，之後編範例會用到它產生的檔案。
- 記憶體不夠而失敗時，把 `$(nproc)` 換成小一點的數字，例如 `4`。

## 5. 做一個小系統

kernel 開機後，需要有第一支程式可以執行，名字叫 `init`。我們自己寫一個，裡面只做三件事：放好指令、掛上幾個特殊目錄、給你一個 shell。

```bash
mkdir -p ~/kdoc-lab/rootfs/bin ~/kdoc-lab/rootfs/proc ~/kdoc-lab/rootfs/sys ~/kdoc-lab/rootfs/dev
cd ~/kdoc-lab/rootfs
cp /bin/busybox bin/
cat > init <<'END'
#!/bin/busybox sh
/bin/busybox --install -s /bin
mount -t proc none /proc
mount -t sysfs none /sys
mount -t devtmpfs none /dev
dmesg -n 7
exec sh
END
chmod +x init
```

- `/proc`、`/sys`：kernel 用檔案的樣子，讓你看系統狀態。`/dev`：裝置檔。
- `dmesg -n 7`：讓範例印的訊息直接出現在畫面上。

## 6. 打包、開機

```bash
cd ~/kdoc-lab/rootfs
find . | cpio -o -H newc | gzip > ../initramfs.gz
cd ~/kdoc-lab
qemu-system-x86_64 -smp 2 -m 1G -nographic -kernel linux/arch/x86/boot/bzImage -initrd initramfs.gz -append "console=ttyS0 quiet"
```

- `initramfs.gz`：把整個小系統包成一個檔案，開機時解開到記憶體裡。所以在虛擬機裡改的東西，關機就不見。
- `-smp 2`：兩顆 CPU。很多問題要兩顆 CPU 才會發生。
- `-m 1G`：1 GB 記憶體。
- `-nographic` 和 `console=ttyS0`：不開視窗，畫面直接顯示在終端機。
- `quiet`：開機時少印一點訊息。

出現 `#` 就是開好了，試試看：

```bash
uname -r
nproc
```

應該看到 `6.18.0` 和 `2`。畫面上的 `can't access tty; job control turned off` 不影響使用。有時 kernel 的訊息會蓋住 `#`，看起來像停住了，按一下 Enter 就會再出現。

## 7. 離開虛擬機

先按 `Ctrl+A`，兩個鍵都放開，再按 `X`。**虛擬機卡死時也是這樣離開**，WSL 和 Windows 都不受影響。

沒有卡死的話，也可以在虛擬機裡執行 `poweroff -f`。

## 8. 下載範例

```bash
cd ~/kdoc-lab
git clone https://github.com/benfzc/kdoc-on-air-labs.git labs
```

環境到這裡就好了，可以開始做 [第一季第 1 集](../s1-memory-barriers/ep01/)。以後每一集都是同樣四步：**編範例 → 放進小系統 → 重新打包 → 開機**。

## 常見問題

- **`apt` 說 `Unmet dependencies`**：之前有套件沒裝完。先執行 `sudo apt --fix-broken install`，看清楚它要改什麼再同意，然後重做第 1 步。
- **`C compiler is too old`**：gcc 比 8.1 舊，通常是 Ubuntu 太舊。照第 0 步另外裝 Ubuntu 22.04，從第 1 步重做。
- **編範例時說 `No such file or directory`**：`Makefile` 裡的 `KDIR` 沒有指到你的 kernel。改成正確的路徑，或建一個捷徑，之後所有指令都能照抄。例如放在 `~/ssd/kdoc-lab`：`ln -s ~/ssd/kdoc-lab ~/kdoc-lab`。
- **開機時出現 `Unable to mount root fs`**：kernel 找不到 `init`。檢查第 5 步有沒有做完，並確認有執行 `chmod +x init`，再重新打包。
- **想開機更快**：在 QEMU 指令後面加 `-enable-kvm`，使用硬體加速。如果說沒有權限，執行 `sudo usermod -aG kvm $USER`，再到 PowerShell 執行 `wsl --shutdown`，重新打開 Ubuntu。不加也完全可以做練習。
- **不想留了**：刪掉 `~/kdoc-lab` 整個資料夾就好。
