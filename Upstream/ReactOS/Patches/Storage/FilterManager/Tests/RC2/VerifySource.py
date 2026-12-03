"""Verify the default RC2 amd64/i386 series and the already applied ReactOS checkout.
Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT (see ../ReactOSGuest/LICENSE).
"""
import hashlib
import json
import os
from pathlib import Path
import subprocess as sp
import tempfile

HERE = Path(__file__).resolve().parent
PATCHES = HERE.parents[3]
UP = PATCHES.parent / "Source"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    m = json.loads((HERE / "rc2-media.json").read_text(encoding="utf-8"))
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("GIT_")}
    env.update(GIT_OPTIONAL_LOCKS="0", GIT_NO_REPLACE_OBJECTS="1")

    def git(cwd, *args, data=None):
        return sp.check_output(["git", "-C", cwd, *args], input=data, env=env)

    root = Path(git(HERE, "rev-parse", "--show-toplevel").decode().strip())
    prefix = PATCHES.relative_to(root).as_posix() + "/"
    manifest = git(root, "show", "HEAD:" + prefix + "Series.tsv")
    seven = (HERE / "seven-hashes.json").read_bytes()
    if sha(manifest) != m["series_sha256"] or sha(seven) != m["seven_hashes_sha256"]:
        raise ValueError("wrong series or seven-layer receipt")
    selected = [line.split("\t")[1] for line in manifest.decode().splitlines() if line.startswith("All\t")]
    layers = [(n, git(root, "show", "HEAD:" + prefix + n)) for n in selected]
    if ([{"name": n, "sha256": sha(b)} for n, b in layers] != m["series"] or
            [(n, sha(b)) for n, b in layers if n.startswith("Storage/FilterManager/")] != list(json.loads(seven).items())):
        raise ValueError("patch bytes or order differ from the booted series")
    git(root, "diff", "--quiet", "HEAD", "--", "Build/ReactOSSeries.cmd", prefix + "Series.tsv",
        *(prefix + n for n in selected))
    if (git(UP, "rev-parse", "HEAD").decode().strip() != m["pin"] or
            git(root, "rev-parse", "HEAD:Upstream/ReactOS/Source").decode().strip() != m["pin"]):
        raise ValueError("wrong submodule pin")
    objects = git(UP, "rev-parse", "--path-format=absolute", "--git-path", "objects").decode().strip()
    # Patch and compare the entire tree in a disposable object store and index.
    with tempfile.TemporaryDirectory() as tmp:
        git(tmp, "init", "--bare", "-q", "--template=", tmp)
        (Path(tmp) / "objects/info/alternates").write_bytes((Path(objects).as_posix() + "\n").encode())
        def private(*args, data=None):
            return git(UP, "--git-dir=" + tmp, "--work-tree=" + str(UP), *args, data=data)
        private("read-tree", m["pin"])
        for _, patch in layers:
            private("apply", "--cached", "--whitespace=nowarn", "-", data=patch)
        tree = private("write-tree").decode().strip()
        if tree != m["head_tree"]:
            raise ValueError("complete patched tree differs: " + tree)
        for n, row in m["source_blobs"].items():
            oid = private("rev-parse", tree + ":" + n).decode().strip()
            if oid != row["git_blob"] or sha(private("cat-file", "blob", oid)) != row["blob_sha256"]:
                raise ValueError("sealed source blob differs: " + n)
        private("update-index", "--refresh")
        private("diff-files", "--quiet", "--")
        extras = private("ls-files", "--others", "--exclude-standard", "-z")
        if extras:
            raise ValueError("unexpected additional source files; use a clean isolated checkout")
    print(f"PASS {len(layers)} layers, complete checkout {tree}, {len(m['source_blobs'])} sealed source blobs")


if __name__ == "__main__":
    main()
