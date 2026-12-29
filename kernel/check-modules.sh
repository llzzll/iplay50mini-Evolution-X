#!/bin/bash
# Compare the six modules rebuilt for r30 against the identical r31b boot modules.
set -euo pipefail
K=$(dirname "$(realpath "$0")")
export K
six=$(realpath -e "$1")
(cd "$six" && sha256sum --quiet -c "$K/boot-init/modules.sha256")
export PATH="$K/kleaf/prebuilts/clang/host/linux-x86/clang-r596125/bin:$K/kleaf/prebuilts/kernel-build-tools/linux_musl-x86/bin:$PATH"
export ARCH=arm64 LLVM=1 LLVM_IAS=1 CROSS_COMPILE=aarch64-linux-gnu-
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
mkdir work
clang --version|grep 'Android (15682573'
export MINDONE="$K/kleaf/common/mindone/modules"
m="$tmp/work/modules"
mkdir -p "$m"
cp -a "$MINDONE/mt6358_battery/." "$K/board/supply/t811m_supply.c" "$K/board/ddr/." "$MINDONE/mtk_dvfsrc_start/mtk_dvfsrc_start.c" "$K/board/renderfreq/t811m_renderfreq.c" "$K/board/port/t811m_port.c" "$m/"
cat "$K/port.mk" >"$m/Makefile"
cat >>"$m/Makefile" <<'MK'
obj-m += t811m_renderfreq.o t811m_ddr.o mtk_dvfsrc_start.o t811m_port.o
CFLAGS_mtk_dvfsrc_start.o += -I$(MINDONE)/mtk_dvfsrc_start -I$(MINDONE)/include/include -DCONFIG_MTK_DVFSRC=1
CFLAGS_t811m_ddr.o += -I$(MINDONE)/mtk_dvfsrc_devfreq -I$(MINDONE)/include/include -DCONFIG_MTK_DVFSRC=1 -I$(src)
MK
for n in mtk_dvfsrc pmic_lbat_service;do
 modprobe --show-exports "$six"/$n.ko |awk -v name="$n" '{print $1"\t"$2"\t"name"\tEXPORT_SYMBOL_GPL\t"}'
done >work/extra.symvers
make -j6 -C "$K/kleaf/common" O="$K/obj" M="$m" KBUILD_EXTRA_SYMBOLS="$tmp/work/extra.symvers" modules
for f in "$m/"*.ko;do
 n=${f##*/}
 a="$six"/$n
 readelf -SW "$f" |grep -F " .BTF " >/dev/null
 llvm-strip --strip-debug "$f"
 diff -u <(modprobe --show-modversions "$a"|sort) <(modprobe --show-modversions "$f"|sort)
 for src in "$a" "$f";do
  readelf -SW "$src" |grep -F ' .text ' >/dev/null
 done
 readelf -x .text "$a" >work/shipping.text
 readelf -x .text "$f" >work/rebuilt.text
 test -s work/shipping.text
 cmp work/shipping.text work/rebuilt.text
 echo "TEXT MATCH $n"
done
test "$(find "$m" -maxdepth 1 -name '*.ko' |wc -l)" -eq 6
