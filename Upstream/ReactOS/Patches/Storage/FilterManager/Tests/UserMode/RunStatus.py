"""Run StatusHost with the patched fltlib target's real headers and ABI.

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
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def main(build):
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    arch = re.search(r"^ARCH:\w+=(.*)$", cache, re.M)[1].strip()
    if os.environ.get("VSCMD_ARG_TGT_ARCH", "").lower() != {"amd64": "x64", "i386": "x86"}.get(arch):
        raise SystemExit("Use the MSVC developer prompt matching the private fltlib build.")
    ninja = re.search(r"^CMAKE_MAKE_PROGRAM:FILEPATH=(.*)$", cache, re.M)[1].strip()
    commands = subprocess.check_output([ninja, "-C", str(build), "-t", "commands", "fltlib"],
                                       text=True, encoding="utf-8", errors="replace")
    line = next(s for s in commands.splitlines() if re.search(r" -c .*[\\/]fltlib\.c$", s, re.I))
    # Use the target's own definitions and include paths (space-free source/build paths).
    flags = [f for f in re.findall(r"(?:^|\s)(-[DI][^\s]+)", line)
             if not f.startswith(("-D__RELFILE__=", "-D__RUNTIME_CHECKS__"))]
    source = Path(__file__).resolve().with_name("StatusHost.c")
    with tempfile.TemporaryDirectory(prefix="flt-status-", dir=build) as temp:
        subprocess.run(["cl", "/nologo", "/TC", "/O1", "/Oi", "/X", "/Zl", "/GS-", "/W3", "/wd4819",
                        *flags, str(source), "/link", "/nodefaultlib", "/entry:entry", "/subsystem:console",
                        "/incremental:no", str(build / "dll/win32/msvcrt/libmsvcrt.lib"),
                        "kernel32.lib", "ntdll.lib"], cwd=temp, check=True)
        subprocess.run([str(Path(temp) / "StatusHost.exe")], cwd=temp, check=True)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python RunStatus.py <private Ninja fltlib build>")
    main(Path(sys.argv[1]).resolve())
