/*
 * FilterAggregateStandardInformation: public FltLib record and cursor test.
 * Adapted from Tests/UserMode/FltUserProbe.c, Tests/VM/FullCursor.c and
 * Tests/Management/ManagementHost.c; sizing cases from fmwin-live-ad26/Probe.py.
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
#include <windows.h>
#include <fltuser.h>
#include <intrin.h>
#include <stdarg.h>
#include <stddef.h>

#define STANDARD FilterAggregateStandardInformation
#define SHORT_BUFFER HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)
#define END_OF_LIST  HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS)
#define MARK ((HANDLE)(ULONG_PTR)0x11111111UL)
#define FILL 0xa5
#define CAP 0x20000UL /* Covers any USHORT altitude offset plus USHORT length. */
#define EXTRA 16UL
#define LIMIT 4096UL

typedef FILTER_AGGREGATE_STANDARD_INFORMATION ASI;
typedef FILTER_AGGREGATE_BASIC_INFORMATION ABI;
typedef FILTER_FULL_INFORMATION FULL;
C_ASSERT(sizeof(ASI) == 28 && offsetof(ASI, Type.LegacyFilter.FilterAltitudeBufferOffset) == 18 &&
         sizeof(ABI) == 24 && offsetof(FULL, FilterNameBuffer) == 14);

typedef struct {
    BYTE lead[16];
    union {
        ASI standard;
        ABI basic;
        FULL full;
        BYTE data[CAP + EXTRA + 64];
    } u;
    DWORD bytes;
} ROW;

typedef enum { First, Next, Get } API;
static DECLSPEC_ALIGN(16) ROW first, second, later, work;
static const ROW *target;
static DWORD rows, minis, emptyLegacy;
static BOOL failed, changed, mismatch;

/* Only internal labels and numbers reach this formatter. */
static void msg(const char *fmt, ...)
{
    char line[512];
    DWORD written;
    va_list args;
    va_start(args, fmt);
    wvsprintfA(line, fmt, args);
    va_end(args);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line, (DWORD)lstrlenA(line), &written, NULL);
}

static void fail(const char *tag, const char *reason)
{
    failed = TRUE;
    msg("FAIL %s: %s\r\n", tag, reason);
}

static BOOL intact(const BYTE *p, DWORD count)
{
    while (count--) if (*p++ != FILL) return FALSE;
    return TRUE;
}

static BOOL equal(const BYTE *a, const BYTE *b, DWORD count)
{
    while (count--) if (*a++ != *b++) return FALSE;
    return TRUE;
}

static BOOL same(const ROW *a, const ROW *b)
{
    return a->bytes == b->bytes && equal(a->u.data, b->u.data, a->bytes);
}

/* Aligned, even, bounded spans. Never pass a path or truncated name to Create. */
static BOOL text(const BYTE *p, DWORD bytes, BOOL key)
{
    const WCHAR *s = (const void *)p;
    DWORD i, count = bytes / 2;
    for (i = 0; i < count; ++i) {
        if (!s[i] || IS_LOW_SURROGATE(s[i])) return FALSE;
        if (key && (s[i] == L'\\' || s[i] == L'/')) return FALSE;
        if (IS_HIGH_SURROGATE(s[i])) {
            ++i;
            if (i == count || !IS_LOW_SURROGATE(s[i])) return FALSE;
        }
    }
    return TRUE;
}

/* The caller has bounded bytes by the offer. Read only the active arm. */
static BOOL layout(const ROW *r, const char *tag)
{
    const ASI *s = &r->u.standard;
    DWORD head, n, a, no, ao;
    if (r->bytes < 8 || s->NextEntryOffset) return FALSE;
    if (s->Flags == FLTFL_ASI_IS_MINIFILTER) {
        head = 28;
        if (r->bytes < head || s->Type.MiniFilter.Flags) return FALSE;
        n = s->Type.MiniFilter.FilterNameLength;
        no = s->Type.MiniFilter.FilterNameBufferOffset;
        a = s->Type.MiniFilter.FilterAltitudeLength;
        ao = s->Type.MiniFilter.FilterAltitudeBufferOffset;
        if (n > FILTER_NAME_MAX_BYTES || !a) return FALSE;
    } else if (s->Flags == FLTFL_ASI_IS_LEGACYFILTER) {
        head = 20;
        if (r->bytes < head || s->Type.LegacyFilter.Flags) return FALSE;
        n = s->Type.LegacyFilter.FilterNameLength;
        no = s->Type.LegacyFilter.FilterNameBufferOffset;
        a = s->Type.LegacyFilter.FilterAltitudeLength;
        ao = s->Type.LegacyFilter.FilterAltitudeBufferOffset;
    } else return FALSE;

    /* All four fields are USHORTs widened before arithmetic. Empty legacy
     * altitude starts at the end of the row; it contributes no WCHAR. */
    if (!n || ((n | a) & 1) || no != head || ao != head + n || r->bytes != ao + a)
        return FALSE;
    if (!text(r->u.data + no, n, s->Flags == FLTFL_ASI_IS_MINIFILTER) ||
        !text(r->u.data + ao, a, FALSE)) return FALSE;
    if (tag) {
        msg("%s type=%lu name=%lu+%lu altitude=%lu+%lu", tag, s->Flags, no, n, ao, a);
        if (s->Flags == FLTFL_ASI_IS_MINIFILTER)
            msg(" frame=%lu instances=%lu", s->Type.MiniFilter.FrameID, s->Type.MiniFilter.NumberOfInstances);
        msg("\r\n");
    }
    return TRUE;
}

/* Establish ownership before checking status, guards or record contents. */
static HANDLE take(const char *tag, HRESULT hr, HANDLE h)
{
    if (FAILED(hr)) {
        if (h != INVALID_HANDLE_VALUE) fail(tag, "expected INVALID_HANDLE_VALUE");
        return NULL;
    }
    if (h && h != INVALID_HANDLE_VALUE && h != MARK) return h;
    fail(tag, "no handle transferred");
    return NULL;
}

static void closeSearch(HANDLE *h)
{
    if (*h && FilterFindClose(*h) != S_OK) fail("FilterFindClose", "close failed");
    *h = NULL;
}

static HRESULT query(const char *tag, API api, HANDLE *h, FILTER_INFORMATION_CLASS cls,
                     DWORD cap, ROW *r)
{
    HANDLE out = MARK;
    HRESULT hr;
    DWORD used;
    const char *where = tag ? tag : "scan";
    if (!cap || cap > CAP + EXTRA || (api != First && !*h)) {
        fail(where, "invalid test input");
        return E_FAIL;
    }
    __stosb((BYTE *)r, FILL, sizeof(*r));
    r->bytes = 0xccccccccUL;
    if (api == First) {
        hr = FilterFindFirst(cls, r->u.data, cap, &r->bytes, &out);
        *h = take(where, hr, out);
    } else if (api == Next) {
        hr = FilterFindNext(*h, cls, r->u.data, cap, &r->bytes);
    } else {
        hr = FilterGetInformation(*h, cls, r->u.data, cap, &r->bytes);
    }
    if (tag || hr != S_OK)
        msg("%s cap=%lu hr=%08lX bytes=%lu%s\r\n", where, cap, (DWORD)hr, r->bytes,
            api == First && out == INVALID_HANDLE_VALUE ? " handle=invalid" : "");

    used = hr == S_OK && r->bytes <= cap ? r->bytes : 0;
    if (!intact(r->lead, sizeof(r->lead)) ||
        !intact(r->u.data + used, (DWORD)sizeof(r->u.data) - used))
        fail(where, "write outside returned data");
    if (hr == S_OK) {
        if (!used || (cls == STANDARD && !layout(r, cap == CAP ? tag : NULL)))
            fail(where, "bad size or layout");
    } else if (hr == SHORT_BUFFER) {
        if (!(cap & 1) || r->bytes != cap + 1) fail(where, "wrong required size");
    } else if (hr != END_OF_LIST || api == Get || r->bytes != 0) {
        fail(where, "unexpected result");
    }
    return failed ? E_FAIL : hr;
}

/* Keep two cursor witnesses and, only if necessary, one later mini. */
static void scan(BOOL verify)
{
    HANDLE h = NULL;
    DWORD total = 0, count = 0, empty = 0;
    for (;;) {
        ROW *slot = !total ? &first : total == 1 ? &second : NULL;
        ROW *r = verify ? &work : slot ? slot : target ? &work : &later;
        const char *tag = verify || !slot ? NULL : !total ? "First.ref" : "Next.ref";
        HRESULT hr = query(tag, total ? Next : First, &h, STANDARD, CAP, r);
        if (hr != S_OK) break;
        if (++total > LIMIT) { fail("scan", "row limit exceeded"); break; }
        if (verify && slot && !same(r, slot)) changed = TRUE;
        if (r->u.standard.Flags == FLTFL_ASI_IS_MINIFILTER) {
            if (++count == 1) {
                if (!verify) target = r;
                else if (!target || !same(r, target)) changed = TRUE;
            }
        } else if (!r->u.standard.Type.LegacyFilter.FilterAltitudeLength) ++empty;
    }
    closeSearch(&h);
    if (!verify) {
        rows = total;
        minis = count;
        emptyLegacy = empty;
    } else if (total != rows || count != minis || empty != emptyLegacy) changed = TRUE;
}

/* A fresh full-size scan distinguishes observed churn from a stable mismatch.
 * Malformed records, counts, handles and writes always fail independently. */
static BOOL trial(const char *tag, API api, HANDLE *h, const ROW *ref, DWORD cap)
{
    HRESULT hr = query(tag, api, h, STANDARD, cap, &work);
    if (failed) return FALSE;
    if (cap < ref->bytes ? hr == SHORT_BUFFER && work.bytes == ref->bytes :
                           hr == S_OK && same(&work, ref)) return TRUE;
    mismatch = TRUE;
    msg("%s differs from reference\r\n", tag);
    return FALSE;
}

/* Basic has the same mixed order, but its legacy arm contains only a name. */
static BOOL basic(const char *tag, API api, HANDLE *h, const ROW *ref)
{
    const ASI *s = &ref->u.standard;
    const ABI *b = &work.u.basic;
    DWORD n, a;
    if (query(tag, api, h, FilterAggregateBasicInformation, CAP, &work) != S_OK) return FALSE;
    if (s->Flags == FLTFL_ASI_IS_LEGACYFILTER) {
        n = s->Type.LegacyFilter.FilterNameLength;
        return work.bytes == 12 + n && !b->NextEntryOffset && b->Flags == FLTFL_AGGREGATE_INFO_IS_LEGACYFILTER &&
               b->Type.LegacyFilter.FilterNameLength == n && b->Type.LegacyFilter.FilterNameBufferOffset == 12 &&
               equal(work.u.data + 12, ref->u.data + 20, n);
    }
    n = s->Type.MiniFilter.FilterNameLength;
    a = s->Type.MiniFilter.FilterAltitudeLength;
    return work.bytes == 24 + n + a && !b->NextEntryOffset && b->Flags == FLTFL_AGGREGATE_INFO_IS_MINIFILTER &&
           b->Type.MiniFilter.FrameID == s->Type.MiniFilter.FrameID &&
           b->Type.MiniFilter.NumberOfInstances == s->Type.MiniFilter.NumberOfInstances &&
           b->Type.MiniFilter.FilterNameBufferOffset == 24 && b->Type.MiniFilter.FilterNameLength == n &&
           b->Type.MiniFilter.FilterAltitudeBufferOffset == 24 + n && b->Type.MiniFilter.FilterAltitudeLength == a &&
           equal(work.u.data + 24, ref->u.data + 28, n + a);
}

static void cursors(void)
{
    HANDLE h = NULL;
    if (!basic("First.basic", First, &h, &first) ||
        (rows >= 2 && !basic("Next.basic", Next, &h, &second))) {
        mismatch = TRUE;
        msg("Basic cursor differs from reference\r\n");
    }
    closeSearch(&h);
    if (failed) return;
    trial("First.short", First, &h, &first, first.bytes - 1);
    closeSearch(&h);
    if (failed) return;
    if (trial("First.exact", First, &h, &first, first.bytes) && rows >= 2 &&
        trial("Next.short", Next, &h, &second, second.bytes - 1))
        trial("Next.retry.exact", Next, &h, &second, second.bytes);
    closeSearch(&h);
    if (failed) return;
    if (trial("First.spare", First, &h, &first, first.bytes + EXTRA) && rows >= 2)
        trial("Next.spare", Next, &h, &second, second.bytes + EXTRA);
    closeSearch(&h);
}

/* Compare the same open mini, not equal ordinals in a mini-only search. */
static void controls(HFILTER h)
{
    const ASI *s = &target->u.standard;
    const FULL *f = &work.u.full;
    DWORD n = s->Type.MiniFilter.FilterNameLength;
    DWORD frame = s->Type.MiniFilter.FrameID, count = s->Type.MiniFilter.NumberOfInstances;
    if (query("Get.full", Get, &h, FilterFullInformation, CAP, &work) != S_OK ||
        work.bytes != 14 + n || f->NextEntryOffset || f->FilterNameLength != n ||
        f->FrameID != frame || f->NumberOfInstances != count ||
        !equal(work.u.data + 14, target->u.data + 28, n))
        fail("Get.full", "mini control mismatch");
    if (!failed && !basic("Get.basic", Get, &h, target))
        fail("Get.basic", "mini control mismatch");
}

static void named(void)
{
    WCHAR name[FILTER_NAME_MAX_CHARS + 1];
    DWORD n = target->u.standard.Type.MiniFilter.FilterNameLength, size = target->bytes;
    HFILTER out = MARK, h;
    HRESULT hr;
    __movsb((BYTE *)name, target->u.data + 28, n);
    name[n / sizeof(WCHAR)] = 0;
    hr = FilterCreate(name, &out);
    h = take("FilterCreate", hr, out);
    msg("FilterCreate hr=%08lX\r\n", (DWORD)hr);
    if (hr != S_OK) fail("FilterCreate", "cannot open enumerated mini");
    if (!h) return;
    if (!failed && trial("Get.ref", Get, &h, target, CAP) &&
        trial("Get.short", Get, &h, target, size - 1) &&
        trial("Get.exact", Get, &h, target, size) &&
        trial("Get.spare", Get, &h, target, size + EXTRA))
        controls(h);
    if (FilterClose(h) != S_OK) fail("FilterClose", "close failed");
}

void __cdecl entry(void)
{
    DWORD rc;
    scan(FALSE);
    if (!failed && rows) cursors();
    if (!failed && target) named();
    if (!failed) scan(TRUE);
    if (!failed && mismatch && !changed) fail("comparison", "stable reference mismatch");
    if (!failed) {
        if (rows < 2) msg("INCOMPLETE need two rows\r\n");
        if (!target) msg("INCOMPLETE no minifilter\r\n");
        if (changed) msg("INCOMPLETE reference changed\r\n");
    }
    rc = failed ? 1 : (rows < 2 || !target || changed) ? 2 : 0;
    msg("%s rows=%lu mini=%lu legacy=%lu emptyLegacy=%lu exit=%lu\r\n",
        rc == 1 ? "FAIL" : rc == 2 ? "INCOMPLETE" : "PASS", rows, minis, rows - minis, emptyLegacy, rc);
    ExitProcess(rc);
}
