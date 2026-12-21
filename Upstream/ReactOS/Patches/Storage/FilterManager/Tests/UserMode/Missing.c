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
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0502
#endif
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x05020100
#endif
#include <windows.h>
#include <fltuser.h>
#include <intrin.h>

typedef struct { BYTE data[4096]; DWORD bytes; HANDLE find; } PROBE_ROW;
static PROBE_ROW rows[3];

static char *field(char *p, const char *key, ULONG_PTR value, SIZE_T digits)
{
    while (*key) *p++ = *key++;
    while (digits)
        *p++ = "0123456789ABCDEF"[(value >> (4 * --digits)) & 15];
    return p;
}

/* Exit: 0 all matched, 1 mismatch, 2 output failure, 3 unexpected close failure. */
void __cdecl entry(void)
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD i;
    if (!out || out == INVALID_HANDLE_VALUE) ExitProcess(2);
    for (i = 0; i < 3; ++i) {
        PROBE_ROW *r = &rows[i];
        char line[128], *p;
        DWORD j, rc, size, written;
        HRESULT hr;
        __stosb(r->data, 0xA5, sizeof(r->data));
        r->bytes = 0xDEADBEEFUL;
        r->find = NULL;
        hr = FilterInstanceFindFirst(L"KundowsMissing76a343", (INSTANCE_INFORMATION_CLASS)i,
                                     r->data, (DWORD)sizeof(r->data), &r->bytes, &r->find);
        for (j = 0; j < sizeof(r->data) && r->data[j] == 0xA5; ++j) {}
        rc = ((DWORD)hr == 0x801F0013UL && r->bytes == 0xDEADBEEFUL &&
              r->find == INVALID_HANDLE_VALUE && j == sizeof(r->data)) ? 0 : 1;
        p = field(line, "class=", i, 1);
        p = field(p, " hr=0x", (DWORD)hr, 8);
        p = field(p, " bytes=0x", r->bytes, 8);
        p = field(p, " find=0x", (ULONG_PTR)r->find, 2 * sizeof(HANDLE));
        p = field(p, " unchanged=", j == sizeof(r->data), 1);
        if (SUCCEEDED(hr) && r->find && r->find != INVALID_HANDLE_VALUE) {
            HRESULT closed = FilterInstanceFindClose(r->find);
            p = field(p, " close=0x", (DWORD)closed, 8);
            if (closed != S_OK) rc = 3;
        }
        p = field(p, " rc=", rc, 1);
        *p++ = '\r'; *p++ = '\n';
        size = (DWORD)(p - line);
        if (!WriteFile(out, line, size, &written, NULL) || written != size) ExitProcess(2);
        if (rc) ExitProcess(rc);
    }
    ExitProcess(0);
}
