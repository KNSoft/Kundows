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
/* Ordinary guest probe; no debug interface, no kernel address reads. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winternl.h>
#include <fltuser.h>
#include <psapi.h>
#include <stdio.h>
#include <string.h>
#include "Witness.h"

static const char *const Base[] = {
    "SYSTEM\\CurrentControlSet\\Services\\QaRundP\\Parameters\\Witness",
    "SYSTEM\\CurrentControlSet\\Services\\QaRundA\\Parameters\\Witness"
};
static const WCHAR *const Name[] = {L"QaRundP", L"QaRundA"};
static const WCHAR *const Alt[] = {L"0123456.8110", L"0123456.8120"};

static int read_value(HKEY root, const char *key, const char *value, DWORD type, void *data, DWORD size)
{
    HKEY h;
    DWORD got = size, t;
    LONG rc = RegOpenKeyExA(root, key, 0, KEY_QUERY_VALUE, &h);
    if (rc)
        return 0;
    rc = RegQueryValueExA(h, value, NULL, &t, data, &got);
    RegCloseKey(h);
    return rc == ERROR_SUCCESS && t == type && got == size;
}

static int qualification(void)
{
    const char *const root = "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    char text[MAX_PATH], product[sizeof("ReactOS")];
    HMODULE flt = GetModuleHandleA("fltlib.dll");
    const IMAGE_DOS_HEADER *d;
    const IMAGE_NT_HEADERS64 *n;
    if (GetWindowsDirectoryA(text, ARRAYSIZE(text)) != sizeof("C:\\ReactOS") - 1 ||
        _stricmp(text, "C:\\ReactOS") ||
        GetFileAttributesA("C:\\REGIRQL\\EXPECT.TXT") == INVALID_FILE_ATTRIBUTES ||
        !read_value(HKEY_LOCAL_MACHINE, root, "ProductName", REG_SZ, product, sizeof(product)) ||
        memcmp(product, "ReactOS", sizeof(product)) ||
        !flt || !GetModuleFileNameA(flt, text, ARRAYSIZE(text)) ||
        _stricmp(text, "C:\\ReactOS\\system32\\fltlib.dll"))
        return 0;
    d = (const IMAGE_DOS_HEADER *)flt;
    if (d->e_magic != IMAGE_DOS_SIGNATURE || d->e_lfanew <= 0 || d->e_lfanew > 4096)
        return 0;
    n = (const IMAGE_NT_HEADERS64 *)((const BYTE *)flt + d->e_lfanew);
    if (n->Signature != IMAGE_NT_SIGNATURE || n->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64)
        return 0;
    printf("Mapped FltLib %s machine=%04x stamp=%08lx size=%08lx checksum=%08lx\n",
           text, n->FileHeader.Machine, n->FileHeader.TimeDateStamp, n->OptionalHeader.SizeOfImage, n->OptionalHeader.CheckSum);
    return 1;
}

static int public_lookup(unsigned target, int present)
{
    HFILTER f = INVALID_HANDLE_VALUE;
    HRESULT s = FilterCreate(Name[target], &f);
    printf("FilterCreate(%ls)=%08lx handle=%s\n", Name[target], s,
           f && f != INVALID_HANDLE_VALUE ? "live" : "invalid");
    if (!present) {
        if (f && f != INVALID_HANDLE_VALUE) {
            FilterClose(f);
            return 0;
        }
        return s == (HRESULT)0x801f0013UL && f == INVALID_HANDLE_VALUE;
    }
    if (s == S_OK && f && f != INVALID_HANDLE_VALUE) {
        union { FILTER_AGGREGATE_BASIC_INFORMATION Info; BYTE Bytes[256]; } u;
        DWORD got = 0, off, len, no, nl;
        WCHAR actual[32];
        HRESULT q = FilterGetInformation(f, FilterAggregateBasicInformation, &u, sizeof(u), &got);
        HRESULT c = FilterClose(f);
        printf("FilterGetInformation=%08lx bytes=%lu FilterClose=%08lx\n", q, got, c);
        if (q != S_OK || c != S_OK || got < sizeof(u.Info) || got > sizeof(u) ||
            u.Info.Flags != FLTFL_AGGREGATE_INFO_IS_MINIFILTER)
            return 0;
        off = u.Info.Type.MiniFilter.FilterAltitudeBufferOffset;
        len = u.Info.Type.MiniFilter.FilterAltitudeLength;
        no = u.Info.Type.MiniFilter.FilterNameBufferOffset;
        nl = u.Info.Type.MiniFilter.FilterNameLength;
        if (off < sizeof(u.Info) || off > got || len > got - off || len >= sizeof(actual) ||
            len != wcslen(Alt[target]) * sizeof(WCHAR) || memcmp(u.Bytes + off, Alt[target], len) ||
            no < sizeof(u.Info) || no > got || nl > got - no ||
            nl != wcslen(Name[target]) * sizeof(WCHAR) || memcmp(u.Bytes + no, Name[target], nl))
            return 0;
        memcpy(actual, u.Bytes + off, len);
        actual[len / sizeof(WCHAR)] = 0;
        printf("Public altitude=%ls instances=%lu frame=%lu\n", actual, u.Info.Type.MiniFilter.NumberOfInstances,
               u.Info.Type.MiniFilter.FrameID);
        return !u.Info.Type.MiniFilter.NumberOfInstances && !u.Info.Type.MiniFilter.FrameID;
    }
    return 0;
}

static int registration(unsigned target)
{
    RundRegistration r;
    if (!read_value(HKEY_LOCAL_MACHINE, Base[target], "Registration", REG_BINARY, &r, sizeof(r)))
        return 0;
    r.Altitude[ARRAYSIZE(r.Altitude) - 1] = 0;
    printf("Witness %ls entry=%lu call=%lu/%lu restored=%lu status=%08lx handle=%lu query=%08lx start=%08lx altitude=%ls bytes=%lu\n",
           Name[target], r.Entry, r.CallIn, r.CallOut, r.Restored, r.Status, r.HasHandle, r.Query, r.Start, r.Altitude, r.AltBytes);
    return r.Tag == RUND_TAG && !r.Entry && r.CallIn == target && r.CallOut == target && !r.Restored &&
        !r.Status && r.HasHandle == 1 && !r.Query && !r.Start && !wcscmp(r.Altitude, Alt[target]) &&
        r.AltBytes == wcslen(Alt[target]) * sizeof(WCHAR) && public_lookup(target, 1);
}

static int stop_record(unsigned target, const char *field, ULONG flags, ULONG returned, ULONG decision)
{
    RundStop r;
    if (!read_value(HKEY_LOCAL_MACHINE, Base[target], field, REG_BINARY, &r, sizeof(r)))
        return 0;
    printf("Witness %ls %s irql=%lu flags=%lu unregister_returned=%lu decision=%08lx\n",
           Name[target], field, r.Irql, r.Flags, r.Returned, r.Decision);
    return r.Tag == RUND_TAG && !r.Irql && r.Flags == flags && r.Returned == returned && r.Decision == decision;
}

static int optional(int allow)
{
    HRESULT hr = FilterUnload(Name[0]);
    printf("FilterUnload(%ls)=%08lx\n", Name[0], hr);
    if (!allow)
        return hr == (HRESULT)0x801f0010UL &&
            stop_record(0, "OptionalVeto", 0, 0, 0xc01c0010UL) && public_lookup(0, 1);
    return hr == S_OK && stop_record(0, "OptionalAllow", 0, 1, 0) && public_lookup(0, 0);
}

/* Start only the installed CLI, inspect its main PE header, then let it run normally.
 * This involves no debugger, breakpoints or kernel reads. */
static int cli(void)
{
    static const char exe[] = "C:\\ReactOS\\system32\\fltmc.exe";
    char cmd[] = "C:\\ReactOS\\system32\\fltmc.exe filters";
    STARTUPINFOA si = {0};
    PROCESS_INFORMATION pi = {0};
    PROCESS_BASIC_INFORMATION pbi;
    void *base = NULL;
    char path[MAX_PATH] = "", vol[MAX_PATH] = "", wanted[MAX_PATH] = "";
    DWORD code = 1, wait;
    IMAGE_DOS_HEADER d;
    IMAGE_NT_HEADERS64 n = {0};
    SIZE_T got;
    BOOL mapped;
    typedef NTSTATUS (NTAPI *NtQueryFn)(HANDLE, PROCESSINFOCLASS, PVOID, ULONG, PULONG);
#pragma warning(suppress: 4191)
    NtQueryFn query = (NtQueryFn)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationProcess");
    si.cb = sizeof(si);
    if (!query || !QueryDosDeviceA("C:", vol, ARRAYSIZE(vol)) ||
        sprintf_s(wanted, sizeof(wanted), "%s\\ReactOS\\system32\\fltmc.exe", vol) < 0)
        return 0;
    fflush(stdout);
    if (!CreateProcessA(exe, cmd, NULL, NULL, TRUE, CREATE_SUSPENDED, NULL, NULL, &si, &pi))
        return 0;
    mapped = GetProcessImageFileNameA(pi.hProcess, path, ARRAYSIZE(path)) && !_stricmp(path, wanted) &&
             query(pi.hProcess, ProcessBasicInformation, &pbi, sizeof(pbi), NULL) >= 0 && pbi.PebBaseAddress &&
             ReadProcessMemory(pi.hProcess, &pbi.PebBaseAddress->Reserved3[1], &base, sizeof(base), &got) &&
             got == sizeof(base) && base &&
             ReadProcessMemory(pi.hProcess, base, &d, sizeof(d), &got) && got == sizeof(d) &&
             d.e_magic == IMAGE_DOS_SIGNATURE && d.e_lfanew > 0 && d.e_lfanew < 4096 &&
             ReadProcessMemory(pi.hProcess, (const BYTE *)base + d.e_lfanew, &n, sizeof(n), &got) &&
             got == sizeof(n) && n.Signature == IMAGE_NT_SIGNATURE && n.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64;
    if (mapped)
        printf("Mapped FltMC %s machine=%04x stamp=%08lx size=%08lx checksum=%08lx\n",
               path, n.FileHeader.Machine, n.FileHeader.TimeDateStamp, n.OptionalHeader.SizeOfImage, n.OptionalHeader.CheckSum);
    else
        printf("CLI pre-entry image identity not available (win32=%lu path=%s expected=%s)\n", GetLastError(), path, wanted);
    fflush(stdout);
    ResumeThread(pi.hThread);
    wait = WaitForSingleObject(pi.hProcess, 15000);
    if (wait == WAIT_OBJECT_0)
        GetExitCodeProcess(pi.hProcess, &code);
    printf("FltMC child exit=%lu\n", code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return mapped && wait == WAIT_OBJECT_0 && code == 0;
}

int main(int argc, char **argv)
{
    int ok = 0;
    if (argc != 2 || !qualification())
        return 2;
    if (!strcmp(argv[1], "p"))
        ok = registration(0);
    else if (!strcmp(argv[1], "a"))
        ok = registration(1);
    else if (!strcmp(argv[1], "stop-p"))
        ok = stop_record(0, "Mandatory", 1, 1, 0) && public_lookup(0, 0);
    else if (!strcmp(argv[1], "stop-a"))
        ok = stop_record(1, "Mandatory", 1, 1, 0) && public_lookup(1, 0);
    else if (!strcmp(argv[1], "veto"))
        ok = optional(0);
    else if (!strcmp(argv[1], "allow"))
        ok = optional(1);
    else if (!strcmp(argv[1], "cli"))
        ok = cli();
    if (!ok)
        printf("FAIL %s win32=%lu\n", argv[1], GetLastError());
    return !ok;
}
