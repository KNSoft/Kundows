# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Report remaining ReactOS strings in the menus, dialogs and string tables on an ISO."""
import argparse
import hashlib
import io
import re
import struct
import subprocess
import tempfile
from contextlib import closing
from pathlib import Path
import pefile
import pycdlib


def ui_strings(kind,data,block):
    if kind==6:
        offset=0
        for i in range(16):
            n=2*struct.unpack_from("<H",data,offset)[0]
            yield str((block-1)*16+i),data[offset+2:offset+2+n].decode("utf-16-le","replace")
            offset+=2+n
    elif kind==11:
        for block_index in range(struct.unpack_from("<I",data)[0]):
            low,high,offset=struct.unpack_from("<III",data,4+12*block_index)
            for index in range(low,high+1):
                size,flags=struct.unpack_from("<HH",data,offset)
                if size<4 or offset+size>len(data):
                    raise ValueError("Invalid message resource entry")
                value=data[offset+4:offset+size]
                yield hex(index),value.decode("utf-16-le" if flags&1 else "latin1","replace").rstrip("\0")
                offset+=size
    else:
        # UI templates are word-aligned and titles/captions zero terminated.
        text=data[:len(data)//2*2].decode("utf-16-le","surrogatepass")
        for s in text.split("\0"):
            if "reactos" in s.lower():
                # For a predefined window class the preceding ordinal is
                # 0xffff, <class>. Strip the final class and binary prefix.
                if kind==5 and "\uffff" in s:
                    s=s.rsplit("\uffff",1)[1]
                    if s and 0x80<=ord(s[0])<=0x85:
                        s=s[1:]
                yield str(block),s


def classify(module,kind,ident,s):
    if (kind==11 and module.lower() in ("ntoskrnl.exe","ntkrnlmp.exe","ntkrnlpa.exe","ntkrpamp.exe")
            and ident=="0x4000009f" and "GNU General Public License" in s):
        return "kernel license and warranty notice"
    if any(fragment in s.lower() for fragment in ("copyright","(c)","©","gpl","reactos team","@reactos.")):
        return "legal/credit"
    if ident in CREDIT_IDS.get(module.lower(),{}).get(kind,()):
        return "upstream credit page"
    if module.lower()=="shell32.dll" and kind==5 and ident=="2" and re.search(
            r"equipo|équipe|ekipi|takımı|taldea|команда|echipa|tim reactos|צוות|gruppen",s,re.I):
        return "copyright holder"
    if kind==6 and ident=="1040" and module.lower() in ("setup.exe","welcome.exe") and s.lower()=="reactos.exe":
        return "setup executable name"
    if kind==6 and ident=="109" and module.lower()=="sndrec32.exe" and s=="REACTOS_SNDREC32":
        return "window class (LoadString)"
    if kind==6 and ident=="10003" and module.lower()=="openglcfg.cpl":
        return "renderer identifier"
    if module.endswith(".msstyles") and kind==6 and ident in ("5002","5003","5004","5005","5006"):
        return "theme author metadata"
    return "review"


CREDIT_IDS = {
    "shell32.dll":{5:("3",)},  # IDD_ABOUT_AUTHORS
    "syssetup.dll":{5:("1010",),6:("3011",)},  # acknowledgements page/subtitle
    "cmd.exe":{6:("704",)},  # VER /C
    "chkdsk.exe":{6:("103",)},  # original port credit
}


PE_SUFFIXES=(".dll",".exe",".cpl",".sys",".scr",".msstyles",".acm",".ocx",".drv",".efi")


def inspect(path,data,rows):
    if b"reactos" not in data.lower() and not re.search(b"r\0e\0a\0c\0t\0o\0s\0",data,re.I):
        return 0
    try:
        pe=pefile.PE(data=data,fast_load=True)
    except pefile.PEFormatError:
        return 0  # DOS/NE binaries have no PE resource directory
    checked=0
    with closing(pe):
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_RESOURCE"]])
        for typ in getattr(getattr(pe,"DIRECTORY_ENTRY_RESOURCE",None),"entries",[]):
            if typ.id not in (4,5,6,11):
                continue
            for item in typ.directory.entries:
                block=item.id if item.id is not None else str(item.name)
                for lang in item.directory.entries:
                    checked+=1
                    entry=lang.data.struct
                    payload=pe.get_data(entry.OffsetToData,entry.Size)
                    for ident,s in ui_strings(typ.id,payload,block):
                        if "reactos" in s.lower():
                            reason=classify(path.rsplit("/",1)[-1],typ.id,ident,s)
                            rows.append((reason,path,str(typ.id),ident,hex(lang.id)," ".join(s.split())))
    return checked


def audit(image,report):
    rows,seen=[],set()
    checked=cab_files=0
    with closing(pycdlib.PyCdlib()) as iso, tempfile.TemporaryDirectory() as tmp:
        iso.open(str(image))
        root=Path(tmp)
        cabs=[]
        for directory,dirs,files in iso.walk(iso_path="/"):
            for name in files:
                path=directory.rstrip("/")+"/"+name
                if name.lower()=="reactos.cab":
                    cabs.append(path)
                elif name.lower().endswith(PE_SUFFIXES):
                    buf=io.BytesIO()
                    iso.get_file_from_iso_fp(buf,iso_path=path)
                    data=buf.getvalue()
                    seen.add(hashlib.sha256(data).digest())
                    checked+=inspect(path,data,rows)
        for i,path in enumerate(cabs):
            dest=root/str(i)
            dest.mkdir()
            cab=root/f"{i}.cab"
            with cab.open("wb") as f:
                iso.get_file_from_iso_fp(f,iso_path=path)
            subprocess.run(["expand.exe","-F:*",str(cab),str(dest)],check=True,stdout=subprocess.DEVNULL)
            for item in dest.rglob("*"):
                if item.suffix.lower() in PE_SUFFIXES and item.is_file():
                    cab_files+=1
                    data=item.read_bytes()
                    if hashlib.sha256(data).digest() not in seen:
                        checked+=inspect(path+"!/"+item.relative_to(dest).as_posix(),data,rows)
    with report.open("w",encoding="utf-8",errors="backslashreplace",newline="\n") as f:
        f.write("reason\timage path\tresource type\tresource ID\tlanguage\ttext\n")
        for row in rows:
            f.write("\t".join(row)+"\n")
    count=sum(r[0]=="review" for r in rows)
    print(f"{checked} UI/message resource blocks, {cab_files} CAB modules checked; {len(rows)} remaining strings; {count} require review: {report}")
    return count


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image",type=Path)
    parser.add_argument("report",type=Path)
    args=parser.parse_args()
    raise SystemExit(1 if audit(args.image,args.report) else 0)
