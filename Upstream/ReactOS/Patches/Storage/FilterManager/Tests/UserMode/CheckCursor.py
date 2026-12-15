"""Check short FilterFindNext logs from the quiet Kundows x64 two-filter fixture.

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
from itertools import islice
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Aggregate" / "Guest"))
from CheckAgg import CALL, Row, cli_rows, completion, need, row, scan


def pair(log, kind):
    # Heading, two (short, exact retry, row) triples, exhaustion, END, close.
    block = list(islice(log, 10))
    need(len(block) == 10 and block[0] == "SCAN filters." + kind, "missing or misplaced " + kind)
    rows = scan(block, kind)
    # scan checks retry adjacency, sizes, handles and rows. Require both shorts.
    first, second, end = (CALL.fullmatch(block[i]) for i in (1, 4, 7))
    for op, call in (("First", first), ("Next", second)):
        need(call and call.groups()[:3] == (op, "8007007A", "4"), f"{kind}: missing short {op}")
    need(end and end[3] == str(128 * 1024), f"{kind}: expected large-buffer exhaustion")
    return rows, int(second[4])


def check(probe, rc, before, after):
    lines = probe.splitlines()
    log = iter(lines)

    def expect(want):
        got = next(log, None)
        need(got == want, f"expected {want!r}, got {got!r}")

    expect("FltUserProbe v2 64-bit scope=filters")
    need(next(log, "").casefold() == r'loaded="c:\\kundows\\system32\\fltlib.dll"', "wrong provider path")
    for label in ("absent", "255 chars"):
        expect(f"FilterCreate({label}) hr=801F0013 handle=invalid")
    expect("FilterCreate(256 chars) hr=80070057 handle=invalid")
    expect("SCAN filters.standard")
    expect("  First hr=80070057 offered=4 bytes=0 handle=invalid")
    expect("LIMIT standard class unavailable; see full/basic baseline scan")

    full, full_size = pair(log, "full")
    basic, basic_size = pair(log, "aggregate-basic")
    need(basic == [Row("instancesampler2", 0, 0, "385742"), Row("nullfilter", 1, 0, "370020")],
         "expected only InstanceSampleR2 then NullFilter in AggregateBasic")
    need(full == [r._replace(altitude=None) for r in basic], "Full differs from AggregateBasic")
    completion(lines, full, rc, allow_small=False)

    # The probe selects the first attached mini for its named queries.
    for kind, target, size in (("full", full[1], full_size), ("aggregate-basic", basic[1], basic_size),
                               ("standard", None, 0)):
        expect("FilterCreate hr=00000000 handle=live")
        query = "FilterGetInformation class=filters." + kind
        if target:
            expect(f"{query} hr=8007007A offered=4 bytes={size}")
            expect(f"{query} hr=00000000 offered={size} bytes={size}")
            need(row(next(log, ""), size, kind == "aggregate-basic") == target, "wrong named " + kind)
        else:
            expect(f"{query} hr=80070057 offered=4 bytes=0")
            expect("LIMIT standard named-filter query unavailable")
        expect("FilterClose hr=00000000")

    # completion validates the unique witness, retry, actual exit and summary.
    need(next(log, "").startswith("cursor witness="), "misplaced Full witness")
    for _ in range(2):
        expect("cursor FindClose hr=00000000")
    need(re.fullmatch(r"ownership loops=16 before=([1-9][0-9]*) after=\1", next(log, "")), "handle ownership")
    expect(lines[-1])
    need(next(log, None) is None, "extra probe records")
    for phase, text in (("before", before), ("after", after)):
        table = [s for s in text.splitlines() if s.strip()]
        need(len(table) == len(full) + 2 and
             ' '.join(table[0].split()) == 'Filter Name Num Instances Frame',
             f"{phase}: expected English fltmc heading, rule and two rows")
        need(cli_rows(text) == full, f"{phase}: fltmc differs from Full")


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit("python -IB CheckCursor.py <probe.txt> <actual-exit-code> <fltmc-before.txt> <fltmc-after.txt>")
    try:
        probe, rc, before, after = sys.argv[1:]
        need(not Path(before).samefile(after), "before and after fltmc logs must be distinct files")
        check(Path(probe).read_text(encoding="ascii"), rc,
              Path(before).read_text(encoding="utf-8"), Path(after).read_text(encoding="utf-8"))
    except (ValueError, OSError) as exc:
        sys.exit("NO PASS: " + str(exc))
    print("PASS: Kundows x64 short FilterFindNext log (Full and AggregateBasic retries; Full witness).")
