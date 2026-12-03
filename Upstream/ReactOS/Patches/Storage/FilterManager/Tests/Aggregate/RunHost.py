"""Run the pin's FS-notification inventory and the patched queries in user mode.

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


def pick(source, pattern):
    match = re.search(pattern, source, re.M | re.S)
    if not match:
        raise SystemExit("Expected ReactOS source declaration not found: " + pattern)
    return match[0]


def main(build):
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    src = Path(pick(cache, r"^CMAKE_HOME_DIRECTORY:INTERNAL=[^\n]+").split("=", 1)[1])
    arch = pick(cache, r"^ARCH:\w+=[^\n]+").split("=", 1)[1]
    if os.environ.get("VSCMD_ARG_TGT_ARCH", "").lower() != {"amd64": "x64", "i386": "x86"}.get(arch):
        raise SystemExit("Use the x64 or x86 VS Developer Command Prompt matching the build.")
    commands = subprocess.check_output(["ninja", "-C", str(build), "-t", "commands", "fltmgr"],
                                       text=True, encoding="utf-8", errors="replace")
    compile_line = next(s for s in commands.splitlines() if re.search(r" -c .*[\\/]Aggregate\.c$", s, re.I))
    includes = re.findall(r"(?:^|\s)(-I[^\s]+)", compile_line)
    defines = [s for s in re.findall(r"(?:^|\s)(-D[^\s]+)", compile_line)
               if not s.startswith(("-D__RELFILE__", "-DDBG=", "-D__RUNTIME_CHECKS__"))]
    # The pin has legacy-encoded author comments; selected C declarations are ASCII.
    io = (src / "ntoskrnl/io/iomgr/volume.c").read_text(encoding="latin-1")
    header = (src / "ntoskrnl/include/internal/io.h").read_text(encoding="latin-1")
    pieces = [pick(header, r"^typedef struct _FS_CHANGE_NOTIFY_ENTRY\b.*?^\} FS_CHANGE_NOTIFY_ENTRY,[^;]+;")]
    for result, name in (("NTSTATUS", "IoRegisterFsRegistrationChange"),
                         ("VOID", "IoUnregisterFsRegistrationChange"),
                         ("NTSTATUS", "IoEnumerateRegisteredFiltersList")):
        body = pick(io, rf"^{name}\([^{{;]*\)\n\{{.*?^\}}")
        pieces.append(f"static {result} Test" + body)
    cli_dir = src / "base/applications/fltmc"
    cli = (cli_dir / "fltmc.cpp").read_text(encoding="utf-8")
    # ListFilters is C-compatible apart from its C++ declaration rules (C99
    # locals are sufficient); the record printer and localization are observers.
    chooser = pick(cli, r"^void\nListFilters\(\)\n\{.*?^\}")
    with tempfile.TemporaryDirectory(prefix="aggregate-", dir=build) as tmp:
        (Path(tmp) / "IoList.inc").write_text("\n".join(pieces), encoding="utf-8")
        (Path(tmp) / "ListFilters.inc").write_text(chooser, encoding="utf-8")
        subprocess.run(["cl", "/nologo", "/TC", "/O1", "/Oi", "/GS-", "/Zl", "/X",
                        "/W3", "/wd4819", "/DDBG=0", *defines, "/I" + str(cli_dir), *includes, "/I" + tmp,
                        str(Path(__file__).resolve().with_name("AggregateHost.c")),
                        "/link", "/nodefaultlib", "/entry:entry", "/subsystem:console", "/opt:ref",
                        "/incremental:no", str(build / "dll/win32/msvcrt/libmsvcrt.lib"),
                        "kernel32.lib", "ntdll.lib"], cwd=tmp, check=True)
        subprocess.run([str(Path(tmp) / "AggregateHost.exe")], cwd=tmp, check=True)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("RunHost.py <private ReactOS MSVC/Ninja build with 060 applied>")
    main(Path(sys.argv[1]).resolve())
