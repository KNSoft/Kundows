# Copyright (c) 2026 Kundows contributors
# SPDX-License-Identifier: MIT (see LICENSE)
"""Display fields, not a global identifier rename. All non-replaced hits are reported."""
import bisect
import re

HIT = re.compile("reactos", re.I | re.ASCII)
# Do not change e-mail, paths, URLs, filenames, resource names or macro tokens.
WORD = re.compile(r"(?:(?<![a-z0-9_@.$%/\\])|(?<=\\n)|(?<=\\t))reactos(?![a-z0-9_/]|\\(?![nrt0\"])|\.[a-z])",
                  re.I | re.ASCII)
HOME = re.compile(r"https?://(?:www\.)?reactos\.org/?(?![a-zA-Z0-9/_-])", re.I)
ISSUES = re.compile(r"https?://(?:jira|bugs)\.reactos\.org/?(?![a-zA-Z0-9/_-])", re.I)
# C/RC comments, character constants and literals; RC also escapes quotes as "".
TOKENS = re.compile(r"""//[^\r\n]*|/\*[\s\S]*?\*/|'(?:\\[\s\S]|[^'\\\r\n])*'|"(?:\\[\s\S]|""|[^"\\])*" """, re.X)
NOTICE = re.compile(r"copyright|©|\(c\)|SPDX|trademark|appropriat[e]ly|199[0-9]|no warranty|GNU |GPL|"
                    r"reactos (?:team|project|foundation|developers|portable systems group)|"
                    r"@reactos\.(?:org|com)|ReactOS™", re.I)
ROOTS = ("base/", "dll/", "drivers/", "hal/", "ntoskrnl/", "boot/", "media/",
         "win32ss/", "subsystems/", "sdk/")
# Match only the shipped hard-disk defaults. Leave other answer files, ARC
# and media paths and explicitly customized destination values alone.
INSTALL_DEFAULTS = {
    "boot/bootdata/txtsetup.sif": ("[setupdata]", r"DefaultPath\s*=\s*\\"),
    "boot/bootdata/bootcd/unattend.inf": ("[unattend]", r"InstallationDirectory\s*=\s*"),
}
# Manually reviewed C literals; arbitrary string constants may be internal contracts.
CODE = {
    "base/applications/cmdutils/wscript/main.c": r"Script Host",
    "base/applications/drwtsn32/main.cpp": r"Crash Reporter",
    "base/applications/drwtsn32/sysinfo.cpp": r"^ReactOS $",
    "base/applications/mmc/console.c": r"Management Console",
    "base/applications/mstsc/win32.c": r"Remote Desktop",
    "base/applications/screensavers/3dtext/settings.c": r"Rocks!",
    "base/applications/winver/winver.c": r"^ReactOS$",
    "base/setup/lib/bootsup.c": r'^\\\"ReactOS(?: |\\\")',
    "base/setup/lib/utils/bldrsup.c": r"Boot Manager",
    "base/setup/reactos/reactos.c": r"New ReactOS installation",
    "base/setup/reactos/spapisup/fileqsup.c": r"^ReactOS$",  # source disk description
    "base/setup/usetup/cmdcons.c": r"Recovery Console",
    "base/setup/usetup/usetup.c": r"Setup could not|cannot install",
    "base/setup/welcome/welcome.c": r"^ReactOS(?:$| $| - Welcome)",
    "base/system/userinit/livecd.c": r"LiveCD",
    "boot/armllb/main.c": r"Low-Level Boot Loader",
    "boot/freeldr/bootsect/isoboot.S": r"Press any key",
    "boot/freeldr/freeldr/arch/i386/i386bug.c": r"Bug Tracker",
    "boot/freeldr/freeldr/arch/i386/pc/pchw.c": r"requires",
    "boot/freeldr/freeldr/arch/i386/pc98/pc98hw.c": r"requires",
    "boot/freeldr/freeldr/arch/i386/pc/pcmem.c": r"please report",
    "boot/freeldr/freeldr/custom.c": r"^ReactOS(?: Setup)?$|Enter the path|Enter additional",
    "boot/freeldr/freeldr/ntldr/advopts.c": r"Start ReactOS normally",
    "boot/freeldr/freeldr/ntldr/setupldr.c": r"Loading ReactOS Setup",
    "boot/freeldr/freeldr/ui/tui.c": r"thermal condition",
    "dll/cpl/mmsys/mmsys.c": r"^ReactOS (Logon|Logoff|Standard)$",
    "dll/cpl/sysdm/advanced.c": r"jira\.reactos\.org",
    "dll/directx/msdvbnp/msdvbnp.cpp": r"^ReactOS DVBT Network Provider$",
    "dll/directx/wine/wined3d/adapter_gl.c": r"OpenGL|3D acceleration",
    "dll/shellext/netshell/setup.cpp": r"^ReactOS Setup$",
    "dll/win32/browseui/shellbrowser.cpp": r"^ReactOS$",
    "dll/win32/devmgr/devmgmt/MainWindow.cpp": r"Device Manager",
    "dll/win32/kernel32/client/console/init.c": r"^ReactOS Console$",
    "dll/win32/syssetup/install.c": r"ReactOS Setup|LiveCD|Installing ReactOS",
    "dll/win32/syssetup/wizard.c": r"^ReactOS Setup$",
    "dll/win32/userenv/profile.c": r"could not load",
    "ntoskrnl/inbv/bootanim.c": r"ready to be booted|with Love",
    "sdk/lib/crt/misc/__crt_MessageBoxA.c": r"C Runtime Library",
    "sdk/lib/crt/misc/dbgrpt.cpp": r"C\+\+ Runtime Library",
    "subsystems/mvdm/dos/command.S": r"DOS32 Command",
    "subsystems/mvdm/ntvdm/bios/bios.c": r"ReactOS NTVDM",
    "subsystems/mvdm/ntvdm/bios/bios32/bios32.c": r"BIOS Version",
    "subsystems/mvdm/ntvdm/dos/dos32krnl/process.c": r"Applications Manager",
    "subsystems/mvdm/ntvdm/dos/mouse32.c": r"Mouse Driver",
    "subsystems/mvdm/ntvdm/ntvdm.c": r"Virtual DOS Machine",
    "win32ss/user/ntuser/desktop.c": r"ReactOS Version",
    "win32ss/user/winsrv/consrv/console.c": r"^ReactOS Console$",
}


def display(value, pack, links=False):
    if links:
        value = ISSUES.sub(pack["issues"], HOME.sub(pack["homepage"], value))
    return WORD.sub(pack["name"], value)


def protected_rc(path, lines):
    protected = set()
    legal = False
    for i, line in enumerate(lines):
        if path.startswith("dll/win32/shell32/lang/") and i and "LTEXT COPYRIGHT_YEAR" in lines[i-1]:
            protected.add(i)  # localized name of the copyright holder
        if "DIALOG" in line and re.match(r"\s*ID\w+\s+DIALOG",line):
            legal = bool(re.search(r"ACKPAGE|ABOUT_AUTHORS|LICEN[CS]E",line,re.I))
        if path.startswith("base/setup/usetup/lang/") and re.search(r"\bMUI_ENTRY\b",line):
            legal = "LicensePageEntries" in line
        if legal and not ("KERNEL_VERSION_STR" in line or line.lstrip().startswith("CAPTION")):
            protected.add(i)
        if re.match(r"\s*(?:END\b|\};)",line):
            legal = False
    return protected


def replace_literals(path, text, pack):
    lines = text.split("\n")
    positions = [m.start() for m in re.finditer("\n",text)]
    lang = path.endswith(".rc") and "/lang/" in path
    setup = path.startswith("base/setup/usetup/lang/")
    protected = protected_rc(path, lines) if lang or setup else set()
    code = CODE.get(path)
    def literal(m):
        s = m.group()
        if not s.startswith('"') or not HIT.search(s):
            return s
        i = bisect.bisect_left(positions,m.start())
        line, value = lines[i], s[1:-1]
        if i in protected:
            return s
        if path=="boot/freeldr/freeldr/bootmgr.c":
            if "contact ReactOS developers" in value:
                return '"For distributor support, visit:\\n"'
            if "official ReactOS Mattermost" in value:
                return '"' + pack["issues"] + '."'
        if path=="ntoskrnl/ex/init.c" and value==r"REACTOS (R)\r\n":
            return '"' + pack["name"] + r'\r\n"'
        if (path=="base/setup/usetup/usetup.c" and "installDirectory" in pack
                and value==r"\\ReactOS" and "wcscpy(InstallDir," in line):
            return '"\\\\' + pack["installDirectory"] + '"'  # no DefaultPath in txtsetup.sif
        if path=="dll/win32/syssetup/wizard.c" and value=="REACTOS-":
            return '"DESKTOP-"'  # seven characters and hyphen; fixed-size NetBIOS name
        if path=="sdk/include/reactos/version.rc" and "DEFAULT_STR_COMPANY_NAME" in line:
            return '"' + pack["publisher"] + '"'
        # Keep VER_COMPANYNAME_STR in ntverp.h. Setup recognizes the vendor
        # of ntoskrnl.exe and ntdll.dll via this field across OEM installations.
        if path=="base/shell/explorer/explorer.rc" and "IDS_HELP_COMMAND" in line:
            return '"' + pack["homepage"] + '"'
        if path=="dll/directx/ksproxy/ksproxy.rc" and value.startswith("ReactOS WDM"):
            return '"' + (pack["publisher"] if '"CompanyName"' in line else display(value,pack)) + '"'
        if path.startswith("base/shell/cmd/lang/") and "STRING_VERSION_HELP5" in line:
            value = re.sub(r"(?:ros-dev@reactos\.(?:org|com)|jira\.reactos\.org)",pack["issues"],value,flags=re.I)
            return '"' + HOME.sub(pack["homepage"],value) + '"'
        if (NOTICE.search(s) or re.search(r"LEGAL_|COPYRIGHT|CREDITS|ACKSUBTITLE|VERSION_HELP[2-47]|TRANSLAT|AUTHORS",line,re.I)
                or path.startswith("base/system/chkdsk/lang/") and "Emanuele" in s):
            return s
        if lang:
            if path.startswith("media/themes/") and re.match(r"\s*500[2-6]\b",line):
                return s  # author/company, URL, legal strings of the theme
            if "IDS_RENDERER_RSWR" in line:  # OpenGL implementation identifier
                return s
        if lang or setup:
            if line.lstrip().startswith("#") or re.search(r"\b(ICON|BITMAP|RCDATA)\s+\"",line):
                return s
            links = path.startswith(("base/setup/usetup/", "dll/cpl/sysdm/", "base/applications/rapps/"))
            if "IDC_ROSHOMEPAGE_LINK" in line:
                value=re.sub(r'https?://(?:www\.)?reactos\.org/[^"\s]*',pack["homepage"],value,flags=re.I)
            if path.startswith(("dll/win32/netid/lang/","dll/win32/rasdlg/lang/")):
                value=re.sub(r"\breactos\.org\b","example.org",value,flags=re.I)
            if path.startswith("base/applications/cmdutils/where/lang/"):
                value=value.replace(r"C:\\ReactOS;C:\\ReactOS\\system32",r"C:\\Tools;C:\\SDK\\bin")
            # Declension (Estonian/Basque), RTL punctuation and literal octal
            # character escapes in the text-mode installer are display text.
            if path.endswith(("/et-EE.rc","/et-EE.h","/eu-ES.rc")):
                value=re.sub(r"\bReactOS(?=i\b|ek\b|en\b)",pack["name"],value)
            if setup:
                value=re.sub(r"(?<!\w)\.ReactOS\b","."+pack["name"],value)
                value=re.sub(r"\bReactOS(?=\\[0-7]{3})",pack["name"],value)
            if path=="base/setup/welcome/lang/bg-BG.rc":
                value=value.replace("ReactOSS",pack["name"])
            if path=="base/applications/sndrec32/lang/sk-SK.rc" and "IDS_APP_TITLE" in line:
                value=value.replace("reactOS_sndrec32",pack["name"]+" sndrec32")
            return '"' + display(value,pack,links) + '"'
        if (path.endswith(".rc") and re.search(r"#\s*define\s+REACTOS_(?:DEFAULT_)?STR_(?:FILE_DESCRIPTION|DESCRIPTION|PRODUCT_NAME)\s",line)
                or path=="sdk/include/psdk/ntverp.h" and value=="ReactOS Operating System"
                or code and re.search(code,value,re.I)
                or path.startswith("dll/keyboard/") and re.search(r"\{\s*0x[0-9a-f]+,\s*L\"",line,re.I)):
            return '"' + display(value,pack,True) + '"'
        return s
    return TOKENS.sub(literal,text)


def data_lines(path,text,pack):
    body = []
    section = ""
    in_message=False
    symbol=""
    install = INSTALL_DEFAULTS.get(path) if "installDirectory" in pack else None
    for line in text.splitlines(keepends=True):
        s=line.strip()
        if path.endswith(".mc"):
            # An '=' or the word "license" inside a message (e.g. firmware
            # date = %2, license-enforcement errors) is ordinary display text.
            if in_message:
                if s==".":
                    in_message=False
                elif not re.search(r"COPYRIGHT|DISCLAIMER",symbol,re.I) and not NOTICE.search(s):
                    line=display(line,pack)
            elif s.lower().startswith("symbolicname="):
                symbol=s.partition("=")[2]
            elif s.lower().startswith("language="):
                in_message=True
            body.append(line)
            continue
        if s.startswith("["):
            section = s.lower()
        if install and section==install[0] and HIT.search(s):
            line = re.sub(rf"^(\s*{install[1]})ReactOS(?=\s*(?:;|$))",
                          lambda m: m[1] + pack["installDirectory"], line, flags=re.I)
            if path.endswith("unattend.inf") and s==r"; Install to \Device\Harddisk0\Partition1\ReactOS":
                line=line.replace(r"\ReactOS", "\\" + pack["installDirectory"])
        if not s or s.startswith((";","#")) or not HIT.search(s):
            body.append(line)
            continue
        if path.endswith(".ini") and path.startswith("boot/bootdata/"):
            if s.lower().startswith("titletext=") or section=="[operating systems]":
                key,sep,val=line.partition("=")
                line=key+sep+display(val,pack)
        elif path=="boot/bootdata/txtsetup.sif":
            if s.split("=")[0].strip().lower() in ("cdname","productname"):
                line=display(line,pack)
        elif path.endswith(".inf") and path.startswith(("boot/bootdata/","media/inf/")):
            if path.endswith("/hivebcd.inf") and "12000004" in line:
                line=display(line,pack)
            elif path.endswith(("/hivesft.inf","/hivecls.inf","/hivedef.inf")) and s.startswith(("HKCU,","HKLM,","HKCR,")):
                # Value data only, except the cursor scheme label which is both
                # a named value and the selected string.
                if path.endswith("hivesft.inf") and 'Cursors\\Schemes","ReactOS Default"' in line:
                    line=line.replace('"ReactOS Default"',f'"{pack["name"]} Default"')
                head, sep, val=line.rpartition(",")
                line=head+sep+display(val,pack)
            elif section.startswith("[strings") and "=" in line:
                key,sep,val=line.partition("=")
                if (key.strip().lower() not in ("reactos","provider","manufacturer","mfgname")
                        and not NOTICE.search(val)):
                    line=key+sep+display(val,pack)
            elif path.endswith("kscaptur.inf") and ('"Description"' in line or '"FriendlyName"' in line):
                line=display(line,pack)
        elif path.lower().endswith(".inf") and section.startswith("[strings") and "=" in line:
            key,sep,val=line.partition("=")
            if re.search(r"(?:\bDiskId\d+|ServiceDesc|SvcDesc|DeviceDesc|FriendlyName)\s*$",key,re.I) and not NOTICE.search(val):
                line=key+sep+display(val,pack)
        body.append(line)
    return "".join(body)


def transform(path,text,pack):
    if path=="boot/bootdata/readme.txt":
        eol="\r\n" if "\r\n" in text else "\n"
        text=eol.join((pack["name"], "="*len(pack["name"]), "",
                       "An independent distribution based on ReactOS. Not an official upstream release.",
                       "Distributor: "+pack["publisher"], "Project: "+pack["homepage"], "Support: "+pack["issues"],
                       "", "This is alpha software. Use a virtual machine or back up your data before installation.",
                       "Upstream credits, licenses and original README: see the licenses directory on the installation medium.", ""))
    elif path.startswith("base/applications/mspaint/help/") and path.endswith((".html",".hhp")):
        text=re.sub(r"(Paint f.r )ReactOS",lambda m:m[1]+pack["name"],text)
    elif path.startswith(("modules/rosapps/applications/devutils/vgafontedit/lang/",
                          "modules/rosapps/applications/sysutils/systeminfo/lang/")):
        text=replace_literals(path,text,pack)
    elif path.startswith(ROOTS) and (path.endswith(".rc") or path in CODE
            or path.startswith(("base/setup/usetup/lang/", "dll/keyboard/"))
            or path in ("ntoskrnl/ex/init.c","boot/freeldr/freeldr/bootmgr.c","sdk/include/psdk/ntverp.h")):
        text=replace_literals(path,text,pack)
    elif path.startswith(ROOTS) and path.endswith((".ini",".inf",".sif",".mc")):
        text=data_lines(path,text,pack)
    hits=[]
    for i,line in enumerate(text.split("\n"),1):
        if HIT.search(line):
            s=line.strip()
            if NOTICE.search(s) or re.search(r"AUTHORS|CREDITS|COPYING|LICENSE",path,re.I):
                kind="attribution/legal"
            elif s.startswith(("*","//","/*",";")) or path.endswith((".md",".txt")) or path.startswith(("modules/","sdk/tools/")):
                kind="source/documentation"
            elif (re.search(r"__REACTOS|REACTOS_[A-Z]|[\\/]reactos|reactos[\\/._]|%ReactOS%|\$ReactOS\$|BootType=ReactOSSetup",s,re.I)
                  or s.startswith(("#include","project(","add_","set("))):
                kind="identifier/path"
            else:
                kind="review"
            hits.append((i,kind,s.replace("\t"," ")[:250]))
    return text,hits
