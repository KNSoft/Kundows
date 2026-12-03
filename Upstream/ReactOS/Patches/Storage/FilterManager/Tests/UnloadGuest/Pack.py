"""Package the two RC2 guest fixtures and compare every ISO member after extraction.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
AGG = HERE.parent / "Aggregate/Guest"
sys.path.insert(0, str(AGG))
import MakeMedia as agg


def pack(out, mkisofs, tar):
    build = out / "x64"
    iso = out / "fixture-rc2.iso"
    seed = out / "seed"
    if any(p.exists() for p in (seed, iso, out / "host", out / "handoff.json")):
        raise ValueError("use a fresh build output directory; not replacing an earlier handoff")
    groups = {"AGG": agg.payload(build)}
    driver = (build / "QAUNMINI.sys").read_bytes()
    agg.check_pe(driver, True)
    un = groups["UNLOAD"] = {
        "QAUNMINI.SYS": driver,
        "PROBE.EXE": groups["AGG"]["PROBE.EXE"],
        "RUNUN.CMD": agg.crlf((HERE / "RunUn.cmd").read_text("ascii")),
        "NOTICE.TXT": agg.crlf((HERE.parent / "ReactOSGuest/LICENSE").read_text("ascii")),
    }
    un["UNID.TXT"] = agg.crlf("Kundows ROS amd64 QAUNMINI optional unload fixture v1\n" +
                              "\n".join(agg.sha(b) + "  " + n for n, b in sorted(un.items())))
    files = {f"{group}/{leaf}": b for group, members in groups.items() for leaf, b in members.items()}
    seed.mkdir()
    for group in groups:
        (seed / group).mkdir()
    for rel, data in files.items():
        (seed / rel).write_bytes(data)
    with (out / "mkisofs.log").open("wb") as log:
        subprocess.run([mkisofs.resolve(), "-quiet", "-J", "-R", "-V", "RC2FIXQA", "-o", iso, seed],
                       cwd=out, stdout=log, stderr=subprocess.STDOUT, check=True)
    with tempfile.TemporaryDirectory(dir=out, prefix="readback-") as tmp:
        # libarchive/bsdtar reads the file without mounting a drive.
        subprocess.run([tar, "-xf", iso], cwd=tmp, check=True)
        tmp = Path(tmp)
        seen = {p.relative_to(tmp).as_posix(): p.read_bytes() for p in tmp.rglob("*") if p.is_file()}
        if seen != files:
            raise ValueError("ISO readback differs from allowlisted build inputs")

    inputs = agg.sources() + [HERE / n for n in
                              ("Build.cmd", "VetoMini.c", "RunUn.cmd", "CheckUnload.py", "Pack.py",
                               "TestScore.py", "README.md")]
    inputs += [AGG / "README.md", HERE.parent / "ReactOSGuest/LICENSE"]
    checkers = {}
    for src in (AGG / "CheckAgg.py", HERE / "CheckUnload.py"):
        dst = out / "host" / src.relative_to(HERE.parent)
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(src.read_bytes())
        checkers[dst.relative_to(out).as_posix()] = agg.sha(dst.read_bytes())
    iso_hash = agg.sha(iso.read_bytes())
    manifest = {
        "kind": "QA-only nonbootable data CD; host-built and read back; guest results pending",
        "target": "isolated installed amd64 ReactOS RC2 / pin 4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6",
        "iso": {"path": iso.name, "bytes": iso.stat().st_size, "sha256": iso_hash},
        "seed": seed.name,
        "files": {n: {"bytes": len(b), "sha256": agg.sha(b)} for n, b in sorted(seen.items())},
        "source_sha256": {p.relative_to(agg.ROOT).as_posix(): agg.sha(p.read_bytes()) for p in inputs},
        "guest_entries": ["AGG/RUNAGG.CMD", "UNLOAD/RUNUN.CMD"],
        "host_checkers": checkers,
        "installer_sha256": None,  # Supplied separately by the RC2 installer owner, not this ISO's hash.
    }
    (out / "readback.log").write_text(
        "\n".join(f"{agg.sha(b)}  {len(b):6}  {n}" for n, b in sorted(seen.items())) +
        f"\n{len(seen)}/{len(files)} byte-identical. ISO {iso_hash}\n", encoding="ascii")
    (out / "handoff.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="ascii")
    print(f"{iso}: {iso_hash}\n{len(seen)} members verified; {out / 'handoff.json'}")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--out", type=Path, default=agg.ROOT / "OutDir/FilterManager-Fixture-QA")
    p.add_argument("--mkisofs", type=Path, default=agg.ROOT / "OutDir/amd64/Debug/host-tools/bin/Debug/mkisofs.exe")
    p.add_argument("--tar", default="tar.exe", help="libarchive/bsdtar with ISO9660 support")
    args = p.parse_args()
    try:
        pack(args.out.resolve(), args.mkisofs, args.tar)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit("Not packaged: " + str(exc))
