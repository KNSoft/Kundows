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
/* User process, same DDK layouts and checked forwarding/entry code as the build. */
#include "fltmgr.h"
#include "fltmgrint.h"
#include <ndk/iotypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tag.h"
#include "InterfaceTypes.inc"

static ULONG Checks;
#define CHECK(e) do { ++Checks; if (!(e)) { printf("FAIL %u: %s\n", __LINE__, #e); exit(1); } } while (0)
#undef FLT_ASSERT
#undef ASSERT
#undef PAGED_CODE
#undef CODE_SEG
#define FLT_ASSERT CHECK
#define ASSERT CHECK
#define PAGED_CODE() ((void)0)
#define CODE_SEG(s)
#define DPRINT1(...) ((void)0)

enum { Good, KeyPool, ListResource, VolumeResource, MainDevice, MainLink, FastTable,
       FsCallbacks, MsgDevice, MsgLink, NotifyEntry, ClientType };
static ULONG FailAt, ResourceCalls, Resources, Blocks, Critical, DbHeld, DriverRefs, TypeLock;
static ERESOURCE IopDatabaseResource;
static LIST_ENTRY IopFsNotifyChangeQueueHead;
static DRIVER_OBJECT Manager, LowerDriver;
static EXTENDED_DRIVER_EXTENSION Ext;
static DEVICE_OBJECT Devices[2], Source, Lower;
static BOOLEAN Live[2], Link[2];
static ULONG OwnType[2];
static UCHAR TypeStorage[2];

static PVOID Alloc(POOL_TYPE Pool, SIZE_T N, ULONG Tag)
{
    ULONG_PTR *p;
    if ((FailAt == KeyPool && Tag == FM_TAG_REGISTRY_DATA) ||
        (FailAt == FastTable && Tag == FM_TAG_DISPATCH_TABLE) ||
        (FailAt == FsCallbacks && Tag == 'gmSF') ||
        (FailAt == NotifyEntry && Tag == TAG_FS_CHANGE_NOTIFY)) return NULL;
    p = malloc(sizeof(*p) + N);
    CHECK(p && N); *p = Tag; ++Blocks;
    return p + 1;
}
static VOID Drop(PVOID P, ULONG Tag)
{
    ULONG_PTR *p = (ULONG_PTR *)P - 1;
    CHECK(P && *p == Tag && Blocks); --Blocks; free(p);
}
static NTSTATUS InitResource(PERESOURCE R)
{
    ++ResourceCalls;
    if ((ResourceCalls == 1 && FailAt == ListResource) ||
        (ResourceCalls == 2 && FailAt == VolumeResource)) return STATUS_INSUFFICIENT_RESOURCES;
    ++Resources; return STATUS_SUCCESS;
}
static VOID EndResource(PERESOURCE R) { CHECK(Resources); --Resources; }
static BOOLEAN Acquire(PERESOURCE R, BOOLEAN Wait)
{
    CHECK(R == &IopDatabaseResource && Critical == 1 && !DbHeld && Wait);
    ++DbHeld; return TRUE;
}
static VOID Release(PERESOURCE R) { CHECK(R == &IopDatabaseResource && DbHeld == 1); --DbHeld; }
static BOOLEAN Named(PCUNICODE_STRING S, PCWSTR Z)
{
    UNICODE_STRING Other;
    RtlInitUnicodeString(&Other, Z);
    return RtlEqualUnicodeString(S, &Other, FALSE);
}
static NTSTATUS Device(PDRIVER_OBJECT D, ULONG N, PUNICODE_STRING Name, DEVICE_TYPE T,
                       ULONG C, BOOLEAN Exclusive, PDEVICE_OBJECT *Out)
{
    ULONG i = Named(Name, L"\\FileSystem\\Filters\\FltMgrMsg");
    CHECK(i || Named(Name, L"\\FileSystem\\Filters\\FltMgr"));
    CHECK(!N && D == &Manager && !Live[i]);
    *Out = NULL;
    if (FailAt == (i ? MsgDevice : MainDevice)) return STATUS_INSUFFICIENT_RESOURCES;
    *Out = &Devices[i]; Live[i] = TRUE;
    Devices[i].DriverObject = D; Devices[i].Flags = DO_DEVICE_INITIALIZING;
    Devices[i].NextDevice = D->DeviceObject; D->DeviceObject = *Out; ++DriverRefs;
    return STATUS_SUCCESS;
}
static ULONG LinkIndex(PUNICODE_STRING Name)
{
    if (Named(Name, L"\\DosDevices\\FltMgrMsg")) return 1;
    CHECK(Named(Name, L"\\??\\FltMgr")); return 0;
}
static NTSTATUS MakeLink(PUNICODE_STRING Name, PUNICODE_STRING Target)
{
    ULONG i = LinkIndex(Name);
    CHECK(Named(Target, i ? L"\\FileSystem\\Filters\\FltMgrMsg" : L"\\FileSystem\\Filters\\FltMgr"));
    CHECK(Live[i] && !Link[i]); /* Other owners may already have a conflicting link. */
    if (FailAt == (i ? MsgLink : MainLink)) return STATUS_OBJECT_NAME_COLLISION;
    Link[i] = TRUE; return STATUS_SUCCESS;
}
static VOID Unlink(PUNICODE_STRING Name)
{
    ULONG i = LinkIndex(Name);
    CHECK(Live[i] && Link[i]); Link[i] = FALSE;
}
static VOID DeleteDevice(PDEVICE_OBJECT D)
{
    ULONG i = (D == &Devices[1]);
    CHECK(D == &Devices[i] && !Link[i] && Live[i] && DriverRefs && Manager.DeviceObject == D);
    Manager.DeviceObject = D->NextDevice; Live[i] = FALSE; --DriverRefs;
}
static VOID ReplayEmpty(VOID)
{
    CHECK(!FltpRegistrationReady() && Link[0] && Link[1] && Ext.FsFilterCallbacks && DbHeld);
}
static NTSTATUS MakeType(PUNICODE_STRING Name, POBJECT_TYPE_INITIALIZER I, PVOID Reserved, POBJECT_TYPE *Out)
{
    ULONG i = Named(Name, L"FilterCommunicationPort");
    CHECK(TypeLock == 1 && FltpRegistrationReady() && (i || Named(Name, L"FilterConnectionPort")));
    CHECK(I->Length == sizeof(*I) && I->CloseProcedure && I->DeleteProcedure && !OwnType[i]);
    if (i && FailAt == ClientType) return STATUS_INSUFFICIENT_RESOURCES;
    ++OwnType[i]; *Out = (POBJECT_TYPE)&TypeStorage[i]; return STATUS_SUCCESS;
}
static NTSTATUS NTAPI NoDispatch(PDEVICE_OBJECT D, PIRP I) { CHECK(FALSE); return STATUS_UNSUCCESSFUL; }
static NTSTATUS MsgDispatch(PDEVICE_OBJECT D, PIRP I)
{
    CHECK(D == CommsDeviceObject); return STATUS_NOT_IMPLEMENTED;
}
static ULONG Irps;
static NTSTATUS NextDriver(PDEVICE_OBJECT D, PIRP I)
{
    PIO_STACK_LOCATION Sp;
    CHECK(D == &Lower && I->CurrentLocation == 2);
    --I->CurrentLocation; --I->Tail.Overlay.CurrentStackLocation;
    Sp = IoGetCurrentIrpStackLocation(I);
    CHECK(Sp->MajorFunction == IRP_MJ_DEVICE_CONTROL);
    CHECK(Sp->Parameters.DeviceIoControl.IoControlCode == 0x120000);
    *(PULONG)I->AssociatedIrp.SystemBuffer = 27; ++Irps;
    I->IoStatus.Information = sizeof(ULONG);
    return I->IoStatus.Status = STATUS_SUCCESS;
}
static VOID NTAPI FltpFsNotification(PDEVICE_OBJECT D, BOOLEAN Active) { CHECK(FALSE); }
static VOID NTAPI DummyClose(PEPROCESS P, PVOID O, ACCESS_MASK A, ULONG_PTR X, ULONG_PTR Y) { CHECK(FALSE); }
static VOID NTAPI DummyDelete(PVOID O) { CHECK(FALSE); }
static NTSTATUS NoRaw(PUNICODE_STRING Name, ACCESS_MASK Access, PFILE_OBJECT *File, PDEVICE_OBJECT *D)
{
    CHECK(Named(Name, L"\\Device\\RawDisk") || Named(Name, L"\\Device\\RawCdRom"));
    *File = NULL; *D = NULL; return STATUS_OBJECT_NAME_NOT_FOUND;
}
#define FltpServerPortClose DummyClose
#define FltpClientPortClose DummyClose
#define FltpServerPortDelete DummyDelete
#define FltpClientPortDelete DummyDelete
#define FltpDispatchHandler NoDispatch
#define FltpDeviceControlHandler NoDispatch
#define FltpMsgCreate NoDispatch
#define FltpMsgDispatch MsgDispatch
#define ExAllocatePoolWithTag Alloc
#define ExFreePoolWithTag Drop
#undef ExFreePool
#define ExFreePool(P) CHECK(FALSE)
#define ExInitializeResourceLite InitResource
#define ExDeleteResourceLite EndResource
#undef ExInitializeFastMutex
#define ExInitializeFastMutex(M) ((void)(M))
#define KeEnterCriticalRegion() (++Critical)
#define KeLeaveCriticalRegion() CHECK(Critical-- == 1)
#define ExAcquireResourceExclusiveLite Acquire
#define ExReleaseResourceLite Release
#define KeInitializeMutex(M,L) CHECK(!TypeLock)
#define KeWaitForSingleObject(M,R,K,A,T) CHECK(!TypeLock++)
#define KeReleaseMutex(M,W) CHECK(TypeLock-- == 1)
#define IoCreateDevice Device
#define IoDeleteDevice DeleteDevice
#define IoCreateSymbolicLink MakeLink
#define IoDeleteSymbolicLink Unlink
#define IoDetachDevice(D) CHECK(FALSE)
#define IoGetDeviceObjectPointer NoRaw
#define IopNotifyAlreadyRegisteredFileSystems(L,R,S) ReplayEmpty()
#undef ObReferenceObject
#undef ObDereferenceObject
#define ObReferenceObject(D) do { CHECK((D) == (PVOID)&Manager); ++DriverRefs; } while (0)
#define ObDereferenceObject(D) do { CHECK((D) == (PVOID)&Manager && DriverRefs); --DriverRefs; } while (0)
#define ObCreateObjectType MakeType
#define MmUnloadSystemImage(S) CHECK(FALSE)
#define IofCallDriver NextDriver
#define IofCompleteRequest(I,B) CHECK(FALSE)
/* Use real bodies, but do not define imported DDK names in a user executable. */
#define IoRegisterFsRegistrationChange TestRegister
#define IoUnregisterFsRegistrationChange TestUnregister
#define FsRtlRegisterFileSystemFilterCallbacks TestRegisterCallbacks
#include "InterfaceBodies.inc"

static ULONG LowerCalls;
static BOOLEAN NTAPI Control(PFILE_OBJECT F, BOOLEAN W, PVOID In, ULONG InSize, PVOID Out,
                             ULONG OutSize, ULONG Code, PIO_STATUS_BLOCK S, PDEVICE_OBJECT D)
{
    CHECK(D == &Lower && Code == 0x120000 && W && OutSize == sizeof(ULONG));
    *(PULONG)Out = 27; S->Information = sizeof(ULONG); S->Status = STATUS_SUCCESS; ++LowerCalls;
    return TRUE;
}
static BOOLEAN NTAPI QueryOpen(PIRP I, PFILE_NETWORK_OPEN_INFORMATION N, PDEVICE_OBJECT D)
{
    CHECK(D == &Lower && IoGetCurrentIrpStackLocation(I)->DeviceObject == D);
    ++LowerCalls; return FALSE;
}
static MDL Chain;
static BOOLEAN NTAPI ReadMdl(PFILE_OBJECT F, PLARGE_INTEGER O, ULONG Len, ULONG Key, PMDL *M,
                             PIO_STATUS_BLOCK S, PDEVICE_OBJECT D)
{
    CHECK(D == &Lower && Len == 4 && !*M);
    *M = &Chain; ++LowerCalls; return TRUE;
}
static BOOLEAN NTAPI CompleteMdl(PFILE_OBJECT F, PMDL M, PDEVICE_OBJECT D)
{
    CHECK(D == &Lower && M == &Chain); ++LowerCalls; return TRUE;
}
static VOID CheckFast(VOID)
{
    FLTMGR_DEVICE_EXTENSION E = {0};
    FAST_IO_DISPATCH Table = {0};
    PFAST_IO_DISPATCH Fast = Manager.FastIoDispatch;
    FILE_OBJECT F = {0};
    FILE_NETWORK_OPEN_INFORMATION N = {0};
    LARGE_INTEGER Off = {0};
    IRP I = {0}; IO_STACK_LOCATION Sp[2] = {{0}};
    IO_STATUS_BLOCK S = {0};
    PMDL M = NULL;
    ULONG i, Value = 0;
    E.AttachedToDeviceObject = &Lower; Lower.DriverObject = &LowerDriver; Source.DeviceExtension = &E;
    I.Tail.Overlay.CurrentStackLocation = Sp; I.StackCount = 2; I.CurrentLocation = 1;
    I.AssociatedIrp.SystemBuffer = &Value; Sp[0].MajorFunction = IRP_MJ_DEVICE_CONTROL;
    Sp[0].DeviceObject = &Source; Sp[0].Parameters.DeviceIoControl.IoControlCode = 0x120000;
    for (i = 0; i != 3; ++i)
    {
        /* Valid NULL table, full table with absent member, shorter advertised
         * extent. The backing object in case 3 has an observer beyond that extent. */
        LowerDriver.FastIoDispatch = i ? &Table : NULL;
        Table.SizeOfFastIoDispatch = (i == 2) ? FIELD_OFFSET(FAST_IO_DISPATCH, FastIoDeviceControl) : sizeof(Table);
        Table.FastIoDeviceControl = (i == 2) ? Control : NULL;
        Value = 0; S.Status = STATUS_PENDING; S.Information = 99;
        CHECK(!Fast->FastIoDeviceControl(&F, TRUE, NULL, 0, &Value, sizeof(Value), 0x120000, &S, &Source));
        CHECK(!LowerCalls && !Value && S.Status == STATUS_PENDING && S.Information == 99);
        CHECK(!Fast->FastIoCheckIfPossible(&F, &Off, 4, TRUE, 0, TRUE, &S, &Source));
        CHECK(!Manager.MajorFunction[IRP_MJ_DEVICE_CONTROL](&Source, &I));
        CHECK(Value == 27 && I.IoStatus.Information == sizeof(Value) && Irps == i + 1);
    }
    Table.SizeOfFastIoDispatch += sizeof(Table.FastIoDeviceControl); /* exact field end */
    CHECK(Fast->FastIoDeviceControl(&F, TRUE, NULL, 0, &Value, sizeof(Value), 0x120000, &S, &Source));
    CHECK(LowerCalls == 1 && S.Status == STATUS_SUCCESS && S.Information == 4 && Irps == 3);
    Table.FastIoQueryOpen = QueryOpen;
    Sp[0].DeviceObject = &Devices[0]; /* save the incoming pointer, not an assumed one */
    CHECK(!Fast->FastIoQueryOpen(&I, &N, &Source) && LowerCalls == 1);
    Table.SizeOfFastIoDispatch = sizeof(Table);
    CHECK(!Fast->FastIoQueryOpen(&I, &N, &Source) && LowerCalls == 2);
    CHECK(Sp[0].DeviceObject == &Devices[0]);
    CHECK(!Fast->FastIoRead(&F, &Off, 4, TRUE, 0, &Value, &S, &Source));
    CHECK(!Fast->FastIoWrite(&F, &Off, 4, TRUE, 0, &Value, &S, &Source));
    Table.MdlRead = ReadMdl;
    CHECK(!Fast->MdlRead(&F, &Off, 4, 0, &M, &S, &Source) && !M && LowerCalls == 2);
    Table.MdlReadComplete = CompleteMdl;
    Table.SizeOfFastIoDispatch = FIELD_OFFSET(FAST_IO_DISPATCH, MdlReadComplete);
    CHECK(!Fast->MdlRead(&F, &Off, 4, 0, &M, &S, &Source) && !M && LowerCalls == 2);
    CHECK(!Fast->MdlReadComplete(&F, &Chain, &Source) && LowerCalls == 2);
    Table.SizeOfFastIoDispatch += sizeof(Table.MdlReadComplete);
    CHECK(Fast->MdlRead(&F, &Off, 4, 0, &M, &S, &Source) && M == &Chain);
    CHECK(Fast->MdlReadComplete(&F, M, &Source) && LowerCalls == 4);
    CHECK(!Fast->FastIoDeviceControl(&F, TRUE, NULL, 0, NULL, 0, 0, &S, DriverData.DeviceObject));
    CHECK(!Fast->FastIoDeviceControl(&F, TRUE, NULL, 0, NULL, 0, 0, &S, CommsDeviceObject));
    CHECK(Manager.MajorFunction[IRP_MJ_DEVICE_CONTROL](CommsDeviceObject, &I) == STATUS_NOT_IMPLEMENTED);
}

void entry(void)
{
    UNICODE_STRING Path = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\FltMgr");
    ULONG Stage;
    InitializeListHead(&IopFsNotifyChangeQueueHead);
    for (Stage = KeyPool; Stage <= NotifyEntry; ++Stage)
    {
        FailAt = Stage; ResourceCalls = 0; Manager.DriverExtension = (PDRIVER_EXTENSION)&Ext;
        NTSTATUS Expected = (Stage == MainLink || Stage == MsgLink) ?
                            STATUS_OBJECT_NAME_COLLISION : STATUS_INSUFFICIENT_RESOURCES;
        CHECK(DriverEntry(&Manager, &Path) == Expected);
        CHECK(!FltpRegistrationReady() && !DriverData.DriverObject && !DriverData.ServiceKey.Buffer &&
              !DriverData.DeviceObject && !CommsDeviceObject && !Manager.FastIoDispatch);
        CHECK(!Manager.DeviceObject && !Live[0] && !Live[1] && !Link[0] && !Link[1] && !DriverRefs);
        CHECK(!Resources && !Critical && !DbHeld && IsListEmpty(&IopFsNotifyChangeQueueHead));
        CHECK(!OwnType[0] && !OwnType[1]);
        /* The only surviving block belongs to the driver extension, not FltMgr. */
        CHECK(!!Ext.FsFilterCallbacks == (Stage >= MsgDevice));
        CHECK(Blocks == !!Ext.FsFilterCallbacks);
        IopDeleteDriver(&Manager); CHECK(!Blocks);
        RtlZeroMemory(&Ext, sizeof(Ext)); RtlZeroMemory(&Manager, sizeof(Manager));
    }
    FailAt = Good; ResourceCalls = 0; Manager.DriverExtension = (PDRIVER_EXTENSION)&Ext;
    CHECK(!DriverEntry(&Manager, &Path));
    CHECK(FltpRegistrationReady() && Link[0] && Link[1] && Live[0] && Live[1] && Resources == 2 && DriverRefs == 3);
    CHECK(IoRegisterFsRegistrationChange(&Manager, FltpFsNotification) == STATUS_DEVICE_ALREADY_ATTACHED);
    CHECK(!DbHeld && !Critical && DriverRefs == 3 && !OwnType[0] && !OwnType[1]);
    CheckFast();
    FailAt = ClientType;
    CHECK(FltpEnsurePortTypes() == STATUS_INSUFFICIENT_RESOURCES && !PortTypesReady && !TypeLock);
    CHECK(OwnType[0] == 1 && !OwnType[1]); FailAt = Good;
    CHECK(!FltpEnsurePortTypes() && !FltpEnsurePortTypes() && PortTypesReady && !TypeLock);
    CHECK(OwnType[0] == 1 && OwnType[1] == 1);
    /* Test-process shutdown only: a successfully loaded manager is resident. */
    IoUnregisterFsRegistrationChange(&Manager, FltpFsNotification);
    FltpDeleteCommunicationObjects(); UNICODE_STRING Main = RTL_CONSTANT_STRING(L"\\??\\FltMgr");
    Unlink(&Main); DeleteDevice(&Devices[0]); FltpDeleteFilterList();
    Drop(Manager.FastIoDispatch, FM_TAG_DISPATCH_TABLE); Drop(DriverData.ServiceKey.Buffer, FM_TAG_REGISTRY_DATA);
    IopDeleteDriver(&Manager);
    CHECK(!Blocks && !DriverRefs && !Critical && !DbHeld && !Resources);
    printf("PASS: %u checks; DriverEntry rollback/reinit, resident types and checked Fast I/O (%u-bit)\n",
           Checks, (unsigned)(sizeof(PVOID) * 8));
    exit(0);
}
