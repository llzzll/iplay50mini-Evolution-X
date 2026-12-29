#!/bin/bash
# Extract the stock Android build inputs, never flash them as the 6.18 boot image.
set -euo pipefail
unset PYTHONOPTIMIZE
root=$(dirname "$(realpath "$0")")
[[ $# == 2 ]]
zip=$(realpath -e "$1")
out=$(realpath -m "$2")
[[ ! -e "$out" ]]
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
python3 "$root/stock.py" "$zip" stock --build-inputs
unpack_bootimg --boot_img stock/boot.img --out b
unpack_bootimg --boot_img stock/vendor_boot.img --out v
mkdir -p result/dtb rd dlkm
cp b/kernel result/Image.gz
cp v/dtb result/dtb/mt6789.dtb
cp stock/dtbo.img result/
(cd rd && lz4 -dc ../v/vendor_ramdisk00 | cpio -idm --no-absolute-filenames --quiet 'lib/modules/*')
cp -a rd/lib/modules result/modules-ramdisk
simg2img stock/super.img super.raw
python3 "$root/lp_extract.py" super.raw ext --only vendor_dlkm_a
debugfs -R 'rdump /lib/modules dlkm' ext/vendor_dlkm_a.img
cp -a dlkm/modules result/modules-dlkm
(cd result && sha256sum --strict --quiet -c "$root/stock-inputs.sha256")
mv result "$out"
