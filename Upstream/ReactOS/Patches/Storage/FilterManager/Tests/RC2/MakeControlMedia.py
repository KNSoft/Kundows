"""Make FIRST/PAIR data CDs for a new installer; derive references from the ISO itself.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT (see ../ReactOSGuest/LICENSE).
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess as sp
import tempfile

HERE = Path(__file__).resolve().parent


def sha(data):
    return hashlib.sha256(data).hexdigest()


def file_hash(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def pe64(data):
    off = int.from_bytes(data[60:64], "little")
    if data[:2] != b"MZ" or data[off:off+6] != b"PE\0\0\x64\x86" or data[off+24:off+26] != b"\x0b\x02":
        raise ValueError("expected an AMD64 PE32+ build product")
    return data


def batch(path):
    return ("\r\n".join(path.read_text(encoding="ascii").splitlines()) + "\r\n").encode()


def pack(a):
    installer = a.installer.resolve(strict=True)
    fixtures = a.fixtures.resolve(strict=True)
    kit = json.loads((fixtures / "handoff.json").read_text(encoding="utf-8"))
    if file_hash(fixtures / kit["iso"]["path"]) != kit["iso"]["sha256"]:
        raise ValueError("fixture disc does not match its receipt")
    def fixture(name):
        data = (fixtures / "seed/AGG" / name).read_bytes()
        if sha(data) != kit["files"]["AGG/" + name]["sha256"]:
            raise ValueError("fixture member differs: " + name)
        return pe64(data)
    def extract(archive, name):
        return [str(a.sevenzip), "x", "-so", "-bd", str(archive), name.replace("/", "\\")]

    h = file_hash(installer)
    out = a.out.resolve()
    out.mkdir(parents=True, exist_ok=False)
    common = {"PROBE.EXE": fixture("PROBE.EXE"), "CURSOR.EXE": pe64(a.cursor.read_bytes()),
              "RC2HASH.TXT": (h + "\r\n").encode(), "LICENSE.TXT": (HERE.parent / "ReactOSGuest/LICENSE").read_bytes()}
    first = dict(common, **{"FIRST.CMD": batch(HERE / "First.cmd")})
    pair = dict(common, **{n.upper(): batch(HERE / n) for n in ("Pair.cmd", "Verify.cmd", "Length.cmd")})
    pair.update({"QAFLTA.SYS": fixture("QAAGLOW.SYS"), "QAFLTB.SYS": fixture("QAAGHIGH.SYS")})
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        cab = Path(tmp) / "reactos.cab"
        with cab.open("wb") as f:
            sp.run(extract(installer, "amd64/reactos.cab"), check=True, stdout=f)
        for name in ("fltlib.dll", "fltmc.exe", "fltmgr.sys", "ntoskrnl.exe", "ntkrnlmp.exe"):
            if name in ("fltlib.dll", "fltmc.exe"):
                cmd = extract(cab, name)
            else:
                cmd = extract(installer, "amd64/system32/" + ("drivers/" if name == "fltmgr.sys" else "") + name)
            pair["REF/" + name] = pe64(sp.check_output(cmd))

    expected = {r"ReactOS\system32\ntoskrnl.exe": [sha(pair["REF/" + n]) for n in ("ntoskrnl.exe", "ntkrnlmp.exe")],
                r"ReactOS\system32\drivers\fltmgr.sys": [sha(pair["REF/fltmgr.sys"])],
                **{"ReactOS\\system32\\" + n: [sha(pair["REF/" + n])] for n in ("fltlib.dll", "fltmc.exe")},
                **{"FLTQA\\" + n: [sha(common[n])] for n in ("PROBE.EXE", "CURSOR.EXE")}}
    result = {"installation_media": {"sha256": h}, "installed_expected": expected,
              "data_cd_sha256": {"agg_unload": kit["iso"]["sha256"]}}
    for label, files in (("first", first), ("pair", pair)):
        seed, iso = out / label, out / (label + ".iso")
        files["SHA256.TXT"] = "".join(sha(b) + " *" + n + "\r\n" for n, b in sorted(files.items())).encode()
        for n, b in files.items():
            p = seed / n
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b)
        sp.run([a.mkisofs, "-quiet", "-iso-level", "3", "-J", "-joliet-long", "-V", "FMRC2" + label.upper(),
                "-o", iso, seed], check=True)
        for n, b in files.items():
            if sp.check_output(extract(iso, n)) != b:
                raise ValueError("ISO readback differs: " + n)
        result["data_cd_sha256"][label] = file_hash(iso)
    receipt = out / "expected.json"
    receipt.write_text(json.dumps(result, indent=2) + "\n", encoding="ascii")
    print("Installer", h, "new-run reference:", receipt)


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    for flag in ("installer", "fixtures", "cursor", "mkisofs", "out"):
        p.add_argument("--" + flag, type=Path, required=True)
    p.add_argument("--sevenzip", default="7z.exe")
    pack(p.parse_args())
