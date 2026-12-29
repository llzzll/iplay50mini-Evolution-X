#!/bin/bash
set -eu
cd "$(dirname "$0")"
export PATH="$PWD/kleaf/prebuilts/clang/host/linux-x86/clang-r596125/bin:$PWD/kleaf/prebuilts/kernel-build-tools/linux_musl-x86/bin:$PATH"
export ARCH=arm64 LLVM=1 LLVM_IAS=1 CROSS_COMPILE=aarch64-linux-gnu-
clang --version |grep -q 15682573
python3 - <<'PY'
from pathlib import Path
s=set()
for p in Path('kleaf/bazel-bin/common/mindone/modules').glob('*/*_Module.symvers'):
 for line in p.read_text().splitlines():
  fields=line.split()
  if len(fields)<4:continue
  if not fields[2].split('/')[-1].replace('-','_').startswith(('mtk_vcu','mtk_vcodec','vcp','adsp','ccci_rtc','irq_dbg','audio_ipi')):s.add(line)
Path('legacy-extra.symvers').write_text('\n'.join(sorted(s))+'\n')
PY
make --output-sync=target -k -j4 -C "$PWD/kleaf/common" O="$PWD/obj" M="$PWD/legacy" KBUILD_EXTRA_SYMBOLS="$PWD/legacy-extra.symvers" modules
