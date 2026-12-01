# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Build-time mkisofs adapter. Never edit the generated CMake graft list."""
import json
import subprocess
import sys
from pathlib import Path


def main(state, exe, args):
    pack = json.loads(Path(state).read_text(encoding="utf-8"))
    if pack:
        for flag, key in (("-publisher", "publisher"), ("-preparer", "publisher"),
                          ("-volid", "volume"), ("-volset", "volume")):
            args[args.index(flag) + 1] = pack[key]
        i = args.index("-path-list") + 1
        original = Path(args[i])
        grafts = []
        for line in original.read_text(encoding="utf-8").splitlines():
            dest, sep, source = line.partition("=")
            if dest.endswith(("/Install ReactOS.lnk", "/ReactOS Explorer.lnk")):
                dest = dest.rsplit("/", 1)[0] + "/" + dest.rsplit("/", 1)[1].replace("ReactOS", pack["name"])
            grafts.append(dest + sep + source)
        root = Path(pack["source"])
        for name in ("COPYING", "COPYING.LIB", "COPYING3", "COPYING3.LIB", "COPYING.ARM", "CREDITS"):
            grafts.append(f"licenses/{name}={(root / name).as_posix()}")
        grafts.append("licenses/UPSTREAM.txt=" + (Path(state).parent / "upstream.txt").as_posix())
        grafts.append("licenses/OEM-CHANGES.txt=" + (Path(state).parent / "changes.txt").as_posix())
        # Derive the file from the selected build snapshot, never the pack on
        # disk at MakeISO time. Each image target owns its own graft-list files.
        version_file = original.with_suffix(".version.json")
        version_file.write_bytes((json.dumps(pack["release"], indent=2) + "\n").encode("utf-8"))
        grafts.append("version.json=" + version_file.as_posix())
        branded = original.with_suffix(".oem.lst")
        branded.write_bytes(("\n".join(grafts) + "\n").encode("utf-8"))
        args[i] = str(branded)
    return subprocess.call([exe, *args])


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2], sys.argv[3:]))
