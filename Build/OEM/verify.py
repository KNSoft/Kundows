# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Inspect the actual x86/x64 BootCD, including its CAB, not the build directory."""
import argparse
from contextlib import closing
import hashlib
import io
import struct
import subprocess
import tempfile
from pathlib import Path
import pefile
import pycdlib
from Registry import Registry
from assets import mapping
from stage import ROOT, read_pack


def need(condition, message):
    if not condition:
        raise ValueError(message)


def container(path, arch):
    system = "/reactos/system32/"
    owners = {
        "dll/branding/rosbrand/": "rosbrand.dll", "ntoskrnl/": "ntoskrnl.exe",
        "base/setup/welcome/": "/setup.exe", "base/setup/reactos/": f"/{arch}/reactos.exe",
        "dll/win32/syssetup/": "syssetup.dll", "base/shell/progman/": "progman.exe",
        "base/system/logonui/": "logonui.exe", "dll/win32/msgina/": "msgina.dll",
        "dll/win32/shell32/": "shell32.dll", "base/system/userinit/": "userinit.exe",
        "dll/cpl/sysdm/": "sysdm.cpl", "base/shell/explorer/": "/reactos/explorer.exe",
        "dll/win32/browseui/": "browseui.dll", "win32ss/user/user32/": "user32.dll",
        "base/applications/screensavers/logon/": "logon.scr", "base/applications/osk/": "osk.exe",
        "dll/win32/cards/": "cards.dll",
    }
    if path.startswith("media/themes/"):
        theme = path.split("/")[2]
        return f"/reactos/Resources/Themes/{theme}/{theme.lower()}.msstyles"
    owner = next(v for k,v in owners.items() if path.startswith(k))
    return owner if owner.startswith("/") else system+owner


def pieces(name, data):
    if name.endswith(".bmp"):
        if int.from_bytes(data[30:34],"little")==3:
            # MS rc.exe repeats the three BI_BITFIELDS masks between the
            # V4/V5 DIB header and the unchanged pixels when embedding a BMP.
            offset=int.from_bytes(data[10:14],"little")
            return [data[14:offset],data[offset:]]
        return [data[14:]]  # RT_BITMAP contains the DIB, without BITMAPFILEHEADER
    if name.endswith(".ico"):
        result = []
        for i in range(int.from_bytes(data[4:6],"little")):
            size,offset = struct.unpack_from("<II",data,14+i*16)
            result.append(data[offset:offset+size])
        return result
    return [data]


def check(image, pack_id, arch):
    pack, meta = read_pack(pack_id)
    name=meta["name"]
    upstream=ROOT/"Upstream/ReactOS/Source"
    with closing(pycdlib.PyCdlib()) as iso:
        iso.open(str(image))
        def get(path):
            f=io.BytesIO()
            iso.get_file_from_iso_fp(f,iso_path=path)
            return f.getvalue()
        need(iso.pvd.volume_identifier.rstrip()==meta["volume"].encode(),"Volume ID")
        need(iso.pvd.publisher_identifier.text.rstrip()==meta["publisher"].encode(),"Publisher")
        need(iso.eltorito_boot_catalog and iso.eltorito_boot_catalog.sections,"BIOS and EFI boot entries")
        ini=get("/freeldr.ini").decode("ascii")
        for s in [f"TitleText={name} Boot Media",f'Setup="{name} Setup (Text Mode)"',"BootType=ReactOSSetup",r"SystemPath=\reactos"]:
            need(s in ini,s)
        need("based on ReactOS" in get("/readme.txt").decode("utf-8"),"Derivative notice")
        for n in ("COPYING","COPYING.ARM","COPYING3","COPYING.LIB","COPYING3.LIB","CREDITS"):
            need(get("/licenses/"+n)==(upstream/n).read_bytes(),n)
        need(get("/licenses/UPSTREAM.txt")== (upstream/"boot/bootdata/readme.txt").read_bytes(),"upstream README")
        need(b"ntoskrnl/inbv/resources/logo.bmp" in get("/licenses/OEM-CHANGES.txt"),"dated modification list")
        get("/Users/Public/Desktop/Install "+name+".lnk")
        pe_files={}
        lautus=[]
        for asset, paths in mapping().items():
            data=(pack/"Assets"/asset).read_bytes()
            if asset=="disc.ico":
                need(get("/icon.ico")==data,asset)
                continue
            for path in paths:
                module=container(path,arch)
                if module not in pe_files:
                    pe_files[module]=get(module)
                present=all(part in pe_files[module] for part in pieces(asset,data))
                if asset.startswith("start-lautus."):
                    lautus.append(present)  # mutually exclusive USE_PNG_IMAGES branches
                else:
                    need(present,f"{asset}: resource not present in {module}")
        need(any(lautus),"Lautus start button: neither branded resource is present")
        brand=get("/reactos/system32/rosbrand.dll")
        pe=pefile.PE(data=brand)
        version=pe.FileInfo[0][0].StringTable[0].entries
        need(version[b"ProductName"]==(name+" Operating System").encode(),"PE ProductName")
        need(version[b"CompanyName"]==meta["publisher"].encode(),"PE CompanyName")
        need(b"ReactOS Project" in version[b"LegalCopyright"],"PE LegalCopyright")
        pe.close()
        for filename in ("ntoskrnl.exe","ntdll.dll"):
            pe=pefile.PE(data=get("/reactos/system32/"+filename))
            core=pe.FileInfo[0][0].StringTable[0].entries
            need(b"ReactOS" in core[b"CompanyName"],filename+" installer vendor-detection contract")
            pe.close()
        hive=Registry.Registry(io.BytesIO(get("/reactos/system32/config/software")))
        need(hive.open(r"Microsoft\Windows NT\CurrentVersion").value("ProductName").value()==name,"SOFTWARE ProductName")
        need((name+" Setup").encode("utf-16-le") in pe_files["/reactos/system32/syssetup.dll"],"graphical setup text")
        need(("Welcome to "+name+" Setup").encode("ascii") in get(f"/{arch}/system32/smss.exe"),"text setup welcome")
        loader_setup=get(f"/{arch}/system32/setuplib.dll")
        for value in ('"'+name+' (Debug)"',"ReactOS_Debug"):
            need(value.encode("utf-16-le") in loader_setup,"installed FreeLdr caption/key: "+value)
        need((name+" Version %S").encode("utf-16-le") in get("/reactos/system32/win32k.sys"),"desktop watermark")
        with tempfile.TemporaryDirectory() as tmp:
            cab=Path(tmp)/"reactos.cab"
            cab.write_bytes(get(f"/{arch}/reactos.cab"))
            subprocess.run(["expand.exe","-F:rosbrand.dll",str(cab),tmp],check=True,stdout=subprocess.DEVNULL)
            dll=next(Path(tmp).rglob("rosbrand.dll"))
            need(dll.read_bytes()==brand,"installer CAB does not match Live system")
    print(f"{image}: verified {len(mapping())-1} active assets, setup/CAB, hive, notices and boot contracts")
    print("SHA-256:",hashlib.sha256(image.read_bytes()).hexdigest().upper())


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image",type=Path)
    parser.add_argument("pack")
    parser.add_argument("--arch",choices=("amd64","i386"),default="amd64")
    args=parser.parse_args()
    check(args.image,args.pack,args.arch)
