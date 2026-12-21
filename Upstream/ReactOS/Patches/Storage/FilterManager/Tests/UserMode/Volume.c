/*
 * Windows FltLib: first two volume rows, one-byte-short Next and a
 * different-class exact retry on the same cursor. No names in the log.
 * MSVC x86/x64: cl /TC /W4 /WX /O1 /Oi /GS- /Zl Volume.c /link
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

#define BASIC FilterVolumeBasicInformation
#define STANDARD FilterVolumeStandardInformation
#define SHORT_BUFFER HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)
#define END_OF_LIST HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS)
#define CAP 0x10010UL /* 18 + largest even USHORT */
#define FILL 0xA5

typedef FILTER_VOLUME_INFORMATION_CLASS VOL_CLASS;
typedef FILTER_VOLUME_BASIC_INFORMATION VBI;
typedef FILTER_VOLUME_STANDARD_INFORMATION VSI;
C_ASSERT(BASIC == 0 && STANDARD == 1 && offsetof(VBI, FilterVolumeName) == 2 &&
         offsetof(VSI, FilterVolumeNameLength) == 16 && offsetof(VSI, FilterVolumeName) == 18);

typedef struct {
    union { VBI basic; VSI standard; BYTE data[CAP + 16]; } u;
    DWORD bytes;
} ROW;
typedef enum { Capture, Verify, Exact, OneShort } STEP;
static ROW refs[2][2], work;
static HANDLE out;
static BOOL failed, mismatch, ioError;
static const char *incomplete;

static char *field(char *p, const char *key, ULONG_PTR value, SIZE_T digits)
{
    while (*key) *p++ = *key++;
    while (digits)
        *p++ = "0123456789ABCDEF"[(value >> (4 * --digits)) & 15];
    return p;
}

static void emit(char *line, char *p)
{
    DWORD size, written;
    *p++ = '\r'; *p++ = '\n';
    size = (DWORD)(p - line);
    if (!WriteFile(out, line, size, &written, NULL) || written != size) ioError = TRUE;
}

/* At +16 the Standard row contains the entire Basic counted name. */
static BOOL same(const ROW *a, const ROW *b, DWORD skip)
{
    DWORD i;
    if (a->bytes + skip != b->bytes) return FALSE;
    for (i = 0; i < a->bytes; ++i)
        if (a->u.data[i] != b->u.data[skip + i]) return FALSE;
    return TRUE;
}

/* cursor is the expected zero-based ordinal, witnessed by the exact replay. */
static BOOL query(HANDLE *h, VOL_CLASS cls, DWORD cursor, STEP step)
{
    static const char *const tags[] = { "ref", "verify", "exact", "short" };
    ROW *ref = &refs[cls][cursor], *r = step == Capture ? ref : &work;
    DWORD cap = step == OneShort ? ref->bytes - 1 : step == Exact ? ref->bytes : CAP;
    DWORD head = cls == BASIC ? 2 : 18, i, n = 0;
    HANDLE find = *h;
    HRESULT hr;
    BOOL valid = FALSE, equal = FALSE, tail;
    char line[320], *p;

    __stosb(r->u.data, FILL, sizeof(r->u.data));
    r->bytes = 0xDEADBEEFUL;
    if (!cursor) {
        hr = FilterVolumeFindFirst(cls, r->u.data, cap, &r->bytes, &find);
        if (SUCCEEDED(hr) && find && find != INVALID_HANDLE_VALUE) *h = find;
        else if (SUCCEEDED(hr) || find != INVALID_HANDLE_VALUE) failed = TRUE;
    } else {
        hr = FilterVolumeFindNext(find, cls, r->u.data, cap, &r->bytes);
    }

    /* Failure must leave even the offered bytes untouched. */
    i = hr == S_OK && r->bytes <= cap ? r->bytes : 0;
    while (i < sizeof(r->u.data) && r->u.data[i] == FILL) ++i;
    tail = i == sizeof(r->u.data);
    p = field(line, tags[step], 0, 0);
    p = field(p, cursor ? ".Next cursor=" : ".First cursor=", cursor, 1);
    p = field(p, " class=", (DWORD)cls, 1);
    p = field(p, " find=0x", (ULONG_PTR)find, 2 * sizeof(HANDLE));
    p = field(p, " cap=0x", cap, 8);
    p = field(p, " hr=0x", (DWORD)hr, 8);
    p = field(p, " bytes=0x", r->bytes, 8);
    p = field(p, " tail=", tail, 1);
    if (hr == S_OK && r->bytes >= head && r->bytes <= cap) {
        const VSI *s = &r->u.standard;
        n = cls == BASIC ? r->u.basic.FilterVolumeNameLength : s->FilterVolumeNameLength;
        valid = !(n & 1) && r->bytes == head + n;
        if (cls == STANDARD) {
            if (s->NextEntryOffset) valid = FALSE;
            p = field(p, " next=0x", s->NextEntryOffset, 8);
            p = field(p, " flags=0x", s->Flags, 8);
            p = field(p, " frame=0x", s->FrameID, 8);
            p = field(p, " fs=0x", (DWORD)s->FileSystemType, 8);
        }
        p = field(p, " nameBytes=0x", n, 4);
        for (i = head; valid && i < r->bytes; i += 2)
            if (!r->u.data[i] && !r->u.data[i + 1]) valid = FALSE;
    }
    if (hr == S_OK) p = field(p, " layout=", valid, 1);
    if (step != Capture) {
        p = field(p, " refBytes=0x", ref->bytes, 8);
        if (hr == S_OK) {
            equal = valid && same(r, ref, 0);
            p = field(p, " same=", equal, 1);
        } else if (hr == SHORT_BUFFER) {
            p = field(p, " needEq=", r->bytes == ref->bytes, 1);
        }
    }
    emit(line, p);

    if (!tail || (hr == S_OK && !valid) ||
        (hr != S_OK && hr != SHORT_BUFFER && hr != END_OF_LIST)) failed = TRUE;
    if (failed || ioError) return FALSE;
    if (step == Capture || step == Verify) {
        if (hr == END_OF_LIST) incomplete = "INCOMPLETE fewer than two rows";
        else if (hr != S_OK) failed = TRUE;
        else if (!n) incomplete = "INCOMPLETE unnamed row";
        else if (step == Verify && !equal) incomplete = "INCOMPLETE reference changed";
        return !failed && !incomplete;
    }
    if (step == OneShort ? hr == SHORT_BUFFER && r->bytes == ref->bytes : equal) return TRUE;
    mismatch = TRUE;
    return FALSE;
}

/* The two controls use one class each. Trials switch only after short Next. */
static void pair(VOL_CLASS cls, STEP step)
{
    HANDLE h = NULL;
    if (failed || ioError || incomplete) return;
    if (query(&h, cls, 0, step)) {
        if (step != Exact) query(&h, cls, 1, step);
        else if (query(&h, cls, 1, OneShort))
            query(&h, cls == BASIC ? STANDARD : BASIC, 1, Exact);
    }
    if (h) {
        HRESULT hr = FilterVolumeFindClose(h);
        char line[80], *p = field(line, "Close find=0x", (ULONG_PTR)h, 2 * sizeof(HANDLE));
        emit(line, field(p, " hr=0x", (DWORD)hr, 8));
        if (hr != S_OK) failed = TRUE;
    }
}

/* Exit 0 pass, 1 contract failure, 2 insufficient/changing evidence, 3 output error. */
void __cdecl entry(void)
{
    char line[96], *p;
    DWORD rc;
    out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE) ExitProcess(3);
    pair(BASIC, Capture);
    pair(STANDARD, Capture);
    if (!failed && !ioError && !incomplete) {
        BOOL first = same(&refs[BASIC][0], &refs[STANDARD][0], 16);
        BOOL second = same(&refs[BASIC][1], &refs[STANDARD][1], 16);
        p = field(line, "Basic/Standard same0=", first, 1);
        emit(line, field(p, " same1=", second, 1));
        if (!first || !second) mismatch = TRUE;
        else if (same(&refs[BASIC][0], &refs[BASIC][1], 0))
            incomplete = "INCOMPLETE indistinguishable names";
        else {
            pair(BASIC, Exact);
            pair(STANDARD, Exact);
        }
        pair(BASIC, Verify);
        pair(STANDARD, Verify);
    }
    if (ioError) ExitProcess(3);
    if (!incomplete && mismatch) failed = TRUE;
    rc = failed ? 1 : incomplete ? 2 : 0;
    p = field(line, failed ? "FAIL" : incomplete ? incomplete : "PASS", 0, 0);
    emit(line, field(p, " exit=", rc, 1));
    ExitProcess(ioError ? 3 : rc);
}
