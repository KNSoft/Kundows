/*
 * Single-threaded source-bound contract test, not a driver. Compile the
 * actual managed-list and control-request code, including its production
 * DDK types. Substitute only kernel services and input objects. The filter
 * names are fixture data, not assumptions about a host's filter inventory.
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
#include "fltmgr.h"
#include "fltmgrint.h"
#include <fltmgr_shared.h>
#include <stdio.h>
#include <stdlib.h>

static unsigned Checks;
#define CHECK(expr) do { \
    ++Checks; \
    if (!(expr)) { printf("FAIL line %u: %s\n", __LINE__, #expr); exit(1); } \
} while (0)

LIST_ENTRY FilterList;
ERESOURCE FilterListLock;
static FLTP_FRAME Frame;
static FLT_FILTER Top, Bottom;
static int Critical, ListLocks, InstanceLocks, CursorLocks, PoolBlocks;
static BOOLEAN QueryTestReady;

static BOOLEAN Acquire(PERESOURCE Resource, BOOLEAN Wait)
{
    CHECK(Critical && Wait);
    if (Resource == &FilterListLock) {
        CHECK(!InstanceLocks);
        ++ListLocks;
    } else {
        CHECK(Resource == &Top.InstanceList.rLock || Resource == &Bottom.InstanceList.rLock);
        CHECK(!ListLocks);
        ++InstanceLocks;
    }
    return TRUE;
}

static void Release(PERESOURCE Resource)
{
    CHECK(Critical);
    if (Resource == &FilterListLock) { CHECK(ListLocks == 1); --ListLocks; }
    else { CHECK(InstanceLocks == 1); --InstanceLocks; }
}

/* Fail reference acquisition while draining, and detect provisional refs
 * that survive failure or idle user handles that prevent retirement. */
static NTSTATUS Ref(PFLT_FILTER Filter)
{
    CHECK(Filter == &Top || Filter == &Bottom);
    if (Filter->Base.RundownRef.Count)
        return STATUS_FLT_DELETING_OBJECT;
    ++Filter->Base.PointerCount;
    return STATUS_SUCCESS;
}

static void Deref(PFLT_FILTER Filter)
{
    CHECK(Filter->Base.PointerCount != 0);
    --Filter->Base.PointerCount;
}

static PVOID Alloc(POOL_TYPE Pool, SIZE_T Size, ULONG Tag)
{
    PVOID Block = malloc(Size);
    CHECK(Pool == NonPagedPool && Tag == FM_TAG_CCB && Block);
    ++PoolBlocks;
    return Block;
}

static void Free(PVOID Block, ULONG Tag)
{
    CHECK(PoolBlocks && Tag == FM_TAG_CCB && Block);
    --PoolBlocks;
    free(Block);
}

#define KeEnterCriticalRegion() (++Critical)
#define KeLeaveCriticalRegion() (--Critical)
#define ExAcquireResourceSharedLite Acquire
#define ExAcquireResourceExclusiveLite Acquire
#define ExReleaseResourceLite Release
#define FltObjectReference Ref
#define FltObjectDereference Deref
#define ExAllocatePoolWithTag Alloc
#define ExFreePoolWithTag Free
#define ExInitializeFastMutex(M) ((void)(M))
#define ExAcquireFastMutex(M) ((void)(M), ++CursorLocks)
#define ExReleaseFastMutex(M) ((void)(M), --CursorLocks)
/* The load/unload cases share Dispatch.c, but are never requested here. */
#define SeSinglePrivilegeCheck(P,M) FALSE
#define FltLoadFilter(N)   ((void)(N), STATUS_NOT_SUPPORTED)
#define FltUnloadFilter(N) ((void)(N), STATUS_NOT_SUPPORTED)
#define FltpRegistrationReady() QueryTestReady

#include "Query.c"
#include "Dispatch.c"

static void Publish(PFLT_FILTER Filter, PCWSTR Name, PCWSTR Altitude, ULONG Count)
{
    RtlZeroMemory(Filter, sizeof(*Filter));
    RtlInitUnicodeString(&Filter->Name, Name);
    RtlInitUnicodeString(&Filter->DefaultAltitude, Altitude);
    Filter->Frame = &Frame;
    Filter->InstanceList.rCount = Count;
    InsertTailList(&FilterList, &Filter->Base.PrimaryLink);
}

typedef union {
    ULONGLONG Alignment;
    UCHAR Bytes[1024]; /* Fits a 256-unit bind and a Full row for a 255-unit name. */
    FILTER_FULL_INFORMATION Full;
    FILTER_AGGREGATE_BASIC_INFORMATION Basic;
} RESULT;

static void VerifyFull(RESULT *R, ULONG Returned, PFLT_FILTER F)
{
    ULONG Prefix = FIELD_OFFSET(FILTER_FULL_INFORMATION, FilterNameBuffer);
    CHECK(Returned == Prefix + F->Name.Length);
    CHECK(R->Full.NextEntryOffset == 0 && R->Full.FilterNameLength == F->Name.Length);
    CHECK(R->Full.FrameID == F->Frame->FrameID && R->Full.NumberOfInstances == F->InstanceList.rCount);
    CHECK(!memcmp(R->Full.FilterNameBuffer, F->Name.Buffer, F->Name.Length));
    CHECK(R->Bytes[Returned] == 0xdd);
}

static void VerifyBasic(RESULT *R, ULONG Returned, PFLT_FILTER F)
{
    const FILTER_AGGREGATE_BASIC_INFORMATION *B = &R->Basic;
    CHECK(Returned == sizeof(*B) + F->Name.Length + F->DefaultAltitude.Length);
    CHECK(!B->NextEntryOffset && B->Flags == FLTFL_AGGREGATE_INFO_IS_MINIFILTER);
    CHECK(B->Type.MiniFilter.FrameID == F->Frame->FrameID);
    CHECK(B->Type.MiniFilter.NumberOfInstances == F->InstanceList.rCount);
    CHECK(B->Type.MiniFilter.FilterNameLength == F->Name.Length);
    CHECK(B->Type.MiniFilter.FilterNameBufferOffset == sizeof(*B));
    CHECK(B->Type.MiniFilter.FilterAltitudeLength == F->DefaultAltitude.Length);
    CHECK(B->Type.MiniFilter.FilterAltitudeBufferOffset == sizeof(*B) + F->Name.Length);
    CHECK(!memcmp(R->Bytes + B->Type.MiniFilter.FilterNameBufferOffset, F->Name.Buffer, F->Name.Length));
    CHECK(!memcmp(R->Bytes + B->Type.MiniFilter.FilterAltitudeBufferOffset,
                  F->DefaultAltitude.Buffer, F->DefaultAltitude.Length));
    CHECK(R->Bytes[Returned] == 0xdd);
}

static void CheckDdis(void)
{
    static WCHAR MaxName[FILTER_NAME_MAX_CHARS + 1];
    UNICODE_STRING MixedCase = RTL_CONSTANT_STRING(L"QuErYa");
    UNICODE_STRING Missing = RTL_CONSTANT_STRING(L"Missing");
    ULONG N, Bytes, i;
    PFLT_FILTER Out[2], F;
    RESULT R;

    CHECK(FltEnumerateFilters(NULL, 0, &N) == STATUS_FLT_NOT_INITIALIZED && !N);
    QueryTestReady = TRUE;
    CHECK(FltEnumerateFilters(NULL, 0, &N) == STATUS_SUCCESS && !N);
    CHECK(FltEnumerateFilterInformation(0, FilterFullInformation, NULL, 0, &N) ==
          STATUS_NO_MORE_ENTRIES && !N);
    Publish(&Top, L"QueryA", L"9999.1", 0);
    for (i = 0; i < FILTER_NAME_MAX_CHARS; ++i)
        MaxName[i] = L'B';
    Publish(&Bottom, MaxName, L"1000", 3);
    CHECK(FltEnumerateFilters(NULL, 0, &N) == STATUS_BUFFER_TOO_SMALL && N == 2);
    CHECK(FltEnumerateFilters(Out, 1, &N) == STATUS_BUFFER_TOO_SMALL && N == 2);
    CHECK(!Top.Base.PointerCount && !Bottom.Base.PointerCount);
    CHECK(FltEnumerateFilters(Out, 2, &N) == STATUS_SUCCESS && N == 2);
    CHECK(Out[0] == &Top && Out[1] == &Bottom);
    CHECK(Top.Base.PointerCount == 1 && Bottom.Base.PointerCount == 1);
    Deref(Out[0]); Deref(Out[1]);
    Bottom.Base.RundownRef.Count = 1;
    CHECK(FltEnumerateFilters(Out, 2, &N) == STATUS_FLT_DELETING_OBJECT && !N);
    CHECK(!Top.Base.PointerCount && !Bottom.Base.PointerCount);
    Bottom.Base.RundownRef.Count = 0;
    CHECK(FltGetFilterFromName(&MixedCase, &F) == STATUS_SUCCESS && F == &Top);
    Deref(F);
    CHECK(FltGetFilterFromName(&Missing, &F) == STATUS_FLT_FILTER_NOT_FOUND && !F);
    CHECK(FltGetFilterInformation(&Top, FilterAggregateBasicInformation, NULL, 0, &Bytes) ==
          STATUS_BUFFER_TOO_SMALL);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(FltGetFilterInformation(&Top, FilterAggregateBasicInformation, &R, Bytes - 1, &N) ==
          STATUS_BUFFER_TOO_SMALL && N == Bytes && R.Bytes[0] == 0xdd);
    CHECK(FltGetFilterInformation(&Top, FilterAggregateBasicInformation, &R, Bytes, &N) == STATUS_SUCCESS);
    VerifyBasic(&R, N, &Top);
    CHECK(FltEnumerateFilterInformation(1, FilterFullInformation, NULL, 0, &Bytes) == STATUS_BUFFER_TOO_SMALL);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(FltEnumerateFilterInformation(1, FilterFullInformation, &R, Bytes, &N) == STATUS_SUCCESS);
    VerifyFull(&R, N, &Bottom);
    CHECK(FltEnumerateFilterInformation(2, FilterFullInformation, &R, sizeof(R), &N) == STATUS_NO_MORE_ENTRIES);
    CHECK(FltEnumerateFilterInformation(0, FilterAggregateStandardInformation, &R, sizeof(R), &N) ==
          STATUS_INVALID_PARAMETER);
}

/* Model only METHOD_BUFFERED copy-in/copy-out (see ntoskrnl/io/iomgr/irp.c).
 * The driver under test must prevent a required size being used as a copy size. */
static NTSTATUS Control(PFILE_OBJECT File, ULONG Code, PVOID In, ULONG InSize,
                        RESULT *Out, ULONG Capacity, PULONG Returned)
{
    IRP Irp = {0};
    IO_STACK_LOCATION Sp = {0};
    RESULT Sys;
    NTSTATUS Status;
    CHECK(InSize <= sizeof(Sys) && Capacity <= sizeof(Sys));
    Irp.IoStatus.Information = (ULONG_PTR)-1;
    Irp.Tail.Overlay.CurrentStackLocation = &Sp;
    Irp.AssociatedIrp.SystemBuffer = &Sys;
    Irp.Flags = IRP_BUFFERED_IO | (Capacity ? IRP_INPUT_OPERATION : 0);
    Sp.MajorFunction = IRP_MJ_DEVICE_CONTROL;
    Sp.FileObject = File;
    Sp.Parameters.DeviceIoControl.IoControlCode = Code;
    Sp.Parameters.DeviceIoControl.InputBufferLength = InSize;
    Sp.Parameters.DeviceIoControl.OutputBufferLength = Capacity;
    RtlCopyMemory(&Sys, In, InSize);
    Status = FltpDeviceControlHandler(NULL, &Irp);
    *Returned = (ULONG)Irp.IoStatus.Information;
    if (!NT_ERROR(Status) && (Irp.Flags & IRP_INPUT_OPERATION)) {
        CHECK(*Returned <= Capacity);
        RtlCopyMemory(Out, &Sys, *Returned);
    }
    CHECK(!Critical && !ListLocks && !InstanceLocks && !CursorLocks);
    return Status;
}

static void CloseFile(PFILE_OBJECT File)
{
    IRP Irp = {0};
    IO_STACK_LOCATION Sp = {0};
    Irp.Tail.Overlay.CurrentStackLocation = &Sp;
    Sp.MajorFunction = IRP_MJ_CLOSE;
    Sp.FileObject = File;
    CHECK(FltpDispatchHandler(NULL, &Irp) == STATUS_SUCCESS && !File->FsContext2);
}

static void CheckFailedBind(PFILE_OBJECT File, PFLT_CTL_OPEN Open, ULONG Size, NTSTATUS Expected)
{
    int Blocks = PoolBlocks;
    ULONG N;
    CHECK(Control(File, IOCTL_FILTER_CREATE, Open, Size, NULL, 0, &N) == Expected);
    CHECK(!N && !File->FsContext2 && PoolBlocks == Blocks);
}

static void CheckNamedBoundary(void)
{
    static const struct { USHORT Units; NTSTATUS Expected; } Missing[] = {
        {  0, STATUS_FLT_FILTER_NOT_FOUND },
        {254, STATUS_FLT_FILTER_NOT_FOUND },
        {255, STATUS_FLT_FILTER_NOT_FOUND },
        {256, STATUS_INVALID_PARAMETER }
    };
    struct {
        FLT_CTL_OPEN Open;
        FLT_CTL_NAME Data;
        WCHAR Name[256];
    } Bind = {{FLT_CTL_NAMED_FILTER, sizeof(FLT_CTL_OPEN)}, {0, sizeof(FLT_CTL_NAME)}};
    const ULONG Prefix = sizeof(Bind.Open) + sizeof(Bind.Data);
    int InitialBlocks = PoolBlocks;
    FILE_OBJECT Named = {0};
    FILTER_INFORMATION_CLASS Class = FilterFullInformation;
    RESULT R;
    ULONG i, N;

    for (i = 0; i < RTL_NUMBER_OF(Bind.Name); ++i)
        Bind.Name[i] = L'X';
    for (i = 0; i < RTL_NUMBER_OF(Missing); ++i) {
        Bind.Data.Length = (USHORT)(Missing[i].Units * sizeof(WCHAR));
        CheckFailedBind(&Named, &Bind.Open, Prefix + Bind.Data.Length, Missing[i].Expected);
    }

    /* Under-limit names still need whole UTF-16 units and the exact extent. */
    Bind.Data.Length = 1;
    CheckFailedBind(&Named, &Bind.Open, Prefix + 1, STATUS_INVALID_PARAMETER);
    Bind.Data.Length = sizeof(WCHAR);
    CheckFailedBind(&Named, &Bind.Open, Prefix, STATUS_INVALID_PARAMETER);

    /* A valid 255-unit prefix is no reason to truncate a 256-unit bind. */
    CHECK(Bottom.Name.Length == 255 * sizeof(WCHAR));
    RtlCopyMemory(Bind.Name, Bottom.Name.Buffer, Bottom.Name.Length);
    Bind.Name[0] = L'b';
    Bind.Data.Length = sizeof(Bind.Name);
    CheckFailedBind(&Named, &Bind.Open, Prefix + Bind.Data.Length, STATUS_INVALID_PARAMETER);
    Bind.Data.Length = Bottom.Name.Length;
    CHECK(Control(&Named, IOCTL_FILTER_CREATE, &Bind, Prefix + Bind.Data.Length,
                  NULL, 0, &N) == STATUS_SUCCESS && !N);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&Named, IOCTL_FILTER_GET_INFO, &Class, sizeof(Class),
                  &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyFull(&R, N, &Bottom);
    CloseFile(&Named);
    CHECK(PoolBlocks == InitialBlocks && !Bottom.Base.PointerCount);
}

static void CheckControl(void)
{
    FILE_OBJECT A = {0}, B = {0}, Named = {0}, Reloaded = {0};
    FLT_CTL_OPEN Open = { FLT_CTL_FILTER_SEARCH, 0 };
    struct {
        FLT_CTL_OPEN Open;
        FLT_CTL_NAME Data;
        WCHAR Name[6];
    } ByName = {{FLT_CTL_NAMED_FILTER, 8}, {12, 4}, {'q','u','e','r','y','A'}};
    FILTER_INFORMATION_CLASS Class = FilterFullInformation;
    RESULT R;
    ULONG N, Bytes;

    CHECK(Control(&A, IOCTL_FILTER_CREATE, &Open, sizeof(Open), NULL, 0, &N) == STATUS_SUCCESS && !N);
    CHECK(Control(&B, IOCTL_FILTER_CREATE, &Open, sizeof(Open), NULL, 0, &N) == STATUS_SUCCESS);
    CHECK(Control(&Named, IOCTL_FILTER_CREATE, &ByName, sizeof(ByName), NULL, 0, &N) == STATUS_SUCCESS);
    CHECK(PoolBlocks == 3 && !Top.Base.PointerCount);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_FIRST, &Class, sizeof(Class), &R, 1, &Bytes) == STATUS_FLT_BUFFER_TOO_SMALL);
    CHECK(R.Bytes[0] == 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_FIRST, &Class, sizeof(Class), &R, Bytes, &N) == STATUS_SUCCESS);
    VerifyFull(&R, N, &Top);
    CheckNamedBoundary(); /* A's short Next and retry must still find Bottom. */
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_NEXT, &Class, sizeof(Class), &R, 1, &Bytes) == STATUS_FLT_BUFFER_TOO_SMALL);
    CHECK(R.Bytes[0] == 0xdd);
    CHECK(Control(&B, IOCTL_FILTER_FIND_FIRST, &Class, sizeof(Class), &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyFull(&R, N, &Top);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&A, IOCTL_FILTER_FIND_NEXT, &Class, sizeof(Class), &R, Bytes, &N) == STATUS_SUCCESS);
    VerifyFull(&R, N, &Bottom);
    CHECK(Control(&A, IOCTL_FILTER_FIND_NEXT, &Class, sizeof(Class), &R, sizeof(R), &N) == STATUS_NO_MORE_ENTRIES && !N);
    Class = FilterAggregateBasicInformation;
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&Named, IOCTL_FILTER_GET_INFO, &Class, sizeof(Class), &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyBasic(&R, N, &Top);
    /* Remove and republish even at the same address and with the same name. */
    CHECK(!Top.Base.PointerCount);
    RemoveEntryList(&Top.Base.PrimaryLink);
    CHECK(Control(&Named, IOCTL_FILTER_GET_INFO, &Class, sizeof(Class), &R, sizeof(R), &N) == STATUS_FLT_DELETING_OBJECT);
    Publish(&Top, L"QueryA", L"900", 0);
    CHECK(Control(&Reloaded, IOCTL_FILTER_CREATE, &ByName, sizeof(ByName), NULL, 0, &N) == STATUS_SUCCESS);
    CHECK(Control(&Named, IOCTL_FILTER_GET_INFO, &Class, sizeof(Class), &R, sizeof(R), &N) == STATUS_FLT_DELETING_OBJECT);
    RtlFillMemory(&R, sizeof(R), 0xdd);
    CHECK(Control(&Reloaded, IOCTL_FILTER_GET_INFO, &Class, sizeof(Class), &R, sizeof(R), &N) == STATUS_SUCCESS);
    VerifyBasic(&R, N, &Top);
    CloseFile(&Reloaded); CloseFile(&Named); CloseFile(&B); CloseFile(&A);
    CHECK(!PoolBlocks && !Top.Base.PointerCount && !Bottom.Base.PointerCount);
}

void entry(void)
{
    InitializeListHead(&FilterList);
    Frame.FrameID = 5; /* detect a fabricated constant frame ID */
    CheckDdis();
    CheckControl();
    printf("PASS: %u checks including kernel-service invariants (%u-bit)\n",
           Checks, (unsigned)(8 * sizeof(PVOID)));
    exit(0);
}
