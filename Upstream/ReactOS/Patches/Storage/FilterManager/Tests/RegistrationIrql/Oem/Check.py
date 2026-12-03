"""Verify the recorded x64 OEM media, installed bytes and independent public results.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See ../LICENSE.txt.
"""
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

import argparse
import hashlib
from pathlib import Path
import re

ISO_SHA = "2732440e4c95d1185f7e35bf4586974558f276a37345a5d821ebdb245f3155fd"
# System32 paths; the installed kernel is the MP kernel. The HAL is an additional check.
FILES = {
    "ntoskrnl.exe": "abb826b0fdd12366e8b7f8f722eaafbcb3e93bcde1b5bc9e3b600a2708fd1012",
    "services.exe": "c9ef5b591f6c1e5afe8e87b21fd9c5cb8b3c92c78fbdda5375e7656096dcb51a",
    "drivers/fltmgr.sys": "350df2967713744dae1461dcb212b9ca44a4b7f4d32e7b425b755fc54dc6b9f7",
    "fltlib.dll": "c10f9e21801bea6b4335e393d48496e853f440e0beb12bddc3cd6a9eef185fbb",
    "fltmc.exe": "80d083f9680c184f73070f42af644c0cad8443aa2e5b1b29ad289a611e1bcb3a",
    "hal.dll": "524b691ad5be4270b13829b650b307a1a9d14a978dc898650150af6dde83ba15",
}


def require(ok, label):
    if not ok:
        raise ValueError(label)


def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def check(iso, first, after):
    def text(root, name):
        return (root / "OEMQA" / name).read_text(encoding="utf-8-sig")

    def state(root, name, service, code, status):
        data = text(root, name + ".txt")
        require(re.search(rf"^SERVICE_NAME:\s*{service}\s*$", data, re.M) and
                re.search(rf"^\s*STATE\s*:\s*{code}\s+{status}\s*$", data, re.M), name)

    require(sha(iso) == ISO_SHA, "installation ISO")
    for root in (first, after):
        for path, digest in FILES.items():
            require(sha(root / "Kundows/system32" / path) == digest, f"{root.name}/{path}")
    require(text(first, "first-root.txt").strip().casefold() == r"c:\kundows", "SystemRoot")
    require(text(first, "first-arch.txt").strip() == "AMD64", "architecture")
    qc = text(first, "first-qc.txt")
    for pattern in (r"TYPE\s*:\s*2\s+FILE_SYSTEM_DRIVER", r"START_TYPE\s*:\s*3\s+DEMAND_START",
                    r"BINARY_PATH_NAME\s*:\s*system32\\drivers\\fltmgr\.sys", r"FSFilter Infrastructure"):
        require(re.search(pattern, qc, re.I), "first service configuration")
    state(first, "first-state", "FltMgr", 1, "STOPPED")
    for name in ("first-qc", "first-state", "first-file"):
        require(text(first, name + ".rc").strip() == "0", name)

    for name in ("online-boot", "smoke-manager-start", "smoke-empty", "mini-start", "mini-live", "cli-live",
                 "dos", "mini-stop", "mini-absent", "cli-after", "mini-delete"):
        require(text(after, name + ".rc").strip() == "0", name)
    state(after, "smoke-manager-before", "FltMgr", 1, "STOPPED")
    state(after, "smoke-manager-live", "FltMgr", 4, "RUNNING")
    state(after, "mini-running", "RegPassive", 4, "RUNNING")
    live = text(after, "mini-live.txt").splitlines()
    row = "ROW name=RegPassive altitude=0123456.8110 instances=0 frame=0"
    require(live.count(row) == 2 and "FilterCreate(RegPassive)=00000000 handle=live" in live and
            "FilterGetInformation=00000000 bytes=68 FilterClose=00000000" in live and
            "FilterFindNext=80070103 bytes=0 FilterFindClose=00000000" in live, "named and enumerated rows")
    require(re.search(r"^\s*RegPassive\s+0\s+0\s*$", text(after, "cli-live.txt"), re.M), "CLI live row")
    dos = text(after, "dos.txt").splitlines()
    for source in ("C:\\", r"\Device\HarddiskVolume1"):
        require(f"FilterGetDosName input={source} hr=00000000 name=C:" in dos, "DOS name")
    state(after, "mini-stopped", "RegPassive", 1, "STOPPED")
    for phase in ("smoke-empty.txt", "mini-absent.txt"):
        empty = text(after, phase).splitlines()
        require("FilterCreate(RegPassive)=801f0013 handle=invalid" in empty and
                "FilterFindFirst=80070103 bytes=0" in empty and not any(l.startswith("ROW ") for l in empty), phase)
    cli = text(after, "cli-after.txt").casefold()
    require("regpassive" not in cli and "0x80070103" in cli, "CLI after stop")
    require("DeleteService SUCCESS" in text(after, "mini-delete.txt") and
            "1060" in text(after, "mini-deleted.txt"), "separate service cleanup")
    state(after, "smoke-manager-final", "FltMgr", 4, "RUNNING")
    # Check the recorded discrepancy only after independent product checks.
    require(text(after, "smoke.rc").strip() == "21" and text(after, "cli-after-search.rc").strip() == "0"
            and text(after, "cli-after-search.txt").strip().upper() == "---------- CLI-AFTER.TXT",
            "original wrapper and negative-search result")
    print("PASS recorded ISO, first-install and public checks; original QA wrapper exit 21")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("iso", "first", "after"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    check(args.iso, args.first, args.after)
