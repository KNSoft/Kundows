# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Exercise the A -> B -> no pack -> A transition on patched inputs, without building an OS."""
import codecs
import hashlib
import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import stage
from assets import mapping
from rules import transform

PACK, META = stage.read_pack("Kundows")
UP = stage.ROOT / "Upstream/ReactOS/Source"


class PresentationTests(unittest.TestCase):
    def test_message_body_vs_mc_metadata(self):
        s=("SymbolicName=REACTOS_COPYRIGHT_NOTICE\nLanguage=English\nReactOS is free.\n.\n"
           "SymbolicName=FIRMWARE_CHANGED\nLanguage=English\nReactOS reports date = %2.\n.\n"
           "SymbolicName=LICENSE_ERROR\nLanguage=English\nReactOS cannot verify the license.\n.\n")
        result,_=transform("sdk/include/reactos/mc/errcodes.mc",s,META)
        self.assertIn("ReactOS is free.",result)
        self.assertIn("Kundows reports date = %2.",result)
        self.assertIn("Kundows cannot verify the license.",result)

    def test_resource_encodings(self):
        text='IDS_TITLE "ReactOS 示例"\r\n'
        for bom,encoding in ((b"","utf-16-be"),(b"","utf-16-le"),
                             (codecs.BOM_UTF16_BE,"utf-16-be"),(codecs.BOM_UTF8,"utf-8")):
            data=bom+text.encode(encoding)
            self.assertEqual(stage.decode(data),(bom,encoding,text))
        legacy=b'IDS_TITLE "R\xe9parer ReactOS"\r\n'
        bom,enc,before=stage.decode(legacy)
        after,_=transform("base/setup/reactos/lang/fr-FR.rc",before,META)
        self.assertEqual(bom+after.encode(enc,"surrogateescape"),legacy.replace(b"ReactOS",b"Kundows"))

    def test_switch_and_reset(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            source,tree,state=(root/n for n in ("baseline","solution-inputs","state"))
            source.mkdir()
            run=lambda *args: subprocess.run(["git","-C",str(source),*args],check=True, capture_output=True)
            run("init","-q")
            for paths in mapping().values():
                for path in paths:
                    stage.put(source/path,(UP/path).read_bytes())
            for path in ("boot/bootdata/readme.txt","boot/bootdata/bootcd.ini",
                         "sdk/include/reactos/version.rc","base/setup/lib/bootsup.c"):
                stage.put(source/path,(UP/path).read_bytes())
            run("add","-A")
            # Added by the functional patch series, not a file in upstream HEAD.
            new="dll/win32/test/lang/en-US.rc"
            raw=codecs.BOM_UTF16_LE+('IDS_REACTOS_SETUP "ReactOS Setup %s"\r\n'
                                    '// Copyright ReactOS Project\r\n').encode("utf-16-le")
            stage.put(source/new, raw)
            for pack_id in ("A","B"):
                p=root/"OEM"/pack_id
                shutil.copytree(PACK,p)
                stage.put_json(p/"oem.json",dict(META,name=pack_id,volume="VOLUME_"+pack_id))
            # Even the bitmaps differ between our two packs.
            banner="dll/branding/rosbrand/resources/bmp/brand_banner.bmp"
            p=root/"OEM/B/Assets/banner.bmp"
            bitmap=bytearray(p.read_bytes())
            bitmap[-1]^=255
            p.write_bytes(bitmap)
            snapshot=lambda: {x.relative_to(tree):hashlib.sha256(x.read_bytes()).digest()
                              for x in tree.rglob("*") if x.is_file()}
            with patch.object(stage, "ROOT",root), patch.object(stage,"revision",return_value="test-pin"):
                for pack_id in ("A","B",None,"A"):
                    stage.project(source,tree,state,pack_id)
                    if pack_id:
                        result=(tree/new).read_text(encoding="utf-16")
                        self.assertIn(f'IDS_REACTOS_SETUP "{pack_id} Setup %s"',result)
                        self.assertIn("Copyright ReactOS Project",result)
                        ini=(tree/"boot/bootdata/bootcd.ini").read_text()
                        self.assertIn('BootType=ReactOSSetup',ini)
                        self.assertIn(r'SystemPath=\reactos',ini)
                        self.assertIn('TitleText='+pack_id+' Boot Media',ini)
                        self.assertEqual((tree/banner).read_bytes(),(root/"OEM"/pack_id/"Assets/banner.bmp").read_bytes())
                    else:
                        self.assertEqual((tree/new).read_bytes(),raw)
                        self.assertEqual((tree/banner).read_bytes(),(source/banner).read_bytes())
                    if pack_id=="A":
                        if hasattr(self,"a_snapshot"):
                            self.assertEqual(snapshot(),self.a_snapshot)
                        self.a_snapshot=snapshot()
                (source/new).unlink()
                stage.project(source,tree,state)
                self.assertFalse((tree/new).exists())
                with self.assertRaises(ValueError):
                    stage.read_pack("../B")
                (root/"OEM/A/Assets/boot.bmp").write_bytes(b"not a bitmap")
                with self.assertRaises(ValueError):
                    stage.project(source,tree,state,"A")
            self.assertEqual(run("diff","--stat").stdout,b"")

    def test_credits_in_languages_and_loader_ids(self):
        for f in (UP/"dll/win32/shell32/lang").glob("*.rc"):
            text=stage.decode(f.read_bytes())[2]
            original=text.splitlines()
            branded=transform(f.relative_to(UP).as_posix(),text,META)[0].splitlines()
            for i,s in enumerate(original[:-1]):
                if "LTEXT COPYRIGHT_YEAR" in s:
                    self.assertEqual(original[i+1],branded[i+1],f.name)
        path="base/setup/lib/bootsup.c"
        branded=transform(path,(UP/path).read_text(encoding="utf-8"),META)[0]
        self.assertIn('MAKESTRKEY(L"ReactOS")',branded)
        self.assertIn(r'FriendlyName = L"\"Kundows\""',branded)

    def test_runtime_media_args(self):
        import media
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            cfg=root/"media.json"
            original=root/"bootcd.lst"
            original.write_text("Users/Public/Desktop/Install ReactOS.lnk=C:/upstream/Install ReactOS.lnk\n")
            opts=["-volid","ReactOS","-volset","ReactOS","-publisher","ReactOS Project","-preparer",
                  "ReactOS Project","-eltorito-boot","loader/isoboot.bin","-path-list",str(original)]
            with patch.object(media.subprocess,"call",return_value=0) as call:
                stage.put_json(cfg,{})
                media.main(cfg,"mkisofs",opts[:])
                call.assert_called_with(["mkisofs",*opts])
                stage.put_json(cfg,dict(META,source=str(UP)))
                media.main(cfg,"mkisofs",opts[:])
                args=call.call_args.args[0]
                self.assertEqual(args[args.index("-volid")+1],"KUNDOWS")
                grafts=Path(args[-1]).read_text()
                self.assertIn("Install Kundows.lnk=C:/upstream/Install ReactOS.lnk",grafts)
                self.assertIn("licenses/CREDITS=",grafts)
                self.assertEqual(original.read_text().count("Kundows"),0)

    def test_failed_selection_cannot_publish_previous_build(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            state=root/"build/.oem"
            stage.put_json(state/"built.json",{"pack":"Previous","media":"old"})
            stage.put(state/"configured-stock",b"old fallback")
            with patch.dict(stage.os.environ,kw_up=str(root/"baseline"),kw_src=str(root/"inputs"),
                            kw_out=str(root/"build"),kw_oem="Missing"),patch.object(stage,"ROOT",root):
                with self.assertRaises(FileNotFoundError):
                    stage.main("build")
                with self.assertRaisesRegex(ValueError,"Run Build.cmd"):
                    stage.main("iso")
                self.assertFalse((state/"built.json").exists())


if __name__=="__main__":
    unittest.main()
