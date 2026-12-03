"""Run the registration reader in a user process using the fltmgr target's headers.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See LICENSE.txt.
"""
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

import argparse
import hashlib
import os
from pathlib import Path
import re
import subprocess as sp
import tempfile


def require(test, message):
    if not test:
        raise SystemExit(message)


def main(src, build):
    here = Path(__file__).resolve().parent
    cache = dict(re.findall(r"^(\w+):[^=\n]+=(.*)$", (build / "CMakeCache.txt").read_text(), re.M))
    require(Path(cache["CMAKE_HOME_DIRECTORY"]).resolve() == src, "Build uses a different checkout")
    cpu = {"i386": "x86", "amd64": "x64"}[cache["ARCH"]]
    require(os.environ.get("VSCMD_ARG_TGT_ARCH") == cpu, f"Use an MSVC {cpu} developer prompt")
    require(" " not in str(src) and " " not in str(build), "Use space-free source and build paths")
    for line in (here / "BoundSources.tsv").read_text().splitlines()[1:]:
        path, _, digest = line.split("\t")
        raw = (src / path).read_bytes().replace(b"\r\n", b"\n")
        require(hashlib.sha256(raw).hexdigest() == digest, f"Source differs from reviewed combination: {path}")

    fm = src / "drivers/filters/fltmgr"
    ninja = cache["CMAKE_MAKE_PROGRAM"]
    commands = sp.check_output([ninja, "-C", build, "-t", "commands", "fltmgr"], text=True)
    line, = [s for s in commands.splitlines() if " -c " in s and
             Path(s.rsplit(" -c ", 1)[1].strip('"')).resolve() == fm / "Filter.c"]
    flags = [x for x in re.findall(r"(?:^|\s)(-[ID]\S+)", line) if not
             x.startswith(("-D__RELFILE__", "-DDBG=", "-D__RUNTIME_CHECKS__"))]
    deps = sp.check_output([ninja, "-C", build, "-t", "deps",
                            "drivers/filters/fltmgr/CMakeFiles/fltmgr.dir/Filter.c.obj"], text=True)
    require(any((build / s.strip()).resolve() == fm / "RegistrationConfig.inc"
                for s in deps.splitlines()[1:] if s.strip()), "Build fltmgr first; reader dependency missing")
    require("dispatcher.c.obj" not in commands and "PassiveCreate.c.obj" not in commands, "Expected ordinary target")
    driver = (src / "ntoskrnl/io/iomgr/driver.c").read_text()
    region = driver[driver.index("ExAcquireResourceExclusiveLite(&IopDriverLoadResource"):
                    driver.index("\nIopLoadUnloadDriverWorker(")]
    require(region.index("IopInitializeDriverModule(") < region.rindex("ExReleaseResourceLite(&IopDriverLoadResource")
            and "driverObject->DriverInit(driverObject, &RegistryPath)" in driver, "Loader boundary changed")
    with tempfile.TemporaryDirectory(prefix="reader-", dir=build) as tmp:
        def run(*args):
            sp.run(args, cwd=tmp, check=True)
        run("cl", "/nologo", "/c", "/TC", "/O1", here / "WinSync.c")
        run("cl", "/nologo", "/c", "/TC", "/O1", "/Gy", "/Oi", "/GS-", "/Zl", "/X", "/W3",
            "/we4013", "/wd4819", "/DDBG=0", *flags, here / "Host.c")
        run("link", "/nologo", "/opt:ref", "/incremental:no", "/out:Irql.exe", "Host.obj", "WinSync.obj",
            "kernel32.lib", "ntdll.lib", "legacy_stdio_definitions.lib")
        output = sp.check_output([Path(tmp) / "Irql.exe"], cwd=tmp, timeout=45, text=True)
        print(output, end="")
        for witness in ("RegPassive IRQL=0/0", "RegApc IRQL=1/1", "private enqueues/waits=7/7 ",
                        "created/joined/closed=2/2/2; no outstanding storage"):
            require(witness in output, "Missing normal-path observation: " + witness)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument("build", type=Path)
    a = p.parse_args()
    main(a.source.resolve(), a.build.resolve())
