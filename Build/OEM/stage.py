# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Materialize the post-series working tree. Only the private copy is branded."""
import codecs
import contextlib
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys
from pathlib import Path
from release import HEADER, header, release_info, ui_overlay, upstream_info

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent


def put(path, data):
    if path.is_file() and path.read_bytes() == data:
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".oem-tmp")
    tmp.write_bytes(data)
    os.replace(tmp, path)


def put_json(path, value):
    put(path, (json.dumps(value, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))


def read_pack(pack_id):
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,39}", pack_id):
        raise ValueError("Invalid OEM package ID")
    base = ROOT / "OEM" / pack_id
    pack = json.loads((base / "oem.json").read_text(encoding="utf-8-sig"))
    if pack.get("schema") != 2 or "version" not in pack:
        raise ValueError(f"{pack_id}: oem.json requires schema 2 and a product version (e.g. 0.1.0)")
    version = pack["version"]
    if not isinstance(version, str) or len(version) > 24 or not re.fullmatch(
            r"(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}(?:-[A-Za-z0-9]+(?:[.-][A-Za-z0-9]+)*)?", version):
        raise ValueError(f"{pack_id}: invalid OEM version")
    if "upstream" in pack or "release" in pack:
        raise ValueError(f"{pack_id}: upstream identity is resolved from the ReactOS checkout")
    if "installDirectory" in pack:
        # Setup validates each component as an 8.3 name; accept one plain
        # directory name (no drive, paths, spaces, extensions or DOS devices).
        folder = pack["installDirectory"]
        if (not isinstance(folder, str) or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{0,7}", folder)
                or re.fullmatch(r"CON|PRN|AUX|NUL|(?:COM|LPT)[1-9]", folder, re.I)):
            raise ValueError(f"{pack_id}: invalid default installDirectory")
    datetime.date.fromisoformat(pack["modified"])
    if "customAssets" in pack:
        from assets import mapping
        if not isinstance(pack["customAssets"],list) or not set(pack["customAssets"]).issubset(mapping()):
            raise ValueError("Unknown customAssets entries")
    # These strings also appear in BIOS text, INF/RC literals and ISO grafts.
    for key, regex in {
        "name": r"[A-Za-z0-9][A-Za-z0-9 _-]{0,19}",
        "publisher": r"[A-Za-z0-9][A-Za-z0-9 ._-]{0,63}",
        "volume": r"[A-Z0-9_]{1,32}",
        "homepage": r"https://[A-Za-z0-9./_~-]{1,80}",
        "issues": r"https://[A-Za-z0-9./_~-]{1,100}",
    }.items():
        if not re.fullmatch(regex, pack[key]) or pack[key] != pack[key].strip():
            raise ValueError(f"{base.name}: invalid {key}")
    return base, pack


def decode(data):
    for bom, enc in ((codecs.BOM_UTF16_LE, "utf-16-le"), (codecs.BOM_UTF16_BE, "utf-16-be"),
                     (codecs.BOM_UTF8, "utf-8")):
        if data.startswith(bom):
            try:
                return bom, enc, data[len(bom):].decode(enc)
            except UnicodeDecodeError:
                return None  # some bitmap/font records also start with FF FE
    if b"\0" in data[:8192]:
        # Windows also has BOM-less Unicode resource files.
        for enc in ("utf-16-le", "utf-16-be"):
            if "reactos".encode(enc) in data.lower() and len(data) % 2 == 0:
                try:
                    value = data.decode(enc)
                except UnicodeDecodeError:
                    continue
                if "\0" not in value and "reactos" in value.lower():
                    return b"", enc, value
        return None
    # surrogateescape preserves the text Setup's OEM code pages byte-for-byte.
    return b"", "utf-8", data.decode("utf-8", "surrogateescape")


def filenames(source):
    raw = subprocess.check_output(["git", "-C", str(source), "ls-files", "-z", "--cached",
                                   "--others", "--exclude-standard"])
    files = {os.fsdecode(p) for p in raw.split(b"\0") if p}
    # These ignored directories are legitimate, opt-in build/media inputs.
    # Keep them opaque (and never copy nested Git metadata).
    for sub in ("optional","bootcd_extras","livecd_extras","3rdparty"):
        directory=source/"modules"/sub
        if directory.is_dir():
            for root,dirs,names in os.walk(directory):
                dirs[:] = [d for d in dirs if d != ".git"]
                files.update((Path(root)/n).relative_to(source).as_posix() for n in names if n != ".git")
    return files


def check_labels(iso, volume, publisher):
    # BootCD has an ISO-9660 primary volume descriptor at sector 16.
    # Reject a stale/stock ISO before publishing it under a branded filename.
    with iso.open("rb") as f:
        f.seek(16*2048)
        desc=f.read(2048)
    if (desc[:7]!=b"\x01CD001\x01" or desc[40:72].rstrip(b" ")!=volume.encode("ascii")
            or desc[318:446].rstrip(b" ")!=publisher.encode("ascii")):
        raise ValueError(f"{iso}: ISO label/publisher does not match the selected build")


def project(source, tree, state, pack_id=None, *, arch=None):
    if source.resolve()==tree.resolve():
        raise ValueError("OEM staging requires a private source directory")
    meta = {}
    images = {}
    overlay = {}
    if pack_id:
        from rules import transform
        from assets import mapping, layout
        base, meta = read_pack(pack_id)
        meta["release"] = release_info(meta, source)
        release_header = header(meta["release"], arch)
        for asset, targets in mapping().items():
            data = (base / "Assets" / asset).read_bytes()
            for target in targets:
                if layout(asset, data) != layout(asset, (source / target).read_bytes()):
                    raise ValueError(f"{base.name}/{asset}: layout does not match {target}")
                images[target] = data
        overlay = ui_overlay(source)
    paths = filenames(source)
    missing = set(images) - paths
    if missing:
        raise ValueError("OEM targets missing from upstream: " + ", ".join(sorted(missing)))
    if pack_id and HEADER in paths:
        raise ValueError(f"Generated OEM header collides with source file: {HEADER}")
    manifest = state / "files.json"
    old = set(json.loads(manifest.read_text(encoding="utf-8")) if manifest.exists() else [])
    live = set()
    count = 0
    changed = []
    rows = []
    for rel in sorted(paths):
        src, dest = source / rel, tree / rel
        if not src.is_file():  # tracked deletion in the developer's checkout
            continue
        live.add(rel)
        raw = src.read_bytes()
        data = overlay.get(rel, images.get(rel, raw))
        if pack_id and rel not in images and (rel in overlay or b"reactos" in data.lower() or b"\0" in data[:128]):
            text = decode(data)
            if text:
                bom, enc, before = text
                after, hits = transform(rel, before, meta)
                delta = 0
                if after != before or rel in overlay:
                    mark = f'OEM presentation modified by {meta["publisher"]}, {meta["modified"]}.'
                    eol = "\r\n" if "\r\n" in before else "\n"
                    if rel.endswith((".rc", ".c", ".cpp", ".h", ".S")):
                        after = f"/* {mark} */{eol}" + after
                    elif rel.endswith(".mc"):
                        # MC copies the characters after ';' into a C header.
                        after = f";/* {mark} */{eol}" + after
                    elif rel.endswith((".ini", ".inf", ".sif")):
                        after = f"; {mark}{eol}" + after
                    elif rel.endswith(".txt"):
                        after += mark + eol
                    delta = int(rel.endswith((".rc", ".c", ".cpp", ".h", ".S", ".ini", ".inf", ".sif", ".mc")))
                    data = bom + after.encode(enc, "surrogateescape")
                rows.extend(f"{rel}\t{line+delta}\t{kind}\t{sample}" for line, kind, sample in hits)
        if data != raw:
            count += 1
            changed.append(rel)
        put(dest, data)
    if pack_id:
        put(tree / HEADER, release_header)
        live.add(HEADER)
        changed.append(HEADER)
        count += 1
    for rel in old - live:
        dest=tree/rel
        if not dest.resolve().is_relative_to(tree.resolve()):
            raise ValueError(f"Invalid path in OEM source manifest: {rel}")
        dest.unlink(missing_ok=True)
    put_json(manifest, sorted(live))
    if pack_id:
        put(state / "remaining.tsv", ("file\tline\tkind\ttext\n" + "\n".join(rows) + "\n").encode("utf-8", "backslashreplace"))
        put(state / "upstream.txt", (source / "boot/bootdata/readme.txt").read_bytes())
        put(state / "changes.txt", ("\r\n".join((f'{meta["name"]}: OEM presentation changes by {meta["publisher"]}, {meta["modified"]}.',
            f'OEM release: {meta["version"]}. Upstream: ReactOS {meta["release"]["upstream"]["version"]} '
            f'({meta["release"]["upstream"]["commit"]})',
            "Upstream copyright and component licenses remain in effect.", "", *changed, ""))).encode("utf-8"))
        print(f"OEM {pack_id} {meta['version']}: {count} changed inputs, {len(images)} image destinations. Audit: {state/'remaining.tsv'}", flush=True)
    else:
        (state / "remaining.tsv").unlink(missing_ok=True)
    put_json(state / "media.json", dict(meta, source=str(tree)) if meta else {})


@contextlib.contextmanager
def lock(state):
    import msvcrt
    state.mkdir(parents=True, exist_ok=True)
    with (state / "lock").open("a+b") as f:
        f.seek(0)
        try:
            msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
        except OSError:
            raise ValueError("Another build is using this configuration")
        yield


def main(mode):
    env = os.environ
    source = Path(env["kw_up"])
    tree = Path(env["kw_src"])
    out = Path(env["kw_out"])
    state = out / ".oem"
    built = state / "built.json"
    stock = state / "configured-stock"
    with lock(state):
        if mode == "configure":
            built.unlink(missing_ok=True)
            stock.unlink(missing_ok=True)
            project(source, tree, state)
            subprocess.run(sys.argv[2:], check=True)
            put(stock,b"Configured unbranded solution\n")
            return 0
        if mode == "build":
            built.unlink(missing_ok=True)
            stock.unlink(missing_ok=True)
            pack_id = env.get("kw_oem")
            project(source, tree, state, pack_id, arch=env["kw_arch"])
            subprocess.run([str(Path(env["kw_vs"]) / "Common7/IDE/devenv.com"), env["kw_solution"],
                            "/Build", env["kw_config"] + "|" + env["kw_platform"]], check=True)
            put_json(built, {"pack": pack_id, "media": hashlib.sha256((state / "media.json").read_bytes()).hexdigest()})
            return 0
        if mode != "iso":
            raise ValueError("Unknown stage")
        if built.exists():
            record = json.loads(built.read_text(encoding="utf-8"))
            if record["media"] != hashlib.sha256((state / "media.json").read_bytes()).hexdigest():
                raise ValueError("OEM selection changed; run Build.cmd again")
        elif stock.exists() and json.loads((state/"media.json").read_text(encoding="utf-8"))=={}:
            # The pre-existing workflow also allows Build Solution in the IDE.
            record = {"pack": None}
        else:
            raise ValueError("Run Build.cmd successfully for this configuration before MakeISO.cmd")
        if record["pack"]:
            media=json.loads((state/"media.json").read_text(encoding="utf-8"))
            if media.get("release", {}).get("upstream") != upstream_info(source):
                raise ValueError("Upstream version or commit changed, or the build predates versioned packs; run Build.cmd again")
        subprocess.run([env["kw_cmake"], "--build", str(out), "--config", env["kw_config"], "--target", "bootcd"], check=True)
        dest = Path(env["kw_iso"])
        if record["pack"]:
            check_labels(out/"bootcd.iso",media["volume"],media["publisher"])
            dest = dest.with_name(dest.stem + "-" + record["pack"] + ".iso")
        os.replace(out / "bootcd.iso", dest)
        print("BootCD:", dest)
        return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1]))
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
