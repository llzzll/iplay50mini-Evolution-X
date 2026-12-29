#!/bin/bash
set -eu
cd "$(dirname "$0")"
python3 stage-ddk.py
cd kleaf
tools/bazel --host_jvm_args=-Xmx2600m build --jobs=2 --make_jobs=3 --local_resources=cpu=4 --local_resources=memory=4096 --verbose_failures --keep_going "$@"
