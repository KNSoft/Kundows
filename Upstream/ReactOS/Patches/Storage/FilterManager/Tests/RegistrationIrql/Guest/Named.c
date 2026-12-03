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
/* Public, read-only witness for the same RegPassive service before and after reload. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <fltuser.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    char path[MAX_PATH], product[32];
    DWORD cb = sizeof(product), type = 0, size = 0;
    HFILTER h = INVALID_HANDLE_VALUE;
    HMODULE f = GetModuleHandleA("fltlib.dll");
    static const WCHAR name[] = L"RegPassive", altitude[] = L"0123456.8110";
    union { FILTER_AGGREGATE_BASIC_INFORMATION Row; BYTE Data[1024]; } b;
    HRESULT hr, cl;
    HKEY key;
    LONG reg;
    USHORT no, nl, ao, al;
    if (argc != 2 || (strcmp(argv[1], "live") && strcmp(argv[1], "absent")) ||
        GetWindowsDirectoryA(path, ARRAYSIZE(path)) != sizeof("C:\\ReactOS") - 1 ||
        _stricmp(path, "C:\\ReactOS") ||
        GetFileAttributesA("C:\\REGIRQL\\EXPECT.TXT") == INVALID_FILE_ATTRIBUTES ||
        RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                      0, KEY_QUERY_VALUE, &key))
        return 2;
    reg = RegQueryValueExA(key, "ProductName", NULL, &type, (BYTE *)product, &cb);
    RegCloseKey(key);
    if (reg || type != REG_SZ || cb != sizeof("ReactOS") || memcmp(product, "ReactOS", cb) ||
        !f || !GetModuleFileNameA(f, path, ARRAYSIZE(path)) ||
        _stricmp(path, "C:\\ReactOS\\system32\\fltlib.dll"))
        return 2;
    printf("FltLib mapped: %s\n", path);
    hr = FilterCreate(name, &h);
    printf("FilterCreate(RegPassive)=%08lx handle=%s\n", hr,
           !h || h == INVALID_HANDLE_VALUE ? "invalid" : "live");
    if (!strcmp(argv[1], "absent")) {
        if (h && h != INVALID_HANDLE_VALUE) {
            FilterClose(h);
            return 1;
        }
        return !(hr == (HRESULT)0x801f0013UL && h == INVALID_HANDLE_VALUE);
    }
    if (hr != S_OK || !h || h == INVALID_HANDLE_VALUE)
        return 1;
    hr = FilterGetInformation(h, FilterAggregateBasicInformation, &b, sizeof(b), &size);
    cl = FilterClose(h);
    printf("FilterGetInformation(AggregateBasic)=%08lx bytes=%lu FilterClose=%08lx\n", hr, size, cl);
    if (hr != S_OK || cl != S_OK || size < sizeof(b.Row) || size > sizeof(b) ||
        b.Row.Flags != FLTFL_AGGREGATE_INFO_IS_MINIFILTER || b.Row.Type.MiniFilter.NumberOfInstances)
        return 1;
    no = b.Row.Type.MiniFilter.FilterNameBufferOffset;
    nl = b.Row.Type.MiniFilter.FilterNameLength;
    ao = b.Row.Type.MiniFilter.FilterAltitudeBufferOffset;
    al = b.Row.Type.MiniFilter.FilterAltitudeLength;
    if (no < sizeof(b.Row) || no > size || nl > size - no || nl != sizeof(name) - sizeof(WCHAR) ||
        memcmp(b.Data + no, name, nl) || ao < sizeof(b.Row) || ao > size || al > size - ao ||
        al != sizeof(altitude) - sizeof(WCHAR) || memcmp(b.Data + ao, altitude, al))
        return 1;
    printf("Named row name=%.*ls altitude=%.*ls instances=0\n",
           (int)(nl / sizeof(WCHAR)), (const WCHAR *)(b.Data + no),
           (int)(al / sizeof(WCHAR)), (const WCHAR *)(b.Data + ao));
    return 0;
}
