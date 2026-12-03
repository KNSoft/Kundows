"""Source-bind the DriverEntry, owner teardown and Fast I/O tests.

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
import subprocess as sp
import sys
import tempfile


def section(s, start, end):
    a = s.index(start)
    return s[a:s.index(end, a)] if end else s[a:]


def function(text, decl):
    result, name = decl.rsplit(" ", 1)
    bodies = re.findall(rf"^{name}\([^;{{}}]*?\)\s*\{{.*?^\}}", text, re.M | re.S)
    if len(bodies) != 1:
        raise ValueError(decl)
    return result + "\n" + bodies[0]


def main(build):
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    src = Path(re.search(r"^CMAKE_HOME_DIRECTORY:INTERNAL=(.+)$", cache, re.M)[1])
    arch = re.search(r"^ARCH:\w+=(.+)$", cache, re.M)[1]
    if os.environ.get("VSCMD_ARG_TGT_ARCH") != {"i386": "x86", "amd64": "x64"}[arch]:
        raise SystemExit("Select the developer prompt matching the private build.")
    commands = sp.check_output(["ninja", "-C", build, "-t", "commands", "fltmgr"], text=True)
    cl = next(s for s in commands.splitlines() if re.search(r" -c .*[/\\]Interface\.c\"?$", s))
    flags = [a or b or c for a, b, c in re.findall(r'(?:^|\s)(?:"(-[ID][^"]+)"|-[I]"([^"]+)"|(-[ID]\S+))', cl)]
    flags = [s if s.startswith("-") else "-I" + s for s in flags
             if not s.startswith(("-D__RELFILE__", "-D__RUNTIME_CHECKS__", "-DDBG="))]
    def source(path):
        # Some pin files have legacy-encoded author comments. No C code is transcoded.
        return (src / path).read_bytes().replace(b"\r\n", b"\n").decode("latin-1")

    flt = "drivers/filters/fltmgr/"
    f, m, i = [source(flt + s) for s in ("Filter.c", "Messaging.c", "Interface.c")]
    io = source("ntoskrnl/include/internal/io.h")
    v = source("ntoskrnl/io/iomgr/volume.c")
    parts = [
        section(io, "#define IoGetDrvObjExtension(", "\n\n"),
        re.search(r"(?ms)^typedef struct _FS_CHANGE_NOTIFY_ENTRY\b.*?^\} FS_CHANGE_NOTIFY_ENTRY,[^;]+;", io)[0],
        section(f, "LIST_ENTRY FilterList;", "static\nNTSTATUS"),
        section(m, "UNICODE_STRING CommsDeviceName =", "static NTSTATUS FltpEnsurePortTypes"),
        section(i, "#define VALID_FAST_IO_DISPATCH_HANDLER", "#define IS_MY_DEVICE_OBJECT"),
        "DRIVER_DATA DriverData;",
    ]
    bodies = [
        *(function(f, d) for d in ("NTSTATUS FltpInitializeFilterList", "VOID FltpEnableRegistration",
                                    "BOOLEAN FltpRegistrationReady", "VOID FltpDeleteFilterList")),
        function(source("ntoskrnl/fsrtl/fastio.c"), "NTSTATUS NTAPI FsRtlRegisterFileSystemFilterCallbacks"),
        function(source("ntoskrnl/io/iomgr/driver.c"), "VOID NTAPI IopDeleteDriver"),
        function(v, "NTSTATUS NTAPI IoRegisterFsRegistrationChange"),
        function(v, "VOID NTAPI IoUnregisterFsRegistrationChange"),
        *(function(m, d) for d in ("static NTSTATUS FltpEnsurePortTypes", "NTSTATUS FltpSetupCommunicationObjects",
                                   "VOID FltpDeleteCommunicationObjects")),
        function(i, "static VOID FltpDetachControlDevice"),
        section(i, "/* DISPATCH ROUTINES", 'CODE_SEG("PAGE")\nDRIVER_FS_NOTIFICATION '),
        section(i, 'static\nCODE_SEG("INIT")\nNTSTATUS\nSetupDispatchAndCallbacksTables', None),
    ]
    with tempfile.TemporaryDirectory(prefix="life-interface-", dir=build) as temp:
        d = Path(temp)
        for name, pieces in (("InterfaceTypes.inc", parts), ("InterfaceBodies.inc", bodies)):
            (d / name).write_bytes(("\n\n".join(pieces) + "\n").encode("latin-1"))
        sp.run(["cl", "/nologo", "/TC", "/O1", "/Oi", "/GS-", "/Zl", "/X", "/W3", "/wd4819",
                "/DDBG=1", *flags, "/I" + temp, "/I" + str(src / "ntoskrnl/include/internal"),
                str(Path(__file__).with_name("InterfaceHost.c").resolve()),
                "/link", "/nodefaultlib", "/entry:entry", "/subsystem:console", "/opt:ref", "/incremental:no",
                str(build / "dll/win32/msvcrt/libmsvcrt.lib"), "kernel32.lib", "ntdll.lib"], cwd=d, check=True)
        sp.run([d / "InterfaceHost.exe"], cwd=d, check=True, timeout=20)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("RunInterface.py <private ReactOS MSVC/Ninja build; build fltmgr and libmsvcrt first>")
    main(Path(sys.argv[1]).resolve())
