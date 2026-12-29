#!/bin/bash
# Apply the port to a clean checkout. Never reset an existing tree.
set -eo pipefail
repo_root=$(dirname "$(dirname "$(realpath "$0")")")
[[ $# -ge 2 ]] || { echo "Usage: bash android.sh TREE prepare|build [goals...]" >&2; exit 2; }
cd "$(realpath -e "$1")"
action=$2
shift 2
test -f build/envsetup.sh
board=device/alldocube/T811M
case "$action" in
  prepare)
    [[ ! -e "$board" && ! -L "$board" ]]
    python3 - "$repo_root" <<'PY'
import pathlib, re, subprocess, sys, xml.etree.ElementTree as ET
src=pathlib.Path(sys.argv[1])
manifest=ET.parse(src/"device/alldocube/T811M/source-manifest.xml")
paths={p.get("path"):p.get("revision") for p in manifest.findall("project")}
for name in re.findall(r"^\+\+\+ b/(.+)$",(src/"patches/android.patch").read_text(), re.M):
    proj=max((p for p in paths if name.startswith(p+"/")), key=len)
    revision=subprocess.check_output(["git","-C",proj,"rev-parse","HEAD"], text=True).strip()
    if revision!=paths[proj]: raise SystemExit("Wrong base revision: "+proj)
PY
    git apply --check "$repo_root/patches/android.patch"
    mkdir -p device/alldocube
    git apply "$repo_root/patches/android.patch"
    cp -R "$repo_root/$board" "$board"
    ;;
  build)
    for f in "$board"/BoardConfig.mk "$board"-kernel/{Image.gz,kernel-headers/Makefile,dtb/mt6789.dtb,dtbo.img,modules-ramdisk/modules.load,modules-ramdisk/modules.load.recovery,modules-dlkm/modules.load} vendor/alldocube/T811M/{T811M-vendor,BoardConfigVendor}.mk; do
      [[ -s "$f" ]] || { echo "Missing $f" >&2; exit 1; }
      if [[ "$f" == *.mk ]] && grep -q 'Temporary stub' "$f"; then echo "Incomplete $f" >&2; exit 1; fi
    done
    export WITH_GMS=false SOONG_INCREMENTAL_ANALYSIS=false SOONG_NINJA=ninja NINJA_HIGHMEM_NUM_JOBS=1
    source build/envsetup.sh
    lunch lineage_T811M-cp2a-user
    if [[ $# == 0 ]]; then set -- nothing; fi
    m -j"${JOBS:-8}" "$@"
    ;;
  *) exit 2 ;;
esac
