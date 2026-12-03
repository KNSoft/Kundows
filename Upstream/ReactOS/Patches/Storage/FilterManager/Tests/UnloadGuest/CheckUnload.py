"""Score the normal two-call FilterUnload sequence for the fixed QAUNMINI.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
"""
from pathlib import Path
import re
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "Aggregate/Guest"))
from CheckAgg import Row, completion, focused, need, run_identity, scan


TARGET = Row("qaunmini", 0, 0, None)
KEY = r"HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Services\QAUNMINI"
# phase -> (after start / veto / after unregister, exact callback flags, ordinal)
EVENTS = {"live": (1, 0, 0), "veto": (2, 0, 1), "allow": (3, 0, 2),
          "reload": (1, 0, 0), "stop": (3, 1, 1)}


def state(text, name, running):
    tag = "4 RUNNING" if running else "1 STOPPED"
    lines = [" ".join(s.split()) for s in text.splitlines()]
    for head, value in (("SERVICE_NAME:", name), ("TYPE :", "2 FILE_SYSTEM_DRIVER"), ("STATE :", tag)):
        need([s for s in lines if s.startswith(head)] == [head + " " + value], f"expected {name} {tag}")


def witness(text, phase):
    lines = [s.strip() for s in text.splitlines() if s.strip()]
    need(len(lines) == 2 and lines[0].casefold() == KEY.casefold(), phase + ": not the owned service key")
    m = re.fullmatch(r"QAWitness\s+REG_BINARY\s+([0-9A-Fa-f]{24})", lines[1])
    need(m and struct.unpack("<III", bytes.fromhex(m[1])) == EVENTS[phase],
         phase + ": wrong callback stage, flags or count")


def cli(veto, allow, veto_rc, allow_rc):
    # UnloadFilter in the installed pin's fltmc prints this exact HRESULT from
    # FilterUnload; it prints only wmain's leading newline on S_OK. Both exits
    # are normally zero. Allow is additionally witnessed below, not inferred
    # from missing output.
    lines = [s.strip() for s in veto.splitlines() if s.strip()]
    need(veto_rc == allow_rc == "0" and lines and
         lines[0] == "Failed to unload the filter (0x801F0010)" and
         allow and not allow.strip(), "expected optional veto HRESULT then normal fltmc return")


def named_full(text):
    # With a single mini the probe must have bound and queried this very one.
    name_bytes = len(TARGET.name.encode("utf-16-le"))
    n = 14 + name_bytes
    query = (r'^FilterCreate hr=00000000 handle=live\n'
             rf'FilterGetInformation class=filters\.full hr=8007007A offered=4 bytes={n}\n'
             rf'FilterGetInformation class=filters\.full hr=00000000 offered={n} bytes={n}\n'
             r'  filter="(?i:QAUNMINI)" attached=0 frame=0\nFilterClose hr=00000000$')
    need(len(re.findall(query, text, re.M)) == 1, "no successful fresh named Full open/query/close")


def check(folder, installer, kit):
    def read(leaf):
        return (folder / ("un-" + leaf)).read_text(encoding="ascii")
    run = run_identity(folder, installer, kit, "un")
    cli(read("veto-api.txt"), read("allow-api.txt"), read("veto-api.rc").strip(), read("allow-api.rc").strip())
    for phase in ("pre", "final"):
        need("[SC] OpenService FAILED 1060:" in read(phase + "-qc.txt").splitlines() and
             read(phase + "-key.txt").strip() == "reg: Unable to find the specified registry key",
             phase + ": no evidence that the service/key is absent")
    for op in ("create", "delete"):
        need("[SC] " + op.capitalize() + "Service SUCCESS" in read(op + ".txt").splitlines(),
             "missing SCM " + op)
    scm = [" ".join(s.split()).casefold() for s in read("config.txt").splitlines()]
    for line in ("type : 2 file_system_driver", "start_type : 3 demand_start",
                 r"binary_path_name : system32\drivers\qaunmini.sys", "dependencies : fltmgr"):
        need(line in scm, "service config: " + line)
    state(read("manager.txt"), "fltmgr", True)
    state(read("end-manager.txt"), "fltmgr", True)
    for op in ("live-start", "reload-start", "stop-scm"):
        state(read(op + ".txt"), "QAUNMINI", op != "stop-scm")

    for phase in ("pre", *EVENTS, "final"):
        live = phase in ("live", "veto", "reload")
        try:
            if phase in EVENTS:
                state(read(phase + "-state.txt"), "QAUNMINI", live)
                witness(read(phase + "-reg.txt"), phase)
            text = read(phase + ".txt")
            # This score is for public unload even on a revision without 060.
            # Only CheckAgg awards mixed-enumeration credit.
            lines = focused(text)
            full = scan(lines, "full")
            completion(lines, full, read(phase + ".rc").strip(), allow_small=True)
            need(full == ([TARGET] if live else []), "wrong complete Full inventory")
            if live:
                named_full(text)
        except ValueError as exc:
            raise ValueError(phase + ": " + str(exc)) from exc
    print(f"PASS {run}: QAUNMINI optional veto 801F0010, fresh named/Full present; optional unregister "
          "(flags=0, call=2), absent; same-name reload, mandatory cleanup (flags=1), absent. Unload score only.")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("CheckUnload.py <post-test pull> <approved installer SHA256> <approved seed/UNID.TXT>")
    try:
        check(Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3]))
    except (OSError, ValueError) as exc:
        sys.exit("NO PASS: " + str(exc))
