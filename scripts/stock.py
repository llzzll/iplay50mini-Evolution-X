"""Check the exact T811M international archive. Output only to a new local directory."""
import argparse
import hashlib
from pathlib import Path
import shutil
import tempfile
import zipfile

STOCK = "c2f1629934bf33523ebe82c552c856762b4c2035dafe2e3257b70d5a43952521"
VENDOR = "2c2e0ccc037515120f1ab423d35b6b9ccb6672d5d976d40ff53488aefcc592e8"
DTBO = "0f529397c1b1f372b55cac31c9020e0662dce4445a0c927193b424413068df9a"
VBMETA = "6bbcf92f9028012c81e4248373dab329bb64ae61308237e7eaf39db24b7d77bb"


def check(path, expected):
    with path.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != expected:
            raise SystemExit(f"Wrong file: {path.name}")
    print("OK", path.name, flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--build-inputs", action="store_true", help="also extract stock boot and super for Android")
    args = parser.parse_args()
    if args.out.exists() or args.out.is_symlink():
        parser.error("output must not exist")
    check(args.zip, STOCK)
    names = ["vbmeta.img", "dtbo.img", "vendor_boot.img"]
    if args.build_inputs:
        names.extend(["boot.img", "super.img"])
    with zipfile.ZipFile(args.zip) as z, tempfile.TemporaryDirectory(dir=args.out.parent) as work:
        dest = Path(work) / "stock"
        dest.mkdir()
        for name in names:
            entry, = (p for p in z.namelist() if Path(p).name == name)
            with z.open(entry) as src, (dest / name).open("xb") as dst:
                shutil.copyfileobj(src, dst, 4 << 20)
        check(dest / "vbmeta.img", VBMETA)
        check(dest / "vendor_boot.img", VENDOR)
        check(dest / "dtbo.img", DTBO)
        dest.rename(args.out)
