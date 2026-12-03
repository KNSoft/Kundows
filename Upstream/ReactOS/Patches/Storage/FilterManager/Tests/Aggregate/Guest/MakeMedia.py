"""Build a separate data CD using only an explicit allowlist of guest files.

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
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[7]
OUT = ROOT / "OutDir/FilterManager-Aggregate-QA"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def crlf(text):
    return ("\r\n".join(text.splitlines()) + "\r\n").encode("ascii")


def check_pe(data, driver):
    pe, = struct.unpack_from("<I", data, 0x3c)
    opt = pe + 24
    if (data[:2] != b"MZ" or data[pe:pe+6] != b"PE\0\0\x64\x86" or
        struct.unpack_from("<H", data, opt)[0] != 0x20b or
        struct.unpack_from("<HH", data, opt + 48) != (5, 2) or
        struct.unpack_from("<H", data, opt + 68)[0] != (1 if driver else 3) or
        (driver and struct.unpack_from("<H", data, opt + 70)[0] & 0x2000)):
        raise ValueError("need an AMD64 PE32+ subsystem 5.02 console app or non-WDM native driver")


def payload(build):
    files = {}
    for leaf, image in (("PROBE.EXE", "FltUserProbe.exe"), ("QAAGPEER.SYS", "QAAGPEER.sys"),
                        ("QAAGLOW.SYS", "LifeMini.sys"), ("QAAGHIGH.SYS", "LifeQuery.sys")):
        files[leaf] = (build / image).read_bytes()
        check_pe(files[leaf], leaf.endswith(".SYS"))
    if files["QAAGLOW.SYS"] == files["QAAGHIGH.SYS"]:
        raise ValueError("need two distinct mini images")
    files["RUNAGG.CMD"] = crlf((HERE / "RunAgg.cmd").read_text(encoding="ascii"))
    files["NOTICE.TXT"] = crlf("Guest fixtures and FltUserProbe\n" + __doc__.split("\n\n", 1)[1])
    files["AGGID.TXT"] = crlf("Kundows ROS amd64 AggregateBasic registration fixture v1\n" +
                              "\n".join(sha(data) + "  " + name for name, data in sorted(files.items())))
    return files


def sources():
    tests = HERE.parents[1]
    return ([HERE / n for n in ("Build.cmd", "Peer.c", "RosProduct.h", "RunAgg.cmd", "CheckAgg.py", "MakeMedia.py")] +
            [tests / n for n in ("Lifecycle/BuildMini.cmd", "Lifecycle/LifeMini.c",
                                 "UserMode/Build.cmd", "UserMode/FltUserProbe.c")])


def main(mkisofs):
    files = payload(OUT / "x64")
    media = Path(tempfile.mkdtemp(dir=OUT, prefix="media-"))
    seed = media / "seed"
    seed.mkdir()
    for name, data in files.items():
        (seed / name).write_bytes(data)
    iso = media / "agg060.iso"
    with (media / "mkisofs.log").open("wb") as log:
        subprocess.run([mkisofs.resolve(), "-quiet", "-J", "-R", "-V", "AGG060QA", "-o", iso, seed],
                       cwd=media, stdout=log, stderr=subprocess.STDOUT, check=True)
    manifest = dict(ISO=str(iso), ISO_SHA256=sha(iso.read_bytes()), Seed=str(seed),
                    Files={n: sha(b) for n, b in sorted(files.items())},
                    Sources={p.relative_to(ROOT).as_posix(): sha(p.read_bytes()) for p in sources()})
    path = media / "media.json"
    path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="ascii")
    print(path)
    print("ISO SHA-256:", manifest["ISO_SHA256"])


if __name__ == "__main__":
    if len(sys.argv) > 2:
        sys.exit("MakeMedia.py [path-to-mkisofs.exe]")
    main(Path(sys.argv[1]) if len(sys.argv) == 2 else ROOT / "OutDir/amd64/Debug/host-tools/bin/Debug/mkisofs.exe")
