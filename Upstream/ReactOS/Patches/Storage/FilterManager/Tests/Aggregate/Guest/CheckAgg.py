"""Score RunAgg's four *global* FltUserProbe scans on a quiet ROS candidate.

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
from typing import NamedTuple


def need(ok, why):
    if not ok:
        raise ValueError(why)


class Row(NamedTuple):
    name: str
    instances: int | None
    frame: int | None
    altitude: str | None


HIGH = Row("qaaghigh", 0, 0, "370101.612")
LOW = Row("qaaglow", 0, 0, "370101.611")
PEER = Row("qaagpeer", None, None, None)
Q = r'"(?:\\.|[^"\\])*"'
CALL = re.compile(r"  (First|Next) hr=([0-9A-F]{8}) offered=(\d+) bytes=(\d+) handle=(live|invalid)")


def row(line, size, basic):
    legacy = re.fullmatch(rf'  filter=({Q}) legacy altitude=""', line)
    mini = re.fullmatch(rf"  filter=({Q}) attached=(\d+) frame=(\d+)" +
                        (rf" altitude=({Q})" if basic else ""), line)
    need(mini or (basic and legacy), "expected one correctly typed global row, got: " + line)
    name = json.loads((mini or legacy)[1])
    alt = json.loads(mini[4]) if basic and mini else None
    # Clipped probe presentation is not sufficient for byte/identity comparison.
    need(name and not name.endswith("...") and not (alt or "").endswith("..."), "clipped/missing identity")
    prefix = (24 if mini else 12) if basic else 14
    need(size == prefix + len((name + (alt or "")).encode("utf-16-le", "surrogatepass")),
         "wrong counted row extent for " + name)
    return Row(name.casefold(), int(mini[2]) if mini else None, int(mini[3]) if mini else None, alt)


def scan(lines, kind):
    heading = "SCAN filters." + kind
    need(lines.count(heading) == 1, "missing/duplicate " + heading)
    it = iter(lines[lines.index(heading) + 1:])
    result, retry = [], None
    # Consume only this enumeration. Named FilterGetInformation results later
    # in the same log also have filter= lines, but do not witness a global list.
    while True:
        line = next(it, "")
        call = CALL.fullmatch(line)
        need(call, f"{heading}: expected First/Next, got {line!r}")
        op, hr, offered, size, handle = call.groups()
        cap, size = int(offered), int(size)
        need(op == ("Next" if result else "First"), heading + ": wrong cursor operation")
        need(handle == ("live" if result or hr == "00000000" else "invalid"), heading + ": handle")
        if retry is not None:
            need(hr == "00000000" and cap == size == retry, heading + ": short retry did not return exact row")
        elif len(result) < 2:
            need(cap == 4, heading + ": missing small-buffer First/Next")
        if hr == "8007007A":
            need(size > cap, heading + ": no required size")
            retry = size
        elif hr == "00000000":
            need(0 < size <= cap, heading + ": invalid successful byte count")
            result.append(row(next(it, ""), size, kind == "aggregate-basic"))
            retry = None
        else:
            need(hr == "80070103" and size == 0, heading + ": expected normal exhaustion (0 bytes), got " + hr)
            ending = "exhausted" if result else "empty"
            need(next(it, "") == f"  END {ending} records={len(result)}", heading + ": record count/end")
            if result:
                need(next(it, "") == "  FindClose hr=00000000", heading + ": no successful close")
            return result


def focused(text):
    lines = text.splitlines()
    need(len(lines) > 2 and lines[0] == "FltUserProbe v2 64-bit scope=filters", "no x64 focused probe")
    need(lines[1].startswith("loaded=") and
         json.loads(lines[1][7:]).casefold() == r"c:\reactos\system32\fltlib.dll", "wrong provider path")
    return lines


def completion(lines, full, rc, allow_small):
    # The existing caller separately tests Full cursor identity and named opens.
    # A test can deliberately inventory zero/one mini; the named/dual-cursor
    # skip for that population is not an incomplete *global* scan.
    allowed = []
    if allow_small and len(full) < 2:
        allowed = ["INCOMPLETE " + ("need two registered filters to check short Next position" if full else
                                    "no enumerated minifilter for named query")]
    need([s for s in lines if s.startswith("INCOMPLETE ")] == allowed and
         not any(s.startswith("FAIL ") for s in lines) and rc == ("2" if allowed else "0") and
         lines[-1] == f"SUMMARY failures=0 incomplete={len(allowed)}", "partial/failed probe or wrong exit")
    if len(full) >= 2:
        witness = [re.fullmatch(rf"cursor witness=({Q}) retry=({Q})", s) for s in lines if s.startswith("cursor witness=")]
        need(len(witness) == 1 and witness[0] and
             all(json.loads(s).casefold() == full[1].name for s in witness[0].groups()), "Full cursor witness")


def capture(text, rc, allow_small):
    lines = focused(text)
    std = "SCAN filters.standard"
    need(lines.count(std) == 1, "missing/duplicate Standard scan")
    standard_reply = lines[lines.index(std)+1:][:1]
    need(standard_reply and re.fullmatch(r"  First hr=80070057 offered=4 bytes=\d+ handle=invalid",
                                         standard_reply[0]), "expected WS03 SP1 Standard rejection")
    full, basic = scan(lines, "full"), scan(lines, "aggregate-basic")
    need(all(s in ("LIMIT standard class unavailable; see full/basic baseline scan",
                   "LIMIT standard named-filter query unavailable") for s in lines if s.startswith("LIMIT ")),
         "unexpected LIMIT for a measured class")
    need(full == [r._replace(altitude=None) for r in basic if r.frame is not None],
         "Basic mini projection differs from Full (including order, frame or instance count)")
    need(all(r.name != "fltmgr" for r in basic), "manager appeared as a row")
    completion(lines, full, rc, allow_small)
    return full, basic


def compare(pre, mix, post, final):
    names = {HIGH.name, LOW.name, PEER.name}
    need([r for r in pre if r.name in names] == [HIGH, LOW], "baseline needs both named minis, not the peer")
    need(mix == [PEER, *pre], "mixed Basic must add exactly the newly registered legacy peer above frame 0")
    need(post == pre, "fresh search after peer stop did not restore the mini baseline")
    need(final == [r for r in pre if r.name not in names], "final search retained a fixture or inventory changed")


def cli_rows(text):
    lines = [s.strip() for s in text.splitlines() if s.strip()]
    header = [i for i, s in enumerate(lines) if re.fullmatch(r"-+\s+-+\s+-+", s)]
    need(len(header) == 1, "no Full fallback CLI table")
    rows = []
    for line in lines[header[0]+1:]:
        m = re.fullmatch(r"(.+?)\s+(\d+)\s+(\d+)", line)
        need(m, "unexpected CLI output: " + line)
        rows.append(Row(m[1].casefold(), int(m[2]), int(m[3]), None))
    return rows


def run_identity(folder, installer, kit, prefix):
    def read(name):
        return (folder / name).read_text(encoding="ascii")
    rid = read("RUNID.TXT").splitlines()
    need(len(rid) == 2 and re.fullmatch(r"Kundows-FltQA-ROS-[a-f0-9]{12}", rid[0]) and
         re.fullmatch(r"[a-fA-F0-9]{64}", installer) and rid[1].lower() == installer.lower() and
         read(prefix + "-id.txt").splitlines() == rid, "installer/run ID mismatch")
    need(kit.read_bytes() == (folder / (prefix + "-kit.txt")).read_bytes(), "different QA payload")
    need(read("FIRST.TXT").strip() and read(prefix + "-done.txt").strip() and not (folder / (prefix + "-fail.txt")).exists(),
         "missing completed capture/cleanup")
    return rid[0]


def check(folder, installer, kit):
    def read(name):
        return (folder / name).read_text(encoding="ascii")
    run = run_identity(folder, installer, kit, "agg")
    scm = (folder / "agg-scm.txt").read_bytes().splitlines()
    for r in [PEER, HIGH, LOW]:
        for mark in ("STATE %s RUNNING", "STATE %s STOPPED", "REMOVED %s"):
            need((mark % r.name.upper()).encode() in scm, "missing SCM evidence for " + r.name)
    captures = []
    for phase in ("pre", "mix", "post", "final"):
        try:
            captures.append(capture(read(f"agg-{phase}.txt"), read(f"agg-{phase}.rc").strip(), phase == "final"))
        except ValueError as e:
            raise ValueError(f"{phase}: {e}") from e
    compare(*(basic for _, basic in captures))
    need(read("agg-cli.rc").strip() == "0" and cli_rows(read("agg-cli.txt")) == captures[1][0],
         "fltmc output did not match the mixed phase's Full rows")
    print(f"PASS {run}: QAAGPEER Basic legacy 0 -> 1 -> 0, Full 0 throughout; "
          "QAAGHIGH/QAAGLOW in both classes through peer stop; CLI matched Full; all fixtures removed.")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("CheckAgg.py <post-test pull> <approved installer SHA256> <approved seed/AGGID.TXT>")
    try:
        check(Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]))
    except (ValueError, OSError) as exc:
        sys.exit("NO PASS: " + str(exc))
