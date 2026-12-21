/*
 * FltLib user-mode volume enumeration: observe the first terminal Next.
 * WDK 22621, MSVC x86/x64: cl /TC /W4 /WX /O1 /Oi /GS- /Zl End.c /link
 *   /nodefaultlib /entry:entry /subsystem:console kernel32.lib fltLib.lib
 *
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
#define _WIN32_WINNT 0x0601
#endif
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x06010000
#endif
#include <windows.h>
#include <fltuser.h>
#include <intrin.h>
#include <stddef.h>

#define CAP 0x10010UL /* Standard header + largest even USHORT */
#define MAX_NEXT 4096UL
#define END_OF_LIST HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS)
#define BYTES_IN 0xDEADBEEFUL
#define FILL 0xA5
#define TAIL_IN 0xA5A5A5A5UL

typedef struct {
    union {
        FILTER_VOLUME_BASIC_INFORMATION basic;
        FILTER_VOLUME_STANDARD_INFORMATION standard;
        BYTE data[CAP];
    } u;
    DWORD tail;
    DWORD bytes;
} ROW;
C_ASSERT(offsetof(ROW, tail) == CAP);
static ROW row;

static void prime(void)
{
    __stosb(row.u.data, FILL, CAP);
    row.tail = TAIL_IN;
    row.bytes = BYTES_IN;
}

static char *field(char *p, const char *key, DWORD value, DWORD digits)
{
    while (*key) *p++ = *key++;
    while (digits)
        *p++ = "0123456789ABCDEF"[(value >> (4 * --digits)) & 15];
    return p;
}

static DWORD measure(HANDLE out, FILTER_VOLUME_INFORMATION_CLASS cls)
{
    HANDLE find = INVALID_HANDLE_VALUE;
    DWORD calls = 0, rc = 1, size, written;
    HRESULT first, hr;
    BOOL opened;
    char line[256], *p;

    prime();
    first = FilterVolumeFindFirst(cls, row.u.data, CAP, &row.bytes, &find);
    opened = SUCCEEDED(first) && find && find != INVALID_HANDLE_VALUE;
    hr = first;
    while (opened && hr == S_OK && row.tail == TAIL_IN && calls < MAX_NEXT) {
        prime();
        ++calls;
        hr = FilterVolumeFindNext(find, cls, row.u.data, CAP, &row.bytes);
    }

    p = field(line, "class=", (DWORD)cls, 1);
    p = field(p, " First=0x", (DWORD)first, 8);
    p = field(p, " nextCalls=0x", calls, 8);
    if (calls) p = field(p, " Next=0x", (DWORD)hr, 8);
    if (hr != S_OK) {
        DWORD i;
        /* Observe both outputs independently; never use a failure length as a bound. */
        for (i = 0; i < CAP && row.u.data[i] == FILL; ++i) {}
        p = field(p, " bytesIn=0x", BYTES_IN, 8);
        p = field(p, " bytes=0x", row.bytes, 8);
        p = field(p, " changed=", row.bytes != BYTES_IN, 1);
        p = field(p, " bufferUnchanged=", i == CAP, 1);
    }
    p = field(p, " tailIn=0x", TAIL_IN, 8);
    p = field(p, " tail=0x", row.tail, 8);
    if (hr == END_OF_LIST) rc = calls ? 0 : 2;
    else if (hr == S_OK && calls == MAX_NEXT) rc = 2;
    if (row.tail != TAIL_IN) rc = 1;
    if (opened) {
        HRESULT closed = FilterVolumeFindClose(find);
        p = field(p, " Close=0x", (DWORD)closed, 8);
        if (closed != S_OK) rc = 1;
    }
    p = field(p, " rc=", rc, 1);
    *p++ = '\r'; *p++ = '\n';
    size = (DWORD)(p - line);
    if (!WriteFile(out, line, size, &written, NULL) || written != size) return 3;
    return rc;
}

/* 0 Next EOF + intact guard + close; 1 failure; 2 empty/limit; 3 output error. */
void __cdecl entry(void)
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD basic, standard;
    if (!out || out == INVALID_HANDLE_VALUE) ExitProcess(3);
    basic = measure(out, FilterVolumeBasicInformation);
    if (basic == 3) ExitProcess(3);
    standard = measure(out, FilterVolumeStandardInformation);
    if (standard == 3) ExitProcess(3);
    if (basic == 1 || standard == 1) ExitProcess(1);
    ExitProcess(basic | standard);
}
