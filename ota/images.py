"""Rebuild the archived r31b A-layout image pair. No USB access or signing keys."""
import argparse
import hashlib
import lzma
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / "src"))
import update_metadata_pb2 as pb

PARTS = "system product system_ext vendor vendor_dlkm odm_dlkm".split()


def hashes(name):
    return {path: digest for digest, path in
            (line.split() for line in (ROOT / name).read_text().splitlines())}


def check(path, digest):
    with path.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != digest:
            raise ValueError(f"SHA-256 mismatch: {path}")
    print("OK", path.name, digest, flush=True)


def unpack(archive, raw):
    check(archive, hashes("packages.sha256")["packages/T811M-full-r31b.zip"])
    with zipfile.ZipFile(archive) as z, z.open("payload.bin") as f:
        magic, version, length, sig = struct.unpack(">4sQQI", f.read(24))
        if (magic, version) != (b"CrAU", 2):
            raise ValueError("Unexpected payload")
        m = pb.DeltaArchiveManifest.FromString(f.read(length))
        f.read(sig)
        if m.block_size != 4096 or [p.partition_name for p in m.partitions] != PARTS + ["boot"]:
            raise ValueError("Unexpected partitions")
        pos = 0
        for part in m.partitions:
            path = raw / (part.partition_name + ".img")
            with path.open("xb") as out:
                for op in part.operations:
                    ext, = op.dst_extents
                    size = ext.num_blocks * 4096
                    if ext.start_block * 4096 != out.tell():
                        raise ValueError("Non-sequential operation")
                    if op.type == op.ZERO:
                        data = bytes(size)
                    elif op.type in (op.REPLACE, op.REPLACE_XZ) and op.data_offset == pos:
                        data = f.read(op.data_length)
                        pos += len(data)
                        if op.type == op.REPLACE_XZ:
                            data = lzma.decompress(data)
                    else:
                        raise ValueError("Unsupported operation")
                    if len(data) != size:
                        raise ValueError("Unexpected extent size")
                    out.write(data)
    shutil.copyfile(ROOT / "records/stamp", raw / "stamp")


def pack(raw, out):
    for name, digest in hashes("records/target.sha256").items():
        check(raw / name, digest)
    cmd = ["lpmake", "--metadata-size", "65536", "--metadata-slots", "3",
           "--device", "super:9663676416", "--virtual-ab", "--sparse",
           "--group", "main_a:9659482112", "--group", "main_b:9659482112"]
    for name in PARTS:
        image = raw / (name + ".img")
        cmd += ["--partition", f"{name}_a:readonly:{image.stat().st_size}:main_a",
                "--image", f"{name}_a={image}"]
    subprocess.run(cmd + ["--output", str(out / "super.img")], check=True)
    shutil.copyfile(raw / "boot.img", out / "boot.img")
    for name, digest in hashes("images.sha256").items():
        check(out / Path(name).name, digest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="T811M-full-r31b.zip or verified raw directory")
    parser.add_argument("output", type=Path, help="new directory to receive images")
    args = parser.parse_args()
    if args.output.exists() or args.output.is_symlink():
        parser.error("output must not exist")
    with tempfile.TemporaryDirectory(dir=args.output.parent) as td:
        directory = Path(td)
        raw = args.input
        if args.input.is_file():
            raw = directory / "raw"
            raw.mkdir()
            unpack(args.input, raw)
        images = directory / "images"
        images.mkdir()
        pack(raw, images)
        images.rename(args.output)
