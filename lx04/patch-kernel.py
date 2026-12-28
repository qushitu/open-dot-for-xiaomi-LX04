#!/usr/bin/env python3
"""Enable the legacy kernel initramfs marker, only on matching original kernels."""
from pathlib import Path
import argparse
import hashlib

parser=argparse.ArgumentParser()
parser.add_argument("source")
parser.add_argument("output")
args=parser.parse_args()
src=Path(args.source)
dst=Path(args.output)
old=src.read_bytes()
before=b"skip_initramfs"
after=b"want_initramfs"
if old.count(before)!=1 or old.count(after)!=0 or len(before)!=len(after):
    raise SystemExit("Unexpected kernel markers: stop and inspect this device's stock kernel.")
offset=old.index(before)
new=old[:offset]+after+old[offset+len(before):]
assert len(new)==len(old)
dst.write_bytes(new)
print("marker offset",offset,"SHA256",hashlib.sha256(new).hexdigest())
