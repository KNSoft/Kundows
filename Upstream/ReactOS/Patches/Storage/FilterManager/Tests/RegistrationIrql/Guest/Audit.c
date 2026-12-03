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
/* Read-only identity and public enumeration witness for the disposable AMD64 ReactOS QA guest. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <psapi.h>
#include <fltuser.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const Files[] = {
    "ntoskrnl.exe", "services.exe", "drivers\\fltmgr.sys", "fltlib.dll",
    "fltmc.exe", "drivers\\RegPassive.sys", "drivers\\RegApc.sys", "hal.dll"
};
static const char Prefix[] = "C:\\ReactOS\\system32\\";

static int fail(const char *what)
{
    printf("FAIL: %s win32=%lu\n", what, GetLastError());
    return 1;
}

static int guest(void)
{
    char s[MAX_PATH];
    DWORD cb = sizeof(s), type = 0;
    HKEY k;
    LONG rc;
    if (GetWindowsDirectoryA(s, ARRAYSIZE(s)) != sizeof("C:\\ReactOS") - 1 ||
        _stricmp(s, "C:\\ReactOS") ||
        GetFileAttributesA("C:\\REGIRQL\\EXPECT.TXT") == INVALID_FILE_ATTRIBUTES)
        return 0;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                      0, KEY_QUERY_VALUE, &k))
        return 0;
    rc = RegQueryValueExA(k, "ProductName", NULL, &type, (BYTE *)s, &cb);
    RegCloseKey(k);
    if (rc || type != REG_SZ || cb != sizeof("ReactOS") || memcmp(s, "ReactOS", cb))
        return 0;
    printf("ProductName=%s SystemRoot=C:\\ReactOS\n", s);
    return 1;
}

static int digest(HCRYPTPROV prov, const char *path, char hex[65])
{
    static const char digits[] = "0123456789abcdef";
    HCRYPTHASH h = 0;
    BYTE buf[32768], sum[32];
    DWORD n, size = sizeof(sum);
    unsigned i;
    BOOL ok;
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    ok = CryptCreateHash(prov, CALG_SHA_256, 0, 0, &h);
    while (ok) {
        ok = ReadFile(f, buf, sizeof(buf), &n, NULL);
        if (!ok || !n)
            break;
        ok = CryptHashData(h, buf, n, 0);
    }
    if (ok)
        ok = CryptGetHashParam(h, HP_HASHVAL, sum, &size, 0);
    if (h)
        CryptDestroyHash(h);
    CloseHandle(f);
    if (!ok || size != sizeof(sum))
        return 0;
    for (i = 0; i < sizeof(sum); ++i) {
        hex[2 * i] = digits[sum[i] >> 4];
        hex[2 * i + 1] = digits[sum[i] & 15];
    }
    hex[64] = 0;
    return 1;
}

static int verify_files(void)
{
    unsigned i;
    HCRYPTPROV prov = 0;
    int rc = 1;
    FILE *expect = NULL;
    if (fopen_s(&expect, "C:\\REGIRQL\\EXPECT.TXT", "r"))
        return fail("expected manifest");
    if (!CryptAcquireContextA(&prov, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        fail("CryptAcquireContext(PROV_RSA_AES)");
        goto out;
    }
    for (i = 0; i < ARRAYSIZE(Files); ++i) {
        char path[MAX_PATH], relative[MAX_PATH], expected[65], got[65];
        if (fscanf_s(expect, "%259s %64s", relative, (unsigned)sizeof(relative),
                     expected, (unsigned)sizeof(expected)) != 2 || strcmp(relative, Files[i])) {
            fail("manifest order");
            goto out;
        }
        sprintf_s(path, sizeof(path), "%s%s", Prefix, Files[i]);
        if (!digest(prov, path, got)) {
            fail(path);
            goto out;
        }
        printf("SHA256 %s %s %s\n", got, path, strcmp(got, expected) ? "MISMATCH" : "MATCH");
        if (strcmp(got, expected))
            goto out;
    }
    rc = 0;
out:
    if (prov)
        CryptReleaseContext(prov, 0);
    fclose(expect);
    return rc;
}

/* SystemModuleInformation uses this layout on AMD64; read kernel loader metadata only. */
typedef struct {
    PVOID Section, MappedBase, ImageBase;
    ULONG ImageSize, Flags;
    USHORT LoadOrderIndex, InitOrderIndex, LoadCount, OffsetToFileName;
    char FullPathName[256];
} MODULE_ROW;
typedef struct { ULONG Count; MODULE_ROW Rows[1]; } MODULE_LIST;
typedef LONG (WINAPI *QuerySystemFn)(ULONG, PVOID, ULONG, PULONG);

static int modules(unsigned expected)
{
    static const char *const names[] = {"ntoskrnl.exe", "fltmgr.sys", "RegPassive.sys", "RegApc.sys", "hal.dll"};
    static const char Arc[] = "multi(0)disk(0)rdisk(0)partition(1)\\ReactOS\\";
    static const char *const paths[] = {
        "system32\\ntoskrnl.exe", "system32\\drivers\\fltmgr.sys",
        "system32\\drivers\\RegPassive.sys", "system32\\drivers\\RegApc.sys", "system32\\hal.dll"
    };
    ULONG size = 0, i;
    unsigned seen = 0, j;
    LONG s;
    MODULE_LIST *list;
    int rc = 1, bad = 0;
#pragma warning(suppress: 4191)
    QuerySystemFn query = (QuerySystemFn)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQuerySystemInformation");
    if (!query)
        return fail("NtQuerySystemInformation export");
    query(11, NULL, 0, &size);
    if (!size || size > 524288)
        return fail("module sizing");
    size += 8192;
    list = (MODULE_LIST *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size);
    if (!list)
        return fail("module buffer");
    s = query(11, list, size, &size);
    printf("SystemModuleInformation=%08lx entries=%lu\n", s, list->Count);
    if (s < 0 || size < (ULONG)FIELD_OFFSET(MODULE_LIST, Rows) ||
        list->Count > (size - FIELD_OFFSET(MODULE_LIST, Rows)) / sizeof(MODULE_ROW))
        goto out;
    for (i = 0; i < list->Count; ++i) {
        const MODULE_ROW *m = &list->Rows[i];
        for (j = 0; j < ARRAYSIZE(names); ++j) {
            const char *rel;
            unsigned bit = 1u << j;
            if (m->OffsetToFileName >= sizeof(m->FullPathName) ||
                !memchr(m->FullPathName, 0, sizeof(m->FullPathName)) ||
                _stricmp(m->FullPathName + m->OffsetToFileName, names[j]))
                continue;
            printf("Mapped kernel image %s base=%p size=%08lx\n",
                   m->FullPathName, m->ImageBase, m->ImageSize);
            if (!_strnicmp(m->FullPathName, "\\SystemRoot\\", sizeof("\\SystemRoot\\") - 1))
                rel = m->FullPathName + sizeof("\\SystemRoot\\") - 1;
            else if (!_strnicmp(m->FullPathName, "\\??\\C:\\ReactOS\\", sizeof("\\??\\C:\\ReactOS\\") - 1))
                rel = m->FullPathName + sizeof("\\??\\C:\\ReactOS\\") - 1;
            else if (!_strnicmp(m->FullPathName, Arc, sizeof(Arc) - 1))
                rel = m->FullPathName + sizeof(Arc) - 1;
            else
                rel = NULL;
            if (!rel || _stricmp(rel, paths[j]) || !m->ImageBase || !m->ImageSize || (seen & bit)) {
                printf("Unqualified path or duplicate: %s\n", m->FullPathName);
                bad = 1;
                continue;
            }
            seen |= bit;
        }
    }
    printf("Mapped mask=%02x expected=%02x (nt=1 fltmgr=2 passive=4 apc=8 hal=10h)\n",
           seen, expected);
    rc = bad || seen != expected;
out:
    HeapFree(GetProcessHeap(), 0, list);
    return rc;
}

static int scm_image(void)
{
    HANDLE proc;
    HMODULE mod;
    DWORD need, pid;
    BOOL more;
    size_t n;
    char path[MAX_PATH] = "", env[16], *end;
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nt = {0};
    /* The PID comes from tasklist on the already-qualified isolated guest.
     * Do not infer identity from the PID; validate the mapped full image path. */
    need = GetEnvironmentVariableA("RIGSCMPID", env, ARRAYSIZE(env));
    if (!need || need >= ARRAYSIZE(env))
        return fail("set RIGSCMPID to the services.exe PID from guest tasklist");
    pid = strtoul(env, &end, 10);
    if (!pid || *end)
        return fail("invalid RIGSCMPID");
    proc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!proc)
        return fail("open services.exe for image read");
    more = EnumProcessModules(proc, &mod, sizeof(mod), &need) && need >= sizeof(mod) &&
           GetModuleFileNameExA(proc, mod, path, ARRAYSIZE(path)) &&
           !_stricmp(path, "C:\\ReactOS\\system32\\services.exe") &&
           ReadProcessMemory(proc, mod, &dos, sizeof(dos), &n) && n == sizeof(dos) &&
           dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew > 0 && dos.e_lfanew < 4096 &&
           ReadProcessMemory(proc, (const BYTE *)mod + dos.e_lfanew, &nt, sizeof(nt), &n) &&
           n == sizeof(nt) && nt.Signature == IMAGE_NT_SIGNATURE &&
           nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64;
    CloseHandle(proc);
    if (!more) {
        printf("Mapped SCM path readback: %s (pid %lu)\n", path, pid);
        return fail("services.exe mapped PE identity");
    }
    printf("Mapped services.exe pid=%lu path=%s base=%p stamp=%08lx size=%08lx checksum=%08lx\n",
           pid, path, mod, nt.FileHeader.TimeDateStamp, nt.OptionalHeader.SizeOfImage,
           nt.OptionalHeader.CheckSum);
    return 0;
}

static int row(WCHAR *dst, DWORD dstchars, const BYTE *data, DWORD size, USHORT off, USHORT len)
{
    if (!len || (len & 1) || (off & 1) || off < sizeof(FILTER_AGGREGATE_BASIC_INFORMATION) ||
        off > size || len > size - off || len / sizeof(WCHAR) >= dstchars)
        return 0;
    memcpy(dst, data + off, len);
    dst[len / sizeof(WCHAR)] = 0;
    return wcslen(dst) == len / sizeof(WCHAR);
}

static int filters(unsigned expected)
{
    union { FILTER_AGGREGATE_BASIC_INFORMATION Row; BYTE Data[4096]; } b;
    WCHAR name[256], alt[64];
    HANDLE find = INVALID_HANDLE_VALUE;
    DWORD size = 0, count = 0;
    unsigned mask = 0;
    HRESULT hr, end = HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS), close = S_OK;
    HMODULE f = GetModuleHandleA("fltlib.dll");
    char path[MAX_PATH];
    if (!f || !GetModuleFileNameA(f, path, ARRAYSIZE(path)) ||
        _stricmp(path, "C:\\ReactOS\\system32\\fltlib.dll"))
        return fail("fltlib loaded path");
    printf("FltLib mapped: %s\n", path);
    hr = FilterFindFirst(FilterAggregateBasicInformation, &b, sizeof(b), &size, &find);
    printf("FilterFindFirst=%08lx bytes=%lu\n", hr, size);
    while (hr == S_OK) {
        unsigned bit;
        if (++count > 2 || size < sizeof(b.Row) || size > sizeof(b) ||
            b.Row.Flags != FLTFL_AGGREGATE_INFO_IS_MINIFILTER ||
            b.Row.Type.MiniFilter.NumberOfInstances != 0 ||
            !row(name, ARRAYSIZE(name), b.Data, size, b.Row.Type.MiniFilter.FilterNameBufferOffset,
                 b.Row.Type.MiniFilter.FilterNameLength) ||
            !row(alt, ARRAYSIZE(alt), b.Data, size, b.Row.Type.MiniFilter.FilterAltitudeBufferOffset,
                 b.Row.Type.MiniFilter.FilterAltitudeLength)) {
            hr = E_FAIL;
            break;
        }
        printf("ROW name=%ls altitude=%ls instances=%lu frame=%lu\n", name, alt,
               b.Row.Type.MiniFilter.NumberOfInstances, b.Row.Type.MiniFilter.FrameID);
        bit = !wcscmp(name, L"RegPassive") && !wcscmp(alt, L"0123456.8110") ? 1u :
              !wcscmp(name, L"RegApc") && !wcscmp(alt, L"0123456.8120") ? 2u : 0u;
        if (!bit || (mask & bit)) {
            hr = E_FAIL;
            break;
        }
        mask |= bit;
        hr = FilterFindNext(find, FilterAggregateBasicInformation, &b, sizeof(b), &size);
        printf("FilterFindNext=%08lx bytes=%lu\n", hr, size);
    }
    if (find != INVALID_HANDLE_VALUE)
        close = FilterFindClose(find);
    printf("Enumeration rows=%lu mask=%x expected=%x end=%08lx close=%08lx\n",
           count, mask, expected, hr, close);
    return !(hr == end && close == S_OK && mask == expected);
}

int main(int argc, char **argv)
{
    if (argc != 2 || !guest())
        return fail("guest/argument guard");
    if (!strcmp(argv[1], "hash"))
        return verify_files();
    if (!strcmp(argv[1], "boot"))
        return modules(0x11) || scm_image();
    if (!strcmp(argv[1], "before") || !strcmp(argv[1], "after"))
        return modules(0x13) || scm_image() || filters(0);
    if (!strcmp(argv[1], "passive"))
        return modules(0x17) || filters(1);
    if (!strcmp(argv[1], "both"))
        return modules(0x1f) || scm_image() || filters(3);
    return fail("mode");
}
