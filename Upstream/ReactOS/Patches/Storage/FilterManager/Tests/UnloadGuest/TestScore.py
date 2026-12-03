"""Offline scoring controls. No driver, guest, SCM, or Filter API is opened.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
"""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest

import CheckUnload as u

STD = r'''FltUserProbe v2 64-bit scope=filters
loaded="C:\\ReactOS\\System32\\FLTLIB.DLL"
SCAN filters.standard
  First hr=80070057 offered=4 bytes=0 handle=invalid
LIMIT standard class unavailable; see full/basic baseline scan
'''
EMPTY = "  First hr=80070103 offered=4 bytes=0 handle=invalid\n  END empty records=0\n"
ONE = '''  First hr=8007007A offered=4 bytes={n} handle=invalid
  First hr=00000000 offered={n} bytes={n} handle=live
  filter="QAUNMINI" attached=0 frame=0{alt}
  Next hr=80070103 offered=4 bytes=0 handle=live
  END exhausted records=1
  FindClose hr=00000000
'''
NAMED = '''FilterCreate hr=00000000 handle=live
FilterGetInformation class=filters.full hr=8007007A offered=4 bytes=30
FilterGetInformation class=filters.full hr=00000000 offered=30 bytes=30
  filter="QAUNMINI" attached=0 frame=0
FilterClose hr=00000000
'''
RUN = "Kundows-FltQA-ROS-000000000001\n" + "a" * 64 + "\n"
VETO = "Failed to unload the filter (0x801F0010)\n"
CONFIG = """TYPE : 2 FILE_SYSTEM_DRIVER
START_TYPE : 3 DEMAND_START
BINARY_PATH_NAME : system32\\drivers\\QAUNMINI.sys
DEPENDENCIES : FltMgr
"""


def sample(live):
    return (STD + "SCAN filters.full\n" + (ONE.format(n=30, alt="") if live else EMPTY) +
            "SCAN filters.aggregate-basic\n" + (ONE.format(n=60, alt=' altitude="370101.621"') if live else EMPTY) +
            (NAMED + "INCOMPLETE need two registered filters to check short Next position\n" if live else
             "INCOMPLETE no enumerated minifilter for named query\n") + "SUMMARY failures=0 incomplete=1\n")


def files():
    def scm(s, state):
        return f"SERVICE_NAME: {s}\nTYPE : 2 FILE_SYSTEM_DRIVER\nSTATE : {state}\n"
    live = scm("QAUNMINI", "4 RUNNING")
    stopped = scm("QAUNMINI", "1 STOPPED")
    logs = {"manager.txt": scm("fltmgr", "4 RUNNING"), "end-manager.txt": scm("fltmgr", "4 RUNNING"),
            "live-start.txt": live, "reload-start.txt": live, "stop-scm.txt": stopped,
            "create.txt": "[SC] CreateService SUCCESS\n", "delete.txt": "[SC] DeleteService SUCCESS\n",
            "config.txt": CONFIG, "id.txt": RUN, "kit.txt": "offline", "done.txt": "complete",
            "veto-api.txt": "\n" + VETO, "allow-api.txt": "\n", "veto-api.rc": "0", "allow-api.rc": "0"}
    for phase in ("pre", "final"):
        logs[phase + "-qc.txt"] = "[SC] OpenService FAILED 1060:\n"
        logs[phase + "-key.txt"] = "reg: Unable to find the specified registry key\n"
        logs[phase + ".txt"] = sample(False)
        logs[phase + ".rc"] = "2"
    for phase, active, binary in (("live", True, "010000000000000000000000"), ("veto", True, "020000000000000001000000"),
                                  ("allow", False, "030000000000000002000000"), ("reload", True, "010000000000000000000000"),
                                  ("stop", False, "030000000100000001000000")):
        logs[phase + "-reg.txt"] = u.KEY + "\n    QAWitness    REG_BINARY    " + binary + "\n"
        logs[phase + "-state.txt"] = live if active else stopped
        logs[phase + ".txt"] = sample(active)
        logs[phase + ".rc"] = "2"
    return {"RUNID.TXT": RUN, "FIRST.TXT": "synthetic", "UNID.TXT": "offline",
            **{"un-" + k: v for k, v in logs.items()}}


class TestScore(unittest.TestCase):
    def test_normal_and_false_positives(self):
        empty, live = sample(False), sample(True)
        cases = (
            ("wrong mapping", {"un-veto-api.txt": VETO.replace("801F0010", "8007013D")}),
            ("both CLI exits zero but no veto", {"un-veto-api.txt": "\n"}),
            ("allow also vetoed", {"un-allow-api.txt": VETO}),
            ("mandatory instead of voluntary", {"un-allow-reg.txt": u.KEY + "\nQAWitness REG_BINARY 030000000100000002000000"}),
            ("still discoverable after allow", {"un-allow.txt": live}),
            ("registration lost on veto", {"un-veto.txt": empty}),
            ("stale SCM status", {"un-allow-state.txt": files()["un-live-state.txt"]}),
            ("no named open after veto", {"un-veto.txt": live.replace(NAMED, "")}),
            ("no global Full despite named success", {"un-veto.txt": live.replace(
                ONE.format(n=30, alt=""), "  First hr=80070032 offered=4 bytes=0 handle=invalid\n")}),
            ("second start not observed", {"un-reload-reg.txt": files()["un-allow-reg.txt"]}),
            ("missing reload", {"un-reload.txt": empty}),
            ("failed cleanup", {"un-fail.txt": "incomplete"}),
            ("wrong media", {"un-kit.txt": "other"}),
        )
        base = Path(__file__).resolve().parents[7] / "OutDir/FilterManager-Fixture-QA"
        base.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=base, prefix="score-unit-") as tmp:
            tmp = Path(tmp)
            for label, delta in (("complete synthetic control", {}), *cases):
                with self.subTest(label), contextlib.redirect_stdout(io.StringIO()):
                    for leaf, text in (files() | delta).items():
                        (tmp / leaf).write_text(text, "ascii")
                    if delta:
                        with self.assertRaises(ValueError):
                            u.check(tmp, "a" * 64, tmp / "UNID.TXT")
                    else:
                        u.check(tmp, "a" * 64, tmp / "UNID.TXT")
                    (tmp / "un-fail.txt").unlink(missing_ok=True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
