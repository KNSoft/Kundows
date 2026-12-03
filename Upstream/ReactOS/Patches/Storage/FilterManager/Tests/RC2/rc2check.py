"""Offline only: validate the VM owner's read-only FIRST pull or the guest length transcript."""
import argparse
import json
import re
import sys
from pathlib import Path


def need(c, why):
    if not c:
        raise ValueError(why)


def check(mode, pull, owner_file, manifest):
    m = json.loads(manifest.read_text(encoding="utf-8"))
    o = json.loads(owner_file.read_text(encoding="utf-8-sig"))
    H = m["installation_media"]["sha256"]
    need(o["InstallerSHA256"].lower() == H, "owner is bound to a different installer")
    rid = (pull/"RUNID.TXT").read_text(encoding="ascii").splitlines()
    need(len(rid) == 2 and re.fullmatch("Kundows-FltQA-ROS-[a-f0-9]{12}", rid[0]) and
         rid[0] == o["Name"] and rid[1].lower() == H, "wrong installer or owner in RUNID.TXT")
    need((pull/"FIRST.TXT").read_text(encoding="ascii").strip() == "First desktop inventory; no provider, CLI or kmtest ran.",
         "missing fresh-desktop inventory")
    def txt(n):
        return (pull/n).read_text(encoding="ascii", errors="replace")
    rows = json.loads((pull/"installed.json").read_text(encoding="utf-8-sig"))
    for name, options in m["installed_expected"].items():
        hits = [r for r in rows if r["Path"].lower() == name.lower()]
        need(len(hits)==1 and hits[0]["Present"] and hits[0]["Machine"].lower()=="0x8664" and
             hits[0]["SHA256"].lower() in options, "installed SHA-256/architecture mismatch: "+name)
    if mode == "first":
        need(re.search(r"(?im)^\s*STATE\s*:\s*1\s+STOPPED\s*$",txt("scm.txt")), "manager not initially stopped")
        for key,val in [("Start","3"), ("Type","2")]:
            need(re.search(rf"(?im)^\s*{key}\s+REG_DWORD\s+0x0*{val}\s*$",txt("service.txt")), "unexpected manager "+key)
        need(re.search(r"(?im)^\s*ImagePath\s+REG_(?:EXPAND_)?SZ\s+system32\\drivers\\fltmgr\.sys\s*$",txt("service.txt")),
             "unexpected manager image path")
        need(not any((pull/n).exists() for n in ("pair-log.txt","pair-done.txt","agg-id.txt","un-id.txt","length.txt")),
             "expected initial pull, not a post-test capture")
        print(f"PASS FIRST: {rid[0]}, installer {H}, installed kernel/driver/DLL/CLI and both probes match, demand/STOPPED.")
    else:
        need((pull/"length-id.txt").read_bytes()==(pull/"RUNID.TXT").read_bytes(),"length run identity")
        need(txt("length.rc").strip()=="0" and txt("length-probe.rc").strip() in ("0","2"),"length probe/score exit")
        for n in ("length.txt","pair-focus.txt"):
            text=txt(n)
            ls=text.splitlines()
            need(len(ls)>=3 and ls[0]=="FltUserProbe v2 64-bit scope=filters" and
                 ls[1].startswith("loaded=") and json.loads(ls[1][7:]).casefold()==r"c:\reactos\system32\fltlib.dll",
                 "wrong provider or probe: "+n)
            for call in ["FilterCreate(255 chars) hr=801F0013 handle=invalid","FilterCreate(256 chars) hr=80070057 handle=invalid"]:
                need(ls.count(call)==1, n+": missing/wrong public boundary: "+call)
            need(not any(s.startswith("FAIL ") for s in ls) and re.fullmatch(r"SUMMARY failures=0 incomplete=\d+",ls[-1]),
                 "other failures in "+n)
        need(txt("pair-focus.rc").strip()=="0","two-mini run did not complete")
        print(f"PASS 255/256: {rid[0]}, absent 255 vs invalid 256 on the installed provider, invalid handles.")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode",choices=["first","lengths"])
    p.add_argument("pull",type=Path)
    p.add_argument("owner",type=Path)
    p.add_argument("--manifest",type=Path,default=Path(__file__).resolve().with_name("rc2-media.json"))
    a=p.parse_args()
    try:
        check(a.mode,a.pull,a.owner,a.manifest)
    except (ValueError,OSError,IndexError,KeyError) as e:
        sys.exit("NO PASS: "+str(e))
