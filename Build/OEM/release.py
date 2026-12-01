# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Resolve release identity at build time and stage its OS-only display consumers."""
import re
import subprocess
import tempfile
from pathlib import Path

UI_PATCH = Path(__file__).with_name("VersionUI.patch")
HEADER = "sdk/include/reactos/oem-release.h"
VERSION_CMAKE = "sdk/include/reactos/version.cmake"


def upstream_info(source):
    sha = subprocess.check_output(["git", "-C", str(source), "rev-parse", "--verify", "HEAD"],
                                  text=True).strip()
    if not re.fullmatch(r"[a-f0-9]{40}|[a-f0-9]{64}", sha):
        raise ValueError("Cannot identify the ReactOS submodule commit")
    # Read the inputs used by this checkout, not an architecture-qualified
    # display string, build date or the most recent tag from git describe.
    text = (source / VERSION_CMAKE).read_text(encoding="utf-8-sig")

    def field(key, values):
        matches = re.findall(rf'^[ \t]*set\([ \t]*KERNEL_VERSION_{key}[ \t]+"?({values})"?[ \t]*\)[ \t]*(?:#.*)?$',
                             text, re.MULTILINE)
        if len(matches) != 1:
            raise ValueError(f"Cannot resolve KERNEL_VERSION_{key} in {VERSION_CMAKE}")
        return matches[0]

    version = ".".join(field(k, "[0-9]+") for k in ("MAJOR", "MINOR", "PATCH_LEVEL"))
    suffix = field("BUILD_TYPE", "[A-Za-z0-9._-]*")
    return {"name": "ReactOS", "version": version + ("-" + suffix if suffix else ""), "commit": sha}


def release_info(pack, source):
    return {"product": {"name": pack["name"], "version": pack["version"]},
            "upstream": upstream_info(source)}


def header(info, arch):
    product, base = info["product"], info["upstream"]
    name, version = product["name"], product["version"]
    # Match upstream's WINARCH spelling using the selected target, not the host.
    target = {"i386": "x86", "amd64": "amd64", "arm64": "arm64"}[arch]
    # Pack and upstream fields are validated ASCII; emit single tokens for
    # the legacy TEXT() / _T() widening macros as well as wide literals.
    return f'''/* Generated OEM display data. Copyright (c) 2026 Kundows contributors.
 * SPDX-License-Identifier: MIT */
#pragma once
#define KW_OEM_VERSION_A "{version}"
#define KW_OEM_TARGET_VERSION_A "{version}-{target}"
#define KW_OEM_NAME_W L"{name}"
#define KW_OEM_LABEL_A "{name} {version}"
#define KW_OEM_LABEL_W L"{name} {version}"
#define KW_OEM_SHORT_COMMIT_W L"{base["commit"][:12]}"
#define KW_OEM_BASE_VERSION_W L"Based on ReactOS {base["version"]}"
#define KW_OEM_BASE_W KW_OEM_BASE_VERSION_W L" (" KW_OEM_SHORT_COMMIT_W L")"
#define KW_OEM_ABOUT_W KW_OEM_NAME_W L"#" KW_OEM_LABEL_W
'''.encode("ascii")


def ui_sources():
    stats = subprocess.check_output(["git", "apply", "--numstat", "-z", str(UI_PATCH)],
                                    cwd=UI_PATCH.parents[2])
    return [row.split(b"\t", 2)[2].decode("ascii") for row in stats.split(b"\0") if row]


def ui_overlay(source):
    # Apply the common, checked-in patch to just its working inputs. This
    # preserves functional patches and local edits; a context conflict fails
    # before writing the projection. No index or worktree in the repo changes.
    paths = ui_sources()
    with tempfile.TemporaryDirectory(prefix="Kundows-VersionUI-") as tmp:
        root = Path(tmp)
        original = {}
        for path in paths:
            raw = (source / path).read_bytes()
            dest = root / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(raw.replace(b"\r\n", b"\n"))
            original[path] = b"\r\n" in raw
        subprocess.run(["git", "-c", "core.autocrlf=false", "apply", str(UI_PATCH)], cwd=root, check=True)
        result = {}
        for path in paths:
            data = (root / path).read_bytes()
            result[path] = data.replace(b"\n", b"\r\n") if original[path] else data
        return result
