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
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

/* Compare two interleaved filter searches, one with an exact-size retry. */
#include <windows.h>
#include <fltuser.h>

static __declspec(align(8)) BYTE buffer[65536];
static FILTER_FULL_INFORMATION *volatile heldInfo;
static volatile HRESULT heldResult;
static volatile DWORD heldBytes;
static char logline[1024], name[3 * FILTER_NAME_MAX_CHARS + 1];
static WCHAR hold[2];

static void print(const char *s)
{
    DWORD written;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    WriteFile(out, s, lstrlenA(s), &written, NULL);
    WriteFile(out, "\r\n", 2, &written, NULL);
}

static void report(const char *label, DWORD capacity, HRESULT hr, DWORD bytes)
{
    const FILTER_FULL_INFORMATION *p = (const FILTER_FULL_INFORMATION *)buffer;
    DWORD head = FIELD_OFFSET(FILTER_FULL_INFORMATION, FilterNameBuffer);
    DWORD written;
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    int n;
    wsprintfA(logline, "%s cap=%lu hr=%08lX bytes=%08lX", label, capacity, hr, bytes);
    print(logline);
    if (hr != S_OK)
        return;
    if (bytes < head || bytes > capacity || capacity > sizeof(buffer) ||
        p->FilterNameLength > bytes - head || p->FilterNameLength > FILTER_NAME_MAX_BYTES ||
        p->FilterNameLength % sizeof(WCHAR)) {
        print("record not within returned bytes");
        return;
    }
    n = WideCharToMultiByte(CP_UTF8, 0, p->FilterNameBuffer, p->FilterNameLength / sizeof(WCHAR),
                            name, sizeof(name), NULL, NULL);
    WriteFile(out, "name=", 5, &written, NULL);
    WriteFile(out, name, n, &written, NULL);
    wsprintfA(logline, " nameBytes=%u frame=%lu instances=%lu nextOffset=%lu",
              (UINT)p->FilterNameLength, p->FrameID, p->NumberOfInstances, p->NextEntryOffset);
    print(logline);
}

static HRESULT read_next(const char *label, HANDLE h, DWORD capacity, DWORD *bytes)
{
    HRESULT hr;
    *bytes = 0xfeedface;
    hr = FilterFindNext(h, FilterFullInformation, buffer, capacity, bytes);
    report(label, capacity, hr, *bytes);
    return hr;
}

void entry(void)
{
    HANDLE a = NULL, b = NULL;
    DWORD bytes = 0xfeedface, capacity;
    HRESULT hr;
    BOOL aOpen = FALSE, bOpen = FALSE;
    hr = FilterFindFirst(FilterFullInformation, buffer, sizeof(buffer), &bytes, &a);
    report("control.First", sizeof(buffer), hr, bytes);
    if (hr != S_OK || !a || a == INVALID_HANDLE_VALUE)
        goto done;
    aOpen = TRUE;
    if (!bytes || bytes > sizeof(buffer))
        goto done;
    if (GetEnvironmentVariableW(L"FLT_ENUM_HOLD", hold, 2) == 1 && hold[0] == L'1') {
        /* CDB -pvr can inspect our retained public result without suspending a
         * thread or altering target memory. No hold during normal comparison. */
        heldResult = hr;
        heldInfo = (FILTER_FULL_INFORMATION *)buffer;
        heldBytes = bytes;
        print("snapshot ready");
        Sleep(90000);
    }
    capacity = bytes;
    bytes = 0xfeedface;
    hr = FilterFindFirst(FilterFullInformation, buffer, capacity, &bytes, &b);
    report("trial.First(exact)", capacity, hr, bytes);
    if (hr != S_OK || !b || b == INVALID_HANDLE_VALUE)
        goto done;
    bOpen = TRUE;
    if (read_next("control.Next(second)", a, sizeof(buffer), &bytes) != S_OK ||
        bytes <= 1 || bytes > sizeof(buffer))
        goto done;
    capacity = bytes - 1;
    hr = read_next("trial.Next(one-short)", b, capacity, &bytes);
    capacity = (hr == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER) && bytes && bytes <= sizeof(buffer))
             ? bytes : sizeof(buffer);
    read_next("trial.Next(retry)", b, capacity, &bytes);
    read_next("control.Next(third)", a, sizeof(buffer), &bytes);
    read_next("trial.Next(after-retry)", b, sizeof(buffer), &bytes);
done:
    if (bOpen) {
        wsprintfA(logline, "trial.Close hr=%08lX", FilterFindClose(b));
        print(logline);
    }
    if (aOpen) {
        wsprintfA(logline, "control.Close hr=%08lX", FilterFindClose(a));
        print(logline);
    }
    ExitProcess(0); /* Transcript of observed calls; not a conformance score. */
}
