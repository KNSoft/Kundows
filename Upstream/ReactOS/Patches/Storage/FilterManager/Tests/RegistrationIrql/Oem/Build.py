"""Build the x64 OEM probe and PASSIVE mini with the matching FltMgr import library.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT. See ../LICENSE.txt.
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
import os
from pathlib import Path
import shutil
import subprocess


def build(lib, out):
    if os.environ.get("VSCMD_ARG_TGT_ARCH", "").lower() != "x64":
        raise SystemExit("Use an x64 MSVC developer prompt with WDK 22621")
    here = Path(__file__).resolve().parent
    kit = Path(os.environ["WindowsSdkDir"])
    inc = kit / "Include/10.0.22621.0"
    km = kit / "Lib/10.0.22621.0/km/x64"
    if lib.name.lower() != "libfltmgr.lib" or not lib.is_file() or not (inc / "km/fltKernel.h").is_file():
        raise SystemExit("Provide the OEM build's libfltmgr.lib and WDK headers")
    # Reproduce the observed fixture: only the product-name literal changes, in a QA copy.
    header = (here.parents[1] / "Aggregate/Guest/RosProduct.h").read_text(encoding="utf-8")
    if header.count('L"ReactOS"') != 1:
        raise SystemExit("Review the guest product guard before building")
    out.mkdir(parents=True, exist_ok=False)
    guest = out / "Aggregate/Guest"
    guest.mkdir(parents=True)
    (guest / "RosProduct.h").write_text(header.replace('L"ReactOS"', 'L"Kundows"'), encoding="utf-8")
    unit = out / "RegistrationIrql/IrqlMini.c"
    unit.parent.mkdir()
    shutil.copyfile(here.parent / "IrqlMini.c", unit)

    def run(*args):
        subprocess.run(args, cwd=out, check=True)

    target = ["/D_WIN32_WINNT=0x0502", "/DNTDDI_VERSION=0x05020100"]
    run("cl", "/nologo", "/c", "/TC", "/kernel", "/O1", "/Oi", "/Zl", "/GS", "/W4", "/WX",
        "/D_AMD64_", "/DAMD64", "/DNT_INLINE_GET_CURRENT_IRQL", *target,
        "/external:I" + str(inc / "km"), "/external:I" + str(inc / "shared"), "/external:W0",
        "/FoRegPassive.obj", unit)
    run("link", "/nologo", "/driver", "/nodefaultlib", "/incremental:no", "/Brepro",
        "/subsystem:native,5.02", "/entry:GsDriverEntry", "RegPassive.obj", lib, "/libpath:" + str(km),
        "BufferOverflowK.lib", "ntoskrnl.lib", "hal.lib", "/out:RegPassive.sys")
    run("cl", "/nologo", "/W4", "/WX", "/O1", "/MT", *target, "/DWINVER=0x0502", "/DPSAPI_VERSION=1",
        here / "OemProbe.c", "advapi32.lib", "psapi.lib", "/link", "/Brepro",
        "/subsystem:console,5.02", "/out:OEMPROBE.EXE")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("import_library", type=Path)
    parser.add_argument("new_output_directory", type=Path)
    args = parser.parse_args()
    build(args.import_library.resolve(), args.new_output_directory.resolve())
