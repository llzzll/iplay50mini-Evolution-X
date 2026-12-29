# 从原厂系统迁移到 Evolution X r31b

**适用范围只有 iPlay 50 mini Pro T811M、国际版 V1.0 20260302、原厂 A 槽。** 以下是基于原厂包、实机分区记录和同版恢复路径整理的工程操作说明。原厂直接首刷到 r31b 的完整流程尚未重新实测。不能接受清空数据、无法启动或需要原厂工具救援时请停止。

**先看你手里有什么。**

| 现有材料 | 可以做什么 |
| --- | --- |
| 只有 GitHub 源码或原厂固件 | 可以阅读、开发、校验原厂文件。还不能刷入 r31b |
| 有准确的 T811M-full-r31b.zip | 在电脑上按[镜像还原](BUILD.md#还原发布镜像)得到 boot.img 和 super.img。不能直接让原厂系统或 Recovery 安装这个 ZIP |
| 有已校验的 r31b 镜像对和指定原厂包 | 符合以下全部条件后才能评估 A 槽首刷 |
| 已运行本项目系统并完成双槽适配 | 跳到[本地更新](#本地更新)，不要重复首刷 |

## 1. 备份与核对

- 备份照片、账号恢复信息、验证器及应用数据到平板之外，确认可以读回。解锁和首次迁移都会丢失数据。确保知道原系统账号密码。
- 预先备好与本机完全匹配的未修改原厂固件、厂商刷机工具、驱动和恢复教程。确认确实能进引导模式。电量充足，用可靠数据线直连电脑。拔掉其他 Android 设备。
- 按机身型号、原厂版本和主板信息核对。T811MAN-V2、非 Pro、国内 Android 13 包、其他修订或未知底包均不适用。Fastboot 返回的产品码不能单独证明型号。不要为了满足条件盲目跨区刷底包。
- 在原系统确认没有待安装、待重启或正在合并的更新。存在快照时不得写 super、清空 metadata 或强切槽。参见 [Android Virtual A/B 说明](https://source.android.com/docs/core/ota/virtual_ab/implement)。

以下命令以 Linux Bash、较新的 Android Platform Tools 和 Python 3.11 以上为例。在 Git 仓库根目录打开终端。将原厂 ZIP 放在 $WORK 内，另外将 r31b 的两份镜像放在 $WORK/images/ 下。**原厂包中同名的 boot.img 和 super.img 不能混入这个目录。**

~~~bash
export PORT="$PWD"
export WORK="$HOME/t811m-work"
python3 scripts/stock.py "$WORK/iPlay50_mini_Pro_V1.0_20260302.zip" "$WORK/stock"
(cd "$WORK" && sha256sum --strict -c "$PORT/ota/images.sha256")
adb version
fastboot --version
~~~

stock.py 只在电脑的新目录提取原厂 vbmeta.img、vendor_boot.img、dtbo.img。它会先验证国际版 ZIP 的 SHA-256 为 c2f1629934bf33523ebe82c552c856762b4c2035dafe2e3257b70d5a43952521。任何错误都应停止。校验电脑上的文件不能证明平板已安装同版底包。

## 2. 解锁并进入 bootloader fastboot

原厂系统开启开发者选项、OEM 解锁和 USB 调试。在平板上确认电脑授权。依次执行，每一步确认成功再继续。

~~~bash
adb devices -l
adb shell getprop ro.product.model
adb shell getprop ro.build.display.id
adb shell getprop ro.boot.slot_suffix
adb reboot bootloader
fastboot devices
~~~

记录 fastboot devices 输出的唯一序列号，只在本机设置变量。必须处于 bootloader fastboot。若 is-userspace 返回 yes，当前是 fastbootd，执行 fastboot reboot bootloader 后重查。

~~~bash
export SERIAL='替换成平板的Fastboot序列号'
fastboot -s "$SERIAL" getvar product
fastboot -s "$SERIAL" getvar current-slot
fastboot -s "$SERIAL" getvar is-userspace
fastboot -s "$SERIAL" getvar unlocked
~~~

预期依次是 tb8781p1_64、a、no 和解锁状态。前三项任一不符先停止。已解锁跳过下一个命令。仅在确认备份完成且设备允许 OEM 解锁时，使用 [Android 标准解锁流程](https://source.android.com/docs/core/architecture/bootloader/locking_unlocking)，按平板屏幕提示确认清除数据。

~~~bash
fastboot -s "$SERIAL" flashing unlock
~~~

设备不支持、拒绝或要求额外授权时停止。不要尝试强制解锁。解锁可能自动重启并恢复出厂设置，等它完成后重新进入 bootloader，重新确认连接、槽位和序列号。

## 3. 写入前的停止条件

~~~bash
python3 scripts/check-fastboot.py "$SERIAL"
~~~

脚本只发送 getvar。要求产品码与模式正确、已解锁、A 槽可启动、snapshot-update-status 明确为 none。super 应为 0x240000000，boot_a 与 vendor_boot_a 各为 0x4000000，vbmeta_a 和 dtbo_a 各为 0x800000。变量为空、不支持或有差异时脚本停止，不要把空值当成没有快照。

这台设备的历史记录表明，r31b 沿用与国际版一致的 vendor_boot，主 vbmeta 与原厂文件关闭 verity 和 verification 后按分区大小补零的摘要一致。**没有证据证明所有原厂设备的 vbmeta_system、vbmeta_vendor 和 B 槽状态相同。** 本流程只考虑未改过其他引导分区的同版设备，保留厂商引导、基带、TEE、dtbo、vendor_boot 和子 vbmeta。曾刷过其他系统或引导链不明时，不要套用。

## 4. A 槽首刷参考命令

**风险边界**　下面开始写盘。主 vbmeta 的两个选项会降低启动完整性保护，须保持 bootloader 解锁。写 super 会替换动态分区布局。最后的 -w 会清除用户数据。仅供前述条件全部满足且具备原厂恢复能力的用户使用。没有在另一台全新原厂平板上验证过这组命令。参考 [AOSP 的 vbmeta 说明](https://source.android.com/docs/core/tests/vts/gsi)，这里不采用 GSI 的单分区刷法。

**逐行执行，不要整段粘贴。** 任何一步出现 FAILED、断连、分区不存在、大小不符或拒绝写入时，保留错误信息，停止后续命令。写入中途不要拔线或重启。

~~~bash
fastboot -s "$SERIAL" --disable-verity --disable-verification flash vbmeta_a "$WORK/stock/vbmeta.img"
fastboot -s "$SERIAL" -S 32M flash boot_a "$WORK/images/boot.img"
fastboot -s "$SERIAL" -S 32M flash super "$WORK/images/super.img"
fastboot -s "$SERIAL" set_active a
fastboot -s "$SERIAL" -w
~~~

若擦除或格式化未完成，先排查工具对 F2FS 的支持及原厂恢复能力，勿单独抹掉 metadata。写完再次确认 A 槽。部分 MTK 引导程序会缓存当前槽位，读值不符时仅重启到 bootloader 后重新检查。

~~~bash
fastboot -s "$SERIAL" getvar current-slot
fastboot -s "$SERIAL" getvar slot-unbootable:a
~~~

只有得到 a、no 且前面全部成功，才执行下一行。

~~~bash
fastboot -s "$SERIAL" reboot
~~~

## 5. 首启与恢复

首次启动需初始化数据。若持续停在 logo、反复重启或回到 fastboot，勿反复清数据、写其他分区或试切 B 槽。能进 bootloader 时记录产品码、当前槽与可启动标志，核对镜像、底包、解锁和写入日志。能进 Android 并重新授权调试后执行以下检查。

~~~bash
adb shell getprop sys.boot_completed
adb shell getprop ro.build.t811m.release
adb shell getprop ro.boot.slot_suffix
adb shell uname -r
adb shell getenforce
adb shell getprop ro.crypto.state
adb shell wc -l /proc/modules
~~~

目标依次为 1、r31b、_a、6.18.39 系列、Enforcing、encrypted 和约 184 个模块。再检查触控、存储、Wi-Fi、充电、声音、相机及息屏唤醒。只有桌面能显示还不足以证明首刷成功。

需要回厂时，用该硬件修订对应的完整未改原厂包，按厂商随包说明恢复匹配的启动链、动态分区和数据布局。不要混用其他设备的 preloader、NVRAM、NVDATA、校准信息或 TEE，不使用全盘格式化。无法进入恢复模式或厂商工具要求授权时，停止并寻求厂商支持。**运行移植系统期间不要重新锁定引导程序。**

## 本地更新

仅适用于已独立核验两槽底层固件、更新信任链和快照能力的本项目设备。初始测试机的 B 槽曾缺少多个固件，原厂 scatter 中 tee_a 为 5 MiB、tee_b 为 6 MiB。不能按分区名批量从 A 克隆到 B。**仅完成上述 A 槽操作的设备请停在这里，不要安装本地更新或手动切 B。** 本仓库没有通用的 B 槽初始化脚本。

已完成双槽适配的设备可在“设置 → 系统 → 系统更新 → 右上角 ⋮ → 安装本地更新”选取匹配签名的包。增量包要求源分区逐字节匹配，r31 → r31b 已实机验证。全量包也依赖现有引导链，只有离线验证记录。重启后等待快照合并完成再进行其他操作。合并后的另一槽不能充当独立备份。
