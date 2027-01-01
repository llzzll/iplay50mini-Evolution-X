# 编译与打包

以下命令在 Linux x86_64 电脑上运行，不需要平板。先按目标选择章节。公开仓库没有成品，单凭原厂包和源码无法生成原签名的 r31b。

| 目标 | 外部输入 |
| --- | --- |
| 还原发布镜像 | 准确的 r31b 全量 ZIP 或已校验的原始分区、lpmake |
| 重编早期 init | r31b boot.img、Android Clang 和镜像工具 |
| 编译外部驱动 | 指定 GKI、Kleaf 及设备内核源码 |
| 开发 Android | Android 工程、原厂包、匹配的内核头和厂商文件 |
| 打包本地更新 | 原始分区、原发布签名身份及 Android 主机签名工具 |

## 环境

使用区分大小写、支持可执行位和符号链接的文件系统，建议 ext4。路径不要含空格。Android 完整同步和编译需要数百 GB。单独还原镜像建议预留至少 30 GiB。临时目录要有足够空间。不要用 Python 的 -O 或 -OO，部分校验依赖断言。

~~~bash
git clone https://github.com/llzzll/iplay50mini-Evolution-X.git
cd iplay50mini-Evolution-X
export PORT="$PWD"
export WORK="$HOME/t811m-work"
export ANDROID="$WORK/android"
export HOST="$ANDROID/out/host/linux-x86"
export TMPDIR="$WORK/tmp"
mkdir -p "$TMPDIR"
unset PYTHONOPTIMIZE
python3 -m venv "$WORK/venv"
source "$WORK/venv/bin/activate"
python -m pip install 'protobuf>=5,<8'
export PATH="$HOST/bin:$PORT/kernel/kleaf/prebuilts/kernel-build-tools/linux_musl-x86/bin:/usr/sbin:$PATH"
~~~

工具包括 Python 3.11 以上、Git、Bash、GNU coreutils、Make、binutils、kmod、cpio、lz4、e2fsprogs、OpenSSL、rsync。Android 同步另需 repo、Git LFS 及平台构建依赖。签名用 JDK 21。镜像操作需 lpmake、simg2img、unpack_bootimg、mkbootimg、avbtool，可使用下文的 Kleaf 工具或已有兼容工具。每节从仓库根目录开始，所有输出使用新路径。

## 还原发布镜像

[images.py](../ota/images.py) 只接受[清单](../ota/packages.sha256)中的 r31b 全量包，或符合 [target.sha256](../ota/records/target.sha256) 的原始分区。先核对 SHA-256，再解析 payload，将六个逻辑分区交给 lpmake，boot 单独输出。全程不需要私钥。

~~~bash
python3 ota/images.py "$WORK/T811M-full-r31b.zip" "$WORK/images"
(cd "$WORK" && sha256sum --strict -c "$PORT/ota/images.sha256")
bash ota/extract-r31b.sh "$WORK" "$WORK/r31b"
bash ota/verify-full.sh r31b "$WORK/r31b" "$WORK/T811M-full-r31b.zip"
~~~

已有 $WORK/images/boot.img 和 super.img 时，从第二行开始。extract-r31b.sh 的第一个参数是 **images 的上级目录**。它会核对镜像，临时展开约 9 GiB 的 super，验证 LP 元数据并提取原始分区和 stamp。全量验签需要足够内存容纳整个 payload 及其副本。

~~~bash
# 已有七个原始分区和 stamp 时重新合成镜像
python3 ota/images.py "$WORK/r31b" "$WORK/repacked"
cmp "$WORK/images/boot.img" "$WORK/repacked/boot.img"
cmp "$WORK/images/super.img" "$WORK/repacked/super.img"
~~~

布局为 4096 字节块、65536 字节元数据、3 个元数据槽。super 为 9663676416 字节，main_a 和 main_b 组上限各为 9659482112 字节，只填充 A 组。不同工具版本的稀疏编码可能不同，最终摘要未匹配就不能当作同版恢复镜像。

## 重编早期 init

使用 Android 平台 clang-r596125 **15071444**，与驱动编译器的构建号不同。脚本核对原 boot、GKI 和 184 个模块，静态编译 [android-init.c](../kernel/boot-init/android-init.c)，按原 header v4 参数封装并拆回验证。原启动头沿用 12.0.0、2023-08，系统版本由系统分区决定。

~~~bash
export PATH="$ANDROID/prebuilts/clang/host/linux-x86/clang-r596125/bin:$PATH"
bash kernel/build-boot.sh "$WORK/images/boot.img" "$WORK/rebuilt-boot.img"
cmp "$WORK/images/boot.img" "$WORK/rebuilt-boot.img"
~~~

init 一致时复用原 cpio 元数据。修改 init 后脚本会重建 ramdisk，输出仅供开发验证。脚本不会自动装入新编译的 ko。boot 使用 64 MiB 分区及 AVB NONE 哈希页脚，不具备原厂锁定启动保证。

## 编译外部驱动

本项目采用 Google android17-6.18-2026-12_r1 GKI，CI 17093686，kernel_aarch64。核心内核为固定预编译版本，板级支持由外部模块实现。不要把 MindOne 的 DTB、DTBO 或 boot 刷给平板。

~~~bash
cd "$PORT/kernel"
bash prepare.sh
bash build-platform.sh
bash legacy-build.sh
cd "$PORT"
~~~

prepare.sh 在新目录获取 [GKI](../kernel/gki-base.json)，核对 [11 项摘要](../kernel/gki.sha256)，按 manifest 同步 Kleaf DDK 项目，取 MindOne 提交 c74343b5a114ceadf0ab6c3eb07b6c229e309156，应用 [common.patch](../kernel/common.patch)，准备构建目录。已有完整 GKI 可提前放入 kernel/gki，须包含 vmlinux。网络失败保留 logs，重试前将已生成的目录移开。Bazel 使用本地 GKI 绝对路径，移动工程后需重新准备。

平台使用 Clang **15682573**。板级目标包括 //common/t811m:tablet_modules 和 //common/t811m_extra:all，输出在 kleaf/bazel-bin/common 下。legacy-build.sh 依赖上一阶段的符号表，输出在 legacy 各子目录。建议在独立开发副本操作。

以下脚本以原版 boot 为对照，不会安装新模块。前者逐个检查导入符号版本，后者重编六个模块、比较 .text 和导入版本，并检查 BTF。改动驱动后预期会出现差异，须人工审查。

~~~bash
mkdir "$WORK/ramdisk"
unpack_bootimg --boot_img "$WORK/images/boot.img" --out "$WORK/unpacked"
(cd "$WORK/ramdisk" && lz4 -dc "$WORK/unpacked/ramdisk" | cpio -idm --no-absolute-filenames)
python3 kernel/abi.py "$WORK/ramdisk/six"
bash kernel/check-modules.sh "$WORK/ramdisk/six"
~~~

## 可选的 r34 充电驱动

[r34 补丁](../kernel/r34/r34.patch)包含 r33 到 r34 的累计改动，针对 T811M 的固定 9 V PD 路径。先按上节准备与 r31b 相匹配的内核源码，需要 GNU patch、C 编译器及 Python 3。以下命令仅在新目录中准备源码并运行主机测试。

~~~bash
cd "$PORT"
bash kernel/r34/prepare.sh "$WORK/r34"
~~~

脚本校验三个原文件，应用补丁，再用实测版源码摘要核对结果。每次运行都要指定新的输出目录。输出位于 `$WORK/r34/candidate`。供电、燃料计和温控驱动分别对应 t811m_supply.ko、mt6358_battery.ko 和 charger_cooling.ko。测试覆盖电压和温度边界、温控优先级、插拔、总线错误、降档恢复及模拟负载。脚本不修改原内核树，不生成或刷入 boot。不要把新模块混入原版 r31b 的复现校验。

## 开发 Android

[清单](../device/alldocube/T811M/source-manifest.xml)固定了 1259 个项目，不含本仓库设备目录及专有组件。历史环境由 LineageOS 和 Evolution X 的多个项目组合而成，替换为最新分支可能导致补丁不适用。以下为新工作树准备流程，本次未从公网同步全部工程。

~~~bash
mkdir -p "$ANDROID"
cd "$ANDROID"
repo init --standalone-manifest -u "file://$PORT/device/alldocube/T811M/source-manifest.xml"
repo sync -j6 --no-tags --fail-fast
cd "$PORT"
bash scripts/android.sh "$ANDROID" prepare
bash scripts/stock-inputs.sh "$WORK/iPlay50_mini_Pro_V1.0_20260302.zip" \
    "$ANDROID/device/alldocube/T811M-kernel"
~~~

prepare 先检查补丁涉及的项目 HEAD，再应用补丁并拷入设备树。已有设备树时会停止。stock-inputs.sh 从指定原厂包提取 Image.gz、dtb、dtbo、两组模块及加载表。普通用户运行 debugfs 可能看到不能改属主的提示，仍须通过全部 379 项校验。

如需预置官方应用宝，完成 prepare 后按[应用宝导入与验证说明](../device/alldocube/T811M/prebuilt/TencentAppStore/README.md)准备单独的 APK。未导入时跳过该模块。原有 r31b 归档保持不变。

还需准备两类输入。

1. 将匹配的头文件树放入 device/alldocube/T811M-kernel/kernel-headers/，含 Makefile、include、usr/include 和架构头。历史树中 Makefile 标注 5.10.177，生成头 utsrelease.h 标注 5.10.234-android12-9-g1377cd04f1a2。它供 Android 构建兼容使用。**不要刷这里的 5.10 内核，也不要直接刷 Android 默认输出的 boot 和 super。**
2. 从合法持有的兼容厂商分区转储提取 vendor 文件。检查 [proprietary-files.txt](../device/alldocube/T811M/proprietary-files.txt) 的来源版本。转储根目录应含 vendor 等子目录。逐项处理缺件，空占位文件不能用于实际厂商构建。历史发布使用独立适配的厂商分区，原厂提取不会自动带入全部改动。

~~~bash
cd "$ANDROID/device/alldocube/T811M"
PYTHONPATH="$ANDROID/tools/extract-utils" python3 extract-files.py "$WORK/factory-dump"
cd "$PORT"
bash scripts/android.sh "$ANDROID" build nothing
JOBS=8 bash scripts/android.sh "$ANDROID" build services SystemUI Settings Updater update_engine
JOBS=8 bash scripts/android.sh "$ANDROID" build systemimage productimage systemextimage
~~~

构建目标为 lineage_T811M-cp2a-user，WITH_GMS=false。nothing 只检查构建图。分区输出通常在 out/target/product/T811M/。补丁已经过比对，但没有完整验证新树的整编、厂商适配或首启。新产物需要重新核验 VINTF、SELinux 标签、分区空间、挂载表、签名和启动兼容性。上述输出不会自动满足下一节的发布约束。详见[验证范围](STATUS.md)。

## 打包本地更新

工具绑定原发布身份。全量包包含 system、product、system_ext、vendor、vendor_dlkm、odm_dlkm、boot。增量包使用前三个旧分区并附带完整目标 boot。两者都用 Virtual A/B 非压缩快照。全量包不含底层固件。

每个版本目录使用未稀疏化的分区名.img 和装有十进制 UTC 秒的 stamp 文件。r31b 为 1798168947。目标时间必须递增，版本属性、指纹、分区尺寸、补丁级别、Updater、update_engine 和可信证书必须通过[检查](../ota/src/preflight.py)。只修改 stamp 会失败。保留原始基线，不要修改源镜像。

**无需私钥的增量验证**需要准确的 r31 和 r31b 原始分区。

~~~bash
bash ota/verify-delta.sh r31 "$WORK/r31" r31b "$WORK/r31b" "$WORK/T811M-r31-to-r31b.zip"
~~~

**仅持有发布私钥的维护者**可以重打原签名更新。OTADIR 要指向仓库外受保护的目录，需有配对的 release.pem 与 release.pk8。T811M_SIGN_TOOLS 指向含 bin/avbtool、framework/signapk.jar、lib64/libconscrypt_openjdk_jni.so 及依赖库的 Android 主机工具目录。可先构建平台目标 signapk 和 avbtool。签名、镜像和临时文件均不要放入仓库。

~~~bash
cd "$PORT"
export OTADIR=/absolute/path/to/private-signing-directory
export T811M_SIGN_TOOLS="$HOST"
export PATH="$ANDROID/prebuilts/jdk/jdk21/linux-x86/bin:$PATH"
mkdir -p "$WORK/dist"
bash ota/build-full.sh r31b "$WORK/r31b" "$WORK/dist/full-r31b.zip"
bash ota/build-local.sh r31 "$WORK/r31" r31b "$WORK/r31b" "$WORK/dist/r31-to-r31b.zip"
~~~

构建脚本会验证整包 CMS、payload 签名、流式偏移及分区重建。只有公开证书时可验签，无法签发原版更新。自建发行分支要在初装系统端配置自己的信任链、版本和分区策略，再同步修改打包器并独立回归。不要关闭更新验签。
