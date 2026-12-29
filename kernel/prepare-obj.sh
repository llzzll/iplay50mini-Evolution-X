#!/bin/bash
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
test -s gki/vmlinux
grep ' gki/kernel_aarch64_filegroup_decl.tar.gz$' gki.sha256 | sha256sum --strict -c -
mkdir obj
decl=gki/kernel_aarch64_filegroup_decl.tar.gz
prefix=bazel-out/k8-fastbuild/bin/common/kernel_aarch64
tar xOf "$decl" "${prefix}_modules_prepare/modules_prepare_outdir.tar.gz" | tar xzf - -C obj
tar xOf "$decl" "$prefix/Module.symvers" >obj/Module.symvers
ln -s ../gki/vmlinux obj/vmlinux
ln -s kleaf/prebuilts prebuilts
