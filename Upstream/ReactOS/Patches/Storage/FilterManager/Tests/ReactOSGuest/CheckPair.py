"""Check guest bytes, not the FullCursor process exit code (always zero)."""
# Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
from pathlib import Path
import re
import struct
import sys


def need(ok, why):
    if not ok:
        raise ValueError(why)


def check_cursor(text):
    # cap is decimal; bytes is hex. A success consumes exactly one Full row.
    records = {}
    current = None
    for line in text.splitlines():
        call = re.fullmatch(r"(\S+) cap=(\d+) hr=([0-9A-F]{8}) bytes=([0-9A-F]{8})", line)
        if call:
            current, cap, hr, size = call.groups()
            need(current not in records, "duplicate cursor call: " + current)
            records[current] = [int(cap), hr, int(size, 16), None]
        elif line.startswith("name="):
            row = re.fullmatch(r"name=(.+) nameBytes=(\d+) frame=(\d+) instances=(\d+) nextOffset=0", line)
            need(row and current and records[current][1] == "00000000", "unexpected Full row")
            records[current][3] = row.groups()
            current = None

    def call(name, hr):
        need(name in records and records[name][1] == hr, name + ": missing or wrong HRESULT")
        cap, _, n, row = records[name]
        if hr == "00000000":
            need(row and 0 < n <= cap, name + ": missing row or invalid extent")
        return cap, n, row

    _, n1, first = call("control.First", "00000000")
    need(call("trial.First(exact)", "00000000") == (n1, n1, first), "First differs across searches")
    _, n2, second = call("control.Next(second)", "00000000")
    need(first[0].casefold() != second[0].casefold(), "no distinct second filter")
    need(call("trial.Next(one-short)", "8007007A") == (n2 - 1, n2, None), "one-short sizing")
    need(call("trial.Next(retry)", "00000000") == (n2, n2, second), "short Next consumed/changed the row")
    ref, trial = "control.Next(third)", "trial.Next(after-retry)"
    need(ref in records and records[ref][1] in ("00000000", "80070103"), "unexpected call after second row")
    hr = records[ref][1]
    _, _, refrow = call(ref, hr)
    _, _, testrow = call(trial, hr)
    need(refrow == testrow, "positions diverged after the retry")
    for handle in ("control", "trial"):
        need(handle + ".Close hr=00000000" in text.splitlines(), "missing successful close: " + handle)
    return first[0], second[0], n2


def check_pair(folder):
    def read(leaf):
        return (folder / leaf).read_text(encoding="ascii", errors="strict").strip()
    need(read("FIRST.TXT") and read("pair-done.txt"), "missing first-desktop or stopped-fixtures marker")
    focus = read("pair-focus.txt")
    need(read("pair-focus.rc") == "0" and "SUMMARY failures=0 incomplete=0" in focus, "focused probe not complete")
    section = re.search(r"(?ms)^SCAN filters\.full\n(.*?)(?=^SCAN |\Z)", focus)
    need(section, "no Full scan")
    rows = re.findall(r'(?m)^  filter="([^"]+)" attached=(\d+) frame=(\d+)$', section[1])
    for expected in ("qaflta", "qafltb"):
        data = [row for row in rows if row[0].casefold() == expected]
        need(len(data) == 1 and data[0][1] == "0", "missing/duplicate/attached fixture " + expected)
        need('filter="' + expected + '"' not in read("pair-after.txt").casefold(), expected + " remained after stop")
    count = re.search(r"END exhausted records=(\d+)", section[1])
    need(count and int(count[1]) == len(rows) >= 2, "no complete nonempty Full enumeration")
    first, second, size = check_cursor(read("pair-cursor.txt"))
    need([s.casefold() for s in (first, second)] == [r[0].casefold() for r in rows[:2]], "list changed across probes")
    need(check_cursor(read("pair-reload.txt")) == (first, second, size), "reloaded filter not republished")
    after = read("pair-after.txt")
    need(re.search(r"(?ms)^SCAN filters\.full\n.*?END (?:empty|exhausted) records=\d+", after)
         and re.search(r"(?m)^SUMMARY failures=0 ", after), "post-stop Full scan did not complete")
    if (folder / "formal-end.txt").is_file():
        need(all(read(f + ".rc") == "0" for f in ("prep", "official", "undo", "same-focus", "FMRC1/probe")), "integration QA return code")
        formal = check_cursor(read("FMRC1/cursor.txt"))
        need(formal == check_cursor(read("same-cursor.txt")) == check_cursor(read("reloaded.txt")), "formal/untouched probe/reload mismatch")
        need(set(s.casefold() for s in formal[:2]) == {"fmqaa", "fmqabeta"}, "wrong formal fixtures")
        need("name=FMQaA " in read("one.txt") and "control.Next(second) cap=65536 hr=80070103" in read("one.txt"), "stop did not remove second formal filter")
        need("control.First cap=65536 hr=80070103" in read("removed.txt"), "formal fixtures remained after cleanup")
        print(f"PASS: official QA scripts and both probe builds; {formal[0]}, {formal[1]}, retry {formal[2]} bytes; 2 -> 1 -> 2 -> 0.")
    if (folder / "enum-phase.txt").is_file():
        phase = read("enum-phase.txt")
        for stage in ("BeforeStart", "AfterStart"):
            row = re.search(rf"{stage}\s+REG_BINARY\s+([0-9A-Fa-f]{{32}})\b", phase)
            need(row, "missing enumeration record: " + stage)
            status, count, hits, released = struct.unpack("<4I", bytes.fromhex(row[1]))
            need(status == 0 and count >= 1 and hits == 1 and released == count, "bad enumeration record: " + stage)
        need(re.search(r"AfterUnregisterFlags\s+REG_DWORD\s+0x1\b", phase), "missing post-unregister mandatory callback record")
        need("name=QAFLTPh " in read("phase-live.txt") and "control.First cap=65536 hr=80070103" in read("phase-empty.txt"), "phase witness live/retired mismatch")
        print("PASS: registration visible before and after start, references released, mandatory unregister returned.")
    print(f"PASS: {len(rows)} Full rows; retry returned {second} ({size} bytes), both searches closed, both fixtures stopped.")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("Usage: python -B CheckPair.py <post-pair pull directory>")
    try:
        check_pair(Path(sys.argv[1]))
    except (ValueError, OSError) as exc:
        sys.exit(f"NO PASS: {exc}")
