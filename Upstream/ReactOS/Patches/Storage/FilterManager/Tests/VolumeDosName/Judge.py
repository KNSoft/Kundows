"""Score the two providers on one stable, already installed RC2 child.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See LICENSE.txt.
"""
import argparse
import json
import re
from pathlib import Path, PureWindowsPath

from Pack import INSTALLER, RC2_DLL, RC2_FULL


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def score(root, manifest):
    def lines(file):
        return (root / ("vdn-" + file)).read_text(encoding="ascii").splitlines()

    def transcript(tag, dll, banner, rc):
        need(lines(tag + ".rc") == [str(rc)], tag + ": unexpected process exit")
        r = lines(tag + ".txt")
        need(len(r) >= 4 and r[0] == banner and r[1].startswith("loaded="), tag + ": no probe")
        need(PureWindowsPath(json.loads(r[1][7:])) == dll, tag + ": wrong provider")
        return r

    installer = lines("run.txt")
    need(len(installer) == 2 and installer[0] and installer[1] == INSTALLER, "wrong FIRST identity")
    stamp = lines("kit.txt")
    need(len(stamp) == 6 and stamp == manifest["stamp"] and stamp[:3] == [INSTALLER, RC2_DLL, RC2_FULL],
         "wrong comparison kit")
    sys, app = map(PureWindowsPath, lines("env.txt"))
    dlls = [sys / "System32/fltlib.dll", app / "fltlib.dll"]
    need(dlls[0].drive.casefold() != dlls[1].drive.casefold(), "expected an app-local DVD comparison")
    def service_state(tag):
        match = re.search(r"(?m)^\s*STATE\s*:\s*([0-9]+)\s+(\w+)", "\n".join(lines(tag + ".txt")))
        need(match and match[1] in ("1", "4"), "missing stable SCM state: " + tag)
        return match.groups()
    state = service_state("svc1")
    need(state == service_state("svc2"), "FltMgr state changed across focused probes")
    focus = "VolumeDosName v1 64-bit"
    old = transcript("old", dlls[0], focus, 1)
    new = transcript("new", dlls[1], focus, 0)
    required = ("root root-noslash short short-one short-zero exact win32-guid nt-guid nt-device "
                "nt-device-slash absent-nt-guid absent-win32-guid absent-device absent-directory "
                "empty-input").split()
    need(old[2] == new[2] and new[2].startswith("DISK root="), "disk identity/mount path changed")
    need(old[-1] == f"SUMMARY cases={len(required)} failures={len(required)}" and
         new[-1] == f"SUMMARY cases={len(required)} failures=0", "bad focused summaries")
    need(len(old) == len(new) == len(required) + 4, "missing/extra focused cases")
    for label, a, b in zip(required, old[3:-1], new[3:-1]):
        need(a.startswith("CASE " + label + " in=") and a.endswith(" hr=80004001 FAIL"), label + ": baseline")
        need(a.partition(" hr=")[0] == b.partition(" hr=")[0] and b.endswith(" PASS"), label + ": candidate")

    full = "FltUserProbe v2 64-bit scope=all"
    before = transcript("all0", dlls[0], full, 1)
    after = transcript("all1", dlls[1], full, 1)
    m = re.fullmatch(r'CASE root in=("(?:[^"\\]|\\.)*") cch=\d+ hr=00000000 name=(.+) PASS', new[3])
    need(m and json.loads(m[2]), "no resolved system drive")
    prefix = "FilterGetDosName input=" + m[1] + " hr="
    need(before[2:5] == [prefix + "80004001", "FilterGetDosName hr=80004001", "FAIL FilterGetDosName"] and
         after[2] == prefix + "00000000 name=" + m[2], "full-probe first difference")
    need(before[5:-1] == after[3:-1], "full-probe results changed outside the single name query")
    def counts(rows):
        match = re.fullmatch(r"SUMMARY failures=(\d+) incomplete=(\d+)", rows[-1])
        need(match, "missing full summary")
        counts = tuple(map(int, match.groups()))
        need(counts == (sum(s.startswith("FAIL ") for s in rows),
                        sum(s.startswith("INCOMPLETE ") for s in rows)), "inconsistent full summary")
        return counts
    base, trial = counts(before), counts(after)
    need(base == (trial[0] + 1, trial[1]), "expected exactly one less failure")
    print(f"PASS DOS-name delta: {len(required)} public cases, FltMgr {state[1]}; scope=all {base} -> {trial} "
          "(failures, incomplete); full probe still exits 1.")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("manifest", type=Path)
    p.add_argument("pull", type=Path)
    a = p.parse_args()
    try:
        score(a.pull, json.loads(a.manifest.read_text("ascii")))
    except (KeyError, OSError, ValueError) as e:
        raise SystemExit("NO PASS: " + str(e))
