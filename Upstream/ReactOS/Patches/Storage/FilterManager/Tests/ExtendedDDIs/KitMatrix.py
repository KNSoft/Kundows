# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT
#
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
"""Verify WDK declaration, redirection, import-library and linked PE boundaries."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

OLD = {"FltAcquirePushLockExclusive", "FltAcquirePushLockShared", "FltReleasePushLock"}
EX = {n + "Ex" for n in OLD}


def need(condition, message):
    if not condition:
        raise SystemExit(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--legacy-module", type=Path, metavar="DIR",
                        help="also check an existing 090 fltmgr.sys and its libfltmgr.lib, read-only")
    args = parser.parse_args()
    cpu = os.getenv("VSCMD_ARG_TGT_ARCH")
    need(cpu in ("x86", "x64"), "Use an x86 or x64 VS native tools prompt with a WDK.")
    kit = Path(os.environ["WindowsSdkDir"])
    ver = os.environ["WindowsSDKVersion"].strip("\\/")
    inc = kit / "Include" / ver
    need((inc / "km" / "fltKernel.h").is_file(), f"Need the WDK km headers in {inc}")
    win8, blue = (kit / "Lib" / v / "km" / cpu / "fltMgr.lib" for v in ("win8", "winv6.3"))
    need(win8.is_file() and blue.is_file(), f"Need both win8 and winv6.3 WDK libraries for {cpu}")
    src = Path(__file__).resolve().with_name("Pairs.c")
    arch = ["/D_AMD64_", "/DAMD64"] if cpu == "x64" else ["/D_X86_", "/Di386"]

    with tempfile.TemporaryDirectory(prefix="flt-lock-abi-") as tmp:
        def run(*command, reject=None):
            p = subprocess.run(command, cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                               text=True, errors="replace")
            if reject is not None:
                # Require the intended three diagnostics, not just a nonzero exit.
                need(p.returncode and all(re.search(reject + r"[^\n]*\b_?" + n + r"\b", p.stdout)
                                          for n in EX), f"Expected rejection of {sorted(EX)}:\n{p.stdout}")
            else:
                need(p.returncode == 0, f"{command[0]} failed ({p.returncode}):\n{p.stdout}")
            return p.stdout

        def compile_case(ntddi, *defs, reject=None):
            run("cl", "/nologo", "/c", "/TC", "/kernel", "/Gd", "/GS", "/W3", *arch,
                f"/D_WIN32_WINNT=0x{ntddi[:4]}", f"/DNTDDI_VERSION=0x{ntddi}",
                *("/D" + d for d in defs), "/I" + str(inc / "km"), "/I" + str(inc / "shared"),
                src, reject=reject)

        def link_case(lib, names, reject=None):
            run("link", "/nologo", "/dll", "/noentry", "/nodefaultlib", "/subsystem:native",
                "/out:Pairs.dll", "Pairs.obj", lib, reject=reject)
            if reject is None:
                got = set(re.findall(r"^\s*[0-9A-Fa-f]+\s+(Flt\w+)\s*$",
                                     run("dumpbin", "/nologo", "/imports:fltmgr.sys", "Pairs.dll"), re.M))
                need(got == names, f"IAT for {lib}: expected {sorted(names)}, got {sorted(got)}")

        legacy, skip, direct = "FLT_MGR_LEGACY_PUSH_LOCKS", "FLT_SKIP_PUSH_LOCK_REDIRECTION", "EXPLICIT_FLAGS"
        for target, switches, names, lib in (
                ("05020100", (), OLD, win8), ("06020000", (), OLD, win8),
                ("06030000", (), EX, blue), ("06030000", (legacy,), OLD, blue),
                ("06030000", (skip,), OLD, blue), ("06030000", (skip, direct), EX, blue)):
            compile_case(target, *switches)
            if cpu == "x86":
                symbols = run("dumpbin", "/nologo", "/symbols", "Pairs.obj")
                suffix = "@8" if names == EX else "@4"
                for n in names:
                    need(re.search(r"\bUNDEF\b[^\n]*\|\s*(?:__imp_)?_" + n + suffix + r"\s*$",
                                   symbols, re.M), f"Missing x86 external _{n}{suffix}")
            link_case(lib, names)
            print(f"PASS {cpu} WDK {ver} {target} {' '.join(switches) or 'default'}: {sorted(names)}")

        # The last object links with winv6.3; win8 must fail on the same named Ex imports.
        link_case(win8, EX, reject=r"LNK(?:2019|2001)")
        if args.legacy_module:
            module = args.legacy_module.resolve()
            rows = {name: int(i) for i, name in re.findall(
                r"^\s*(\d+)\s+[0-9A-Fa-f]+\s+[0-9A-Fa-f]{8}\s+(\w+)",
                run("dumpbin", "/nologo", "/exports", module / "fltmgr.sys"), re.M)}
            order = ("FltInitializePushLock", "FltAcquirePushLockExclusive", "FltAcquirePushLockShared",
                     "FltReleasePushLock", "FltDeletePushLock")
            need([rows.get(n) for n in order] == list(range(64, 69)) and not EX.intersection(rows),
                 "Expected the 090 ordinals 64–68 and no Ex names in this PE")
            link_case(module / "libfltmgr.lib", EX, reject=r"LNK(?:2019|2001)")
            compile_case("05020100")
            link_case(module / "libfltmgr.lib", OLD)
            print("PASS 090 PE + import lib: legacy pairs only")
        for target, defs in (("06020000", ()), ("06030000", (legacy,))):
            compile_case(target, direct, *defs, reject=r"C(?:4013|2065|3861)")
        print("PASS win8 library and pre-Blue/LEGACY declarations reject all three Ex names")


if __name__ == "__main__":
    main()
