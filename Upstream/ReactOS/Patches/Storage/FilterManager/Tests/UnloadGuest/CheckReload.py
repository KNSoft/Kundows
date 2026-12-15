"""Check six public NullFilter snapshots from the Kundows x64 Debug RELOAD fixture.

Supply the original Q01 logs and a separate rows.json with recorded exits[tag]
for each log and change, plus changes[tag].{command,actual,console} for the five
changes. Commands are compared as text only. Samples say nothing about gaps.

Copyright (c) 2026 Kundows contributors
SPDX-License-Identifier: MIT

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
"""
import json
from pathlib import Path
import re
import sys


CHANGES = dict(load="load", dup="load", unload1="unload", load2="load", unload="unload")
DUP = ["Failed to load the filter (0x80070420)", "An instance of the service is already running."]
FILTERS = ["Filter Name Num Instances Frame", "------------------------------ ------------- -----", "NullFilter 0 0"]
SIZES = {"fltmgr.sys": "176128", "nullfilter.sys": "36864"}
END = "END | one sample, no continuous history or in-memory hashes"


def need(ok, message):
    if not ok:
        raise ValueError(message)


def unique(pairs):
    obj = dict(pairs)
    need(len(obj) == len(pairs), "duplicate JSON key")
    return obj


def control(tag, lines, present):
    named = tag[0] == "n"
    dll = json.loads(lines[0], object_pairs_hook=unique)["dll"]
    need(isinstance(dll, str) and dll.isascii() and dll.lower() == r"c:\kundows\system32\fltlib.dll",
         tag + ": system DLL")
    calls = [dict(dll=dll, arch="x64", argv=["filter", "NullFilter"] if named else ["filters"])]
    ok = "0x00000000"
    if named:
        calls.append(dict(api="FilterCreate", hr=ok if present else "0x801F0013"))
    if present:
        item = dict(span=34, next=0, frame=0, instances=0, filter=dict(offset=14, length=20, value="NullFilter"))
        calls.append({"api": "FilterGetInformation" if named else "FilterFindFirst", "hr": ok,
                      "class": "FilterFullInformation", "capacity": 4096, "bytes": 34, "records": [item]})
    if not named:
        calls.append({"api": "FilterFindNext" if present else "FilterFindFirst", "hr": "0x80070103",
                      "win32": 259, "class": "FilterFullInformation", "capacity": 4096, "bytes": 0})
    if present:
        calls.append(dict(api="FilterClose" if named else "FilterFindClose", hr=ok))
    # Exact ControlRun JSONL also rejects extra keys, duplicate keys and false for 0.
    need(lines == [json.dumps(c, separators=(",", ":")) for c in calls], tag + ": unexpected ControlRun log")


def sample(tag, lines, present):
    clock = re.fullmatch(r"  boot=([1-9]\d*) now=([1-9]\d*) \(guest NT time\)", lines[2])
    need(clock and sum(s.startswith("  boot=") for s in lines) == 1 and
         lines.count("  CurrentType=Multiprocessor Checked") == 1 and
         lines.count("  SystemStartOptions=DEBUG DEBUGPORT=COM1 BAUDRATE=115200 SOS") == 1,
         tag + ": guest clock or build")
    heads = [i for i, s in enumerate(lines) if s.startswith("Full module table")]
    need(len(heads) == 1 and lines[-1] == END and lines.count(END) == 1 and
         not any(s.startswith("  ? module") for s in lines), tag + ": incomplete GuestId log")
    rows = lines[heads[0] + 1:-1]
    need(lines[heads[0]] == f"Full module table ({len(rows)}) | index imageBytes path", tag + ": module count")
    seen, listed = set(), []
    for i, row in enumerate(rows):
        m = re.fullmatch(fr"{i} ([1-9]\d*) ([^ /]+)", row)
        need(m, f"{tag}: module row {i}")
        size, path = m.groups()
        name = path.rsplit("\\", 1)[-1].lower()
        need(name and name not in seen and name not in ("instancesampler2.sys", "contextpairr3.sys"),
             tag + ": duplicate or unexpected module " + name)
        seen.add(name)
        if name in SIZES:
            need(size == SIZES[name] and path.lower() == "\\systemroot\\system32\\drivers\\" + name,
                 tag + ": wrong image size or path for " + name)
        if name in ("ntoskrnl.exe", "hal.dll", "bootvid.dll", "fastfat.sys", "fltmgr.sys"):
            listed.append(f"  listed #{i} {path} ({size})")
    # The first sample can precede manager startup.
    if tag == "before" and "fltmgr.sys" not in seen:
        listed.append("  fltmgr.sys: not listed by name")
    need(len(listed) == 5 and listed == [s for s in lines if s.startswith(("  listed #", "  fltmgr.sys:"))],
         tag + ": inconsistent GuestId module summary")
    need(("nullfilter.sys" in seen) == present, tag + ": NullFilter module state")
    return int(clock[1]), int(clock[2])


def check(folder, rows):
    report = json.loads(rows, object_pairs_hook=unique)
    exits, changes = report["exits"], report["changes"]
    need(report.get("case", "RELOAD") == "RELOAD" and changes.keys() == CHANGES.keys() and
         all(type(rc) is int for rc in exits.values()), "expected RELOAD changes and integer exits")
    for tag, verb in CHANGES.items():
        c = changes[tag]
        need(c["command"] == f'"%FM%" {verb} NullFilter' and type(c["actual"]) is int and
             c["actual"] == exits[tag] == int(tag == "dup") and c["console"] == (DUP if tag == "dup" else []),
             tag + ": command, console lines or actual exit")

    def read(tag, rc=0):
        need(exits[tag] == rc, tag + ": wrong actual exit")
        raw = (folder / (tag + ".txt")).read_bytes()
        need(re.fullmatch(rb"(?:[ -~]*\r\n)+", raw), tag + ": expected original ASCII/CRLF")
        return raw.decode("ascii").splitlines()

    def cli(tag, expected):
        need([" ".join(s.split()) for s in read(tag) if s.strip()] == expected, tag + ": fltmc output")

    boot, previous = None, 0
    for i, tag in enumerate(("before", "m1", "m2", "m3", "m4", "end")):
        present = i in (1, 2, 4)
        cli(f"c{i}", FILTERS if present else ["No filters found"])
        if present:
            cli(f"f{i}", ["No instances found"])
        control(f"x{i}", read(f"x{i}"), present)
        if not present or i == 4:
            control(f"n{i}", read(f"n{i}", int(not present)), present)
        start, now = sample(tag, read(tag), present)
        need(boot in (None, start) and now > max(start, previous), tag + ": changed boot or non-increasing time")
        boot, previous = start, now


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("python -IB CheckReload.py <Q01> <rows.json>")
    try:
        check(Path(sys.argv[1]), Path(sys.argv[2]).read_bytes())
    except (OSError, ValueError, KeyError, IndexError, TypeError, AttributeError, RecursionError) as exc:
        sys.exit("NO PASS: " + str(exc))
    print("PASS: Kundows x64 Debug NullFilter RELOAD logs (six snapshots, zero instances).")
