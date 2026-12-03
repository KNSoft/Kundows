"""Score a returned AMD64 RC2-FIRST ordinary-eleven run. Reads files; does not access a VM.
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
import json
from pathlib import Path
import re
import struct

TREE = "af7d4fd32740b4451e1072e5d5495f729dea74e8"
PIN = "4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6"
ISO = "47e19c5f4dba960a78b8ef16dc6df4b25669fb8bf097bac2bb5fbd8239e3bc71"
TAG = 0x31574952


def pe_readback(t, label, r):
    got = re.search(
        rf"^Mapped {label} (.+) machine=(\w+) stamp=(\w+) size=(\w+) checksum=(\w+)$", t, re.M
    )
    assert got, label
    assert got.groups()[1:] == (r["machine"], r["timestamp"], r["size_of_image"], r["checksum"]), label
    return got[1].lower()


def score(guest, cold, pull, st, expected_files):
    def text(name):
        return (guest / name).read_text(encoding="utf-8-sig")

    assert cold["Tree"] == pull["Tree"] == st["source_tree"] == TREE and st["pin"] == PIN
    assert cold["FirstRunId"] == st["first_runid"] and cold["FirstRunId"][1] == ISO
    assert pull["ReadOnly"] and st["actual_mp_source"] == "ntoskrnl/ntkrnlmp/ntkrnlmp.exe"
    assert len(expected_files) == 8 and expected_files == cold["Installed"] == {
        name: image["candidate"] for name, image in st["images"].items()}
    assert pull["Installed"].keys() == expected_files.keys()
    assert all(item["Matches"] and expected_files[name] == item["SHA256"] for name, item in pull["Installed"].items())

    def state(name, service, status):
        t = text(name + ".txt")
        code = {"RUNNING": 4, "STOPPED": 1}[status]
        assert f"SERVICE_NAME: {service}" in t and re.search(rf"STATE\s+:\s+{code}\s+{status}", t), name

    def rows(t):
        return re.findall(r"^ROW name=(\w+) altitude=([\d.]+) instances=(\d+) frame=(\d+)$", t, re.M)

    def registry_binary(name, label):
        m = re.search(rf"^\s*{label}\s+REG_BINARY\s+([0-9a-fA-F]+)\s*$", text(name), re.M)
        assert m, (name, label)
        return bytes.fromhex(m[1])

    for phase, expected in (
        ("setup", 0), ("run", 0), ("reload", 0), ("fltmc-witness", 0),
        ("witness", 48), ("optional-veto-cli", 0), ("optional-allow-cli", 0), ("optional", 0),
    ):
        got = int(text(phase + ".rc").strip())
        assert got == expected, (phase, got)
    logs = {n: text(n + ".log") for n in ("setup", "run", "reload", "witness", "optional")}
    for n, log in logs.items():
        matches = re.findall(r"^SHA256 ([0-9a-f]{64}) C:\\ReactOS\\system32\\(\S+) MATCH$", log, re.M)
        assert len(matches) == (16 if n in ("reload", "optional") else 8)
        for i in range(0, len(matches), 8):
            assert {p: h for h, p in matches[i:i + 8]} == expected_files, (n, i)
        if n != "witness":
            assert log.rstrip().endswith(n.upper() + " OK"), n

    both = text("both.txt")
    for name in ("ntoskrnl.exe", "hal.dll", "fltmgr.sys", "RegPassive.sys", "RegApc.sys"):
        m = re.search(rf"^Mapped kernel image (.*\\{re.escape(name)}) base=(\w+) size=(\w+)$", both, re.M | re.I)
        assert m and int(m[2], 16) and int(m[3], 16), name
        if name == "hal.dll":
            assert m[3] == "00068000"
        else:
            disk = name if name == "ntoskrnl.exe" else "drivers\\" + name
            assert m[3] == st["images"][disk]["size_of_image"], name
    assert "Mapped mask=1f expected=1f" in both
    r = st["images"]["services.exe"]
    pid = re.search(r"^services\.exe\s+(\d+)", text("tasks.txt"), re.M | re.I)[1]
    assert re.search(rf"Mapped services\.exe pid={pid} path=C:\\ReactOS\\System32\\services.exe base=\w+ "
                     rf"stamp={r['timestamp']} size={r['size_of_image']} checksum={r['checksum']}", both)
    cli = text("fltmc-witness.txt")
    assert pe_readback(cli, "FltLib", st["images"]["fltlib.dll"]) == r"c:\reactos\system32\fltlib.dll"
    cli_path = pe_readback(cli, "FltMC", st["images"]["fltmc.exe"])
    assert cli_path.startswith("\\device\\") and cli_path.endswith(r"\reactos\system32\fltmc.exe")
    assert "Failed to list the filters (0x80070103)" in cli and "FltMC child exit=0" in cli
    p = ("RegPassive", "0123456.8110", "0", "0")
    q = ("RegApc", "0123456.8120", "0", "0")
    for phase, expected in (("before", []), ("passive", [p]), ("both", [q, p]), ("one-left", [p]), ("after", [])):
        t = text(phase + ".txt")
        assert rows(t) == expected, phase
        assert re.search(rf"Enumeration rows={len(expected)} .* end=80070103 close=00000000", t)
    for prefix, row, regpath in (("passive", p, "Instances"), ("apc", q, r"Parameters\Instances")):
        cfg = text(prefix + "-config.txt")
        reg = text(prefix + "-reg.txt")
        for token in (row[0], "FILE_SYSTEM_DRIVER", "DEMAND_START", "FSFilter Activity Monitor", "FltMgr"):
            assert token in cfg, (prefix, token)
        assert f"CurrentControlSet\\Services\\{row[0]}\\{regpath}\\Selected" in reg
        assert re.search(r"DefaultInstance\s+REG_SZ\s+Selected", reg)
        assert re.search(r"Altitude\s+REG_SZ\s+" + re.escape(row[1]) + r"[ \t]*$", reg, re.M)
        assert re.search(r"Flags\s+REG_DWORD\s+0x1", reg)
        state(prefix + "-running", row[0], "RUNNING")
        state(prefix + "-stopped", row[0], "STOPPED")
        assert "1060" in text(prefix + "-deleted.txt")
    reload = logs["reload"]
    assert re.findall(r"^FilterCreate\(RegPassive\)=(\w+) handle=(\w+)$", reload, re.M) == [
        ("801f0013", "invalid"), ("00000000", "live"), ("801f0013", "invalid"),
        ("00000000", "live"), ("801f0013", "invalid"),
    ]
    assert rows(reload) == [p, p] and "same-name reload: no service or file mutation" in reload
    assert reload.count("Named row name=RegPassive altitude=0123456.8110 instances=0") == 2
    assert len(re.findall(r"^FilterGetInformation\(AggregateBasic\)=00000000 bytes=\d+ FilterClose=00000000$",
                          reload, re.M)) == 2
    for phase in ("first", "second"):
        state("reload-" + phase + "-running", p[0], "RUNNING")
        state("reload-" + phase + "-stopped", p[0], "STOPPED")
    assert "1060" in text("reload-deleted.txt")

    for name, target, alt in (("p", 0, p[1]), ("a", 1, q[1])):
        t = f"witness-{name}-raw.txt"
        rec = registry_binary(t, "Registration")
        assert len(rec) == 104
        assert struct.unpack_from("<10I", rec) == (TAG, 0, target, target, 0, 0, 1, 0, 0, 24)
        assert rec[40:64].decode("utf-16-le") == alt and not any(rec[64:])
        assert struct.unpack("<5I", registry_binary(t, "Mandatory")) == (TAG, 0, 1, 1, 0)
        service = "QaRund" + name.upper()
        state(f"witness-{name}-running", service, "RUNNING")
        state(f"witness-{name}-stopped", service, "STOPPED")
        assert f"FilterCreate({service})=801f0013 handle=invalid" in logs["witness"]
    assert "IRQL WITNESS OK" in logs["witness"]
    assert "FilterUnload(QaRundP)=80070522" in logs["witness"]
    assert "0x801F0010" in text("optional-veto-cli.txt")
    assert "failed" not in text("optional-allow-cli.txt").lower()
    assert "OptionalVeto" not in text("optional-before.txt") and "OptionalAllow" not in text("optional-before.txt")
    assert struct.unpack("<5I", registry_binary("optional-veto-record.txt", "OptionalVeto")) == (TAG, 0, 0, 0, 0xc01c0010)
    assert struct.unpack("<5I", registry_binary("optional-allow-record.txt", "OptionalAllow")) == (TAG, 0, 0, 1, 0)
    after_veto = logs["optional"].split("[veto by", 1)[1].split("[same load:", 1)[0]
    assert "FilterCreate(QaRundP)=00000000 handle=live" in after_veto
    assert re.search(r"^FilterGetInformation=00000000 bytes=\d+ FilterClose=00000000$", after_veto, re.M)
    assert "Public altitude=0123456.8110 instances=0 frame=0" in after_veto.splitlines()
    state("optional-running", "QaRundP", "RUNNING")
    state("optional-stopped", "QaRundP", "STOPPED")
    assert re.search(r"WIN32_EXIT_CODE\s+:\s+31", text("optional-stopped.txt"))
    assert "Enumeration rows=0" in text("optional-after.txt")
    assert "1060" in text("optional-a-deleted.txt") and "1060" in text("optional-p-deleted.txt")
    state("manager-final", "FltMgr", "RUNNING")

    print("PASS recorded AMD64 derivative: 8 identities; packaged run, order and reload; independent IRQL and serial veto/allow")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without Python -O")
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("guest", type=Path, help="returned workload text and per-process exit codes")
    for field in ("cold", "pull", "staging"):
        p.add_argument(field, type=Path, help="readback or staging JSON from this run")
    p.add_argument("--expect", type=Path, default=Path(__file__).with_name("EXPECT.TXT"))
    a = p.parse_args()
    pairs = dict(line.split() for line in a.expect.read_text().splitlines())
    score(a.guest, *(json.loads(f.read_text(encoding="utf-8-sig")) for f in (a.cold, a.pull, a.staging)), pairs)
