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
/* Offline test of the patched public functions; included sources retain their
 * own notices. File opens, device I/O and waits use only the fixture below. */
#define WIN32_NO_STATUS
#include <windef.h>
#include <winbase.h>
#define NTOS_MODE_USER
#include <ndk/iofuncs.h>
#include <ndk/obfuncs.h>
#include <ndk/rtlfuncs.h>
#include <fltuser.h>
#include <fltmgr_shared.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { printf("FAIL line %u: %s\n", __LINE__, #e); exit(1); } } while (0)
#define FILE_TOKEN  ((HANDLE)(ULONG_PTR)1)
#define EVENT_TOKEN ((HANDLE)(ULONG_PTR)2)

static struct {
    ULONG Code;
    PCWSTR Name;
    NTSTATUS Final;
    BOOL Pending;
    DWORD OpenError, Information;
    HANDLE WaitObject;
    PIO_STATUS_BLOCK Outstanding;
    unsigned Opens, FileCloses, Events, EventCloses, Submits, Waits;
} Io;

static HANDLE Open(PCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa,
                   DWORD disposition, DWORD flags, HANDLE templateFile)
{
    CHECK(!lstrcmpiW(path, L"\\\\.\\FltMgr") && access == GENERIC_WRITE && share == FILE_SHARE_WRITE);
    CHECK(!sa && disposition == OPEN_EXISTING && flags == FILE_ATTRIBUTE_NORMAL && !templateFile);
    ++Io.Opens;
    if (!Io.OpenError) return FILE_TOKEN;
    SetLastError(Io.OpenError);
    return INVALID_HANDLE_VALUE;
}

static HANDLE MakeEvent(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, PCWSTR name)
{
    CHECK(!sa && !manual && !initial && !name);
    ++Io.Events;
    return EVENT_TOKEN;
}

static BOOL Close(HANDLE h)
{
    CHECK(!Io.Outstanding);
    if (h == FILE_TOKEN) ++Io.FileCloses;
    else { CHECK(h == EVENT_TOKEN); ++Io.EventCloses; }
    return TRUE;
}

static NTSTATUS Submit(HANDLE file, HANDLE event, PIO_APC_ROUTINE apc, PVOID context,
                       PIO_STATUS_BLOCK iosb, ULONG code, PVOID in, ULONG nin, PVOID out, ULONG nout)
{
    CHECK(file == FILE_TOKEN && !apc && !context && code == Io.Code);
    if (Io.Name) {
        PFILTER_NAME packet = in;
        ULONG bytes = (ULONG)wcslen(Io.Name) * sizeof(WCHAR);
        CHECK(!event && !out && !nout);
        CHECK(nin == sizeof(USHORT) + bytes && packet->Length == bytes);
        CHECK(!memcmp(packet->FilterName, Io.Name, bytes));
    } else {
        CHECK(event == EVENT_TOKEN && nin == sizeof(FILTER_INFORMATION_CLASS));
        CHECK(*(FILTER_INFORMATION_CLASS *)in == FilterFullInformation && out && nout == 4);
    }
    ++Io.Submits;
    if (Io.Pending) {
        Io.WaitObject = event ? event : file;
        Io.Outstanding = iosb;
        iosb->Status = STATUS_PENDING;
        return STATUS_PENDING;
    }
    /* An immediate error need not write back the IOSB. */
    if (!NT_ERROR(Io.Final)) {
        iosb->Status = Io.Final;
        iosb->Information = Io.Information;
    }
    return Io.Final;
}

static NTSTATUS Wait(HANDLE object, BOOLEAN alertable, PLARGE_INTEGER timeout)
{
    CHECK(Io.Outstanding && object == Io.WaitObject && !alertable && !timeout);
    ++Io.Waits;
    Io.Outstanding->Status = Io.Final;
    Io.Outstanding->Information = Io.Information;
    Io.Outstanding = NULL;
    return STATUS_SUCCESS; /* Wait result is not the I/O result. */
}

static ULONG Dos(NTSTATUS status)
{
    /* The pinned RTL has no FLT message table. A newer host's RTL must not
     * accidentally make the old DOS-only unload path pass this test. */
    if ((((ULONG)status >> 16) & 0xfff) == FACILITY_FILTER_MANAGER)
        return ERROR_MR_MID_NOT_FOUND;
    return RtlNtStatusToDosError(status);
}

#define CreateFileW Open
#define CreateEventW MakeEvent
#define CloseHandle Close
#define NtDeviceIoControlFile Submit
#define NtWaitForSingleObject Wait
#define RtlNtStatusToDosError Dos
#include "fltlib.c"
#include "management.c"

static void Expect(const char *label, HRESULT hr, HRESULT expected)
{
    printf("%s: %08lX\n", label, (ULONG)hr);
    CHECK(hr == expected);
}

static void Service(const char *label, ULONG code, PCWSTR name, BOOL pending,
                    NTSTATUS final, DWORD openError, HRESULT expected, unsigned submits)
{
    HRESULT hr;
    ZeroMemory(&Io, sizeof(Io));
    Io.Code = code; Io.Name = name; Io.Pending = pending; Io.Final = final; Io.OpenError = openError;
    hr = code == IOCTL_FILTER_LOAD ? FilterLoad(name) : FilterUnload(name);
    Expect(label, hr, expected);
    CHECK(Io.Opens == 1 && Io.FileCloses == (openError ? 0u : 1u));
    CHECK(Io.Submits == submits && Io.Waits == (pending ? 1u : 0u));
    CHECK(!Io.Outstanding && !Io.Events && !Io.EventCloses);
}

void entry(void)
{
    PCWSTR name = L"R3StatusFixture";
    WCHAR boundary[FILTER_NAME_MAX_CHARS + 2];
    FILTER_INFORMATION_CLASS info = FilterFullInformation;
    ULONG i, buffer = 0xaaaaaaaa;
    DWORD bytes;
    HRESULT hr;

    Service("unload/absent", IOCTL_FILTER_UNLOAD, name, FALSE, STATUS_FLT_FILTER_NOT_FOUND, 0, ERROR_FLT_FILTER_NOT_FOUND, 1);
    Service("unload/veto", IOCTL_FILTER_UNLOAD, name, FALSE, STATUS_FLT_DO_NOT_DETACH, 0, ERROR_FLT_DO_NOT_DETACH, 1);
    Service("unload/pending veto", IOCTL_FILTER_UNLOAD, name, TRUE, STATUS_FLT_DO_NOT_DETACH, 0, ERROR_FLT_DO_NOT_DETACH, 1);
    Service("unload/privilege", IOCTL_FILTER_UNLOAD, name, FALSE, STATUS_PRIVILEGE_NOT_HELD, 0, HRESULT_FROM_WIN32(ERROR_PRIVILEGE_NOT_HELD), 1);
    Service("unload/pending OK", IOCTL_FILTER_UNLOAD, name, TRUE, STATUS_SUCCESS, 0, S_OK, 1);
    Service("unload/open denied", IOCTL_FILTER_UNLOAD, name, FALSE, STATUS_SUCCESS, ERROR_ACCESS_DENIED, E_ACCESSDENIED, 0);
    Service("load/OK", IOCTL_FILTER_LOAD, name, FALSE, STATUS_SUCCESS, 0, S_OK, 1);
    Service("load/already running", IOCTL_FILTER_LOAD, name, TRUE, STATUS_IMAGE_ALREADY_LOADED, 0, HRESULT_FROM_WIN32(ERROR_SERVICE_ALREADY_RUNNING), 1);
    Service("load/missing service", IOCTL_FILTER_LOAD, name, FALSE, STATUS_OBJECT_NAME_NOT_FOUND, 0, HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), 1);
    Service("unload/timeout", IOCTL_FILTER_UNLOAD, name, TRUE, STATUS_TIMEOUT, 0, HRESULT_FROM_WIN32(WAIT_TIMEOUT), 1);
    for (i = 0; i < FILTER_NAME_MAX_CHARS; ++i) boundary[i] = L'X';
    boundary[i] = 0;
    Service("load/255", IOCTL_FILTER_LOAD, boundary, FALSE, STATUS_SUCCESS, 0, S_OK, 1);
    boundary[i++] = L'X'; boundary[i] = 0;
    Service("unload/256", IOCTL_FILTER_UNLOAD, boundary, FALSE, STATUS_SUCCESS, 0, E_INVALIDARG, 0);

    ZeroMemory(&Io, sizeof(Io));
    Io.Code = IOCTL_FILTER_GET_INFO; Io.Pending = TRUE;
    Io.Final = STATUS_FLT_BUFFER_TOO_SMALL; Io.Information = 38;
    bytes = 0;
    /* Call the actual 045 transport, not a public search or named query. */
    hr = FilterpManagementControl(FILE_TOKEN, Io.Code, &info, sizeof(info), &buffer, sizeof(buffer), &bytes);
    Expect("control/pending size", hr, HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
    CHECK(bytes == 38 && buffer == 0xaaaaaaaa);
    CHECK(Io.Submits == 1 && Io.Waits == 1 && Io.Events == 1 && Io.EventCloses == 1 && !Io.FileCloses);

    ZeroMemory(&Io, sizeof(Io));
    Io.Code = IOCTL_FILTER_FIND_NEXT; Io.Final = STATUS_NO_MORE_ENTRIES;
    hr = FilterpManagementControl(FILE_TOKEN, Io.Code, &info, sizeof(info), &buffer, sizeof(buffer), &bytes);
    Expect("control/no more entries", hr, HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS));
    CHECK(bytes == 0 && buffer == 0xaaaaaaaa);
    CHECK(Io.Submits == 1 && Io.Waits == 0 && Io.Events == 1 && Io.EventCloses == 1 && !Io.FileCloses);

    ZeroMemory(&Io, sizeof(Io));
    Io.Code = IOCTL_FILTER_GET_INFO; Io.Pending = TRUE;
    Io.Final = STATUS_FLT_BUFFER_TOO_SMALL; Io.Information = 38;
    bytes = 0;
    hr = FilterGetInformation(FILE_TOKEN, FilterFullInformation, &buffer, sizeof(buffer), &bytes);
    Expect("query/pending size", hr, HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
    CHECK(bytes == 38 && buffer == 0xaaaaaaaa);
    CHECK(Io.Submits == 1 && Io.Waits == 1 && Io.Events == 1 && Io.EventCloses == 1 && !Io.FileCloses);

    ZeroMemory(&Io, sizeof(Io));
    Io.Code = IOCTL_FILTER_FIND_NEXT; Io.Final = STATUS_NO_MORE_ENTRIES;
    hr = FilterFindNext(FILE_TOKEN, FilterFullInformation, &buffer, sizeof(buffer), &bytes);
    Expect("find/end", hr, HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS));
    CHECK(Io.Submits == 1 && Io.Waits == 0 && Io.Events == 1 && Io.EventCloses == 1 && !Io.FileCloses);
    printf("PASS StatusHost (%u-bit); all device I/O was simulated\n", (unsigned)(8 * sizeof(PVOID)));
    exit(0);
}
