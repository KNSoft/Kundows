"""Build two public-API consumers. No registration, installation or execution.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT (LICENSE.txt).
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

from pathlib import Path
import os
import re
import subprocess as sp
import sys

src, build = (Path(p).resolve() for p in sys.argv[1:])
cache = (build / 'CMakeCache.txt').read_text(encoding='utf-8')
assert Path(re.search(r'^CMAKE_HOME_DIRECTORY:INTERNAL=(.+)$', cache, re.M)[1]).resolve() == src
arch = os.environ['VSCMD_ARG_TGT_ARCH']
assert re.search(r'^ARCH:\w+=' + {'x64':'amd64', 'x86':'i386'}[arch] + '$', cache, re.M)
sdk = Path(os.environ['WindowsSdkDir'])
ver = os.environ.get('REG_IRQL_WDK', '10.0.22621.0')
km = sdk / 'Include' / ver / 'km'
kl = sdk / 'Lib' / ver / 'km' / arch
lib = build / 'drivers/filters/fltmgr/libfltmgr.lib'
assert (km / 'fltKernel.h').is_file() and (kl / 'ntoskrnl.lib').is_file() and lib.is_file()
out = build / 'irql-mini'
out.mkdir(exist_ok=True)
for variant in ('RegPassive', 'RegApc'):
    flags = ['/DREG_APC'] if variant == 'RegApc' else []
    cpu = (['/D_AMD64_', '/DAMD64', '/DNT_INLINE_GET_CURRENT_IRQL'] if arch == 'x64'
           else ['/D_X86_', '/Di386', '/Gz'])
    sp.run(['cl', '/nologo', '/c', '/TC', '/kernel', '/O1', '/Oi', '/Zl', '/GS', '/W4', '/WX',
            '/D_WIN32_WINNT=0x0502', '/DNTDDI_VERSION=0x05020100', *cpu, *flags,
            '/external:I' + str(km), '/external:I' + str(km.parent / 'shared'), '/external:W0',
            '/Fo' + variant + '.obj', Path(__file__).with_name('IrqlMini.c')], cwd=out, check=True)
    sp.run(['link', '/nologo', '/driver', '/nodefaultlib', '/incremental:no', '/Brepro', '/subsystem:native,5.02',
            '/entry:' + ('GsDriverEntry' if arch == 'x64' else 'GsDriverEntry@8'), variant + '.obj',
            lib, '/libpath:' + str(kl), 'BufferOverflowK.lib', 'ntoskrnl.lib', 'hal.lib',
            '/out:' + variant + '.sys'], cwd=out, check=True)
    print(arch, variant, lib)
