"""SPDX-License-Identifier: MIT. Private MSVC Ninja build, matching VS/WDK
prompt. Compile and check a WDK import consumer; execute only a user-mode
source-bound harness. Does not install a service or load either SYS."""
import argparse
import os
from pathlib import Path
import re
import subprocess as sp
import tempfile


def output(*args):
    return sp.check_output(args, text=True, errors="replace")


def need(ok, msg):
    if not ok:
        raise SystemExit(msg)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("build", type=Path)
    p.add_argument("scope", choices=("locks", "sd", "both"))
    p.add_argument("--scratch", type=Path, help="existing private directory for testing a read-only build")
    args = p.parse_args()
    b = args.build.resolve()
    cache = (b / "CMakeCache.txt").read_text(encoding="utf-8")
    arch = re.search(r"^ARCH:\w+=(.*)$", cache, re.M)[1].strip()
    cpu = {"i386": "x86", "amd64": "x64"}.get(arch)
    need(cpu and os.getenv("VSCMD_ARG_TGT_ARCH") == cpu, "Use the matching x86/x64 developer prompt")
    src = Path(re.search(r"^CMAKE_HOME_DIRECTORY:INTERNAL=(.*)$", cache, re.M)[1].strip())
    kit = Path(os.environ["WindowsSdkDir"])
    ver = os.environ["WindowsSDKVersion"].strip("\\/")
    lib = kit / "Lib" / ver / "km" / cpu
    need((lib / "fltmgr.lib").is_file(), f"No matching WDK import library in {lib}")
    here = Path(__file__).resolve().parent
    cmd = next(l for l in output("ninja", "-C", b, "-t", "commands", "fltmgr").splitlines()
               if re.search(r" -c .*[\\/]Object\.c$", l))
    includes = re.findall(r'(?:^|\s)(-I(?:"[^"]+"|\S+))', cmd)
    includes = [i.replace('"', '') for i in includes]
    defines = [d for d in re.findall(r"(?:^|\s)(-D\S+)", cmd)
               if not d.startswith(("-D__RELFILE__", "-DDBG=", "-D__RUNTIME_CHECKS__"))]
    locks = args.scope in ("both", "locks")
    sd = args.scope in ("both", "sd")
    switches = (["/DTEST_LOCKS"] if locks else []) + (["/DTEST_SD"] if sd else [])
    names = set()
    if locks:
        names.update(("FltInitializePushLock", "FltAcquirePushLockShared", "FltAcquirePushLockExclusive",
                      "FltReleasePushLock", "FltDeletePushLock"))
    if sd:
        names.update(("FltBuildDefaultSecurityDescriptor", "FltFreeSecurityDescriptor"))
    module = b / "drivers/filters/fltmgr"
    exports = output("dumpbin", "/nologo", "/exports", module / "fltmgr.sys")
    rows = dict((name, int(n)) for n, name in re.findall(
        r"^[ \t]*(\d+)[ \t]+[0-9A-Fa-f]+[ \t]+[0-9A-Fa-f]{8}[ \t]+(\w+)", exports, re.M))
    need(names <= rows.keys(), f"Missing PE exports: {names - rows.keys()}")
    need(not {"FltReleasePushLockEx", "FltAcquirePushLockSharedEx", "FltAcquirePushLockExclusiveEx"}
         .intersection(rows), "Unexpected auto-boost API in this candidate")
    print("PE exports:", ", ".join(f"{n}@{rows[n]}" for n in sorted(names)), flush=True)

    with tempfile.TemporaryDirectory(prefix="client-ddis-", dir=args.scratch or b) as tmp:
        tmp = Path(tmp)

        def run(*args, **kwargs):
            sp.run(args, cwd=tmp, check=True, **kwargs)

        # WDK header consumer with the pin's public DDI target. Check both
        # independent WDK import thunks and the candidate-generated library.
        cpu_opts = ["/D_AMD64_", "/DAMD64"] if cpu == "x64" else ["/D_X86_", "/Di386", "/Gz"]
        run("cl", "/nologo", "/TC", "/c", "/kernel", "/GS", "/W3", *cpu_opts,
            "/D_WIN32_WINNT=0x0502", "/DNTDDI_VERSION=0x05020100", *switches,
            "/I" + str(kit / "Include" / ver / "km"), here / "Client.c")
        entry = "GsDriverEntry" + ("@8" if cpu == "x86" else "")
        for implib in (lib / "fltmgr.lib", module / "libfltmgr.lib"):
            run("link", "/nologo", "/driver", "/nodefaultlib", "/subsystem:native,5.02",
                "/entry:" + entry, "Client.obj", implib, lib / "ntoskrnl.lib",
                lib / "BufferOverflowK.lib", "/out:Client.sys")
            imports = output("dumpbin", "/nologo", "/imports:fltmgr.sys", tmp / "Client.sys")
            got = set(re.findall(r"^\s*[0-9A-Fa-f]+\s+(Flt\w+)\s*$", imports, re.M))
            need(names == got, f"{implib.name}: expected {sorted(names)}, got {sorted(got)}")
            print(f"PASS WDK client IAT: {implib.name} ({len(got)} names)", flush=True)

        def bind(file, macro, routines, name):
            text = (src / "drivers/filters/fltmgr" / file).read_text(encoding="utf-8")
            bodies = [re.search(r"^#define " + macro + r"\b.*$", text, re.M)[0]]
            for n in routines:
                bodies.append(re.search(r"^(?:VOID|NTSTATUS)\nFLTAPI\n" + n + r"\(.*?^\}", text, re.M | re.S)[0])
            (tmp / name).write_text("\n".join(bodies), encoding="utf-8")

        if sd:
            bind("Misc.c", "FM_TAG_PORT_SD", ("FltBuildDefaultSecurityDescriptor",
                                              "FltFreeSecurityDescriptor"), "descriptor.inc")
        if locks:
            bind("Object.c", "ExpChangePushlock", sorted(n for n in names if "PushLock" in n), "locks.inc")
            executive = (src / "ntoskrnl/ex/pushlock.c").read_text(encoding="utf-8")
            slow = []
            for n in ("ExfWakePushLock", "ExpOptimizePushLockList", "ExfAcquirePushLockExclusive",
                      "ExfAcquirePushLockShared", "ExfReleasePushLock"):
                slow.append(re.search(r"^VOID\nFASTCALL\n" + n + r"\(.*?^\}", executive, re.M | re.S)[0])
            (tmp / "executive.inc").write_text("\n".join(slow), encoding="utf-8")
        run("cl", "/nologo", "/TC", "/c", "/O1", "/W3", *switches, here / "Win.c")
        run("cl", "/nologo", "/TC", "/c", "/O1", "/Oi", "/Gy", "/GS-", "/Zl", "/X", "/W3",
            "/wd4819", "/DDBG=0", *defines, *includes, *switches, "/I.", here / "Host.c")
        run("link", "/nologo", "/opt:ref", "/incremental:no", "Host.obj", "Win.obj",
            "ntdll.lib", "kernel32.lib", "advapi32.lib")
        run(tmp / "Host.exe", timeout=30)


if __name__ == "__main__":
    main()
