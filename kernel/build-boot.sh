#!/bin/bash
# Recompile early init. Use only the pinned r31b boot as ramdisk and module donor.
set -euo pipefail
umask 022
[[ $# == 2 ]] || { echo "Usage: bash build-boot.sh r31b-boot.img new-boot.img" >&2; exit 2; }
here=$(dirname "$(realpath "$0")")
base=$(realpath -e "$1")
out=$(realpath -m "$2")
[[ ! -e "$out" ]]
hash=$(awk '$2=="images/boot.img"{print $1}' "$here/../ota/images.sha256")
echo "$hash  $base" | sha256sum --strict -c -
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cd "$tmp"
unpack_bootimg --boot_img "$base" --out orig
echo "$(awk '$2=="gki/Image.gz"{print $1}' "$here/gki.sha256")  orig/kernel" | sha256sum --strict -c -
mkdir root
(cd root && lz4 -dc ../orig/ramdisk | cpio -idm --no-absolute-filenames --quiet)
(cd root/six && sha256sum --strict --quiet -c "$here/boot-init/modules.sha256")
[[ $(find root/six -name '*.ko' | wc -l) == 184 ]]
clang --version | grep '15071444'
clang --target=aarch64-linux-gnu -Oz -ffunction-sections -fdata-sections \
  -Wl,--gc-sections -fno-stack-protector -ffreestanding -nostdlib -static \
  -fuse-ld=lld -Wl,-e,_start -Wall -Werror "$here/boot-init/android-init.c" -o init
if cmp -s root/init init; then
    echo "Early init identical. Keeping the original cpio metadata."
    cp orig/ramdisk rd.lz4
else
    echo "Early init differs. Output is an untested development image." >&2
    install -m755 init root/init
    (cd root && find . -print0 | LC_ALL=C sort -z | cpio -0 -o -H newc --owner=0:0 | lz4 -l -c >../rd.lz4)
fi
mkbootimg --header_version 4 --os_version 12.0.0 --os_patch_level 2023-08 \
  --kernel orig/kernel --ramdisk rd.lz4 \
  --cmdline 'rdinit=/init panic=8 log_buf_len=4M fw_devlink=permissive deferred_probe_timeout=3' -o boot.img
avbtool add_hash_footer --image boot.img --partition_name boot --partition_size 67108864 \
  --algorithm NONE --salt "$(sha256sum init | cut -d' ' -f1)"
avbtool verify_image --image boot.img
unpack_bootimg --boot_img boot.img --out readback
cmp orig/kernel readback/kernel
cmp rd.lz4 readback/ramdisk
mkdir proof
(cd proof && lz4 -dc ../readback/ramdisk | cpio -idm --no-absolute-filenames --quiet)
cmp proof/init init
diff -qr root proof
cp --update=none boot.img "$out"
cmp boot.img "$out"
sha256sum "$out"
