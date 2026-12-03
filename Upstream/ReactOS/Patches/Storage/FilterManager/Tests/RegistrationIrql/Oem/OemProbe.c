/*
 * Copyright (c) 2026 Kundows contributors
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/* Read-only local Kundows QA: product and mapped paths, then ordinary public FltLib calls. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winternl.h>
#include <psapi.h>
#include <fltuser.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SYS "C:\\Kundows\\system32\\"
#define STOPPED_HR ((HRESULT)0x801f0013UL)
#define END_HR HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS)
static HMODULE Flt;
static const WCHAR Mini[] = L"RegPassive", Alt[] = L"0123456.8110";

static int oem(void)
{
    char s[MAX_PATH];
    DWORD size = sizeof(s), type;
    HKEY key;
    LONG rc;
    if (GetWindowsDirectoryA(s, ARRAYSIZE(s)) != sizeof("C:\\Kundows") - 1 || _stricmp(s, "C:\\Kundows"))
        return 0;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_QUERY_VALUE, &key))
        return 0;
    rc = RegQueryValueExA(key, "ProductName", NULL, &type, (BYTE *)s, &size);
    RegCloseKey(key);
    if (rc || type != REG_SZ || size != sizeof("Kundows") || memcmp(s, "Kundows", sizeof("Kundows")))
        return 0;
    printf("ProductName=%s SystemRoot=C:\\Kundows\n", s);
    return 1;
}

static void pe(const char *label, const char *path, const IMAGE_NT_HEADERS64 *n)
{
    printf("Mapped %s %s stamp=%08lx size=%08lx checksum=%08lx machine=%04x\n", label, path,
           n->FileHeader.TimeDateStamp, n->OptionalHeader.SizeOfImage, n->OptionalHeader.CheckSum, n->FileHeader.Machine);
}

static int scm(void)
{
    char s[16], path[MAX_PATH], *end;
    DWORD n = GetEnvironmentVariableA("OEMSCMPID", s, ARRAYSIZE(s)), pid, got;
    HANDLE p;
    HMODULE mod;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 header = {0};
    SIZE_T size;
    BOOL ok;
    if (!n || n >= ARRAYSIZE(s))
        return 0;
    pid = strtoul(s, &end, 10);
    if (!pid || *end)
        return 0;
    p = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!p)
        return 0;
    ok = EnumProcessModules(p, &mod, sizeof(mod), &got) && got >= sizeof(mod) &&
         GetModuleFileNameExA(p, mod, path, ARRAYSIZE(path)) && !_stricmp(path, SYS "services.exe") &&
         ReadProcessMemory(p, mod, &dos, sizeof(dos), &size) && size == sizeof(dos) &&
         dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew > 0 && dos.e_lfanew < 4096 &&
         ReadProcessMemory(p, (const BYTE *)mod + dos.e_lfanew, &header, sizeof(header), &size) &&
         size == sizeof(header) && header.Signature == IMAGE_NT_SIGNATURE &&
         header.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64;
    CloseHandle(p);
    if (!ok)
        return 0;
    printf("SCM pid=%lu\n", pid);
    pe("SCM", path, &header);
    return 1;
}

/* AMD64 SystemModuleInformation, read loader metadata only. */
typedef struct {
    PVOID Section, MappedBase, ImageBase;
    ULONG ImageSize, Flags;
    USHORT LoadOrderIndex, InitOrderIndex, LoadCount, OffsetToFileName;
    char FullPathName[256];
} MODULE_ROW;
typedef struct { ULONG Count; MODULE_ROW Rows[1]; } MODULE_LIST;
typedef LONG (NTAPI *QueryFn)(ULONG, PVOID, ULONG, PULONG);

static int modules(unsigned wanted)
{
    static const char *const names[] = {"ntoskrnl.exe", "hal.dll", "fltmgr.sys", "RegPassive.sys"};
    static const char *const rels[] = {"system32\\ntoskrnl.exe", "system32\\hal.dll",
                                       "system32\\drivers\\fltmgr.sys", "system32\\drivers\\RegPassive.sys"};
    static const char arc[] = "multi(0)disk(0)rdisk(0)partition(1)\\Kundows\\";
    static const char sr[] = "\\SystemRoot\\", dos[] = "\\??\\C:\\Kundows\\";
    ULONG size = 0, cap, i, j;
    unsigned seen = 0;
    LONG status;
    MODULE_LIST *list;
    int ok = 0;
#pragma warning(suppress: 4191)
    QueryFn q = (QueryFn)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQuerySystemInformation");
    if (!q)
        return 0;
    q(11, NULL, 0, &size);
    if (!size || size > 512 * 1024)
        return 0;
    cap = size + 8192;
    list = (MODULE_LIST *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, cap);
    if (!list)
        return 0;
    status = q(11, list, cap, &size);
    if (status < 0 || size > cap || size < (ULONG)FIELD_OFFSET(MODULE_LIST, Rows) ||
        list->Count > (size - FIELD_OFFSET(MODULE_LIST, Rows)) / sizeof(list->Rows[0]))
        goto done;
    for (i = 0; i < list->Count; ++i) {
        const MODULE_ROW *r = &list->Rows[i];
        const char *p = r->FullPathName, *rel;
        if (r->OffsetToFileName >= sizeof(r->FullPathName) || !memchr(p, 0, sizeof(r->FullPathName)))
            goto done;
        for (j = 0; j < ARRAYSIZE(names); ++j)
            if (!_stricmp(p + r->OffsetToFileName, names[j])) {
                printf("Mapped image %s base=%p size=%08lx\n", p, r->ImageBase, r->ImageSize);
                rel = !_strnicmp(p, arc, sizeof(arc) - 1) ? p + sizeof(arc) - 1 :
                      !_strnicmp(p, sr, sizeof(sr) - 1) ? p + sizeof(sr) - 1 :
                      !_strnicmp(p, dos, sizeof(dos) - 1) ? p + sizeof(dos) - 1 : "";
                if ((seen & (1u << j)) || _stricmp(rel, rels[j]) || !r->ImageBase || !r->ImageSize)
                    goto done;
                seen |= 1u << j;
            }
    }
    printf("Mapped mask=%x expected=%x\n", seen, wanted);
    ok = seen == wanted;
done:
    HeapFree(GetProcessHeap(), 0, list);
    return ok;
}

typedef HRESULT (WINAPI *OpenFn)(LPCWSTR, HFILTER *);
typedef HRESULT (WINAPI *InfoFn)(HFILTER, FILTER_INFORMATION_CLASS, LPVOID, DWORD, LPDWORD);
typedef HRESULT (WINAPI *FirstFn)(FILTER_INFORMATION_CLASS, LPVOID, DWORD, LPDWORD, LPHANDLE);
typedef HRESULT (WINAPI *NextFn)(HANDLE, FILTER_INFORMATION_CLASS, LPVOID, DWORD, LPDWORD);
typedef HRESULT (WINAPI *CloseFn)(HANDLE);
typedef HRESULT (WINAPI *DosFn)(LPCWSTR, LPWSTR, DWORD);
typedef union {
    FILTER_AGGREGATE_BASIC_INFORMATION r;
    BYTE bytes[512];
} AGG;

static int load(void)
{
    char path[MAX_PATH];
    const IMAGE_DOS_HEADER *d;
    const IMAGE_NT_HEADERS64 *n;
    Flt = LoadLibraryA(SYS "fltlib.dll");
    if (!Flt || !GetModuleFileNameA(Flt, path, ARRAYSIZE(path)) || _stricmp(path, SYS "fltlib.dll"))
        return 0;
    d = (const IMAGE_DOS_HEADER *)Flt;
    if (d->e_magic != IMAGE_DOS_SIGNATURE || d->e_lfanew <= 0 || d->e_lfanew > 4096)
        return 0;
    n = (const IMAGE_NT_HEADERS64 *)((const BYTE *)Flt + d->e_lfanew);
    if (n->Signature != IMAGE_NT_SIGNATURE || n->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64)
        return 0;
    pe("FltLib", path, n);
    return 1;
}

static int row(const AGG *u, DWORD got)
{
    const FILTER_AGGREGATE_BASIC_INFORMATION *r = &u->r;
    DWORD no = r->Type.MiniFilter.FilterNameBufferOffset, nl = r->Type.MiniFilter.FilterNameLength;
    DWORD ao = r->Type.MiniFilter.FilterAltitudeBufferOffset, al = r->Type.MiniFilter.FilterAltitudeLength;
    if (got < sizeof(*r) || got > sizeof(*u) || r->Flags != FLTFL_AGGREGATE_INFO_IS_MINIFILTER ||
        r->Type.MiniFilter.NumberOfInstances || r->Type.MiniFilter.FrameID ||
        nl != sizeof(Mini) - sizeof(WCHAR) || al != sizeof(Alt) - sizeof(WCHAR) ||
        no < sizeof(*r) || no > got || nl > got - no || ao < sizeof(*r) || ao > got || al > got - ao ||
        memcmp(u->bytes + no, Mini, nl) || memcmp(u->bytes + ao, Alt, al))
        return 0;
    printf("ROW name=%.*ls altitude=%.*ls instances=%lu frame=%lu\n",
           (int)(nl / sizeof(WCHAR)), (const WCHAR *)(u->bytes + no),
           (int)(al / sizeof(WCHAR)), (const WCHAR *)(u->bytes + ao),
           r->Type.MiniFilter.NumberOfInstances, r->Type.MiniFilter.FrameID);
    return 1;
}

static int filters(int live)
{
    OpenFn open;
    InfoFn info;
    CloseFn close, closefind;
    FirstFn first;
    NextFn next;
    HFILTER f = INVALID_HANDLE_VALUE;
    HANDLE h = INVALID_HANDLE_VALUE;
    AGG u = {0};
    DWORD got = 0;
    HRESULT s, c;
    int ok;
    if (!load())
        return 0;
#pragma warning(push)
#pragma warning(disable: 4191)
    open = (OpenFn)GetProcAddress(Flt, "FilterCreate");
    info = (InfoFn)GetProcAddress(Flt, "FilterGetInformation");
    close = (CloseFn)GetProcAddress(Flt, "FilterClose");
    first = (FirstFn)GetProcAddress(Flt, "FilterFindFirst");
    next = (NextFn)GetProcAddress(Flt, "FilterFindNext");
    closefind = (CloseFn)GetProcAddress(Flt, "FilterFindClose");
#pragma warning(pop)
    if (!open || !info || !close || !first || !next || !closefind)
        return 0;
    s = open(Mini, &f);
    printf("FilterCreate(RegPassive)=%08lx handle=%s\n", s, f && f != INVALID_HANDLE_VALUE ? "live" : "invalid");
    if (!live) {
        if (f && f != INVALID_HANDLE_VALUE)
            close(f);
        if (s != STOPPED_HR || f != INVALID_HANDLE_VALUE)
            return 0;
    } else {
        if (s != S_OK || f == INVALID_HANDLE_VALUE || !f)
            return 0;
        s = info(f, FilterAggregateBasicInformation, &u, sizeof(u), &got);
        c = close(f);
        printf("FilterGetInformation=%08lx bytes=%lu FilterClose=%08lx\n", s, got, c);
        if (s != S_OK || c != S_OK || !row(&u, got))
            return 0;
    }
    got = 0;
    s = first(FilterAggregateBasicInformation, &u, sizeof(u), &got, &h);
    printf("FilterFindFirst=%08lx bytes=%lu\n", s, got);
    if (!live)
        return s == END_HR && h == INVALID_HANDLE_VALUE;
    if (s != S_OK || h == INVALID_HANDLE_VALUE)
        return 0;
    ok = row(&u, got);
    s = next(h, FilterAggregateBasicInformation, &u, sizeof(u), &got);
    c = closefind(h);
    printf("FilterFindNext=%08lx bytes=%lu FilterFindClose=%08lx\n", s, got, c);
    return ok && s == END_HR && c == S_OK;
}

static int dos_name(void)
{
    WCHAR path[MAX_PATH], name[MAX_PATH] = L"";
    DosFn dos;
    HRESULT root, nt;
    if (!load() || !QueryDosDeviceW(L"C:", path, ARRAYSIZE(path)))
        return 0;
#pragma warning(suppress: 4191)
    dos = (DosFn)GetProcAddress(Flt, "FilterGetDosName");
    if (!dos)
        return 0;
    root = dos(L"C:\\", name, ARRAYSIZE(name));
    printf("FilterGetDosName input=C:\\ hr=%08lx name=%ls\n", root, name);
    if (root != S_OK || wcscmp(name, L"C:"))
        return 0;
    name[0] = 0;
    nt = dos(path, name, ARRAYSIZE(name));
    printf("FilterGetDosName input=%ls hr=%08lx name=%ls\n", path, nt, name);
    return nt == S_OK && !wcscmp(name, L"C:");
}

int main(int argc, char **argv)
{
    int ok = 0;
    if (argc != 2 || !oem())
        return 2;
    if (!strcmp(argv[1], "boot"))
        ok = modules(3) && scm();
    else if (!strcmp(argv[1], "before") || !strcmp(argv[1], "after"))
        ok = modules(7) && filters(0);
    else if (!strcmp(argv[1], "live"))
        ok = modules(15) && filters(1);
    else if (!strcmp(argv[1], "dos"))
        ok = dos_name();
    if (Flt)
        FreeLibrary(Flt);
    if (!ok)
        printf("FAIL %s win32=%lu\n", argv[1], GetLastError());
    return !ok;
}
