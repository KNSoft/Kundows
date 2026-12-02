"""Run one probe on Windows with its system and app-local providers.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See LICENSE.txt.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
from pathlib import Path


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("probe", type=Path)
    p.add_argument("dll", type=Path)
    p.add_argument("new_directory", type=Path)
    p.add_argument("--scan", action="store_true", help="sample existing unlettered volumes too")
    a = p.parse_args()
    root = a.new_directory.resolve()
    root.mkdir()
    logs = []
    for role in ("system", "local"):
        target = root / role
        target.mkdir()
        exe = target / "VDN.exe"
        shutil.copyfile(a.probe, exe)
        if role == "local":
            shutil.copyfile(a.dll, target / "fltlib.dll")
        env = dict(os.environ, VDN_DLL=role)
        env.pop("VDN_SCAN", None)
        if a.scan:
            env["VDN_SCAN"] = "1"
        run = subprocess.run([str(exe)], env=env, cwd=target, timeout=120,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        (target / "live.txt").write_bytes(run.stdout)
        (target / "live.rc").write_text(str(run.returncode) + "\n", encoding="ascii")
        rows = run.stdout.decode("ascii").splitlines()
        if run.returncode or not rows or not rows[-1].endswith(" failures=0"):
            raise SystemExit(f"{role}: rc={run.returncode}; see {target / 'live.txt'}")
        print(role, rows[1], rows[-1])
        logs.append(rows[:1] + rows[2:])  # provider path is checked inside the EXE
    if logs[0] != logs[1]:
        raise SystemExit("different public observations; see the two logs")
    print("MATCH; candidate SHA-256", hashlib.sha256(a.dll.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
