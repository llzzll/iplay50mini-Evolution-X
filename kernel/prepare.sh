#!/bin/bash
# Run once in a fresh kernel/ checkout on a case-sensitive Linux filesystem.
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
unset PYTHONOPTIMIZE
test ! -e kleaf/common
test ! -e obj
mkdir -p logs kleaf
if [[ ! -d gki ]]; then
  python3 fetch-gki-prebuilt.py --gki-base gki-base.json --dest gki
fi
sha256sum --strict -c gki.sha256
test -s gki/vmlinux
test ! -e prebuilts
python3 sync-ddk.py
git init -q kleaf/common
git -C kleaf/common remote add origin https://github.com/iasnezhkov/android_kernel_ikko_mindone.git
pin=c74343b5a114ceadf0ab6c3eb07b6c229e309156
git -C kleaf/common fetch --depth=1 origin "$pin"
git -C kleaf/common checkout --detach "$pin"
git -C kleaf/common apply --check "$PWD/common.patch"
git -C kleaf/common apply --whitespace=nowarn "$PWD/common.patch"
cp -R t811m_extra kleaf/common/
python3 - <<'PY'
from pathlib import Path
import json
p=Path('kleaf/MODULE.bazel')
if not p.is_symlink() or 'name = "gki_prebuilts"' in p.read_text():
    raise SystemExit("Check the Kleaf module declaration manually")
with p.open('a') as f:
    f.write('''
kernel_prebuilt_ext = use_extension(
    "//build/kernel/kleaf:kernel_prebuilt_ext.bzl",
    "kernel_prebuilt_ext",
)
kernel_prebuilt_ext.declare_kernel_prebuilts(
    name = "gki_prebuilts",
    local_artifact_path = %s,
    target = "kernel_aarch64",
)
use_repo(kernel_prebuilt_ext, "gki_prebuilts")
''' % json.dumps(str(Path("gki").resolve())))
PY
bash prepare-obj.sh
