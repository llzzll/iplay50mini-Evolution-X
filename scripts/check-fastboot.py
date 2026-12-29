"""Read-only T811M A-slot checks. Does not inspect on-device partition contents."""
import argparse
import re
import subprocess


def get(serial, key):
    result = subprocess.run(["fastboot", "-s", serial, "getvar", key],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            timeout=15, check=True, text=True)
    values = re.findall(r"^[ \t]*(?:\(bootloader\)[ \t]*)?" + re.escape(key)
                        + r":[ \t]*([^\r\n]*)$", result.stdout, re.M | re.I)
    if len(values) != 1:
        raise SystemExit(f"STOP: cannot read {key}")
    return values[0].strip().lower()


def check(serial):
    expected = {"product": "tb8781p1_64", "is-userspace": "no", "unlocked": "yes",
                "current-slot": "a", "slot-unbootable:a": "no",
                "snapshot-update-status": "none", "partition-size:super": 0x240000000,
                "partition-size:boot_a": 0x4000000, "partition-size:vbmeta_a": 0x800000,
                "partition-size:vendor_boot_a": 0x4000000, "partition-size:dtbo_a": 0x800000}
    for name, target in expected.items():
        value = get(serial, name)
        if isinstance(target, int):
            value = int(value, 16)
        if value != target:
            raise SystemExit(f"STOP: unexpected {name} (expected {target})")
        print("OK", name)
    print("Geometry only. Verify firmware, backup and update state separately.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial")
    check(parser.parse_args().serial)
