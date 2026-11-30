# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Author the required icon, raster, mask, sprite and preview variants from Avatar.png."""
import argparse
import math
import struct
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageOps
from assets import layout, mapping
from stage import ROOT, read_pack

NAVY, WHITE = "#172b46", "#f5f8ff"


def label(d, xy, text, size, color=WHITE, anchor="mm"):
    d.text(xy, text, fill=color, font=ImageFont.load_default(size=size), anchor=anchor)


def boot_bmp(img, original):
    # BootVid consumes a bottom-up 4-bpp DIB. Keep the *same* 16 palette entries:
    # the progress bar, copyright and fade sequence share this palette.
    w, h = img.size
    palette = original.getpalette()[:48]
    p = Image.new("P", (1, 1))
    p.putpalette(palette + palette[:3] * 240)
    indexed = img.convert("RGB").quantize(palette=p, dither=Image.Dither.NONE)
    pixels = indexed.tobytes()
    stride = ((w * 4 + 31) // 32) * 4
    buf = bytearray(stride*h)
    for y in range(h):
        for x in range(w):
            buf[(h-1-y)*stride+x//2] |= (pixels[y*w+x] & 15) << (4 if x % 2 == 0 else 0)
    pal = b"".join(bytes((b,g,r,0)) for r,g,b in zip(palette[::3], palette[1::3], palette[2::3]))
    ofs = 14+40+len(pal)
    return (struct.pack("<2sIHHI", b"BM", ofs+len(buf),0,0,ofs)
            + struct.pack("<IiiHHIIiiII",40,w,h,1,4,0,len(buf),0,0,16,16) + pal + buf)


def ico(face, template):
    """Keep every upstream resolution and color depth, including the AND mask."""
    count = struct.unpack_from("<H", template, 4)[0]
    entries, payload = bytearray(), bytearray()
    for i in range(count):
        w,h,_,_,_,bpp = struct.unpack_from("<4B2H",template,6+i*16)
        im = ImageOps.fit(face,(w,h),method=Image.Resampling.LANCZOS)
        im = im.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        alpha = im.getchannel("A").tobytes()
        maskstride = ((w+31)//32)*4
        mask = bytearray(maskstride*h)
        for j,a in enumerate(alpha):
            if a<128:
                y,x=divmod(j,w)
                mask[y*maskstride+x//8] |= 0x80>>(x%8)
        palette = b""
        if bpp==32:
            pixels=im.tobytes("raw","BGRA")
        elif bpp in (4,8):
            indexed=im.convert("RGB").quantize(colors=1<<bpp)
            rgb=bytes(indexed.getpalette()[:3*(1<<bpp)]).ljust(3*(1<<bpp),b"\0")
            palette=b"".join(bytes((b,g,r,0)) for r,g,b in zip(rgb[::3],rgb[1::3],rgb[2::3]))
            stride=((w*bpp+31)//32)*4
            pixels=bytearray(stride*h)
            for j,p in enumerate(indexed.tobytes()):
                y,x=divmod(j,w)
                if bpp==8:
                    pixels[y*stride+x]=p
                else:
                    pixels[y*stride+x//2] |= p << (4 if x%2==0 else 0)
        else:
            raise ValueError(f"Unsupported upstream icon depth: {bpp}")
        dib=struct.pack("<IiiHHIIiiII",40,w,h*2,1,bpp,0,len(pixels),0,0,0,0)+palette+pixels+mask
        entries.extend(struct.pack("<4B2H2I",w,h,16 if bpp==4 else 0,0,1,bpp,len(dib),6+16*count+len(payload)))
        payload.extend(dib)
    return struct.pack("<HHH",0,1,count)+entries+payload


def render(pack_id):
    pack, meta = read_pack(pack_id)
    title = meta["name"]
    face = Image.open(pack / "Avatar.png").convert("RGBA")
    def mark(canvas, x, y, size):
        icon = ImageOps.fit(face, (size, size), method=Image.Resampling.LANCZOS)
        canvas.paste(icon, (x, y), icon)
    out = pack / "Assets"
    out.mkdir(exist_ok=True)
    source = ROOT / "Upstream/ReactOS/Source"
    for key, paths in mapping().items():
        dest = out / key
        original = Image.open(source / paths[0])
        if key in meta.get("customAssets",[]):
            if layout(key,dest.read_bytes()) != layout(key,(source/paths[0]).read_bytes()):
                raise ValueError(f"Invalid custom asset: {dest}")
            continue
        w,h = original.size
        if key.endswith(".ico"):
            dest.write_bytes(ico(face, (source / paths[0]).read_bytes()))
            continue
        canvas = Image.new("RGBA",(w,h),NAVY)
        d = ImageDraw.Draw(canvas)
        if key.startswith("preview-"):
            canvas = original.convert("RGBA")
            d = ImageDraw.Draw(canvas)
            n = key[8:-4]
            if n.isdigit() and int(n)<160:
                # Start-button position is fixed; locked/unlocked changes the
                # position of the task button, not the Start button.
                d.rectangle((4,14,19,26), fill=canvas.getpixel((20,15)))
                mark(canvas,5,14,13)
                if int(n) in (146,147,150,151):
                    x = {146:128,147:145,150:80,151:88}[int(n)]
                    d.rectangle((x,13,x+89,27),fill="#d4d0c8")
                    label(d,(x,20),title+" Explorer",min(10, int(130/(len(title)+2))),"black","lm")
            elif n.isdigit():
                mark(canvas,3,171,8)
                if n=="171":
                    d.rectangle((1,70,10,168), fill=NAVY)
                    mark(canvas,2,157,8)
            else:
                # Preserve each theme's distinct desktop, taskbar and window.
                x,y,size = {"classic":(4,142,18),"lautus":(11,140,21),
                            "lunar":(9,140,20),"mizu":(10,139,23)}[n]
                d.rectangle((x-2,y-1,x+size+2,h-3),fill=canvas.getpixel((1,h-11)))
                mark(canvas,x,y,size)
        elif key.startswith("start-"):
            canvas = original.convert("RGBA")
            d = ImageDraw.Draw(canvas)
            frame = h//3
            for j in range(3):
                y = frame*j
                if key=="start-lautus.png":
                    d.rectangle((0,y,w-1,y+frame-1),fill=(0,0,0,0))
                elif key=="start-lautus.bmp":
                    d.rectangle((0,y,w-1,y+frame-1),fill="#ff00ff")
                else:
                    d.rectangle((3,y+1,w-9,y+frame-2),fill=canvas.getpixel((1,y+frame//2)))
                size = frame-6
                mark(canvas,(w-size)//2-(3 if key=="start-lunar.bmp" else 0),y+3,size)
        elif key=="activity.bmp":
            frame = w
            for j in range(h//frame):
                d.rectangle((0,j*w,w-1,(j+1)*w-1),fill="white")
                size = 16 + round(3*math.cos(2*math.pi*j/(h//frame)))
                mark(canvas,(w-size)//2,j*w+(w-size)//2,size)
        elif key in ("system.bmp","system-mask.bmp"):
            canvas = Image.new("RGBA",(w,h),(0,0,0,0))
            mark(canvas,(w-91)//2,6,91)
            label(ImageDraw.Draw(canvas),(w//2,125),title,32,NAVY)
            if key=="system-mask.bmp":
                canvas = canvas.getchannel("A")
        elif key in ("welcome.bmp","banner.bmp","banner-line.bmp"):
            size = max(1,h*2//3)
            if h>8:
                mark(canvas,14,(h-size)//2,size)
                label(d,(size+30,h//2),title,int(h*.47),anchor="lm")
            else:
                d.rectangle((0,0,w//4,h),fill="#46d8c8")
        elif key=="sidebar.bmp":
            bar = Image.new("RGB",(h,w),NAVY)
            label(ImageDraw.Draw(bar),(10,w//2),title,16,anchor="lm")
            canvas=bar.transpose(Image.Transpose.ROTATE_90)
        elif key in ("boot.bmp","saver.bmp","logon.bmp","card.bmp"):
            d.rectangle((0,0,w,h),fill="black" if key in ("boot.bmp","saver.bmp") else NAVY)
            size = int(min(w*.76,h*.56))
            mark(canvas,(w-size)//2,int(h*.10),size)
            label(d,(w//2,int(h*.81)),title,max(10,min(int(h*.19),int(w/(len(title)*.7)))))
        else:
            canvas = Image.new("RGBA",(w,h),"white" if key=="header.bmp" else (0,0,0,0))
            size = min(w,h)-2
            mark(canvas,(w-size)//2,(h-size)//2,size)
        if key=="boot.bmp":
            dest.write_bytes(boot_bmp(canvas,original))
        elif key.endswith(".png"):
            canvas.save(dest)
        else:
            bpp = struct.unpack_from("<H",(source / paths[0]).read_bytes(),28)[0]
            if bpp==8:
                canvas = canvas if canvas.mode=="L" else canvas.convert("RGB").quantize(colors=256)
            elif bpp==32:
                # V4 BI_BITFIELDS preserves the opacity channel as well as RGB.
                data=canvas.convert("RGBA").transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes("raw","BGRA")
                header=struct.pack("<IiiHHIIiiII4I",108,w,h,1,32,3,len(data),0,0,0,0,
                                   0xff0000,0xff00,0xff,0xff000000)+b"Win "+bytes(48)
                dest.write_bytes(struct.pack("<2sIHHI",b"BM",122+len(data),0,0,122)+header+data)
                continue
            else:
                canvas=canvas.convert("RGB")
            canvas.save(dest)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pack")
    render(parser.parse_args().pack)
