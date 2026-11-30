# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Logical pack assets -> upstream resources. Pillow is only used to author packs."""
import struct


def layout(name, data):
    if name.endswith(".bmp") and data[:2] == b"BM" and len(data) >= 54:
        if struct.unpack_from("<I",data,10)[0] >= len(data):
            raise ValueError(f"{name}: missing pixel data")
        return struct.unpack_from("<iiHH",data,18)  # width/height/planes/bpp
    if name.endswith(".png") and data[:8] == b"\x89PNG\r\n\x1a\n" and data[12:16] == b"IHDR":
        return struct.unpack_from(">2I",data,16)
    if name.endswith(".ico") and data[:4] == b"\0\0\1\0":
        frames = []
        for i in range(struct.unpack_from("<H",data,4)[0]):
            w,h,_,_,_,depth,size,offset = struct.unpack_from("<4B2H2I",data,6+16*i)
            if size < 40 or offset+size > len(data):
                raise ValueError(f"{name}: incomplete icon frame")
            frames.append((w,h,depth))
        return sorted(frames)
    raise ValueError(f"Invalid image: {name}")


def mapping():
    m = {
        "banner.bmp": ["dll/branding/rosbrand/resources/bmp/brand_banner.bmp"],
        "banner-line.bmp": ["dll/branding/rosbrand/resources/bmp/brand_bannerline.bmp"],
        "boot.bmp": ["ntoskrnl/inbv/resources/logo.bmp"],
        "disc.ico": ["boot/bootdata/icon.ico"],
        "welcome.bmp": ["base/setup/welcome/res/title.bmp"],
        "welcome.ico": ["base/setup/welcome/res/welcome.ico"],
        "header.bmp": ["base/setup/reactos/res/header.bmp", "dll/win32/syssetup/resources/header.bmp"],
        "setup.ico": ["base/setup/reactos/res/roslogo.ico", "base/shell/progman/res/roslogo.ico"],
        "logon.bmp": ["base/system/logonui/res/123.bmp"],
        "flag.bmp": ["dll/win32/msgina/resources/reactos_flag.bmp", "dll/win32/shell32/res/bitmaps/reactos_flag.bmp"],
        "system.bmp": ["base/system/userinit/res/rosbitmap.bmp", "dll/cpl/sysdm/resources/rosbitmap.bmp"],
        "system-mask.bmp": ["base/system/userinit/res/rosbitmap_mask.bmp", "dll/cpl/sysdm/resources/rosbitmap_mask.bmp"],
        "start.bmp": ["base/shell/explorer/res/bmp/143.bmp"],
        "sidebar.bmp": ["base/shell/explorer/res/bmp/158.bmp"],
        "activity.bmp": [f"dll/win32/browseui/res/{n}.bmp" for n in (240, 241, 242, 245, 246, 247)],
        "system.ico": ["win32ss/user/user32/resources/oic_reactos.ico"],
        "saver.bmp": ["base/applications/screensavers/logon/res/0.bmp"],
        "saver.ico": ["base/applications/screensavers/logon/res/icon_logon.ico"],
        "key.ico": ["base/applications/osk/res/reactos.ico"],
        "card.bmp": ["dll/win32/cards/res/default/Background_1.bmp"],
        "start-lautus.png": ["media/themes/Lautus/lautus.msstyles/bitmaps/NORMAL_STARTBUTTON.png"],
        "start-lautus.bmp": ["media/themes/Lautus/lautus.msstyles/bitmaps/NORMAL_STARTBUTTON.bmp"],
        "start-lunar.bmp": ["media/themes/Lunar/lunar.msstyles/bitmaps/REACTOS_STARTBUTTON.bmp"],
        "start-mizu.bmp": ["media/themes/Mizu/mizu.msstyles/bitmaps/NORMAL_STARTBUTTON.bmp"],
        "start-modern.bmp": [f"media/themes/Modern/modern.msstyles/bitmaps/{s}/{s.upper()}_STARTBUTTON.bmp"
                             for s in ("Dark", "Light")],
    }
    for n in (*range(146, 154), 170, 171):
        m[f"preview-{n}.bmp"] = [f"base/shell/explorer/res/bmp/{n}.bmp"]
    for theme in ("classic", "lautus", "lunar", "mizu"):
        m[f"preview-{theme}.bmp"] = [f"dll/win32/syssetup/resources/thm{theme}.bmp"]
    return m
