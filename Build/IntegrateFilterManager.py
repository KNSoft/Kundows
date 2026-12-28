"""Rebuild or verify the Filter Manager development overlay from the two pinned Git object stores."""
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Kundows contributors
#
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
import io
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TOOL = "Build/IntegrateFilterManager.py"
LOADER = "Build/ReactOSSeries.cmd"
SOURCE = "Upstream/ReactOS/Source"
PATCHES = "Upstream/ReactOS/Patches/"
SERIES = PATCHES + "Series.tsv"
FM = "Storage/FilterManager/"
DEV = PATCHES + FM + "Development/"
LOCK = DEV + "layers.json"
TAIL = FM + "010-NativeDevelopment.patch"
S = "bcfeceb2b8d2def8737bce9ffb3c7e93756b2589"
PIN = "4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6"
PIN_TREE = "4235676edbfe14f665fbb72c5ad712d55e123d9f"
CUT = "337c3ec5e0cd84ebd1a6f1e437c6ecb4ba5aebed"
R2 = "8c5c08c1e12cab51caa953e15b1619ee853507f5"
R2_LOCK = "ae4b361e661ce5b6b3a71c1bee50e2a6a34a15362ad70cfde7faa2e25107b7a3"
LOADER_BLOB = "c25ae2c8e02669ac6564c08d2d515517f2d7f450"
S_SERIES = "8af9b7db98a1902aace0ca4e31c630c37ab029e3856b21ee28b8498d49f89f96"
ENV = {k: v for k, v in os.environ.items() if not k.upper().startswith("GIT_")}
ENV.update(GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull, GIT_ATTR_NOSYSTEM="1",
           GIT_NO_REPLACE_OBJECTS="1", GIT_NO_LAZY_FETCH="1", GIT_OPTIONAL_LOCKS="0", GIT_TERMINAL_PROMPT="0")


def need(ok, message):
    if not ok:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def encode(value):
    return (json.dumps(value, ensure_ascii=False, indent=2) + "\n").encode()


def read(path, digest):
    data = path.read_bytes()
    need(sha(data) == digest, f"digest mismatch: {path}")
    return data


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as out:
        out.write(data)


def git(repo, *args, data=None, env=ENV):
    return subprocess.check_output(["git", "-C", str(repo), *args], input=data, env=env)


def text(repo, *args):
    return git(repo, *args).decode().strip()


def checkout_config(repo):
    # Carry only the effective checkout EOL settings into the isolated Git commands.
    args = []
    for key, default in (("core.autocrlf", "false"), ("core.eol", "native")):
        value = subprocess.check_output(["git", "-C", str(repo), "config", "--get", "--default=" + default, key])
        args.extend(("-c", key + "=" + value.decode().strip()))
    return args


def regular(path):
    need(stat.S_ISREG(path.lstat().st_mode), f"expected regular file: {path}")
    return path


def source_files(paths):
    files = {p: regular(ROOT / p).read_bytes() for p in paths}
    if ROOT.name == "Overlay" or not (ROOT / ".git").exists():
        return files
    # Only ordinary checkout text can have a CRLF representation. Keep -text inputs opaque.
    text = (TOOL, LOADER, SERIES, DEV + ".gitattributes", DEV + "ReviewIndex.md")
    names = [p for p, b in files.items() if b"\r" in b and
             (p in text or (p.endswith(".md") and not p.startswith(DEV)))]
    if names:
        ids = git(ROOT, *checkout_config(ROOT), "hash-object", "--stdin-paths",
                  data="".join(p + "\n" for p in names).encode()).decode().splitlines()
        need(len(ids) == len(names), "missing checkout blob IDs")
        for p, oid in zip(names, ids):
            lf = files[p].replace(b"\r\n", b"\n")
            need(b"\0" not in lf and b"\r" not in lf and lf.replace(b"\n", b"\r\n") == files[p]
                 and hashlib.sha1(b"blob %d\0" % len(lf) + lf).hexdigest() == oid, f"unexpected EOL: {p}")
            files[p] = lf
    return files


def blobs(repo, rev, paths):
    """Read exact blob bytes (including LF), never a checkout or an archive substitution."""
    raw = git(repo, "cat-file", "--batch", data="".join(f"{rev}:{p}\n" for p in paths).encode())
    stream = io.BytesIO(raw)
    result = {}
    for p in paths:
        oid, kind, size = stream.readline().split()
        need(kind == b"blob", p)
        result[p] = stream.read(int(size))
        need(stream.read(1) == b"\n", p)
    need(not stream.read(), "cat-file framing")
    return result


def fixed_inputs(repo):
    need(text(repo, "rev-parse", f"{S}:{SOURCE}") == PIN and
         text(repo, "rev-parse", f"{S}:{LOADER}") == LOADER_BLOB and
         text(repo / SOURCE, "rev-parse", PIN + "^{tree}") == PIN_TREE, "wrong S, loader or pin")
    fixed = blobs(repo, S, [SERIES, LOADER])
    series = fixed.pop(SERIES)
    need(sha(series) == S_SERIES, "wrong S Series")
    rows = [s.split("\t") for s in series.decode().splitlines()[1:]]
    default = [n for cond, n in rows if cond == "All"]
    optional = [n for cond, n in rows if cond != "All"]
    names = {PATCHES + n for _, n in rows}
    names.update(PATCHES + n.rsplit("/", 1)[0] + "/README.md" for _, n in rows)
    names.remove(PATCHES + FM + "README.md")
    fixed.update(blobs(repo, S, sorted(names)))
    need(len(default) == 28 and default[18] == FM + "010-FilterLifetime.patch", "wrong 010 cut")
    start = series.index(("All\t" + default[18] + "\n").encode())
    fixed[SERIES] = series[:start] + f"All\t{TAIL}\n".encode() + series[series.index(b"ARM64\t"):]
    return fixed, default, optional


def admission(row, before, number):
    need(row["before_tree"] == before and re.fullmatch("[a-f0-9]{40}", row["after_tree"])
         and row["after_tree"] != before, f"layer {number}: disconnected or invalid target")
    for field, suffix in (("origin", ".patch"), ("review", ".md")):
        name = row[field]
        need(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]{0,70}", name) and name.endswith(suffix), field)
    for field in ("credit", "scope"):
        need(isinstance(row[field], str) and row[field].strip() and len(row[field].splitlines()) == 1, field)
    return f"Layers/{number:03}-{Path(row['origin']).stem}.diff", f"Reviews/{number:03}-{row['review']}"


def sources(repo, additions):
    files, default, optional = fixed_inputs(repo)
    wrapper = "Build/ReactOS.cmd"
    need(text(repo, "rev-parse", f"{S}:{wrapper}") == "5aa1e1fd67c933968e92ffea2803e7248eaf01e2", "wrong S wrapper")
    cmd = (ROOT / wrapper).read_bytes()
    # Accept blob c047e220074f138fdf58ecd269f96d41240d01a8 or its exact *.cmd CRLF checkout.
    if sha(cmd) == "e7f3fb1ffffef8fec8a38f8639c0ed360bba8af64034c2f012e91148822fc737":
        cmd = cmd.replace(b"\n", b"\r\n")
    need(sha(cmd) == "f787765abcbf0e90b2fe6c04ccbf14ce42b8ef5633a2554971a38963d9545464", f"digest mismatch: {wrapper}")
    files[wrapper] = cmd
    lock = json.loads((ROOT / LOCK).read_bytes())
    rows = lock["layers"]
    need(sha(encode(dict(lock, layers=rows[:50]))) == R2_LOCK and rows[49]["after_tree"] == R2
         and rows[17]["after_tree"] == CUT, "R2 lock mismatch")
    for n, h in lock["licenses_sha256"].items():
        files[DEV + n] = read(ROOT / DEV / n, h)
    files.update(source_files((TOOL, DEV + "STATUS.md", DEV + ".gitattributes")))
    # One descriptor per externally reviewed successor. No folder discovery or automatic rebasing.
    for descriptor in additions:
        item = json.loads(descriptor.read_bytes())
        need(set(item) == {"origin", "before_tree", "after_tree", "sha256", "review", "review_sha256",
                           "credit", "scope"}, f"review descriptor: {descriptor}")
        number = len(rows) + 1
        name, review = admission(item, rows[-1]["after_tree"], number)
        data = read(descriptor.parent / item["origin"], item["sha256"])
        files[DEV + name] = data
        files[DEV + review] = read(descriptor.parent / item["review"], item["review_sha256"])
        rows.append(dict(item, order=number, file=name, review_file=review, bytes=len(data)))
    originals = []
    previous = PIN_TREE
    for i, row in enumerate(rows, 1):
        need(row["order"] == i and row["before_tree"] == previous, f"layer {i}: predecessor")
        if i <= 28:
            path = PATCHES + default[i - 1]
            need(row["origin"] == S + ":" + path, f"layer {i}: S order")
            data = files[path] if i <= 18 else files.pop(path)
            if i > 18:
                files[DEV + f"Layers/{i:03}-{Path(path).stem}.diff"] = data
        else:
            if i > 50:
                name, review = admission(row, previous, i)
                need(name == row["file"] and review == row["review_file"], "successor paths")
                if DEV + review not in files:
                    files[DEV + review] = read(ROOT / DEV / review, row["review_sha256"])
                need(all(row[key].encode() in files[DEV + review] for key in ("sha256", "after_tree")),
                     f"review must identify patch and result: {review}")
            p = DEV + row["file"]
            if p not in files:
                files[p] = read(ROOT / p, row["sha256"])
            data = files[p]
        need(len(data) == row["bytes"] and sha(data) == row["sha256"], f"layer {i}: content")
        previous = row["after_tree"]
        originals.append(data)
    need(len(set(r["after_tree"] for r in rows) | {PIN_TREE}) == len(rows) + 1, "repeated tree")
    files[LOCK] = encode(lock)
    return files, rows, originals, default[:18] + [TAIL], optional


def database(path, objects, bare=False):
    path.mkdir(parents=True)
    git(path, "init", "--quiet", "--template=", *(["--bare"] if bare else []))
    dot = path if bare else path / ".git"
    put(dot / "objects/info/alternates", (objects.as_posix() + "\n").encode())
    for key, value in (("autocrlf", "false"), ("safecrlf", "false"), ("longpaths", "true"),
                       ("attributesFile", os.devnull), ("excludesFile", os.devnull)):
        git(path, "config", "--local", "core." + key, value)
    if not bare:
        (dot / "HEAD").write_bytes((PIN + "\n").encode())
    git(path, "read-tree", PIN_TREE)


def apply(repo, patch, *, reverse=False, expected=None):
    # Check new source lines on forward index replay; reversal may restore upstream whitespace.
    args = ["apply", "--whitespace=error-all" if expected and not reverse else "--whitespace=nowarn"]
    if expected:
        args.append("--cached")
    if reverse:
        args.append("--reverse")
    git(repo, *args, "--check", "-", data=patch)
    git(repo, *args, "-", data=patch)
    if expected:
        seen = text(repo, "write-tree")
        need(seen == expected, f"expected {expected}, saw {seen}")


def aggregate(db, rows, patches):
    for row, data in zip(rows, patches):
        apply(db, data, expected=row["after_tree"])
    target = rows[-1]["after_tree"]
    diff = git(db, "diff", "--no-ext-diff", "--no-textconv", "--no-renames", "--binary", "--full-index",
               "--diff-algorithm=myers", "--no-color", "--src-prefix=a/", "--dst-prefix=b/", CUT, target)
    header = (f"Kundows Filter Manager development: original layers 19-{len(rows)} (from 010).\n"
              f"Before: {CUT}\nAfter: {target}\n"
              "Source, credits and licenses: README.md and Development/; use only via Series.tsv.\n\n")
    tail = header.encode() + diff
    for row, data in reversed(list(zip(rows, patches))):
        apply(db, data, reverse=True, expected=row["before_tree"])
    git(db, "read-tree", CUT)
    apply(db, tail, expected=target)
    apply(db, tail, reverse=True, expected=CUT)
    return tail


def relpaths(raw):
    return {p.decode() for p in raw.split(b"\0") if p}


def changed(db, before, after):
    return relpaths(git(db, "diff-tree", "-r", "--no-renames", "--name-only", "-z", before, after))


def identities(db, tree, names):
    """Canonical Git bytes, separate from the Windows working files the loader actually writes."""
    data = blobs(db, tree, sorted(names))
    result = {}
    for entry in git(db, "ls-tree", "-rz", tree, "--", *sorted(names)).split(b"\0")[:-1]:
        meta, path = entry.decode().split("\t", 1)
        mode, kind, oid = meta.split()
        need(kind == "blob" and mode in ("100644", "100755"), path)
        result[path] = {"mode": mode, "blob": oid, "sha256": sha(data[path])}
    need(result.keys() == names, "missing target sources")
    return result


def notices(target):
    files = {"dll/win32/fltlib/fltlib.c": (b"GPL-2.0-or-later", b"Ged Murphy", b"Copyright 2023 Ratin Gao",
                                         b"PR #5100", b"a585448721ff23f3c92060b15d821b5483c5c402")}
    for name in ("Unload.c", "CreateOwner.c", "CreateOwner.h", "InstanceContext.c"):
        files["drivers/filters/fltmgr/" + name] = (b"SPDX-License-Identifier: MIT", b"Kundows contributors")
    for path, tokens in files.items():
        need(all(t in target[path] for t in tokens), "missing credit: " + path)
    return sorted(files)


def projection(db, docs):
    paths = set()
    for data in docs:
        for record in git(db, "apply", "--numstat", "-z", "-", data=data).split(b"\0")[:-1]:
            name = record.split(b"\t", 2)[2].decode()
            need(re.fullmatch(r"[A-Za-z0-9_+.-]+(/[A-Za-z0-9_+.-]+)*", name)
                 and not any(p.startswith(".") for p in name.split("/")), f"unsupported path: {name}")
            paths.add(name)
    pinned = relpaths(git(db, "ls-tree", "-r", "-z", "--name-only", PIN_TREE))
    aux = {p for p in pinned if p.endswith(".gitattributes") or
           (p.endswith(".gitignore") and any(n.startswith(p.removesuffix(".gitignore")) for n in paths))}
    need(".gitattributes" in aux and len(paths | aux) <= 180, "projection scope")
    return paths | aux, pinned & (paths | aux), aux


def nul(names):
    return b"".join(n.encode() + b"\0" for n in sorted(names))


def raw(snap):
    return {p: v[0] for p, v in snap.items()}


class Slice:
    def __init__(self, root, db, paths, tracked):
        self.root, self.paths, self.tracked = root, paths, tracked
        self.src = root / SOURCE
        database(self.src, db / "objects")
        git(self.src, "checkout-index", "--stdin", "-z", data=nul(tracked))
        self.metadata = {name: (self.src / ".git" / name).read_bytes() for name in ("index", "HEAD")}

    def observe(self, expected, reference=None):
        snap = {}
        for root, dirs, files in os.walk(self.src):
            if Path(root) == self.src:
                dirs.remove(".git")
            for name in files:
                path = Path(root) / name
                rel = path.relative_to(self.src).as_posix()
                need(rel in self.paths and not path.is_symlink(), "unexpected projected path: " + rel)
                snap[rel] = (path.read_bytes(), path.stat().st_mtime_ns)
        if reference is not None:
            actual = raw(snap)
            for p in actual.keys() | reference.keys():
                need(actual.get(p) == reference.get(p), f"{self.root.name}: raw byte difference: {p}")
        # Stage only the projection into a disposable *observer*, preserving the whole untouched pin index.
        for name, data in self.metadata.items():
            need((self.src / ".git" / name).read_bytes() == data, f"source {name} changed")
        index = self.root / "observer.index"
        index.write_bytes(self.metadata["index"])
        env = dict(ENV, GIT_INDEX_FILE=str(index))
        git(self.src, "add", "-A", "-f", "--pathspec-from-file=-", "--pathspec-file-nul",
            data=nul(self.tracked | snap.keys()), env=env)
        seen = git(self.src, "write-tree", env=env).decode().strip()
        need(seen == expected, f"{self.root.name}: observed {seen}, expected {expected}")
        return snap

    def visible(self, snap):
        # Same Git inclusion rule as S:Build/OEM/stage.py, in the isolated projection.
        names = relpaths(git(self.src, "ls-files", "-z", "--cached", "--others", "--exclude-standard"))
        need(names & self.paths == snap.keys(), "projected path missing from OEM input selection")


def invoke(lane, arch, stage, selected):
    op = ("List", "Apply", "Apply")[stage]
    trace = lane.root / f"git-{stage}.jsonl"
    out = subprocess.run([os.environ["COMSPEC"], "/d", "/c", LOADER.replace("/", "\\"), op, arch],
                         cwd=lane.root, capture_output=True, timeout=90, env=dict(ENV, GIT_TRACE2_EVENT=str(trace)))
    receipt = {"operation": op, "exit": out.returncode, "stdout": out.stdout.decode(errors="replace").splitlines(),
               "stderr": out.stderr.decode(errors="replace").splitlines()}
    if out.returncode:
        print(arch, stage, json.dumps(receipt, ensure_ascii=False), file=sys.stderr)
        raise SystemExit(out.returncode)
    events = [json.loads(s) for s in trace.read_bytes().splitlines()] if trace.exists() else []
    starts = [e for e in events if e["event"] == "start"]
    exits = {e["sid"]: e["code"] for e in events if e["event"] == "exit"}
    paths = [lane.root / PATCHES / n for n in selected]
    checks = [["--quiet", "--reverse", "--check", "--whitespace=nowarn", p] for p in paths]
    expected = [] if not stage else checks + ([["--whitespace=nowarn", *paths]] if stage == 1 else [])
    need(len(starts) == len(expected), f"{arch}/{stage}: unexpected Git process count")
    codes = []
    for start, args in zip(starts, expected):
        argv = start["argv"][1:]
        want = ["-C", lane.src, "apply", *args]
        need(len(argv) == len(want) and all((Path(a) if isinstance(w, Path) else a) == w
                                            for a, w in zip(argv, want)), f"unexpected Git call: {argv}")
        codes.append(exits[start["sid"]])
    if stage == 0:
        need(receipt["stdout"] == selected, "wrong actual List order")
    elif stage == 1:
        need(codes == [1] * len(paths) + [0], "not a clean initial application")
    else:
        need(not any(codes), "reentry reverse check failed")
    return dict(receipt, trace2_reverse_check_exits=codes[:len(paths)],
                trace2_forward_apply_exits=codes[len(paths):])


def formal(lane, arch, files, selected, rows, pin, target):
    for p, data in files.items():
        put(lane.root / p, data)
    tip = rows[-1]["after_tree"]
    steps = []
    before = lane.observe(PIN_TREE, pin)
    for stage in range(3):
        receipt = invoke(lane, arch, stage, selected)
        tree = tip if stage else PIN_TREE
        after = lane.observe(tree, target if stage else pin)
        lane.visible(after)
        need(stage == 1 or before == after, "List or reentry changed content/mtime")
        steps.append(dict(receipt, tree=tree, raw_exact=True, bytes_and_mtime_unchanged=before == after))
        before = after
    for p, data in files.items():
        need((lane.root / p).read_bytes() == data, f"loader input mutation: {p}")
    reverse = []
    for name, tree in reversed(list(zip(selected, [PIN_TREE] + [r["after_tree"] for r in rows[:18]]))):
        apply(lane.src, files[PATCHES + name], reverse=True)
        lane.observe(tree, pin if tree == PIN_TREE else None)
        reverse.append(tree)
    return {"steps": steps, "reverse_trees": reverse, "restored_pin_bytes": True,
            "source_index_and_HEAD_unchanged": True, "projection_visible_to_S_file_selection": True}


def query_layer(rows):
    """Recognize the contiguous filter-query series even when later layers follow."""
    series = (
        ("FilterQueryWinABI.patch", "4fb35654041681223eeffd90cca4bfa3c2cfa1d6"),
        ("LegacyGroupAltitude.patch", "9db3ff9a9d61e1e9bc623805fd5bd31c485d1976"),
        ("FltmcFilterErrors.patch", "d7edad5bf2ca3978d95028102574256fc1ea5306"),
        ("ResidentNameComparison.patch", "1ded5d67ebde3f4add4d6be4155d0849d8d15a55"),
        ("PassiveRegistration.patch", "9c76a2987b352193120e2349a167b9f6406b5159"),
        ("InstanceFirstOrder.patch", "04a96fd4d9b205e8686b50def27a81dc17993dc8"),
        ("InstanceSdk.patch", "33c3025a2a8bb6dbd168860b5d2f926552d2e386"),
        ("FileSystemType.patch", "0e8fc363e92e42486c0e98b6dad60b73db9476e9"),
        ("RoutineAddress.patch", "8acb50304f4e99371486630ae61d15280acd51bf"),
        ("IrpNames.patch", "30ecd9a5b754c2de17e3b9cc8e45a14f9a2f6d6c"),
        ("ParseTail.patch", "a17dbc7916bd55be8fc77c96ad2a375773cfb9ae"),
        ("ContextInit.patch", "a2181f92604cd90d18dd59b5c2a9db984de07217"),
        ("VolumeInfo.patch", "cb449ca3d940e7db28c89bb98f09a73eb99aac7d"),
        ("VolumeDevice.patch", "a7a7f6788649d76d86cd95548ca7e563c3b0880a"),
        ("Contexts.patch", "aa597a386184fac5ea6c595f414f45bf1f5c2c2c"),
        ("PassiveEnd.patch", "c99eb0824c1baaa9e528bb63224e657cd0a8adad"),
        ("IrpTable.patch", "048579294a45b609c96527a9ac914e3107c434f2"),
        ("ParseInfo.patch", "a8233555410d4033693e4ca8423f7fc9bbb5343f"),
        ("VolumeColumns.patch", "064237ab98155c7758ee9cde1c2d5d0483be7db7"),
        ("ModificationDates.patch", "8aaffd2e1c5f2ea9f8fc7e0500839eea5f642f40"),
        ("VolumeQuery.patch", "14cc69b471d113a7356519e68919b3022ec0d42c"),
        ("InstanceWire.patch", "8088216fe20927b639ae8e8d6ec87ea65968b45e"),
        ("AltitudeSplit.patch", "9f31ff690c16a6c3966bb3af6dd050ffc4a39dbb"),
        ("DisplayResult.patch", "89511ba6e127bd7751668b78213d9729c31a09ed"),
        ("ParseEmpty.patch", "63ead0921ad0ea3aad0938f859819904896b7c6e"),
        ("Requestor.patch", "73b78575bfbde63a2fc2c5025f3d4bc768230992"),
        ("NativeFileSupport.patch", "244a5a68a382bea81a7a6d4ddbdb91b7dae9293e"),
        ("GenericWorkItem.patch", "fb427eb26e6c1a56268b0115efeac90d400598bd"),
        ("DecodeParameters.patch", "0ce7c0ddcde58247093773d42967ba4a4a4f11ea"),
        ("FileLockInit.patch", "d550254788added717837d794205498904bc2702"),
        ("OplockBasics.patch", "e714cad17f724462311a2916af32d8f6de01fd6e"),
        ("InstanceAccess.patch", "25d28e86889c35445bc0ffa7825ca71fd9e6a9f7"),
        ("PagedContext.patch", "3d897b09170c47f8865e812c04a460ec70e6461e"),
        ("DisplayError.patch", "3b9bc5037cee406866b86a7d22383686d4477d94"),
        ("CallbackData.patch", "ec50ccd1778ea376edd1173a9a99f319b392e526"),
        ("FileOpen.patch", "90808e81b5f474d49756ee4ac91c3f9730744880"),
        ("ContextSizes.patch", "00b66f7e048c7081654ec3286255651cb766be87"),
        ("StreamSupport.patch", "e88329746b0dc42fe51c11a7db9065fadc18530c"),
        ("InstanceSources.patch", "ff529e730cd93d27ae5b4d77e7c870ffb73af4d0"),
        ("PrintMsg.patch", "d08c197e730b7e456231ec455858f7302258d21b"),
        ("DirectoryResult.patch", "b10dbfb75e4007693073a84c11eb262430528d8d"),
        ("FileLockPool.patch", "926c58d6021117d6e6b44124af7b2e85177e2744"),
        ("FileVolumeQuery.patch", "d8c1c18ca08978b6a752d22a83e63968aeba00bf"),
        ("CallbackDataEx.patch", "bfbaf7bb5b709e94a26af2e6a33aade05ef7b343"),
        ("FileStandardQuery.patch", "02501a2916364d7baff5a9fe355c9f0df608f400"),
    )
    layer, before = 70, "a625574ba4f6af25b437f12b0eedde3b9d7286fa"
    for row, (origin, after) in zip(rows[70:], series):
        if (row.get("order") != layer + 1 or row.get("origin") != origin or
                row.get("before_tree") != before or row.get("after_tree") != after):
            break
        layer, before = layer + 1, after
    return layer


def overview(rows, files):
    option = """
For a reviewed checkout option (if supplied), start from layer 70 and select **one**. Never stack options.
The default build ignores `Development/Options/`; `Overlay` omits that directory.
This example covers passive registration with `FLT_REGISTRATION` 2.00, 2.02 or 2.03.
For other options, replace `RegistrationCompat/layer.json` below with `Setup/layer.json` (SetupAPI `AddService` cleanup)
or `InstanceFirstOrder/layer.json` (preserve the byte count on `FilterInstanceFindFirst` open/bind failure for valid filter names).
`InstanceSdkStrict/layer.json` is a standalone, header-only option: for Win8+ targets it adds `SupportedFeatures`
to both instance aggregate variants and selects `FLT_REGISTRATION` 2.03.
The layer 70 runtime still rejects `InstanceAggregateStandardInformation` queries and 2.02 registrations.
From the checkout root, create and verify a separate package (`../Opt` must not exist):

```bat
python -IB Build/IntegrateFilterManager.py pack ../Opt Upstream/ReactOS/Patches/Storage/FilterManager/Development/Options/RegistrationCompat/layer.json
python -IB ../Opt/Overlay/Build/IntegrateFilterManager.py --repo . verify
```

[Use the new overlay](Development/STATUS.md) only on a fresh S checkout with ReactOS at the pin.
""" if len(rows) == 70 else ""
    usage_layer = 70
    output = """To avoid CRT truncation, the CLI uses `WriteConsoleW` when it can query the console mode
  and BOM-less UTF-8 with CRLF for files and byte pipes. A write-only console (`>CON`) can garble text even on exit 0."""
    exit_codes = """**0** success, help or empty list; **1** operation or output error (including invalid UTF-16
  or a short write); **2** syntax error."""
    query = ""
    layer = query_layer(rows)
    if layer >= 71:
        query = """
**Layer 71 — `fltmc filters` (default).** `fltmgr.sys` and `fltmc.exe` **must come from the same build**.
Layer 70 tests and ISOs do not cover later layers. See the [layer reviews](Development/ReviewIndex.md).

- The CLI first requests `FilterAggregateStandardInformation` (class 2): 28-byte minifilter headers
  and 20-byte legacy headers. By-name queries support only minifilters. Scope: a single frame and valid, supported data.
- Any negative HRESULT from class 2 `FilterFindFirst` triggers a retry with `FilterFullInformation`.
  The CLI never grows its 1024-byte buffer. If the buffer is too small for `FilterFindNext`, API callers
  can retry with a larger buffer on the same handle.
- At layer 71, legacy altitudes are empty.
"""
        if layer >= 72:
            query += """- **Layer 72.** FltMgr derives legacy altitudes from the driver's service `Group` only in permitted
  `PASSIVE_LEVEL` query contexts. Missing, unrecognized or unreadable groups yield an empty altitude.
"""
        if layer >= 73:
            query += """- **Layer 73.** Only `fltmc filters` diagnostics change: a final `0x80070002` from First or Next
  reports that FltMgr is not loaded. For other failures the CLI requests the system message for
  the full HRESULT; if that fails, it prints the HRESULT and the lookup error.
"""
        if layer >= 74:
            query += """- **Layer 74.** `FltGetFilterFromName` and `FltGetVolumeInstanceFromName` compare names at or below
  `APC_LEVEL` using a resident uppercase map built at `PASSIVE_LEVEL`. Both reject odd `Length` or
  `MaximumLength`, `Length > MaximumLength` and a missing buffer with nonzero capacity.
"""
        if layer >= 75:
            table_rule = """Only 2.00 permits an
  END-only operation table. For 2.02/2.03, the operation table pointer, three name callbacks and"""
            if layer >= 86:
                table_rule = """Through layer 85,
  2.02/2.03 required a NULL operation table. For both versions, the three name callbacks and"""
            context_limit = "at most one entry each" if layer < 107 else "multiple sizes (layer 107)"
            query += f"""- **Layer 75.** FltMgr still targets `NTDDI_WS03SP1`. Client headers select `FLT_REGISTRATION`
  2.00 for WS03 SP1, 2.02 for Vista through Windows 7 and 2.03 for Windows 8+. `FltRegisterFilter`
  accepts only passive registrations of the exact size with flags 0 or 1. {table_rule}
  version-specific tail slots must be NULL. For these two versions (not 2.00), Native FAT OFF requires
  a NULL context table; ON allows {context_limit} for volume, instance, stream and stream handle.
"""
        if layer >= 76:
            query += """- **Layer 76.** On open or bind failure, FltLib's `FilterInstanceFindFirst` (classes 0–2) preserves
  the caller's byte count for valid filter names and zeroes it for names containing a backslash.
  The manager's error still takes precedence. Native Windows API tests on x86 and x64 covered only
  the same missing filter name (`0x801F0013`, count unchanged in all three classes).
"""
        if layer >= 77:
            query += """- **Layer 77.** For Windows 8+ targets, SDK headers add `SupportedFeatures` to both arms of
  `INSTANCE_AGGREGATE_STANDARD_INFORMATION` at byte offsets +36 (minifilter) and +24 (legacy).
  This is a header-only change. Runtime instance queries still support only classes 0–2,
  not `InstanceAggregateStandardInformation`.
"""
        if layer >= 78:
            query += """- **Layer 78.** `FltGetFileSystemType` (Vista+ headers, `@189` at `0x600+`) reads the cached type
  at or below `DISPATCH_LEVEL`, even while draining. Hold an instance or volume reference throughout.
  Use resident output at high IRQL. Success does not imply the volume is still mounted.
"""
        if layer >= 79:
            query += """- **Layer 79.** On MSVC x86/x64, `FltGetRoutineAddress` (project `@190`) looks up FltMgr exports
  at or below `APC_LEVEL`. It compares NUL-terminated narrow names case-sensitively and returns
  `NULL` on a miss. Both the routine itself and exported stubs can match.
"""
        if layer >= 80:
            query += """- **Layer 80.** `FltGetIrpName` (`@144`) adds eight diagnostic names (`0xEA–0xEB`, `0xF4–0xF9`).
  Codes `0x1C–0xE9` return `<Invalid IRP Code>`. The ANSI strings are borrowed and read-only.
  The new names do not enable operation registration or dispatch.
"""
        if layer >= 81:
            query += """- **Layer 81.** `FltParseFileName` (`@180`, at or below `APC_LEVEL`) keeps `Extension.Buffer` just
  past a trailing dot in the final component: at the first stream colon or the counted end.
  Both lengths are zero. With no dot before the stream, the extension remains `NULL/0/0`.
"""
        if layer >= 82:
            query += """- **Layer 82.** With Native FAT ON, `FltAllocateContext` (`@96`) zeroes the requested 1–65,535 bytes
  of variable-size volume, instance, stream and stream handle contexts. This extends the 2.02/2.03
  behavior to passive 2.00. Fixed-size allocations and Native FAT OFF are unchanged.
"""
        if layer >= 83:
            query += """- **Layer 83.** For published Native FAT volumes, the five-argument `FltGetVolumeInformation`
  (`@187`, `0x600+` only) and six-argument `FltEnumerateVolumeInformation` (`@136`) support both
  Basic and Standard. `FilterVolumeFindFirst` and `FilterVolumeFindNext` accept either class per call.
  On an index miss, `@136` preserves `BytesReturned`. Management reports zero bytes at end of list.
"""
        if layer >= 84:
            query += """- **Layer 84.** `FltIsFltMgrVolumeDeviceObject` (`@191`, `0x600+`) checks FltMgr ownership and
  the FastFAT volume marker at or below `APC_LEVEL`. Hold a device reference throughout.
  The marker can outlive the attachment.
"""
        if layer >= 85:
            query += """- **Layer 85.** `FltGetContextsEx`/`FltReleaseContextsEx` (`@192`/`@193`, `0x600+`) process up to
  seven whole slots; `@177`/`@178` keep six. Only volume, instance, stream and (with Native FAT ON)
  stream handle lookups can return references. File, transaction and section have no producers.
"""
        if layer >= 86:
            query += """- **Layer 86.** `FltRegisterFilter` treats an END-only operation table as NULL for 2.02/2.03
  as well as 2.00. Active tables, even post-only ones, still fail with `STATUS_NOT_SUPPORTED`.
  Neither mode delivers minifilter I/O callbacks.
"""
        if layer >= 87:
            query += """- **Layer 87.** `FltGetIrpName` (`@144`) now uses a lookup table. It keeps all 50 diagnostic
  names and returns `<Invalid IRP Code>` for the other 206 byte values.
"""
        if layer >= 88:
            query += """- **Layer 88.** `FltParseFileNameInformation` (`@194`, at or below `APC_LEVEL`) parses only an
  existing `FLT_FILE_NAME_INFORMATION` record in place. It does not query or create names.
  The additions to `fltmgr.spec` in layers 84–88 preserve prior export names and ordinals.
"""
        if layer >= 89:
            query += """- **Layer 89.** `fltmc volumes` prints DOS name, volume name, file system and status (`Detached`
  if flagged, otherwise blank). The SDK and CLI add ReFS, OpenAFS and CIMFS labels. Unmapped types
  show `<Unknown>`. Native FAT ON still reports only attached FastFAT volumes.
"""
        if layer >= 90:
            query += """- **Layer 90.** Adds modification notices dated 2026-12-22 for the `IrpNames` table in `Misc.c`
  and the `fltmc volumes` display in `fltmc.cpp`. No behavior changes.
"""
        if layer >= 91:
            searches = "volume FIND (layer 91)"
            if layer >= 92:
                searches += " and instance FIND (layer 92)"
            query += f"""
**Build and install `fltlib.dll` and `fltmgr.sys` together.** For {searches},
the new driver accepts legacy requests from old clients. The new DLL cannot use a driver that predates
the corresponding change. First resets new cursors before lookup; legacy searches restart only on success.

- **Layer 91.** `FilterVolumeFindFirst` opens type 4. First and Next each send one `ULONG` (Basic 0
  or Standard 1). Legacy type `0x1000` uses `0x1001` and `0x1002` respectively.
"""
        if layer >= 92:
            query += """- **Layer 92.** `FilterInstanceFindFirst` binds a filter ID (type 0). `FilterVolumeInstanceFindFirst`
  saves the volume name (type 2) and resolves it on each FIND, using the caller's device map
  for DOS names. Both searches send one `ULONG` per FIND (classes 0–2, no instance Standard).
  Legacy types `0x1010`/`0x1011` keep the parent ID and take a type/class pair.
"""
        if layer >= 93:
            query += """- **Layer 93.** `fltmc filters` and `fltmc instances` align altitudes at the first dot without truncation.
"""
        if layer >= 94:
            query += """- **Layer 94.** Use `fltmc help <command>` for display help. `instances -f` and `-v` now pass even
  empty names to FltLib. Displays ignore search close errors. See exit codes below.
"""
            usage_layer = 94
            exit_codes = """**0** for success, valid help or an empty list. Enumeration failures print a diagnostic
  and return **1** for `filters` but **0** for `volumes` and `instances`. Output errors (including invalid
  UTF-16 or a short write), unknown commands or help topics and display syntax errors return **1**.
  `load`, `unload`, `attach` and `detach` return **1** for operation errors and **2** for syntax errors."""
        if layer >= 95:
            query += """- **Layer 95.** For an empty name, `FltParseFileName` keeps the input pointer in `FinalComponent.Buffer`.
  A trailing separator still yields a NULL buffer.
"""
        if layer >= 96:
            query += """- **Layer 96.** `FltGetRequestorProcessIdEx` (`@195`, HANDLE) and `FltGetRequestorSessionId`
  (`@196`, Win7+ headers) are exported only at `0x600+`. Both PID widths use the captured process
  for IRPs and the current attachment otherwise. The session comes from the thread's owning process.
  `FltIs32bitProcess` (`@197`, no version gate) returns TRUE on x86. On x64 the saved CREATE result
  can be FALSE even for WOW64 callers.
"""
        if layer >= 97:
            query += """  If `Data->Thread` is NULL, `@196` returns `STATUS_UNSUCCESSFUL` without writing the output.
  A process without a session can yield `0xFFFFFFFF` on success.

**Layer 97 onward (source only).**

- **Layer 97.** `FltSupportsFileContexts` (`@198`, ≤ `APC_LEVEL`) checks for a V1+ FCB header with a
  non-NULL `FileContextSupportPointer`. It tests the slot address, not the value stored there.
  The SP1 initializer sets V0. This query neither creates nor emulates file contexts.
"""
        if layer >= 98:
            query += """- **Layer 98.** `FltAllocateGenericWorkItem`, `FltFreeGenericWorkItem` and `FltQueueGenericWorkItem`
  (`@199`–`@201`, ≤ `DISPATCH_LEVEL`) operate on caller-owned items. Queue only on a live filter or
  instance. Both modes start two dedicated FltMgr threads for `DelayedWorkQueue` before registration.
  Critical and HyperCritical use executive queues. The `PASSIVE_LEVEL` callback can free or requeue
  the item before the queue call returns. Instances accept work through `InstanceTeardownComplete`.
  FltMgr holds rundown protection until the callback returns. Never wait for your own detach,
  unregister or unload, or block all workers waiting for work on their queue.
"""
        if layer >= 99:
            query += """- **Layer 99.** `FltDecodeParameters` (`@202`) returns addresses of MDL, buffer and length fields in
  an existing IOPB, plus the required access. Absent fields yield NULL. Only FSCTL minors 0 and 4
  qualify. Unsupported requests return `STATUS_INVALID_PARAMETER` without changing outputs.
  Decoding neither locks pages nor dispatches I/O.
"""
        if layer >= 100:
            query += """- **Layer 100.** `FltInitializeFileLock` and `FltUninitializeFileLock` (`@203`/`@204`, ≤ `APC_LEVEL`)
  delegate to FsRtl with both callbacks NULL at initialization. Callers provide `FILE_LOCK` storage
  and synchronization. These routines do not process lock requests.
"""
        if layer >= 101:
            query += """- **Layer 101.** Set the `OPLOCK` slot to NULL before each `FltInitializeOplock` (`@205`), even on
  reuse. This pin's FsRtl initializer leaves it untouched. `FltUninitializeOplock` (`@206`) enters a
  critical region; callers still synchronize access. `FltCurrentBatchOplock` and `FltOplockIsFastIoPossible`
  (`@207`/`@208`) only query state. All four require IRQL ≤ `APC_LEVEL`.
"""
        if layer >= 102:
            query += """- **Layer 102.** Both layer 92 instance searches now request `GENERIC_READ | GENERIC_WRITE` on the
  fixed manager path. Read-only access no longer suffices. `FilterInstanceFindFirst` uses an overlapped
  handle; `FilterVolumeInstanceFindFirst` uses synchronous nonalertable I/O. FltLib waits for pending
  requests in both cases. The FIND wire format and the layer 76 byte-count rules still apply.
"""
        if layer >= 103:
            query += """- **Layer 103.** `FltAllocateContext` accepts `PagedPool` for instance and stream contexts, and for
  stream handle contexts with Native FAT ON. Volume contexts and reference counts stay resident.
  Release paged contexts at or below `APC_LEVEL`. If the last reference drops at `DISPATCH_LEVEL`,
  FltMgr defers cleanup to a worker.
"""
        if layer >= 104:
            query += """- **Layer 104.** `fltmc` looks up the full HRESULT for ordinary FltLib errors. On `0x80070002`,
  `filters`, `volumes`, `instances` (all or `-v`), `attach` and `detach` report only that FltMgr.sys
  is not loaded (17 languages). `instances -f`, `load` and `unload` use ordinary error reporting.
"""
            usage_layer = 104
        if layer >= 105:
            cbd = "Here the CBD" if layer < 114 else "An ordinary CBD"
            query += f"""- **Layer 105.** `FltAllocateCallbackData`, `FltReuseCallbackData` and `FltFreeCallbackData`
  (`@209`–`@211`) manage generated callback data (CBD). On Windows, separate calls submit I/O.
  {cbd} has no IRP or requestor thread. There is no submission path or I/O callback delivery.
  Keep the instance and optional file object alive. Only the allocating filter may reuse or free
  its idle CBD. Both operations free the manager-owned MDL chain. Reuse clears both IOPB targets.
"""
        if layer >= 106:
            query += """- **Layer 106.** Windows can direct opens below an instance. Here `FltCreateFile` and `FltCreateFileEx`
  use `IoCreateFile` on the normal stack (`Instance = NULL`, `Flags = 0`). Trusted kernel callers at
  `PASSIVE_LEVEL` can open only existing local files (`FILE_OPEN`, `FILE_NON_DIRECTORY_FILE`,
  `OBJ_KERNEL_HANDLE`). Supply a stable `\\Device\\HarddiskVolumeN\\...` path without reparses.
  Access and sharing checks apply, including for writes. Request `SYNCHRONIZE` explicitly for
  synchronous opens. Use `FltClose` and dereference any file object returned by Ex separately.
"""
        if layer >= 107:
            query += """- **Layer 107.** With Native FAT ON, passive 2.00/2.02/2.03 filters can register up to three distinct
  fixed sizes (0–65,535 bytes) and one variable size per supported context type. FltMgr picks the
  smallest exact or explicitly allowed larger size. Only if none matches does it use the variable row.
  Supply a nonzero pool tag. This implementation does not assign the default described in WDK 26100.
"""
        if layer >= 108:
            query += """- **Layer 108.** Windows defines `FltSupports*Contexts` as file object capability queries. In both
  modes, hold a live, successful open through the call (≤ `APC_LEVEL`). FltMgr checks the current
  mounted VPB and matches the volume's `DriverObject` to that of the registered FastFAT control
  device. Other file systems return FALSE. No FltMgr attachment is required.
  `FltSupportsStreamContexts` (`@158`) and `FltSupportsStreamHandleContexts` (`@162`) both test the
  FCB flag `FSRTL_FLAG2_SUPPORTS_FILTER_CONTEXTS`. `FltSupportsFileContexts` still needs the V1+ slot
  absent on SP1 FastFAT. A positive query does not guarantee that FltMgr can set a context.
"""
        if layer >= 109:
            query += """- **Layer 109.** `FltEnumerateInstanceInformationByVolumeName` (`@212`) and
  `FltEnumerateInstanceInformationByDeviceObject` (`@213`) support classes 0–2 on published Native FAT
  volumes in one frame. Public declarations require `FLT_MGR_WIN8`; exports require `0x600+`.
  Device lookup requires FltMgr directly atop the FastFAT volume. Native names and devices allow
  IRQL ≤ `APC_LEVEL`; drive letters require `PASSIVE_LEVEL` with special APCs enabled.
  Both calls count only instances they can reference and preserve `BytesReturned` on an index miss.
  Name lookup skips retiring volumes. Type 2 FIND still clears the count first and preserves
  `STATUS_FLT_DELETING_OBJECT` if only retiring matches remain.
"""
        if layer >= 110:
            query += """- **Layer 110.** Redirected `fltmc` output uses the system OEM code page. The CLI still converts
  lone LF to CRLF and preserves the first output error.
"""
            usage_layer = 110
            output = """`fltmc` uses `WriteConsoleW` only for character devices that pass `GetConsoleMode`.
  Otherwise it writes `CP_OEMCP` bytes with `WriteFile`. Conversion can replace characters, and a
  write-only console (`>CON`) may garble text if its output code page differs."""
        if layer >= 111:
            query += """- **Layer 111.** `FltIsDirectory` (`@171`) clears the result first. Keep a successful FastFAT open and a live
  matching instance throughout. Only eligible paging file and volume opens return FALSE without a query (≤ `APC_LEVEL`).
  A running system needs Native FAT ON to publish volumes and instances. With OFF, only a host model can test these paths.
  Ordinary queries require Native FAT ON, `PASSIVE_LEVEL`, special APCs enabled, no top-level IRP and a synchronous,
  nonalertable, buffered open. FltMgr accepts only a full `STATUS_SUCCESS` reply and rechecks the open and binding.
"""
        if layer >= 112:
            query += """- **Layer 112.** `FltAllocateFileLock` and `FltFreeFileLock` (`@214`/`@215`, ≤ `APC_LEVEL`) use FsRtl.
  Allocation returns NULL for a non-NULL completion callback or on failure. The pinned FsRtl stores
  `UnlockRoutine` but does not call it. Synchronize access and drain all requests before freeing
  each allocated lock once. `FltProcessFileLock` is not exported.
"""
        if layer >= 113:
            query += """- **Layer 113.** `FltQueryVolumeInformationFile` (project `@216`, no version gate) supports only
  `FileFsSizeInformation` (3, 24 bytes), `FileFsDeviceInformation` (4, 8 bytes) and
  `FileFsFullSizeInformation` (7, 32 bytes). Other classes and Native FAT OFF yield `STATUS_NOT_SUPPORTED`.
  ON requires `PASSIVE_LEVEL`, special APCs enabled and no top-level IRP (`STATUS_INVALID_DEVICE_STATE`
  otherwise). Supply distinct writable outputs. A missing required pointer yields `STATUS_INVALID_PARAMETER`.
  Hold a live matching instance and a stable, successful FastFAT open (ordinary, synchronous, nonalertable,
  buffered). Exclude the private mount root, paging files and volume opens. A busy file object yields
  `STATUS_DEVICE_BUSY`. FltMgr calls `IoQueryVolumeInformation` on the full stack for exactly the class size.
  It copies from its 8-byte-aligned local buffer only after exact-size `STATUS_SUCCESS` and a successful recheck of the
  open and binding. A short caller buffer or any other `NT_SUCCESS` reply yields `STATUS_INFO_LENGTH_MISMATCH`.
  Optional `LengthReturned` reports the completed count even on error or failed recheck. Preflight failures
  and IRP allocation failure (`STATUS_INSUFFICIENT_RESOURCES` with the internal count still `MAXULONG`)
  leave it untouched.
"""
        if layer >= 114:
            query += """- **Layer 114.** `FltAllocateCallbackDataEx` (project `@217`, `0x600+`, IRQL ≤ `APC_LEVEL`) clears
  the output first. Its public declaration requires `FLT_MGR_WIN7`. Only `Flags` bit 0 matters.
  With it clear, Ex follows the ordinary `FltAllocateCallbackData` path (zero flags, no IRP). Both paths
  borrow the instance and optional file object until free and leave `Thread` NULL.
  With bit 0 set (`FLT_ALLOCATE_CALLBACK_DATA_PREALLOCATE_ALL_MEMORY`), Native FAT OFF returns
  `STATUS_NOT_SUPPORTED`. With ON, a NULL or wrong-type instance yields `STATUS_INVALID_PARAMETER`.
  A missing volume or device, or device `StackSize` outside 1–126, yields `STATUS_INVALID_DEVICE_STATE`.
  `IoAllocateIrp(StackSize, FALSE)` precedes nonpaged owner allocation. Either failure returns
  `STATUS_INSUFFICIENT_RESOURCES`; owner allocation failure also frees the IRP. With exclusive access to
  the idle CBD, reuse resets the private IRP via `IoReuseIrp` and free releases it via `IoFreeIrp`.
  FltMgr never sends this IRP and does not guarantee `IoAllocateIrpEx` low-memory behavior.
"""
        if layer >= 115:
            query += """- **Layer 115.** `FltQueryInformationFile` (project `@218`, no version gate) uses the public
  six-parameter Windows ABI. Windows supports multiple classes; here only `FileStandardInformation`
  (class 5, 24 bytes) is available. Native FAT OFF returns `STATUS_NOT_SUPPORTED` with outputs untouched.
  With Native FAT ON, layer 113's checks apply: `PASSIVE_LEVEL`, special APCs enabled, no top-level IRP
  and distinct writable outputs. Hold a live matching instance and keep the existing FastFAT open stable.
  Only ordinary files and directories opened for synchronous, nonalertable, buffered I/O qualify.
  Other classes yield `STATUS_NOT_SUPPORTED`. A busy file object yields `STATUS_DEVICE_BUSY`.
  A short buffer yields `STATUS_INFO_LENGTH_MISMATCH`. Bytes beyond the first 24 stay untouched.
  `IoQueryFileInformation` requests 24 bytes through the full stack without instance targeting or
  generated I/O callbacks. FltMgr copies the record only after `STATUS_SUCCESS` with exactly 24 bytes
  and a successful recheck of the open and binding. Any other `NT_SUCCESS` reply yields
  `STATUS_INFO_LENGTH_MISMATCH`. Optional `LengthReturned` reports the count even on error or failed
  recheck. Preflight failures and `STATUS_INSUFFICIENT_RESOURCES` with an internal count of `MAXULONG`
  (including IRP allocation failure) preserve both outputs.
  This query and `FltIsDirectory` use 8-byte-aligned local buffers. On the pinned kernel, IRP allocation
  failure or an inline error can leave `FileObject->Event` cleared.
"""
        if layer >= 87:
            query += "\n**Do not distribute layers 087–089 separately.**\n"
        option = """
Use the retained `Development/Options/` only at commit `0b25b85248cc54431ac0466afb6404ee942bad89`
or in a separate layer 70 checkout. Never stack options.
"""
    open_stubs = "`FltCreateFile`, `FltCreateFileEx`, " if layer < 106 else ""
    text = f"""# Filter Manager — NT 5.2 development

**{len(rows)} source layers.** `fltmgr.sys` and `fltlib.dll` target `NTDDI_WS03SP1`.
`DLL_EXPORT_VERSION=0x600` sets the export level, not the target OS.
{query}
**Layer 70 (source).** Both modes manage passive minifilters. Native **OFF** (default) publishes
no volumes. **ON** adds instances and four context types on eligible, already mounted FastFAT volumes.
Neither mode delivers minifilter I/O callbacks or supports two-way port messaging.

`fltmc load` → `FilterLoad` → FltMgr (`0x88004`) → `FltLoadFilter` → `ZwLoadDriver` → `DriverEntry`.
`FltRegisterFilter` publishes the filter in frame 0. Call `FltStartFiltering` once to allow volume offers.
Attachment must pass `InstanceSetup` if supplied. Start can succeed with **zero instances**.

On [Windows](Analysis/KernelReference.md), forwarded I/O runs pre-callbacks from higher to lower altitude
and post-callbacks in reverse. Here `FltRegisterFilter` rejects active operation tables (`STATUS_NOT_SUPPORTED`),
including PassThrough's CREATE entry. The manager forwards CREATE directly; its internal synchronous READ
and SET (Basic/EOF) paths have no minifilter subscribers.

`FltGetFileNameInformation`, `FltGetFileNameInformationUnsafe`, `FltGetDestinationFileNameInformation`,
{open_stubs}`FltRequestOperationStatusCallback` (`@145`) and `FltSendMessage` return
`STATUS_NOT_IMPLEMENTED`. FltLib send/get/reply return `E_NOTIMPL`. `FltParseFileName` only splits supplied
UTF-16 text. No name objects are produced; `FltReleaseFileNameInformation` (`@23`) is a no-op.
The kernel lacks exports required by the original ClawSandbox, including `PsSetCreateProcessNotifyRoutineEx` and `ExAllocatePool2`.

**AutoBoost FIXME:** Ex push locks have no holder tracking or priority floor.
Acquire a nonpaged `ERESOURCE` in shared or exclusive mode at or below `APC_LEVEL`; release on the same thread.
`FltAllocatePoolAlignedWithTag` accepts only `PagedPool` and `PagedPoolCacheAligned` (≤ `APC_LEVEL`),
or `NonPagedPool` and `NonPagedPoolCacheAligned` (≤ `DISPATCH_LEVEL`). Free once with the same live instance and tag.
See [registration (2.00/2.03) and Windows comparisons](Analysis/DeliveryAcceptance.md).

## Build and check

- **Normal Git checkout:** check the series with `python -IB Build/IntegrateFilterManager.py verify`.
- **[External overlay](Development/STATUS.md):** run `inspect pin` from the package, `List` → `Apply` → `Apply`
  in the receiving checkout, then `inspect target` from the package.

Install the [MSVC prerequisites](../../../../../Docs/Building.md). Run the included wrapper in `cmd.exe` at the checkout root:

```bat
Configure.cmd x64 Debug --native-fat
Build.cmd x64 Debug -OEM=Kundows
MakeISO.cmd x64 Debug
```

`--native-fat` sets `FLTMGR_NATIVE_FAT_VOLUME=ON` on Configure only (x64 or Win32).
Omitting it selects the default **OFF**, even when reconfiguring a cached ON build.
Use the kernel, FastFAT, FltMgr, private headers and import libraries from the same tree and configuration.

Check the [OEM](../../../../../Docs/OEM.md) defaults: editable `\\Kundows` at Setup and the desktop watermark.
**Layer 70, R4B (MSVC x64 Debug, Native ON).** The plain `/FASTDETECT` run completed GUI Setup and ended at the boot menu on restart.
A separate VM used the default `Kundows (Debug)` entry, reached the desktop and shut down cleanly.
Run [two-volume checks](Analysis/DeliveryAcceptance.md#layer-70--two-volume-checks) on a fresh guest copy with a FAT32 system volume and a FAT16 data volume.

Mount the volume first. Native ON scans only at FltMgr entry and on starts that allow automatic attachment.
It requires a local fixed, non-hotplug MBR/GPT partition (SCSI/ATA/SAS/SATA), a current VPB, a successful
root open and an unshared FastFAT stack. There is no continuous scan or first-CREATE guarantee.

To attach or start with instance callbacks, use ON and one default instance subkey with DWORD `Flags`
(`1` blocks automatic attachment, `2` blocks manual attachment). With OFF, NullFilter can register but
its QueryTeardown callback prevents Start. With ON, its original INF (`Flags=1`) permits only manual attachment.

## System `fltmc`

**Layer {usage_layer} usage.** For later packages, follow the [reviews for each added layer](Development/ReviewIndex.md).
When switching packages, use the new build's `fltmc.exe` with its matching `fltlib.dll` and `fltmgr.sys`.

Start FltMgr on demand with `sc.exe start FltMgr` if stopped. For load, unload, attach and detach,
the CLI tries to enable an existing `SeLoadDriverPrivilege`. Even TRUE with `ERROR_NOT_ALL_ASSIGNED` stops the request.
FltLib waits for completion without adjusting privileges. FltMgr checks the caller independently.

1. Load an installed filter by short name: `fltmc load Service`. Check `fltmc filters` (the default view).
2. Run `fltmc volumes` and `fltmc instances [-f Filter | -v Volume]` to check for automatic attachment.
3. Where permitted, use `fltmc attach Filter Volume [-i Instance] [-a Altitude]` on a published volume.
   At layer 70, FltMgr uses the configured default name for `-a` without `-i`. Save the returned name.
   If name validation or output fails after attachment, list instances; **do not retry**.
4. Pass that name to `fltmc detach Filter Volume [Instance]` (quote names with spaces).
   Omitting it selects the highest match. QueryTeardown must allow the detach.
5. `fltmc unload Service` → `FilterUnload` → `FltUnloadFilter` → `IopUnloadDemandFsDriver`.
   Check `fltmc filters` and query by name with `FilterCreate` (`0x801F0013` if absent).

Optional unload requires a demand-start file system driver without devices or `AddDevice`. Its callback
must accept and call `FltUnregisterFilter`, which waits for references but does not unload the image.

- **Lists.** `0x80070103` on the final FindFirst prints an empty-list message; on FindNext it ends the list
  silently. A missing filter or volume in an instance query is an error.
- **Output.** {output}
- **Exit codes.** {exit_codes}

## Reproduce

See the [maintenance notes](Development/STATUS.md) and [review index](Development/ReviewIndex.md).
Use separate checkouts for [RC2](README-S.md#reproduce-the-historical-rc2-receipt) and the [eleven-layer series](README-S.md#reproduce).
{option}
## Source identity

ReactOS tree **`{rows[-1]['after_tree']}`**.
Kundows S `{S}`, ReactOS pin `{PIN}`.
For i386/amd64 the [single Series](../../Series.tsv) selects 18 rows through 005 and
[one aggregate from 010](010-NativeDevelopment.patch). Never apply the archived diffs separately.
The [source ledger](Development/layers.json) records layer order, hashes and tree boundaries.

| Input | SHA-256 |
| --- | --- |
| Series | `{sha(files[SERIES])}` |
| Aggregate | `{sha(files[PATCHES + TAIL])}` |
| Layer lock | `{sha(files[LOCK])}` |

[Scope, attribution, verification and updates](Development/STATUS.md) ·
[Kundows MIT](Development/licenses/Kundows-MIT.txt) · [ReactOS COPYING](Development/licenses/ReactOS-COPYING).
Original notices apply, including Ged Murphy and Copyright 2023 Ratin Gao
([unmerged PR #5100](https://github.com/reactos/reactos/pull/5100), GPL-2.0-or-later).
"""
    return text.encode()


def documentation(repo, rows, files):
    topic = PATCHES + FM
    index, page, checklist = "Docs/README.md", topic + "README.md", topic + "Analysis/DeliveryAcceptance.md"
    notes = git(repo, "ls-tree", "-r", "--name-only", S, "--", topic + "Analysis/").decode().splitlines()
    original = blobs(repo, S, [index, page] + [p for p in notes if p.endswith(".md")])
    entry = f"Filter Manager: [scope, usage and status](../{page}) · [delivery checklist](../{checklist}) · "
    files[index] = original.pop(index).replace(b"Filter Manager: ", entry.encode(), 1)
    files[page] = overview(rows, files)
    files.update(source_files([checklist]))

    # Keep the historical page at the same depth. Redirect patch links to the byte-identical S layers.
    history = topic + "README-S.md"
    heading, body = original.pop(page).split(b"\n\n", 1)
    banner = (f"> Historical snapshot: use Kundows `{S}` **without the overlay** for the eleven-layer "
              "commands below. See [development scope](README.md) for the current series.")
    original[history] = b"\n\n".join((heading, banner.encode(), body.replace(
        b"[ordered series](../../Series.tsv)", b"original `Series.tsv` at S")))
    links = {}
    for r in rows[18:28]:
        name = r["origin"].rsplit("/", 1)[1]
        links[name] = f"Development/Layers/{r['order']:03}-{Path(name).stem}.diff"
    layer = query_layer(rows)
    for path, data in original.items():
        prefix = "" if path == history else "../"
        data = data.replace(b"](../README.md)", b"](../README-S.md)")
        for name, target in links.items():
            data = data.replace(f"]({prefix}{name})".encode(), f"]({prefix}{target})".encode())
        if layer >= 71 and path == topic + "Analysis/Aggregate.md":
            heading, body = data.split(b"\n\n", 1)
            banner = (b"> **Historical scope.** The 060 patch (layer 25) added Basic enumeration but not Standard, "
                      b"so `fltmc filters` fell back to Full and listed only minifilters. [Layer 071](../README.md) "
                      b"adds Standard for enumeration and named minifilter queries, so `fltmc filters` can also "
                      b"list legacy filters.")
            data = b"\n\n".join((heading, banner, body))
        if layer >= 71 and path == topic + "Analysis/Management.md":
            old = (b"Name comparison\n"
                   b"uses `RtlUpcaseUnicodeChar` (allowed through `APC_LEVEL`); the WDK specifies\n"
                   b"`PASSIVE_LEVEL` for `RtlEqualUnicodeString`.")
            new = (b"The 030 patch (layer 22)\n"
                   b"incorrectly assumed that `FltGetFilterFromName` could compare names with\n"
                   b"`RtlUpcaseUnicodeChar` at `APC_LEVEL`. WDK 26100 and the project headers\n"
                   b"require `PASSIVE_LEVEL` for both `RtlUpcaseUnicodeChar` and\n"
                   b"`RtlEqualUnicodeString` (see the [layer reviews](../Development/ReviewIndex.md)).")
            need(data.count(old) == 1, f"unexpected S name comparison: {path}")
            data = data.replace(old, new)
        if path == history or data != original[path]:
            files[path] = data

    text = """# Reviewed layers after 50

Use this index for local copies. Review texts are sealed external originals through layer 70: their relative
links refer to the authors' original folders. Match a patch or earlier review by its original
name below. Manifests, probes and logs cited there are external unless listed here.
Marked portable copies identify the original review and `layer.json` by SHA-256. They imply no new approval or retest.
Read each scope at its result tree; later entries may revise earlier limits.
The [ledger](layers.json) binds patch and review SHA-256, predecessor and result;
[maintenance notes](STATUS.md) cover the earlier layers.
"""
    if layer >= 74:
        text += ("\nLayer 074 supplies the `fltmgrint.h` modification notice and date missing from layer 071 "
                 "(both changes were made on 2026-12-21). Do not distribute layers 071–073 separately.\n")
    if layer >= 90:
        text += ("\nLayer 090 supplies the missing modification notices for `Misc.c` (layer 087) and "
                 "`fltmc.cpp` (layer 089). Both credit Kundows contributors and are dated 2026-12-22.\n")
    if layer >= 87:
        text += "\nDo not distribute layers 087–089 separately.\n"
    for r in rows[50:]:
        text += (f"\n- {r['order']}: [{r['origin']}]({r['file']}) · [{r['review']}]({r['review_file']}) "
                 f"→ `{r['after_tree']}`. {r['scope']} — {r['credit']}.\n")
    files[DEV + "ReviewIndex.md"] = text.encode()


def manifest(files):
    return "".join(f"{sha(data)}  {p}\n" for p, data in sorted(files.items())).encode()


def verify(repo, work, additions, check_saved):
    files, rows, originals, selected, optional = sources(repo, additions)
    db = work / "db"
    database(db, Path(text(repo / SOURCE, "rev-parse", "--path-format=absolute", "--git-path", "objects")), True)
    files[PATCHES + TAIL] = aggregate(db, rows, originals)
    documentation(repo, rows, files)
    if check_saved:
        # Exercise the delivered product paths, including all three unselected S inputs.
        saved = source_files(files)
        for p, expected in files.items():
            need(sha(saved[p]) == sha(expected), f"digest mismatch: {ROOT / p}")
        files = saved
        if ROOT.name == "Overlay":
            need({p.relative_to(ROOT).as_posix() for p in ROOT.rglob("*") if p.is_file()} == files.keys(),
                 "unexpected overlay inventory")
    paths, tracked, aux = projection(db, originals + [files[PATCHES + n] for n in optional + [TAIL]])
    tip = rows[-1]["after_tree"]
    reference = Slice(work / "reference", db, paths, tracked)
    pin = raw(reference.observe(PIN_TREE))
    for patch in originals:
        apply(reference.src, patch)
    target = raw(reference.observe(tip))
    credits = notices(target)
    arms = {}
    for arch in ("i386", "amd64"):
        lane = Slice(work / arch, db, paths, tracked)
        arms[arch] = formal(lane, arch, files, selected, rows, pin, target)
    net = changed(db, PIN_TREE, tip)
    need(net <= paths, "incomplete projection")
    report = {
        "scope": "development source only; no product build, release or runtime qualification",
        "S": S, "S_series_sha256": S_SERIES, "loader_blob": LOADER_BLOB, "loader_sha256": sha(files[LOADER]),
        "pin": PIN, "pin_tree": PIN_TREE, "target_tree": tip, "git": text(db, "--version"),
        "originals": {"lock_sha256": sha(files[LOCK]), "ordered_cached_forward_and_reverse_each": len(rows),
                      "physical_forward": len(rows)},
        "series_sha256": sha(files[SERIES]), "selected": selected, "preserved_not_selected": optional,
        "aggregate": {"file": PATCHES + TAIL, "before": CUT, "after": tip, "layers": [19, len(rows)],
                      "sha256": sha(files[PATCHES + TAIL]), "paths": len(changed(db, CUT, tip))},
        "projection": {"paths": len(paths), "auxiliary": sorted(aux), "net_from_pin": len(net),
                       "target_files": len(target), "target_bytes": sum(map(len, target.values())),
                       "pin_sha256": {p: sha(pin[p]) for p in sorted(pin)},
                       "target_sha256": {p: sha(target[p]) for p in sorted(target)}},
        "target_git_files": identities(db, tip, net), "checked_notices": credits,
        "actual_loader": arms, "overlay_manifest_sha256": sha(manifest(files)),
    }
    return files, report


def check_checkout(root, covered):
    """Compare uncovered tracked files to Git's checkout bytes, independently of cached stat data."""
    candidates = []
    for row in git(root, "ls-files", "--stage", "-t", "-z").split(b"\0")[:-1]:
        fields, path = row.split(b"\t", 1)
        tag, mode, oid, stage = fields.split()
        name = path.decode()
        if name in covered or (mode == b"160000" and name == SOURCE):
            continue
        if tag == b"S" and not os.path.lexists(root / name):  # Unmaterialized sparse entry.
            continue
        need(stage == b"0" and mode in (b"100644", b"100755"), f"unexpected index entry: {name}")
        candidates.append((oid + b" " + path + b"\0", name))

    # The index already matches HEAD. Batch by blob ID plus the path for attribute lookup.
    # cat-file reports the *unfiltered* size: match each echoed request, file and terminator
    # directly, including embedded NULs, and require the entire response to match.
    config = checkout_config(root)
    for start in range(0, len(candidates), 1024):
        batch = candidates[start:start + 1024]
        stream = io.BytesIO(git(root, *config, "cat-file", "--filters", "--buffer", "-Z",
                                "--batch=%(objectname) %(rest)", data=b"".join(q for q, _ in batch)))
        for request, name in batch:
            data = regular(root / name).read_bytes()
            need(stream.read(len(request)) == request and stream.read(len(data)) == data
                 and stream.read(1) == b"\0", f"unexpected checkout bytes: {root / name}")
        need(not stream.read(1), f"extra checkout bytes: {root}")


def inspect(repo, state):
    """Read-only receiving check, run from the package against a separate S checkout before building."""
    need(ROOT.name == "Overlay" and ROOT != repo, "run inspect from the external package")
    src = repo / SOURCE
    for root, commit in ((repo, S), (src, PIN)):
        need(Path(text(root, "rev-parse", "--show-toplevel")) == root and
             text(root, "rev-parse", "HEAD") == commit, f"expected {root} at {commit}")
        git(root, "diff-index", "--cached", "--quiet", commit, "--")
    sums = {p: h for h, p in (line.split("  ", 1) for line in (ROOT.parent / "SHA256SUMS").read_text().splitlines())}
    report = json.loads(read(ROOT.parent / "report.json", sums["report.json"]))
    overlay = {}
    for p, h in sums.items():
        if p.startswith("Overlay/"):
            name = p.removeprefix("Overlay/")
            need(not Path(name).anchor and ".." not in Path(name).parts, name)
            overlay[name] = read(regular(repo / name), h)
    need(sha(manifest(overlay)) == report["overlay_manifest_sha256"], "wrong receiving overlay")

    check_checkout(repo, overlay)
    outer = relpaths(git(repo, "ls-files", "--others", "--exclude-standard", "-z"))
    need(outer <= overlay.keys(), f"unexpected Kundows edits: {sorted(outer - overlay.keys())[:3]}")
    pin = report["projection"]["pin_sha256"]
    expected = report["projection"][state + "_sha256"]
    for p, h in expected.items():
        read(regular(src / p), h)
    check_checkout(src, expected)
    others = relpaths(git(src, "ls-files", "--others", "-z"))
    need(others == expected.keys() - pin.keys(), "unexpected ReactOS edits")
    need(others == relpaths(git(src, "ls-files", "--others", "--exclude-standard", "-z")), "ignored OEM input")
    print("PASS receiving checkout:", state, report["pin_tree" if state == "pin" else "target_tree"])


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--repo", type=Path, default=Path.cwd(), help="Kundows Git object source (default: cwd)")
    cli.add_argument("--scratch", type=Path, default=Path(os.environ["LOCALAPPDATA"]) / "Temp/opencode")
    commands = cli.add_subparsers(dest="command", required=True)
    commands.add_parser("verify", help="recompute and exercise the delivered overlay without writing it")
    check = commands.add_parser("inspect", help="check a separate overlaid S checkout specified by --repo")
    check.add_argument("state", choices=("pin", "target"))
    pack = commands.add_parser("pack", help="create a new verified package, optionally extending the source ledger")
    pack.add_argument("dest", type=Path)
    pack.add_argument("admissions", type=Path, nargs="*")
    args = cli.parse_args()
    if args.command == "inspect":
        inspect(args.repo.resolve(), args.state)
        return
    saved = args.command == "verify"
    if not saved:
        need(not args.dest.exists(), "destination must be new")
    with tempfile.TemporaryDirectory(dir=args.scratch.resolve(), prefix="fm-r2-") as scratch:
        ENV.update(TMP=scratch, TEMP=scratch)
        files, report = verify(args.repo.resolve(), Path(scratch), [] if saved else args.admissions, saved)
    package = {"Overlay/" + n: data for n, data in files.items()}
    package["report.json"] = encode(report)
    if saved:
        sums = ROOT.parent / "SHA256SUMS"
        if ROOT.name == "Overlay" and sums.exists():
            original = json.loads((ROOT.parent / "report.json").read_bytes())
            need(dict(report, git=original["git"]) == original, "receipt mismatch")
            package["report.json"] = encode(original)
            need(manifest(package) == sums.read_bytes(), "package digest mismatch")
    else:
        args.dest.mkdir()
        for name, data in package.items():
            put(args.dest / name, data)
        put(args.dest / "SHA256SUMS", manifest(package))
    print(f"PASS {report['target_tree']}: i386/amd64 List/Apply/Apply; identical bytes, zero reapply; reversed to pin")
    print("Overlay manifest SHA-256:", report["overlay_manifest_sha256"])


if __name__ == "__main__":
    main()
