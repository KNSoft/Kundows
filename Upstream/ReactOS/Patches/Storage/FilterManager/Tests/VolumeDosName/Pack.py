"""Build a read-only amd64 RC2 comparison CD as a plain file, without opening a VM.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See LICENSE.txt.
"""
import argparse
import hashlib
import json
import shutil
import struct
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
INSTALLER = "47e19c5f4dba960a78b8ef16dc6df4b25669fb8bf097bac2bb5fbd8239e3bc71"
RC2_DLL = "9b79aabe9e69526df7a6b53ae1334c12b918411d716c182ccdaa12deeec576f1"
RC2_FULL = "a4897483ea1c34df778df655b2f053729bca4b627909e9309be752382c1a85f9"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_pe(path, dll):
    b = path.read_bytes()
    offset, = struct.unpack_from("<I", b, 0x3c)
    if (b[:2] != b"MZ" or b[offset:offset+4] != b"PE\0\0" or
        struct.unpack_from("<H", b, offset + 4)[0] != 0x8664 or
        bool(struct.unpack_from("<H", b, offset + 22)[0] & 0x2000) != dll):
        raise SystemExit(f"wrong PE/architecture: {path}")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ("vdn", "candidate_dll", "rc2_full_exe", "rc2_dll", "mkisofs", "new_directory"):
        p.add_argument(name, type=Path)
    a = p.parse_args()
    if sha(a.rc2_dll) != RC2_DLL or sha(a.rc2_full_exe) != RC2_FULL:
        raise SystemExit("reference DLL/full probe must be the sealed RC2 bytes")
    for path, dll in ((a.vdn, False), (a.candidate_dll, True), (a.rc2_full_exe, False)):
        check_pe(path, dll)
    if sha(a.candidate_dll) == RC2_DLL:
        raise SystemExit("candidate is the old stub")
    root = a.new_directory.resolve()
    root.mkdir()  # never reuse evidence or allow a stray app-local DLL
    cd = root / "cd"
    for role in ("BASE", "NEXT"):
        sub = cd / role
        sub.mkdir(parents=True)
        shutil.copyfile(a.vdn, sub / "VDN.EXE")
        shutil.copyfile(a.rc2_full_exe, sub / "PROBE.EXE")
    shutil.copyfile(a.candidate_dll, cd / "NEXT/FLTLIB.DLL")
    shutil.copyfile(a.rc2_dll, cd / "RC2.REF")  # comparison only, not loadable by name
    (cd / "RUN.CMD").write_bytes((HERE / "RunGuest.cmd").read_text("ascii").replace("\n", "\r\n").encode())
    shutil.copyfile(HERE / "LICENSE.txt", cd / "LICENSE.TXT")
    patch = sha(HERE.parents[1] / "100-FltLibVolumeDosName.patch")
    stamp = [INSTALLER, RC2_DLL, RC2_FULL, sha(a.vdn), sha(a.candidate_dll), patch]
    (cd / "VDN.ID").write_bytes(("\r\n".join(stamp) + "\r\n").encode())
    iso = root / "VDN.iso"
    subprocess.run([str(a.mkisofs.resolve()), "-quiet", "-J", "-iso-level", "1", "-V", "RC2_VDN",
                    "-o", str(iso), str(cd)], check=True)
    manifest = {"installer": INSTALLER, "stamp": stamp, "iso": sha(iso), "payload": {
        f.relative_to(cd).as_posix(): sha(f) for f in sorted(cd.rglob("*")) if f.is_file()}}
    (root / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="ascii")
    print(iso, manifest["iso"])


if __name__ == "__main__":
    main()
