/*
 * Source-bound registration, indexed enumeration and unregistration. No
 * Windows system driver or private control device is opened by this test.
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
/* Keep the existing suite's DDK declarations, assertions, Query.c, Dispatch.c
 * and buffer-copy model intact. Run its DDI and control cases before our own. */
#define entry ManagementSuiteEntry
#include "../Management/ManagementHost.c"
#undef entry

DRIVER_DATA DriverData;
static DRIVER_OBJECT Drivers[24];
static LONG References[RTL_NUMBER_OF(Drivers)], Registered[RTL_NUMBER_OF(Drivers)];
static ERESOURCE IopDatabaseResource;
static LIST_ENTRY IopFsNotifyChangeQueueHead;
static ULONG DbLock, DbBlocks, ArrayBlocks, Calls, Additions, NextExtra;
static BOOLEAN FailAllocation;
static LONG RemoveAfterCopy = -1;

static BOOLEAN AcquireDb(PERESOURCE R, BOOLEAN Wait)
{
    CHECK(R == &IopDatabaseResource && Critical && Wait && !DbLock && !ListLocks && !InstanceLocks);
    ++DbLock;
    return TRUE;
}

static void ReleaseDb(PERESOURCE R)
{
    CHECK(R == &IopDatabaseResource && DbLock == 1);
    --DbLock;
}

static void DriverRef(PDRIVER_OBJECT D)
{
    CHECK(D >= Drivers && D < Drivers + RTL_NUMBER_OF(Drivers));
    ++References[D - Drivers];
}

static void DriverDrop(PDRIVER_OBJECT D)
{
    CHECK(D >= Drivers && D < Drivers + RTL_NUMBER_OF(Drivers) && References[D - Drivers] > 0);
    --References[D - Drivers];
}

#define TAG_FS_CHANGE_NOTIFY 'nFaT'
static PVOID PoolGet(POOL_TYPE Pool, SIZE_T Size, ULONG Tag)
{
    CHECK(Pool == PagedPool && Size);
    if (Tag == FM_TAG_DRIVER_LIST) {
        CHECK(!DbLock && !ListLocks && !InstanceLocks);
        if (FailAllocation) return NULL;
        ++ArrayBlocks;
    } else {
        CHECK(DbLock && Tag == TAG_FS_CHANGE_NOTIFY);
        ++DbBlocks;
    }
    return malloc(Size);
}

static void PoolDrop(PVOID Ptr, ULONG Tag)
{
    CHECK(Ptr != NULL);
    if (Tag == FM_TAG_DRIVER_LIST) { CHECK(ArrayBlocks == 1 && !DbLock); --ArrayBlocks; }
    else { CHECK(DbLock && DbBlocks && Tag == TAG_FS_CHANGE_NOTIFY); --DbBlocks; }
    free(Ptr);
}

#undef ExAcquireResourceExclusiveLite
#undef ExReleaseResourceLite
#undef ExAllocatePoolWithTag
#undef ExFreePoolWithTag
#undef ObReferenceObject
#undef ObDereferenceObject
#define ExAcquireResourceExclusiveLite AcquireDb
#define ExReleaseResourceLite ReleaseDb
#define ExAllocatePoolWithTag PoolGet
#define ExFreePoolWithTag PoolDrop
#define ObReferenceObject(D) DriverRef(D)
#define ObDereferenceObject(D) DriverDrop(D)
/* No registered filesystems/volumes are needed to create a registered-filter record. */
#define IopNotifyAlreadyRegisteredFileSystems(L,R,S) ((void)0)
#include "IoList.inc"

static VOID NTAPI Notify(PDEVICE_OBJECT D, BOOLEAN Active)
{
    UNREFERENCED_PARAMETER(D);
    UNREFERENCED_PARAMETER(Active);
}

static VOID NTAPI OtherNotification(PDEVICE_OBJECT D, BOOLEAN Active)
{
    UNREFERENCED_PARAMETER(D);
    CHECK(Active); /* No filesystems in the fixture; this routine is not called. */
}

static void Add(ULONG N, PCWSTR Name)
{
    CHECK(!Registered[N]);
    RtlInitUnicodeString(&Drivers[N].DriverName, Name);
    CHECK(TestIoRegisterFsRegistrationChange(&Drivers[N], Notify) == STATUS_SUCCESS);
    Registered[N] = 1;
}

static void Remove(ULONG N)
{
    CHECK(Registered[N] == 1);
    TestIoUnregisterFsRegistrationChange(&Drivers[N], Notify);
    Registered[N] = 0;
}

/* Deterministic changes between sizing and fill, and after a referenced copy. */
static NTSTATUS Capture(PDRIVER_OBJECT *List, ULONG Size, PULONG Count)
{
    NTSTATUS S = TestIoEnumerateRegisteredFiltersList(List, Size, Count);
    ++Calls;
    if (S == STATUS_BUFFER_TOO_SMALL && Additions) {
        --Additions;
        Add(NextExtra++, L"\\FileSystem\\NewPeer");
    }
    if (NT_SUCCESS(S) && RemoveAfterCopy >= 0) {
        Remove((ULONG)RemoveAfterCopy);
        CHECK(References[RemoveAfterCopy] > 0);
        RemoveAfterCopy = -1;
    }
    return S;
}
#define IoEnumerateRegisteredFiltersList Capture
#include "Aggregate.c"

/* Run the actual pin's ListFilters with ordinary in-process query results.
 * Observe the chosen class, First/Next, displayed rows and matching Close. */
#include "resource.h"
static ULONG CliFirst, CliNext, CliClose, CliPrinted, CliErrors, CliHeader;
static const ULONG CliCookie = 42;
static LONG FilterCliRead(ULONG Index, FILTER_INFORMATION_CLASS Class, PVOID Buffer, ULONG Size, PULONG Bytes)
{
    NTSTATUS Status = FltEnumerateFilterInformation(Index, Class, Buffer, Size, Bytes);
    if (Status == STATUS_SUCCESS) return 0;
    if (Status == STATUS_NO_MORE_ENTRIES) return (LONG)0x80070103;
    CHECK(Status == STATUS_INVALID_PARAMETER);
    return (LONG)0x80070057;
}
static LONG CliFindFirst(FILTER_INFORMATION_CLASS Class, PVOID Buffer, ULONG Size, PULONG Bytes, PHANDLE Handle)
{
    LONG Result;
    CHECK(Class == (CliFirst ? FilterFullInformation : FilterAggregateStandardInformation));
    ++CliFirst;
    Result = FilterCliRead(0, Class, Buffer, Size, Bytes);
    *Handle = Result >= 0 ? (HANDLE)&CliCookie : (HANDLE)(LONG_PTR)-1;
    return Result;
}
static LONG CliFindNext(HANDLE Handle, FILTER_INFORMATION_CLASS Class, PVOID Buffer, ULONG Size, PULONG Bytes)
{
    CHECK(Handle == &CliCookie && Class == FilterFullInformation);
    return FilterCliRead(++CliNext, Class, Buffer, Size, Bytes);
}
static LONG CliFindClose(HANDLE Handle)
{
    CHECK(Handle == &CliCookie); ++CliClose;
    return 0;
}
static void CliPrint(PVOID Row, ULONG NewStyle)
{
    PFILTER_FULL_INFORMATION F = Row;
    PFLT_FILTER Wanted = CliPrinted ? &Bottom : &Top;
    CHECK(!NewStyle && !F->NextEntryOffset && F->FilterNameLength == Wanted->Name.Length);
    CHECK(!memcmp(F->FilterNameBuffer, Wanted->Name.Buffer, F->FilterNameLength));
    ++CliPrinted;
}
static void CliMessage(ULONG Id, ...)
{
    if (Id == IDS_ERROR_FILTERS) ++CliErrors;
    else { CHECK(Id == IDS_DISPLAY_FILTERS2); ++CliHeader; }
}
#ifndef SUCCEEDED
#define SUCCEEDED(S) ((LONG)(S) >= 0)
#endif
#ifndef ERROR_NO_MORE_ITEMS
#define ERROR_NO_MORE_ITEMS 259
#endif
#ifndef HRESULT_FROM_WIN32
#define HRESULT_FROM_WIN32(X) ((LONG)(0x80070000 | (X)))
#endif
#define BYTE UCHAR
#define BOOL LONG
#define HRESULT LONG
#define FilterFindFirst CliFindFirst
#define FilterFindNext CliFindNext
#define FilterFindClose CliFindClose
#define PrintFilterInfo CliPrint
#define LoadAndPrintString CliMessage
#define PrintErrorText(H) ((void)(H))
#define wprintf(...) ((void)0)
#include "ListFilters.inc"

static void Balanced(void)
{
    ULONG i;
    CHECK(!DbLock && !ArrayBlocks && !Critical && !ListLocks && !InstanceLocks && !CursorLocks);
    for (i = 0; i < RTL_NUMBER_OF(Drivers); ++i)
        CHECK(References[i] == Registered[i]);
}

static void VerifyLegacy(RESULT *R, ULONG Bytes, PCWSTR Name)
{
    USHORT N = (USHORT)(wcslen(Name) * sizeof(WCHAR));
    CHECK(Bytes == 12u + N && !R->Basic.NextEntryOffset);
    CHECK(R->Basic.Flags == FLTFL_AGGREGATE_INFO_IS_LEGACYFILTER);
    CHECK(R->Basic.Type.LegacyFilter.FilterNameLength == N &&
          R->Basic.Type.LegacyFilter.FilterNameBufferOffset == 12);
    CHECK(!memcmp(R->Bytes + 12, Name, N) && R->Bytes[Bytes] == 0xdd);
}

static void LegacyRow(ULONG Index, PCWSTR Expected)
{
    RESULT R;
    ULONG Need, N;
    CHECK(FltEnumerateFilterInformation(Index, FilterAggregateBasicInformation, NULL, 0, &Need)
          == STATUS_BUFFER_TOO_SMALL && Need >= 12);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(FltEnumerateFilterInformation(Index, FilterAggregateBasicInformation, &R, Need - 1, &N)
          == STATUS_BUFFER_TOO_SMALL && N == Need && R.Bytes[0] == 0xdd);
    CHECK(FltEnumerateFilterInformation(Index, FilterAggregateBasicInformation, &R, Need, &N)
          == STATUS_SUCCESS);
    VerifyLegacy(&R, N, Expected);
    Balanced();
}

static void Search(void)
{
    FILE_OBJECT A = {0}, B = {0};
    FLT_CTL_OPEN Open = { FLT_CTL_FILTER_SEARCH, 0 };
    FILTER_INFORMATION_CLASS Class = FilterAggregateBasicInformation;
    RESULT R;
    ULONG N, Need;
    CHECK(Control(&A, IOCTL_FILTER_CREATE, &Open, sizeof(Open), NULL, 0, &N) == STATUS_SUCCESS);
    CHECK(Control(&B, IOCTL_FILTER_CREATE, &Open, sizeof(Open), NULL, 0, &N) == STATUS_SUCCESS);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_FIRST, &Class, sizeof(Class), &R, 1, &Need) ==
          STATUS_FLT_BUFFER_TOO_SMALL && R.Bytes[0] == 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_FIRST, &Class, sizeof(Class), &R, Need, &N) == STATUS_SUCCESS);
    VerifyLegacy(&R, N, L"Upper");
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_NEXT, &Class, sizeof(Class), &R, 1, &Need) ==
          STATUS_FLT_BUFFER_TOO_SMALL && R.Bytes[0] == 0xdd);
    CHECK(Control(&B, IOCTL_FILTER_FIND_FIRST, &Class, sizeof(Class), &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyLegacy(&R, N, L"Upper");
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_NEXT, &Class, sizeof(Class), &R, Need, &N) == STATUS_SUCCESS);
    VerifyBasic(&R, N, &Top);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_NEXT, &Class, sizeof(Class), &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyLegacy(&R, N, L"Lower");
    CHECK(Control(&A, IOCTL_FILTER_FIND_NEXT, &Class, sizeof(Class), &R, sizeof(R), &N) ==
          STATUS_NO_MORE_ENTRIES && !N);
    CloseFile(&A); CloseFile(&B);
    Balanced();
}

static void CheckAggregate(void)
{
    static WCHAR Counted[] = {L'\\', L'D', L'\\', 0x03a9, L'!', L'Q'};
    ULONG N, i, StartCalls;
    RESULT R;
    DriverData.DriverObject = &Drivers[0];
    InitializeListHead(&FilterList);
    InitializeListHead(&IopFsNotifyChangeQueueHead);
    Add(1, L"\\FileSystem\\Lower");
    Add(0, L"\\FileSystem\\ManagerFixture");
    Add(2, L"\\Driver\\Upper");
    Publish(&Top, L"MiniTop", L"200", 0);
    Publish(&Bottom, L"MiniBottom", L"100", 3);
    LegacyRow(0, L"Upper");
    LegacyRow(3, L"Lower");
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(FltEnumerateFilterInformation(1, FilterAggregateBasicInformation, &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyBasic(&R, N, &Top);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(FltEnumerateFilterInformation(2, FilterAggregateBasicInformation, &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyBasic(&R, N, &Bottom);
    CHECK(FltEnumerateFilterInformation(4, FilterAggregateBasicInformation, &R, sizeof(R), &N) ==
          STATUS_NO_MORE_ENTRIES && !N);
    StartCalls = Calls;
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(FltEnumerateFilterInformation(0, FilterFullInformation, &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyFull(&R, N, &Top);
    CHECK(FltEnumerateFilterInformation(2, FilterFullInformation, &R, sizeof(R), &N) ==
          STATUS_NO_MORE_ENTRIES && !N);
    CHECK(FltEnumerateFilterInformation(0, FilterAggregateStandardInformation, &R, sizeof(R), &N) ==
          STATUS_INVALID_PARAMETER && !N && Calls == StartCalls);
    ListFilters();
    CHECK(CliFirst == 2 && CliNext == 2 && CliClose == 1 && CliPrinted == 2);
    CHECK(!CliErrors && CliHeader == 1 && Calls == StartCalls);
    RemoveEntryList(&Bottom.Base.PrimaryLink);
    Search();

    /* More peers than the inline array, plus a registration between calls. */
    for (i = 3; i < 10; ++i) Add(i, L"\\Driver\\Peer");
    NextExtra = 10;
    Additions = 1;
    StartCalls = Calls;
    LegacyRow(0, L"NewPeer");
    CHECK(Calls > StartCalls + 3 && NextExtra == 11);
    FailAllocation = TRUE;
    CHECK(FltEnumerateFilterInformation(0, FilterAggregateBasicInformation, &R, sizeof(R), &N) ==
          STATUS_INSUFFICIENT_RESOURCES && !N);
    FailAllocation = FALSE;
    Balanced();
    Additions = 4;
    CHECK(FltEnumerateFilterInformation(0, FilterAggregateBasicInformation, &R, sizeof(R), &N) ==
          STATUS_RETRY && !N);
    CHECK(!Additions);
    Balanced();
    for (i = 3; i < NextExtra; ++i) Remove(i);

    RemoveAfterCopy = 2;
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(FltEnumerateFilterInformation(0, FilterAggregateBasicInformation, &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyLegacy(&R, N, L"Upper");
    Balanced();
    RemoveEntryList(&Top.Base.PrimaryLink);
    LegacyRow(0, L"Lower"); /* Empty mini frame consumes no logical index. */
    Remove(1);
    CHECK(FltEnumerateFilterInformation(0, FilterAggregateBasicInformation, &R, sizeof(R), &N) ==
          STATUS_NO_MORE_ENTRIES && !N);
    Add(1, L"LeafOnly");
    LegacyRow(0, L"LeafOnly");
    Drivers[1].DriverName.Buffer = Counted;
    Drivers[1].DriverName.MaximumLength = sizeof(Counted);
    Drivers[1].DriverName.Length = sizeof(Counted) - sizeof(WCHAR);
    LegacyRow(0, L"\x03a9!"); /* Counted name, no terminator, no service-name alias. */
    Remove(0);
    CHECK(FltEnumerateFilterInformation(0, FilterAggregateBasicInformation, &R, sizeof(R), &N) ==
          STATUS_INVALID_DEVICE_STATE && !N);
    Remove(1);
    Add(0, L"\\FileSystem\\ManagerFixture");
    CHECK(TestIoRegisterFsRegistrationChange(&Drivers[0], OtherNotification) == STATUS_SUCCESS);
    ++Registered[0];
    CHECK(FltEnumerateFilterInformation(0, FilterAggregateBasicInformation, &R, sizeof(R), &N) ==
          STATUS_NOT_SUPPORTED && !N); /* Don't expand frame zero twice. */
    Balanced();
    TestIoUnregisterFsRegistrationChange(&Drivers[0], OtherNotification);
    --Registered[0];
    Remove(0);
    Balanced();
    CHECK(!DbBlocks && !PoolBlocks);
}

void entry(void)
{
    InitializeListHead(&FilterList);
    Frame.FrameID = 5;
    CheckDdis(); CheckControl();
    printf("030 regression: %u checks\n", Checks);
    CHECK(!Calls);
    CheckAggregate();
    printf("PASS: %u checks including FS inventory/refcount invariants (%u-bit)\n",
           Checks, (unsigned)(8 * sizeof(PVOID)));
    exit(0);
}
