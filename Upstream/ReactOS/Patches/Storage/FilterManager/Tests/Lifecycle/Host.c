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

/* Execute the checkout's manager and IopUnloadDriver with a small synthetic
 * registry/object namespace. The rundown wait uses the actual pin's executive
 * code with real threads and a host event boundary. No host services or drivers. */
#include "Checks.h"
#pragma comment(lib, "ntdll.lib")
#include <wctype.h>
#ifdef LIFE_COMBINED
#define FLT_MGR_BASELINE 1
#define FLT_MGR_AFTER_XPSP2 1
#define FLT_MGR_LONGHORN 0
#include <fltUserStructures.h>
#else
#define FILTER_NAME_MAX_CHARS 255
#define FILTER_NAME_MAX_BYTES (FILTER_NAME_MAX_CHARS * sizeof(WCHAR))
#endif

#define FLTAPI NTAPI
#define FLT_ASSERT ASSERT
#define NOTHING ((void)0)
#define STATUS_BUFFER_TOO_SMALL ((NTSTATUS)0xc0000023)
#define STATUS_BUFFER_OVERFLOW ((NTSTATUS)0x80000005)
#define STATUS_OBJECT_NAME_NOT_FOUND ((NTSTATUS)0xc0000034)
#define STATUS_OBJECT_PATH_NOT_FOUND ((NTSTATUS)0xc000003a)
#define STATUS_PRIVILEGE_NOT_HELD ((NTSTATUS)0xc0000061)
#define STATUS_DELETE_PENDING ((NTSTATUS)0xc0000056)
#define STATUS_DEVICE_ALREADY_ATTACHED ((NTSTATUS)0xc0000038)
#define STATUS_FLT_DELETING_OBJECT ((NTSTATUS)0xc01c000b)
#define STATUS_FLT_NOT_INITIALIZED ((NTSTATUS)0xc01c0007)
#define STATUS_FLT_INVALID_CONTEXT_REGISTRATION ((NTSTATUS)0xc01c0017)
#define STATUS_FLT_INSTANCE_ALTITUDE_COLLISION ((NTSTATUS)0xc01c0011)
#define STATUS_FLT_FILTER_NOT_FOUND ((NTSTATUS)0xc01c0013)
#define STATUS_FLT_DO_NOT_DETACH ((NTSTATUS)0xc01c0010)
#define STATUS_NOT_SUPPORTED ((NTSTATUS)0xc00000bb)
#define FLT_MAJOR_VERSION 0x0200
#define FLTFL_REGISTRATION_DO_NOT_SUPPORT_SERVICE_STOP 1
#define FLTFL_FILTER_UNLOAD_MANDATORY 1
#define IRP_MJ_OPERATION_END 0x80
#define IRP_MJ_VOLUME_MOUNT ((UCHAR)-19)
#define IRP_MJ_SHUTDOWN 16
#define FLT_ALL_CONTEXTS 63
#define MAX_CONTEXT_TYPES 6
#define FLT_CONTEXT_END 0xffff
#define NonPagedPool 0
#define PagedPool 1
#define FM_TAG_FILTER 'tilF'
#define FM_TAG_CONTEXT_REGISTA 'ctRF'
#define FM_TAG_UNICODE_STRING 'suRF'
#define FM_TAG_TEMP_REGISTRY 'gtRF'
#define TAG_IO ' ioF'
#define RTL_CONSTANT_STRING(x) {sizeof(x)-sizeof(WCHAR), sizeof(x), (PWSTR)(x)}
#define IO_NO_INCREMENT 0
#define DRVO_UNLOAD_INVOKED 1
#define DRVO_LEGACY_DRIVER 2
#define DOE_UNLOAD_PENDING 1
#define DO_BUFFERED_IO 4
#define DO_DIRECT_IO 16
#define DO_DEVICE_INITIALIZING 128
#ifndef FILE_DEVICE_SECURE_OPEN
#define FILE_DEVICE_SECURE_OPEN 256
#endif
#define DEVICE_OBJECT_TYPE 1
#define DRIVER_OBJECT_TYPE 2
#define KeyValuePartialInformation 2
#define KeyBasicInformation 0
#define Executive 0
#define KernelMode 0
#define NotificationEvent 0
#define SynchronizationEvent 1
#define MAXUSHORT ((USHORT)-1)
#define DRIVER_ROOT_NAME L"\\Driver\\"
#define FILESYSTEM_ROOT_NAME L"\\FileSystem\\"
#define STATUS_ILL_FORMED_SERVICE_ENTRY ((NTSTATUS)0xc0000160)
#ifndef UNICODE_STRING_MAX_BYTES
#define UNICODE_STRING_MAX_BYTES ((USHORT)65534)
#endif

typedef UCHAR KPROCESSOR_MODE;
typedef SRWLOCK ERESOURCE, FAST_MUTEX;
typedef ULONG_PTR EX_PUSH_LOCK;
typedef struct { volatile ULONG_PTR Count; } EX_RUNDOWN_REF, *PEX_RUNDOWN_REF;
typedef struct { LONG Set; } KEVENT, *PKEVENT;
typedef struct { volatile SIZE_T Count; KEVENT WakeEvent; } EX_RUNDOWN_WAIT_BLOCK, *PEX_RUNDOWN_WAIT_BLOCK;
typedef USHORT FLT_CONTEXT_TYPE;
typedef ULONG FLT_REGISTRATION_FLAGS, FLT_FILTER_UNLOAD_FLAGS;
typedef NTSTATUS (FLTAPI *PFLT_FILTER_UNLOAD_CALLBACK)(ULONG);
typedef PVOID PFLT_INSTANCE_SETUP_CALLBACK, PFLT_INSTANCE_QUERY_TEARDOWN_CALLBACK, PFLT_INSTANCE_TEARDOWN_CALLBACK;
typedef PVOID PFLT_GENERATE_FILE_NAME, PFLT_NORMALIZE_NAME_COMPONENT, PFLT_NORMALIZE_CONTEXT_CLEANUP;
typedef struct {
    FLT_CONTEXT_TYPE ContextType; USHORT Flags; PVOID ContextCleanupCallback; SIZE_T Size; ULONG PoolTag;
    PVOID ContextAllocateCallback, ContextFreeCallback, Reserved1;
} FLT_CONTEXT_REGISTRATION;
typedef const FLT_CONTEXT_REGISTRATION *PCFLT_CONTEXT_REGISTRATION;
typedef struct {
    UCHAR MajorFunction; ULONG Flags; PVOID PreOperation, PostOperation, Reserved1;
} FLT_OPERATION_REGISTRATION, *PFLT_OPERATION_REGISTRATION;
typedef struct {
    USHORT Size, Version; FLT_REGISTRATION_FLAGS Flags;
    const FLT_CONTEXT_REGISTRATION *ContextRegistration;
    const FLT_OPERATION_REGISTRATION *OperationRegistration;
    PFLT_FILTER_UNLOAD_CALLBACK FilterUnloadCallback;
    PVOID InstanceSetupCallback, InstanceQueryTeardownCallback, InstanceTeardownStartCallback, InstanceTeardownCompleteCallback;
    PVOID GenerateFileNameCallback, NormalizeNameComponentCallback, NormalizeContextCleanupCallback;
} FLT_REGISTRATION;
typedef struct _FLT_FILTER *PFLT_FILTER;
typedef struct _FLTP_FRAME *PFLTP_FRAME;
typedef struct _DRIVER_OBJECT *PDRIVER_OBJECT;
typedef struct _DEVICE_OBJECT *PDEVICE_OBJECT;
typedef VOID NTAPI DRIVER_UNLOAD(PDRIVER_OBJECT);
typedef DRIVER_UNLOAD *PDRIVER_UNLOAD;
#include "types.inc"
typedef struct _FLTP_FRAME { ULONG FrameID; FLT_RESOURCE_LIST_HEAD AttachedVolumes; } FLTP_FRAME;
#ifdef LIFE_RUNDOWN_AUDIT
typedef struct { UNICODE_STRING ServiceKeyName; PVOID AddDevice; LONG ServiceUnloadState; ULONG Count; } DRIVER_EXTENSION, *PEXTENDED_DRIVER_EXTENSION;
#else
typedef struct { UNICODE_STRING ServiceKeyName; PVOID AddDevice; LONG ServiceUnloadState; } DRIVER_EXTENSION, *PEXTENDED_DRIVER_EXTENSION;
#endif
#define IoGetDrvObjExtension(d) ((d)->DriverExtension)
typedef struct { ULONG ExtensionFlags; } EXTENDED_DEVOBJ_EXTENSION, *PEXTENDED_DEVOBJ_EXTENSION;
typedef struct _DEVICE_OBJECT {
    LONG ObRefs; ULONG Flags, DeviceType, Characteristics, ReferenceCount;
    PDRIVER_OBJECT DriverObject; PVOID DeviceExtension;
    PDEVICE_OBJECT NextDevice, Lower, AttachedDevice; EXTENDED_DEVOBJ_EXTENSION Iox;
} DEVICE_OBJECT;
typedef struct _DRIVER_OBJECT {
    LONG ObRefs; ULONG Flags; PDRIVER_UNLOAD DriverUnload; PDEVICE_OBJECT DeviceObject;
    PVOID DriverSection, Client, ClientKey, DriverStart; DRIVER_EXTENSION *DriverExtension; UNICODE_STRING DriverName;
} DRIVER_OBJECT;
typedef struct {
    PDEVICE_OBJECT AttachedToDeviceObject; LONG Detaching;
    UNICODE_STRING DeviceName; WCHAR DeviceNameBuffer[64];
} FLTMGR_DEVICE_EXTENSION, *PFLTMGR_DEVICE_EXTENSION;
static struct { PDRIVER_OBJECT DriverObject; FAST_MUTEX FilterAttachLock; } DriverData;
#define MAX_DEVNAME_LENGTH 64

static LONG ReaderPackages;
static LONG PoolCount, BadTag, FailTag, FailResource, ResCount, KeyCount, ExtensionCount;
static HANDLE AtRundown, AllowUnload, InCallback;
static SRWLOCK EventLock = SRWLOCK_INIT;
static CONDITION_VARIABLE EventCv = CONDITION_VARIABLE_INIT;
static __declspec(thread) LONG CriticalDepth, ListDepth;
typedef PVOID PETHREAD;
#define PsGetCurrentThread() ((PETHREAD)&CriticalDepth)
static __declspec(thread) LONG LoadDepth;
#ifdef LIFE_RUNDOWN_AUDIT
#include "Probe.h"
#endif
static ERESOURCE IopDriverLoadResource = SRWLOCK_INIT;
static __declspec(thread) BOOLEAN Shared;
static ULONG KeNumberProcessors = 2;
static VOID KeEnterCriticalRegion(VOID) { CriticalDepth++; }
static VOID KeLeaveCriticalRegion(VOID) { ASSERT(--CriticalDepth >= 0); }
static VOID KeInitializeEvent(PKEVENT e, int type, BOOLEAN set) { (void)type; e->Set = set; }
static VOID KeClearEvent(PKEVENT e) { InterlockedExchange(&e->Set, 0); }
static VOID KeSetEvent(PKEVENT e, int priority, int boost)
{
    AcquireSRWLockExclusive(&EventLock);
#ifdef LIFE_RUNDOWN_AUDIT
    ProbeSignal(e);
#endif
    e->Set = TRUE;
    WakeAllConditionVariable(&EventCv);
    ReleaseSRWLockExclusive(&EventLock);
}
static NTSTATUS KeWaitForSingleObject(PKEVENT e, int reason, int mode, BOOLEAN alertable, void *time)
{
    ASSERT(!ListDepth);
#ifdef LIFE_RUNDOWN_AUDIT
    ProbeWait(e, reason, mode, alertable, time);
#endif
    if (AtRundown) SetEvent(AtRundown);
    AcquireSRWLockExclusive(&EventLock);
    while (!e->Set) ASSERT(SleepConditionVariableSRW(&EventCv, &EventLock, 5000, 0));
    ReleaseSRWLockExclusive(&EventLock);
    return 0;
}
#define EX_RUNDOWN_ACTIVE 1
#define EX_RUNDOWN_COUNT_INC 2
#define EX_RUNDOWN_COUNT_SHIFT 1
#define ExpChangeRundown(r,v,c) ((ULONG_PTR)InterlockedCompareExchangePointer((PVOID volatile*)&(r)->Count,(PVOID)(ULONG_PTR)(v),(PVOID)(ULONG_PTR)(c)))
#define ExpSetRundown(r,v) InterlockedExchangePointer((PVOID volatile*)&(r)->Count,(PVOID)(ULONG_PTR)(v))
#ifndef InterlockedDecrementSizeT
#ifdef _WIN64
#define InterlockedDecrementSizeT(p) InterlockedDecrement64((LONG64 volatile*)(p))
#else
#define InterlockedDecrementSizeT(p) InterlockedDecrement((LONG volatile*)(p))
#endif
#endif
#include "rundown.inc"
#define ExAcquireRundownProtection ExfAcquireRundownProtection
#define ExInitializeRundownProtection ExfInitializeRundownProtection
#define ExRundownCompleted ExfRundownCompleted
#define ExReleaseRundownProtection ExfReleaseRundownProtection
#define ExWaitForRundownProtectionRelease ExfWaitForRundownProtectionRelease
static NTSTATUS ExInitializeResourceLite(ERESOURCE *r)
{
    if (InterlockedExchange(&FailResource, 0)) return STATUS_INSUFFICIENT_RESOURCES;
    InitializeSRWLock(r); InterlockedIncrement(&ResCount); return 0;
}
static VOID ExDeleteResourceLite(ERESOURCE *r) { (void)r; InterlockedDecrement(&ResCount); }
static VOID ExAcquireResourceExclusiveLite(ERESOURCE *r, int wait)
{
    ASSERT(CriticalDepth && !ListDepth);
    if (r == &IopDriverLoadResource) {
        ASSERT(!LoadDepth); AcquireSRWLockExclusive(r); LoadDepth++; return;
    }
    AcquireSRWLockExclusive(r); ListDepth++;
}
static VOID ExAcquireResourceSharedLite(ERESOURCE *r, int wait)
{
    ASSERT(CriticalDepth && !ListDepth);
    AcquireSRWLockShared(r); ListDepth++; Shared=TRUE;
}
static VOID ExReleaseResourceLite(ERESOURCE *r) {
    if (r == &IopDriverLoadResource) {
        ASSERT(LoadDepth-- == 1); ReleaseSRWLockExclusive(r); return;
    }
    ASSERT(ListDepth-- == 1);
    if (Shared) { Shared=FALSE; ReleaseSRWLockShared(r); }
    else ReleaseSRWLockExclusive(r);
}
#define ExInitializeFastMutex InitializeSRWLock
#define ExAcquireFastMutex AcquireSRWLockExclusive
#define ExReleaseFastMutex ReleaseSRWLockExclusive
static PVOID ExAllocatePoolWithTag(int pool, SIZE_T size, ULONG tag)
{
    SIZE_T *p;
    if (FailTag == (LONG)tag) return NULL;
    p = malloc(sizeof(*p) + size); ASSERT(p);
    *p = tag; if (tag=='qrMF') {ASSERT(InterlockedIncrement(&ReaderPackages)==1);} else InterlockedIncrement(&PoolCount); return p + 1;
}
static VOID ExFreePoolWithTag(PVOID data, ULONG tag)
{
    SIZE_T *p = (SIZE_T*)data - 1;
#ifdef LIFE_RUNDOWN_AUDIT
    ProbeFree(data, tag);
#endif
    if (*p != tag) InterlockedIncrement(&BadTag);
    free(p); if (tag=='qrMF') {ASSERT(InterlockedDecrement(&ReaderPackages)==0);} else InterlockedDecrement(&PoolCount);
}
static VOID HostInit(PUNICODE_STRING s, PCWSTR p)
{
    s->Buffer = (PWSTR)p;
    s->Length = p ? (USHORT)(wcslen(p)*sizeof(WCHAR)) : 0;
    s->MaximumLength = p ? s->Length+sizeof(WCHAR) : 0;
}
static VOID HostEmpty(PUNICODE_STRING s, PWSTR p, USHORT n) { s->Buffer=p; s->Length=0; s->MaximumLength=n; }
static VOID HostCopy(PUNICODE_STRING dest, PCUNICODE_STRING src)
{
    dest->Length=min(dest->MaximumLength,src->Length);
    if (dest->Length) memcpy(dest->Buffer,src->Buffer,dest->Length);
    if (dest->Length+sizeof(WCHAR)<=dest->MaximumLength) dest->Buffer[dest->Length/sizeof(WCHAR)]=0;
}
static NTSTATUS HostAppend(PUNICODE_STRING dest, PCUNICODE_STRING src)
{
    if (src->Length>dest->MaximumLength-dest->Length) return STATUS_BUFFER_TOO_SMALL;
    memcpy((PCHAR)dest->Buffer+dest->Length,src->Buffer,src->Length); dest->Length+=src->Length;
    if (dest->Length+sizeof(WCHAR)<=dest->MaximumLength) dest->Buffer[dest->Length/sizeof(WCHAR)]=0;
    return 0;
}
static NTSTATUS HostAppendZ(PUNICODE_STRING dest, PCWSTR src) { UNICODE_STRING s; HostInit(&s,src); return HostAppend(dest,&s); }
static LONG HostCmp(PCUNICODE_STRING a, PCUNICODE_STRING b, BOOLEAN fold)
{
    ULONG i; LONG diff=0;
    for (i=0;!diff && i<min(a->Length,b->Length)/sizeof(WCHAR);i++)
        diff=fold?(LONG)towupper(a->Buffer[i])-towupper(b->Buffer[i]):(LONG)a->Buffer[i]-b->Buffer[i];
    return diff?diff:(LONG)a->Length-b->Length;
}
static BOOL Is(PCUNICODE_STRING a, PCWSTR b) { UNICODE_STRING s; HostInit(&s,b); return !HostCmp(a,&s,TRUE); }
#define RtlInitUnicodeString HostInit
#define RtlInitEmptyUnicodeString HostEmpty
#define RtlCopyUnicodeString HostCopy
#define RtlAppendUnicodeStringToString HostAppend
#define RtlAppendUnicodeToString HostAppendZ
#define RtlCompareUnicodeString HostCmp
#define RtlEqualUnicodeString(a,b,c) (!HostCmp((a),(b),(c)))

typedef struct { ULONG Title,Type,DataLength; UCHAR Data[1]; } KEY_VALUE_PARTIAL_INFORMATION,*PKEY_VALUE_PARTIAL_INFORMATION;
typedef struct { int Kind; PVOID Owner; } Key;
typedef struct {
    DRIVER_OBJECT Driver; DRIVER_EXTENSION Extension;
    UNICODE_STRING Service, Modern, Legacy;
    WCHAR ServicePath[420], ModernPath[448], LegacyPath[440], ObjectPath[390];
    Key ServiceKey, Instances, Instance;
    PCWSTR Name, Alt, LookupAs; LONG AltBytes; BOOLEAN HasModern, HasLegacy;
    ULONG Type, Start, TypeReads, StartReads; LONG Named, Destroyed; IMAGE_NT_HEADERS Header;
} Service;
static Service A, B, C;
static Service *Table[] = {&A,&B,&C};
static const WCHAR Prefix[] = L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\";
static VOID InitServiceKey(Service *s, PCWSTR name, PCWSTR altitude, BOOLEAN modern)
{
    memset(s,0,sizeof(*s));
    s->Name=name; s->Alt=altitude; s->AltBytes=-1; s->HasModern=modern; s->HasLegacy=!modern;
    swprintf_s(s->ServicePath,_countof(s->ServicePath),L"%ls%ls",Prefix,name);
    swprintf_s(s->LegacyPath,_countof(s->LegacyPath),L"%ls\\Instances",s->ServicePath);
    swprintf_s(s->ModernPath,_countof(s->ModernPath),L"%ls\\Parameters\\Instances",s->ServicePath);
    swprintf_s(s->ObjectPath,_countof(s->ObjectPath),L"\\FileSystem\\%ls",name);
    HostInit(&s->Driver.DriverName,s->ObjectPath); HostInit(&s->Extension.ServiceKeyName,name);
    HostInit(&s->Service,s->ServicePath); HostInit(&s->Modern,s->ModernPath); HostInit(&s->Legacy,s->LegacyPath);
    s->Driver.DriverSection=s; s->Driver.DriverStart=&s->Header; s->Driver.DriverExtension=&s->Extension;
    s->Type=SERVICE_FILE_SYSTEM_DRIVER; s->Start=SERVICE_DEMAND_START;
    s->Instances.Kind=1; s->Instance.Kind=2; s->Instances.Owner=s->Instance.Owner=s->ServiceKey.Owner=s;
}
static NTSTATUS ZwOpenKey(PHANDLE out, ULONG access, POBJECT_ATTRIBUTES attr)
{
    ULONG i; Key *key=attr->RootDirectory;
    ASSERT(attr->Attributes&OBJ_KERNEL_HANDLE);
    for(i=0;i<_countof(Table);i++)
    {
        Service *s=Table[i]; if(!s->Name) continue;
        if (!key && (!HostCmp(attr->ObjectName,&s->Service,TRUE))) *out=&s->ServiceKey;
        else if(!key && ((s->HasModern && !HostCmp(attr->ObjectName,&s->Modern,TRUE)) ||
                         (s->HasLegacy && !HostCmp(attr->ObjectName,&s->Legacy,TRUE)))) *out=&s->Instances;
        else if(key==&s->Instances && Is(attr->ObjectName,L"Default")) *out=&s->Instance;
        else continue;
        InterlockedIncrement(&KeyCount); return 0;
    }
    return STATUS_OBJECT_NAME_NOT_FOUND;
}
static NTSTATUS ZwQueryValueKey(HANDLE handle,PUNICODE_STRING name,int cls,PVOID raw,ULONG cap,PULONG need)
{
    Key *key=handle; Service *s=key->Owner; const WCHAR *value; ULONG bytes;
    PKEY_VALUE_PARTIAL_INFORMATION v=raw;
    if(key->Kind==1 && Is(name,L"DefaultInstance")) value=L"Default";
    else if(key->Kind==2 && Is(name,L"Altitude") && s->Alt) value=s->Alt;
    else return STATUS_OBJECT_NAME_NOT_FOUND;
    bytes=key->Kind==2 && s->AltBytes>=0?(ULONG)s->AltBytes:(ULONG)((wcslen(value)+1)*sizeof(WCHAR));
    *need=FIELD_OFFSET(KEY_VALUE_PARTIAL_INFORMATION,Data)+bytes;
    if(cap<*need) return STATUS_BUFFER_TOO_SMALL;
    v->Type=REG_SZ; v->DataLength=bytes; memcpy(v->Data,value,bytes); return 0;
}
static PDRIVER_OBJECT InitHandle;
static LONG ObDereferenceObject(PVOID);
static NTSTATUS ZwClose(HANDLE handle) {
    ASSERT(handle);
    if (InitHandle == handle) { InitHandle=NULL; ObDereferenceObject(handle); }
    else ASSERT(InterlockedDecrement(&KeyCount)>=0);
    return 0;
}
static PVOID IoGetDriverObjectExtension(PDRIVER_OBJECT d,PVOID tag) { return tag==d->ClientKey ? d->Client : NULL; }
static BOOLEAN FailExtension;
static NTSTATUS IoAllocateDriverObjectExtension(PDRIVER_OBJECT d,PVOID tag,ULONG cb,PVOID *out)
{
    if (FailExtension) { *out=NULL; return STATUS_INSUFFICIENT_RESOURCES; }
    d->ClientKey=tag;
    ASSERT(!d->Client); *out=d->Client=calloc(1,cb); ASSERT(*out); ExtensionCount++; return 0;
}
#ifdef LIFE_RUNDOWN_AUDIT
static VOID ObReferenceObject(PVOID obj) {
    ASSERT(InterlockedIncrement((LONG*)obj)>1); ProbeDriverReference(obj, TRUE);
}
#else
static VOID ObReferenceObject(PVOID obj) { ASSERT(InterlockedIncrement((LONG*)obj)>1); }
#endif
static LONG ImageUnloads;
static LONG ObDereferenceObject(PVOID obj) {
    ULONG i; LONG n=InterlockedDecrement((LONG*)obj); ASSERT(n>=0);
#ifdef LIFE_RUNDOWN_AUDIT
    ProbeDriverReference(obj, FALSE);
#endif
    if (!n) for (i=0;i<_countof(Table);i++) if (obj==&Table[i]->Driver) {
        ASSERT(!Table[i]->Named && !Table[i]->Destroyed);
        Table[i]->Destroyed++; InterlockedIncrement(&ImageUnloads);
    }
    return n;
}
static VOID DropExtension(Service *s) { if(s->Driver.Client){free(s->Driver.Client); s->Driver.Client=NULL; ExtensionCount--;} }
static BOOLEAN Privileged=TRUE;
#define SeLoadDriverPrivilege 10
#define IoDriverObjectType NULL
static KPROCESSOR_MODE ExGetPreviousMode(VOID) { return KernelMode; }
static BOOLEAN SeSinglePrivilegeCheck(ULONG priv,KPROCESSOR_MODE mode) { return Privileged; }
static NTSTATUS ProbeAndCaptureUnicodeString(PUNICODE_STRING to,int mode,PCUNICODE_STRING from) { *to=*from;return 0; }
#define ReleaseCapturedUnicodeString(s,mode) ((void)0)
static NTSTATUS IopOpenRegistryKeyEx(PHANDLE h,HANDLE root,PUNICODE_STRING name,ULONG access)
{
    OBJECT_ATTRIBUTES oa; InitializeObjectAttributes(&oa,name,OBJ_KERNEL_HANDLE|OBJ_CASE_INSENSITIVE,root,NULL);
    return ZwOpenKey(h,access,&oa);
}
static NTSTATUS HostObRef(PCUNICODE_STRING name,ULONG attrs,PVOID a,ULONG b,PVOID type,int mode,PVOID c,PVOID *obj)
{
    ULONG i;
    for(i=0;i<_countof(Table);i++)
        if (Table[i]->Named && !HostCmp(name,&Table[i]->Driver.DriverName,TRUE))
        { *obj=&Table[i]->Driver; ObReferenceObject(*obj); return 0; }
    return STATUS_OBJECT_NAME_NOT_FOUND;
}
#define ObReferenceObjectByName HostObRef
#define IoGetDevObjExtension(d) (&(d)->Iox)
static LONG TempObjects, Loads;
static PDRIVER_OBJECT OpenNameHandle;
static VOID ObMakeTemporaryObject(PDRIVER_OBJECT d) {
    Service *s=d->DriverSection;
    if (d==OpenNameHandle) { ASSERT(s->Named && d->ObRefs>=2); TempObjects++; return; }
    ASSERT(InterlockedExchange(&s->Named,0)==1);
    TempObjects++; ObDereferenceObject(d); /* directory insertion reference */
}
typedef NTSTATUS (NTAPI *PIOP_FS_UNLOAD)(PDRIVER_OBJECT, PVOID);
#include "stop-key.inc"
typedef struct { VOID (NTAPI *Routine)(PVOID); PVOID Context; } HOST_WORK;
typedef struct { NTSTATUS Status; PUNICODE_STRING RegistryPath; PDRIVER_OBJECT DriverObject; HOST_WORK WorkItem;
    PDRIVER_UNLOAD Unload; PIOP_FS_UNLOAD Notify; PVOID Context; BOOLEAN SetEvent; KEVENT Event;
} LOAD_UNLOAD_PARAMS, *PLOAD_UNLOAD_PARAMS;
typedef struct { ULONG Type, DataLength, DataOffset, Dword; } KEY_VALUE_FULL_INFORMATION, *PKEY_VALUE_FULL_INFORMATION;
static PCWSTR FailReadOnce, FailAfterEntry, WrongFormat, AbsentValue;
static ULONG FailReadCount, EntryCount, MapCount, UnwindMaps;
static BOOLEAN FlipStartAtEntry;
static NTSTATUS IopGetRegistryValue(HANDLE h, PCWSTR name, PKEY_VALUE_FULL_INFORMATION *out) {
    Service *s=((Key*)h)->Owner; PKEY_VALUE_FULL_INFORMATION v;
    if (!wcscmp(name,L"Type")) s->TypeReads++;
    if (!wcscmp(name,L"Start")) s->StartReads++;
    if (FailReadOnce && !wcscmp(name,FailReadOnce)) {
        FailReadOnce=NULL; FailReadCount++; return STATUS_INSUFFICIENT_RESOURCES;
    }
    if (AbsentValue && !wcscmp(name,AbsentValue)) return STATUS_OBJECT_NAME_NOT_FOUND;
    if(!wcscmp(name,L"ObjectName") || !wcscmp(name,L"ImagePath")) {
        PCWSTR text=!wcscmp(name,L"ObjectName") ? s->LookupAs : s->ServicePath;
        if (!text) return STATUS_OBJECT_NAME_NOT_FOUND;
        ULONG n=(ULONG)(wcslen(text)+1)*sizeof(WCHAR);
        v=malloc(sizeof(*v)+n); ASSERT(v);
        v->Type=REG_SZ; v->DataOffset=sizeof(*v); v->DataLength=n;
        memcpy(v+1,text,n); *out=v; return 0;
    }
    v=malloc(sizeof(*v)); ASSERT(v);
    ASSERT(!wcscmp(name,L"Type") || !wcscmp(name,L"Start"));
    v->Type=REG_DWORD; v->DataLength=4; v->DataOffset=FIELD_OFFSET(KEY_VALUE_FULL_INFORMATION,Dword);
    if (WrongFormat && !wcscmp(name,WrongFormat)) v->Type=REG_BINARY;
    v->Dword=!wcscmp(name,L"Type") ? s->Type : s->Start; *out=v; return STATUS_SUCCESS;
}
typedef struct { ULONG NameLength; WCHAR Name[1]; } KEY_BASIC_INFORMATION, *PKEY_BASIC_INFORMATION;
static NTSTATUS ZwQueryKey(HANDLE h,int cls,PVOID raw,ULONG cap,PULONG need) {
    Service *s=((Key*)h)->Owner; PKEY_BASIC_INFORMATION k=raw;
    ULONG n=(ULONG)wcslen(s->Name)*sizeof(WCHAR);
    ASSERT(cls==KeyBasicInformation); *need=FIELD_OFFSET(KEY_BASIC_INFORMATION,Name)+n;
    if(cap<*need) return STATUS_BUFFER_TOO_SMALL;
    k->NameLength=n; memcpy(k->Name,s->Name,n); return 0;
}
#define ExFreePool free
#define RtlImageNtHeader(p) ((PIMAGE_NT_HEADERS)(p))
#define RtlUpcaseUnicodeChar(c) ((WCHAR)towupper(c))
static BOOLEAN HostPrefix(PCUNICODE_STRING p, PCUNICODE_STRING s, BOOLEAN fold) {
    UNICODE_STRING part=*s; if(part.Length<p->Length) return FALSE;
    part.Length=p->Length; return !HostCmp(p,&part,fold);
}
#define RtlPrefixUnicodeString HostPrefix
/* Registry/path boundaries of the pin's *ordinary*, non-FS manual stop. */
#define RTL_QUERY_REGISTRY_DIRECT 1
#define RTL_REGISTRY_ABSOLUTE 0
#define RTL_FIND_CHAR_IN_UNICODE_STRING_START_AT_END 1
#define NT_VERIFY(e) ASSERT(e)
typedef struct { PCWSTR Name; ULONG Flags; PVOID EntryContext; } RTL_QUERY_REGISTRY_TABLE;
static NTSTATUS RtlUShortAdd(USHORT a,USHORT b,PUSHORT sum) {
    if ((ULONG)a+b>MAXUSHORT) return STATUS_INTEGER_OVERFLOW;
    *sum=a+b; return STATUS_SUCCESS;
}
static NTSTATUS RtlFindCharInUnicodeString(ULONG mode,PCUNICODE_STRING s,PCUNICODE_STRING sep,PUSHORT at) {
    ULONG n=s->Length/sizeof(WCHAR);
    while(n) if(s->Buffer[--n]==sep->Buffer[0]) { *at=(USHORT)(n*sizeof(WCHAR)); return 0; }
    return STATUS_OBJECT_NAME_NOT_FOUND;
}
static NTSTATUS RtlQueryRegistryValues(ULONG root,PCWSTR path,RTL_QUERY_REGISTRY_TABLE *q,PVOID ctx,PVOID env) {
    PUNICODE_STRING image=q->EntryContext;
    ASSERT(!wcscmp(q->Name,L"ImagePath")); image->Buffer=calloc(1,sizeof(WCHAR)); ASSERT(image->Buffer);
    return 0;
}
static NTSTATUS IopNormalizeImagePath(PUNICODE_STRING image,PCUNICODE_STRING name) {
    ASSERT(image->Buffer && (name ? name->Length : image->Length)); return 0;
}
static NTSTATUS ObReferenceObjectByHandle(HANDLE h,ULONG access,PVOID type,int mode,PVOID *p,PVOID info) {
    ASSERT(h && h==InitHandle); ObReferenceObject(h); *p=h; return 0;
}
/* Keep the image/name/ByHandle and failure boundaries separate. Object creation
 * and the driver entry are emulated; classification and its unwind are bound. */
typedef Service *PHOST_LDR_ENTRY;
#define PLDR_DATA_TABLE_ENTRY PHOST_LDR_ENTRY
static NTSTATUS MmLoadSystemImage(PUNICODE_STRING image,PVOID a,PVOID b,ULONG c,PVOID *module,PVOID *base) {
    for (ULONG i=0;i<_countof(Table);i++) if (Table[i]->Name && Is(image,Table[i]->ServicePath)) {
        ASSERT(LoadDepth && !Table[i]->Named);
        *module=Table[i]; *base=&Table[i]->Header; MapCount++; return 0;
    }
    return STATUS_OBJECT_NAME_NOT_FOUND;
}
static VOID MmUnloadSystemImage(PLDR_DATA_TABLE_ENTRY module) {
    ASSERT(LoadDepth && !module->Named && !module->Driver.ObRefs); UnwindMaps++;
}
#define TAG_RTLREGISTRY 'grTH'
#define RtlFreeUnicodeString(s) ExFreePoolWithTag((s)->Buffer,TAG_RTLREGISTRY)
#define IopDisplayLoadingMessage(n) ((void)0)
static NTSTATUS IopGetDriverNames(HANDLE,PUNICODE_STRING,PUNICODE_STRING,PBOOLEAN);
static NTSTATUS IopInitializeDriverModule(PLDR_DATA_TABLE_ENTRY ModuleObject,HANDLE ServiceHandle,
                                           PDRIVER_OBJECT *out,NTSTATUS *entry,PBOOLEAN DemandFs) {
    Service *s=ModuleObject;
    PIMAGE_NT_HEADERS NtHeaders=&s->Header;
    UNICODE_STRING DriverName,ServiceName;
    HANDLE hDriver=&s->Driver;
    PDRIVER_OBJECT driverObject=NULL;
    NTSTATUS Status;
    ASSERT(LoadDepth && ((Key*)ServiceHandle)->Owner==s);
#include "load-names.inc"
    ASSERT(!HostCmp(&DriverName,&s->Driver.DriverName,TRUE) && Is(&ServiceName,s->Name));
    ExFreePoolWithTag(DriverName.Buffer,TAG_IO); ExFreePoolWithTag(ServiceName.Buffer,TAG_IO);
    ASSERT(!s->Named && !s->Driver.ObRefs && !InitHandle);
    s->Named=TRUE; s->Driver.ObRefs=1; /* insertion in permanent directory */
    ObReferenceObject(&s->Driver); InitHandle=hDriver; /* temporary handle */
#include "by-handle.inc"
    ASSERT(!Status && !InitHandle && driverObject==&s->Driver && driverObject->ObRefs==2);
    *out=driverObject; *entry=STATUS_SUCCESS; EntryCount++;
    if (FlipStartAtEntry) s->Start = s->Start==SERVICE_DEMAND_START ? SERVICE_BOOT_START : SERVICE_DEMAND_START;
    if (FailAfterEntry) { FailReadOnce=FailAfterEntry; FailAfterEntry=NULL; }
#ifdef LIFE_RUNDOWN_AUDIT
    if (UseActualLoadTail) CompleteModelLoad(driverObject);
#endif
    return Status;
}
#include "load.inc"
#define PsInitialSystemProcess ((PVOID)1)
#define DelayedWorkQueue 2
#define UserRequest 1
static __declspec(thread) BOOLEAN HostSystem;
#define PsGetCurrentProcess() (HostSystem ? PsInitialSystemProcess : (PVOID)2)
static VOID NTAPI IopLoadUnloadDriverWorker(PVOID);
static VOID (*BeforeWork)(PLOAD_UNLOAD_PARAMS);
static LONG Queues;
static DWORD WINAPI SystemWork(PVOID data) {
    HOST_WORK work=*(HOST_WORK*)data;
    HostSystem=TRUE; work.Routine(work.Context);
    ASSERT(!LoadDepth && !ListDepth && !CriticalDepth); return 0;
}
#define ExInitializeWorkItem(w,r,c) ((w)->Routine=(r),(w)->Context=(c))
static VOID ExQueueWorkItem(HOST_WORK *w,ULONG q) {
    ASSERT(q==DelayedWorkQueue && !ListDepth);
    if (BeforeWork) BeforeWork(w->Context);
    HANDLE h=CreateThread(NULL,0,SystemWork,w,0,NULL); ASSERT(h); CloseHandle(h);
    InterlockedIncrement(&Queues);
}
#include "dispatch-work.inc"
static NTSTATUS NTAPI IopUnloadDemandFsDriver(PDRIVER_OBJECT, PIOP_FS_UNLOAD, PVOID);
static BOOLEAN WorkerAvailable=TRUE;
static PVOID HostRoutine(PCUNICODE_STRING n) {
    ASSERT(Is(n,L"IopUnloadDemandFsDriver"));
    return WorkerAvailable ? (PVOID)IopUnloadDemandFsDriver : NULL;
}
#define MmGetSystemRoutineAddress HostRoutine
static VOID InitService(Service *s, PCWSTR n, PCWSTR alt, BOOLEAN modern) {
    InitServiceKey(s,n,alt,modern);
    ASSERT(!IopDoLoadUnloadDriver(&s->Service,NULL,NULL,NULL,NULL));
    ASSERT(s->Driver.ObRefs==1 && s->Named);
}
static NTSTATUS ZwLoadDriver(PUNICODE_STRING path) { ASSERT(Is(path,A.ServicePath)); Loads++; return 0; }
static NTSTATUS NTAPI IopUnloadDriver(PUNICODE_STRING path, BOOLEAN pnp);
static NTSTATUS ZwUnloadDriver(PUNICODE_STRING path) { return IopUnloadDriver(path,FALSE); }

static DEVICE_OBJECT NewDo[4];
static FLTMGR_DEVICE_EXTENSION NewExt[4];
static ULONG Creates, Deletes, Detaches;
static NTSTATUS IoCreateDevice(PDRIVER_OBJECT d,ULONG size,PVOID name,ULONG type,ULONG flags,BOOLEAN excl,PDEVICE_OBJECT *out)
{
    DEVICE_OBJECT *n=&NewDo[Creates];
    ASSERT(Creates<_countof(NewDo) && size==sizeof(NewExt[0]));
    n->DeviceExtension=&NewExt[Creates++]; n->DriverObject=d; n->Flags=DO_DEVICE_INITIALIZING;
    n->DeviceType=type; n->ObRefs=1; *out=n; return 0;
}
static PDEVICE_OBJECT IoGetAttachedDeviceReference(PDEVICE_OBJECT d)
{
    while(d->AttachedDevice) d=d->AttachedDevice;
    ObReferenceObject(d); return d;
}
static PDEVICE_OBJECT IoGetLowerDeviceObject(PDEVICE_OBJECT d)
{ if(d->Lower) ObReferenceObject(d->Lower); return d->Lower; }
static NTSTATUS IoAttachDeviceToDeviceStackSafe(PDEVICE_OBJECT source,PDEVICE_OBJECT target,PDEVICE_OBJECT *lower)
{
    ASSERT(!target->AttachedDevice && !source->Lower);
    *lower=source->Lower=target;target->AttachedDevice=source; return 0;
}
static VOID IoDetachDevice(PDEVICE_OBJECT lower)
{
    ASSERT(lower->AttachedDevice); lower->AttachedDevice->Lower=NULL;lower->AttachedDevice=NULL; Detaches++;
}
static VOID IoDeleteDevice(PDEVICE_OBJECT d) { ASSERT(!d->Lower); Deletes++; ObDereferenceObject(d); }
NTSTATUS FltpInstallUnload(PFLT_FILTER, FLT_REGISTRATION_FLAGS);
VOID FltpRestoreUnload(PFLT_FILTER);
/* Controlled callback-policy changes at the modeled atomic boundary. The real
 * interlock still executes. No source under test is edited by the fixture. */
static VOID (*BeforeClaim)(VOID);
/* Isolate the final decision: the dependency can report a pre-owned claim.
 * Observe every store to the public slot, not just its value on return. */
static BOOLEAN ClaimAtDecision, CountPublications;
static ULONG PublicWrites;
static LONG HostOr(LONG volatile *p,LONG bits) {
    if (p==(PLONG)&A.Driver.Flags && !bits && ClaimAtDecision) {
        ASSERT(ListDepth); ClaimAtDecision=FALSE; InterlockedOr(p,DRVO_UNLOAD_INVOKED);
    }
    if (p==(PLONG)&A.Driver.Flags && bits==DRVO_UNLOAD_INVOKED && BeforeClaim) {
        VOID (*action)(VOID)=BeforeClaim; BeforeClaim=NULL; action();
    }
#ifdef LIFE_RUNDOWN_AUDIT
    LONG old = InterlockedOr(p,bits);
    ProbeFlagOp((PLONG)p, TRUE, bits, old);
    return old;
#else
    return InterlockedOr(p,bits);
#endif
}
#undef InterlockedOr
#define InterlockedOr HostOr
static PVOID HostExchangePointer(PVOID volatile *p,PVOID v) {
    if (CountPublications && p==(PVOID volatile *)&A.Driver.DriverUnload) PublicWrites++;
    return InterlockedExchangePointer(p,v);
}
#undef InterlockedExchangePointer
#define InterlockedExchangePointer HostExchangePointer
#ifdef LIFE_RUNDOWN_AUDIT
static LONG ProbeAnd(LONG volatile *p,LONG bits) {
    LONG old = InterlockedAnd(p,bits);
    ProbeFlagOp((PLONG)p, FALSE, bits, old);
    return old;
}
#undef InterlockedAnd
#define InterlockedAnd ProbeAnd
#endif

/* Original N2 suites exercise ordinary PASSIVE registration only. Model
 * manager startup/join here; Host.c in the dedicated reader suite runs it. */
#define KeGetCurrentIrql() 0
#define PASSIVE_LEVEL 0
#define KeAreAllApcsDisabled() FALSE
typedef ULONG KQUEUE;
#define KeInitializeQueue(q,c) ((void)0)
#define KeInsertQueue(q,e) ASSERT((e)==&Reader->Stop)
#define KeRemoveQueue(q,m,t) (abort(),(PLIST_ENTRY)NULL)
#define PsCreateSystemThread(h,a,o,p,i,f,c) (*(h)=(HANDLE)1,STATUS_SUCCESS)
#define PsTerminateSystemThread(s) abort()
#define ZwWaitForSingleObject(h,a,t) ((h)==(HANDLE)1 ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL)
#undef NT_VERIFY
#define NT_VERIFY ASSERT
#define CloseReaderHandle(h) ((h)==(HANDLE)1 ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL)
#ifndef RtlCompareMemory
#define RtlCompareMemory(a,b,l) (memcmp(a,b,l) ? 0 : (l))
#endif
#include "routines.inc"

static VOID BootRelease(PDRIVER_OBJECT DriverObject) {
#include "boot-release.inc"
}
#ifdef LIFE_COMBINED
#define STATUS_INVALID_DEVICE_STATE ((NTSTATUS)0xc0000184)
#define STATUS_NO_MORE_ENTRIES ((NTSTATUS)0x8000001a)
#ifdef LIFE_AGGREGATE
typedef VOID (NTAPI *PDRIVER_FS_NOTIFICATION)(PDEVICE_OBJECT,BOOLEAN);
typedef struct { LIST_ENTRY FsChangeNotifyList; PDRIVER_OBJECT DriverObject; PDRIVER_FS_NOTIFICATION FSDNotificationProc; }
    FS_CHANGE_NOTIFY_ENTRY, *PFS_CHANGE_NOTIFY_ENTRY;
static LIST_ENTRY IopFsNotifyChangeQueueHead;
static ERESOURCE IopDatabaseResource;
#define TAG_FS_CHANGE_NOTIFY 'nFsT'
#define FM_TAG_DRIVER_LIST 'rdMF'
#define IopNotifyAlreadyRegisteredFileSystems(l,r,s) ((void)0)
#define STATUS_RETRY ((NTSTATUS)0xc000022d)
#define MAXULONG ((ULONG)-1)
static VOID NTAPI PeerNotify(PDEVICE_OBJECT d,BOOLEAN active) { ASSERT(0); } /* no volumes in test */
#endif
#include "lookup.inc"
#endif

static LONG Membership(VOID)
{
    LONG n=0; PLIST_ENTRY l; LockList();
    for(l=FilterList.Flink;l!=&FilterList;l=l->Flink)n++;
    UnlockList(); return n;
}
static LONG OldCalls, ClientCalls; static ULONG LastFlags;
static BOOLEAN Veto, SkipUnregister, VetoAfterUnregister; static PFLT_FILTER Self;
static VOID NTAPI PriorUnload(PDRIVER_OBJECT d) { ASSERT(d && !ListDepth); OldCalls++; }
static NTSTATUS FLTAPI ClientUnload(ULONG flags)
{
    ClientCalls++; LastFlags=flags; ASSERT(!ListDepth);
    if(InCallback) { SetEvent(InCallback); ASSERT(WaitForSingleObject(AllowUnload,4000)==WAIT_OBJECT_0); }
    if(Veto && !flags) return STATUS_FLT_DO_NOT_DETACH;
    if(SkipUnregister) return STATUS_SUCCESS;
    FltUnregisterFilter(Self); Self=NULL;
    return VetoAfterUnregister && !flags ? STATUS_FLT_DO_NOT_DETACH : STATUS_SUCCESS;
}
static DWORD WINAPI End(PVOID ptr) { FltUnregisterFilter(ptr); return 0; }
static DWORD WINAPI Start(PVOID ptr) { return FltStartFiltering(ptr); }
static DWORD WINAPI Unload(PVOID ptr) { return FltUnloadFilter(ptr); }
static DWORD WINAPI Mandatory(PVOID ptr) { return ZwUnloadDriver(ptr); }
static DWORD Join(HANDLE h)
{
    DWORD code; ASSERT(WaitForSingleObject(h,6000)==WAIT_OBJECT_0); ASSERT(GetExitCodeThread(h,&code)); CloseHandle(h); return code;
}
int main(void)
{
    FLT_CONTEXT_REGISTRATION contexts[]={{1,0,NULL,32,'abcd'}, {8,0,NULL,64,'efgh'}, {FLT_CONTEXT_END}};
    FLT_OPERATION_REGISTRATION operations[]={{0x00,0,(PVOID)1,NULL},{IRP_MJ_OPERATION_END}};
    FLT_REGISTRATION r={sizeof(r),0x0200,0,contexts,operations,ClientUnload};
    PFLT_FILTER f=NULL,g=NULL,t=(PFLT_FILTER)1;
    HANDLE w1,w2; DWORD s1,s2; NTSTATUS st; ULONG i;
    DRIVER_OBJECT fs={0}, foreign={0}, mgr={0};
    DEVICE_OBJECT base={0}, peer={0}; UNICODE_STRING name; LONG before;
#ifdef LIFE_COMBINED
    ULONGLONG bytes[32]; ULONG count, cb;
    PFILTER_FULL_INFORMATION info=(PVOID)bytes;
    PFLT_FILTER held[2];
#endif

    InitService(&A,L"Alpha",L"9.09",FALSE);
    InitService(&B,L"Beta",L"10.001",TRUE);
    InitService(&C,L"Gamma",L"0009.09000",FALSE);
    A.Driver.DriverUnload=PriorUnload;
    verdict("register before manager ready clears output",FltRegisterFilter(&A.Driver,&r,&t)==STATUS_FLT_NOT_INITIALIZED && !t);
    ASSERT(FltpInitializeFilterList()==0); FltpEnableRegistration();
    r.Version=0x100;
    verdict("major revision rejected before publication",FltRegisterFilter(&A.Driver,&r,&t)==STATUS_INVALID_PARAMETER && !Membership());
    r.Version=0x200;
    FailResource=1;
    verdict("failed instance resource rolls back pool",FltRegisterFilter(&A.Driver,&r,&t)==STATUS_INSUFFICIENT_RESOURCES && !PoolCount && ResCount==2);
    FailTag=FM_TAG_UNICODE_STRING;
    verdict("failed registry allocation unwinds contexts/keys",FltRegisterFilter(&A.Driver,&r,&t)==STATUS_INSUFFICIENT_RESOURCES &&
            !t && !PoolCount && !KeyCount && !Membership() && A.Driver.DriverUnload==PriorUnload);
    FailTag=0; contexts[0].PoolTag=0;
    verdict("bad context error preserved",FltRegisterFilter(&A.Driver,&r,&t)==STATUS_FLT_INVALID_CONTEXT_REGISTRATION && !t && !PoolCount);
    contexts[0].PoolTag='abcd';
    st=FltRegisterFilter(&A.Driver,&r,&f);
    verdict("legacy registration visible once before start",!st && f && Membership()==1 && FilterList.Flink==&f->Base.PrimaryLink &&
            f->Frame && !f->Frame->FrameID && Is(&f->Name,L"Alpha") && Is(&f->DefaultAltitude,L"9.09") && !f->Flags);
    verdict("copied contexts/operations independent; no synthetic instance",f->Operations!=operations && f->Operations[0].PreOperation==(PVOID)1 &&
            f->SupportedContexts[0]->Next==f->SupportedContexts[3] && f->SupportedContexts[3]->Registration.Size==64 &&
            !f->InstanceList.rCount && IsListEmpty(&f->Frame->AttachedVolumes.rList));
#ifdef LIFE_COMBINED
    HostInit(&name,L"aLPHA"); ASSERT(!FltGetFilterFromName(&name,&t));
    st=FltGetFilterInformation(t,FilterFullInformation,info,sizeof(bytes),&cb);
    verdict("030: case-insensitive pre-start lookup returns referenced filter + exact Full row",t==f && !st &&
            cb==FIELD_OFFSET(FILTER_FULL_INFORMATION,FilterNameBuffer)+10 && !info->NumberOfInstances &&
            !info->NextEntryOffset && !info->FrameID && info->FilterNameLength==10 && !memcmp(info->FilterNameBuffer,L"Alpha",10));
    FltObjectDereference(t);
#endif
    verdict("same service twice leaves original registration untouched",
            FltRegisterFilter(&A.Driver,&r,&t)==STATUS_FLT_INSTANCE_ALTITUDE_COLLISION && !t && Membership()==1);
    verdict("numerically equal altitude collision across service names",FltRegisterFilter(&C.Driver,&r,&t)==STATUS_FLT_INSTANCE_ALTITUDE_COLLISION &&
            !t && !C.Driver.Client && !C.Driver.DriverUnload);
    B.AltBytes=(LONG)wcslen(B.Alt)*sizeof(WCHAR);
    st=FltRegisterFilter(&B.Driver,&r,&g);
    verdict("Parameters layout + nonterminated decimal + highest altitude first",!st && FilterList.Flink==&g->Base.PrimaryLink &&
            FilterList.Blink==&f->Base.PrimaryLink && Is(&g->DefaultAltitude,L"10.001"));
#ifdef LIFE_AGGREGATE
    {
        PCWSTR rows[]={L"Upper",L"Beta",L"Alpha",L"Lower"};
        const FILTER_AGGREGATE_BASIC_INFORMATION *basic=(PVOID)bytes;
        mgr.ObRefs=fs.ObRefs=foreign.ObRefs=1; DriverData.DriverObject=&mgr;
        HostInit(&fs.DriverName,L"\\FileSystem\\Lower"); HostInit(&foreign.DriverName,L"\\Driver\\Upper");
        InitializeSRWLock(&IopDatabaseResource); InitializeListHead(&IopFsNotifyChangeQueueHead);
        ASSERT(!IoRegisterFsRegistrationChange(&fs,PeerNotify));
        ASSERT(!IoRegisterFsRegistrationChange(&mgr,PeerNotify));
        ASSERT(!IoRegisterFsRegistrationChange(&foreign,PeerNotify));
        for (i=0;i<_countof(rows);i++)
        {
            BOOLEAN mini=i==1 || i==2;
            ULONG prefix=mini ? 24 : 12, n=(ULONG)wcslen(rows[i])*sizeof(WCHAR);
            ULONG need=prefix+n+(mini ? (i==1 ? 12 : 8) : 0);
            memset(bytes,0x5a,sizeof(bytes));
            ASSERT(FltEnumerateFilterInformation(i,FilterAggregateBasicInformation,bytes,need-1,&cb)==STATUS_BUFFER_TOO_SMALL);
            ASSERT(cb==need && ((PUCHAR)bytes)[0]==0x5a);
            ASSERT(!FltEnumerateFilterInformation(i,FilterAggregateBasicInformation,bytes,need,&cb));
            verdict("060: registered peer/real mini, exact Basic after short",
                cb==need && !basic->NextEntryOffset && basic->Flags==(mini?1:2) &&
                (mini ? basic->Type.MiniFilter.FilterNameBufferOffset : basic->Type.LegacyFilter.FilterNameBufferOffset)==prefix &&
                !memcmp((PUCHAR)bytes+prefix,rows[i],n) && ((PUCHAR)bytes)[cb]==0x5a);
        }
        ASSERT(FltEnumerateFilterInformation(4,FilterAggregateBasicInformation,bytes,sizeof(bytes),&cb)==STATUS_NO_MORE_ENTRIES);
        IoUnregisterFsRegistrationChange(&foreign,PeerNotify);
        verdict("060: fresh Basic sees first remaining mini after ordinary peer retirement",
            !FltEnumerateFilterInformation(0,FilterAggregateBasicInformation,bytes,sizeof(bytes),&cb) &&
            basic->Flags==1 && !memcmp((PUCHAR)bytes+24,L"Beta",8));
        IoUnregisterFsRegistrationChange(&mgr,PeerNotify);
        IoUnregisterFsRegistrationChange(&fs,PeerNotify);
        verdict("060: capture and notify refs independently balanced",fs.ObRefs==1 && mgr.ObRefs==1 && foreign.ObRefs==1);
    }
#endif
    w1=CreateThread(NULL,0,Start,f,0,NULL); w2=CreateThread(NULL,0,Start,f,0,NULL);
    s1=Join(w1);s2=Join(w2);
    verdict("concurrent starts have one winner; no second list entry",
            ((s1==0 && s2==(DWORD)STATUS_INVALID_PARAMETER)||(s2==0 && s1==(DWORD)STATUS_INVALID_PARAMETER)) &&
            Membership()==2 && FlagOn(f->Flags,FLTFL_FILTERING_INITIATED));
    verdict("sequential repeated start has documented status",FltStartFiltering(f)==STATUS_INVALID_PARAMETER);
#ifdef LIFE_COMBINED
    ASSERT(!FltEnumerateFilters(held,2,&count) && count==2);
    verdict("030: two published pointers in descending altitude order",held[0]==g && held[1]==f);
    FltObjectDereference(held[0]); /* retain the actual enumeration result for the wait below */
#else
    ASSERT(FltObjectReference(f)==0);
#endif
    AtRundown=CreateEvent(NULL,TRUE,FALSE,NULL); ASSERT(AtRundown);
    w1=CreateThread(NULL,0,End,f,0,NULL);
    ASSERT(WaitForSingleObject(AtRundown,4000)==WAIT_OBJECT_0);
    verdict("held reference delays unregister after unpublish",Membership()==1 && FltObjectReference(f)==STATUS_FLT_DELETING_OBJECT &&
            WaitForSingleObject(w1,0)==WAIT_TIMEOUT && Is(&f->DefaultAltitude,L"9.09"));
    FltObjectDereference(f); ASSERT(!Join(w1)); CloseHandle(AtRundown); AtRundown=NULL;
    verdict("last release completes unregister and restores prior unload",A.Driver.DriverUnload==PriorUnload && !OldCalls && ResCount==3);
#ifdef LIFE_COMBINED
    st=FltGetFilterFromName(&name,&t);
    verdict("030: fresh lookup misses and indexed row advances after unregister",st==STATUS_FLT_FILTER_NOT_FOUND && !t &&
        !FltEnumerateFilterInformation(0,FilterFullInformation,info,sizeof(bytes),&cb) &&
        info->FilterNameLength==8 && !memcmp(info->FilterNameBuffer,L"Beta",8) &&
        FltEnumerateFilterInformation(1,FilterFullInformation,info,sizeof(bytes),&cb)==STATUS_NO_MORE_ENTRIES);
#endif
    FltUnregisterFilter(g); ASSERT(!Membership() && !PoolCount && !KeyCount);
    C.Alt=L"9..0";
    verdict("malformed altitude rolls back",FltRegisterFilter(&C.Driver,&r,&t)==STATUS_INVALID_PARAMETER && !PoolCount && !Membership());
    C.Alt=NULL;
    verdict("missing altitude does not publish",FltRegisterFilter(&C.Driver,&r,&t)==STATUS_OBJECT_NAME_NOT_FOUND && !KeyCount && !PoolCount);
    C.Alt=L"20"; C.HasLegacy=FALSE;
    verdict("missing instance configuration does not publish",!NT_SUCCESS(FltRegisterFilter(&C.Driver,&r,&t)) && !Membership());
    C.HasLegacy=TRUE;
    verdict("checked load uses service name",!FltLoadFilter(&A.Extension.ServiceKeyName) && Loads==1);
    HostInit(&name,L"bad\\child");
    verdict("service API rejects a path component",FltLoadFilter(&name)==STATUS_INVALID_PARAMETER && Loads==1);
    verdict("unload searches registered services only",FltUnloadFilter(&A.Extension.ServiceKeyName)==STATUS_FLT_FILTER_NOT_FOUND && !ImageUnloads);
    r.ContextRegistration=NULL; r.OperationRegistration=NULL;
    r.Flags=FLTFL_REGISTRATION_DO_NOT_SUPPORT_SERVICE_STOP;
    ASSERT(FltRegisterFilter(&A.Driver,&r,&Self)==0); ASSERT(FltStartFiltering(Self)==0);
    st=ZwUnloadDriver(&A.Service);
    verdict("service stop suppressed while filter registered",st==STATUS_INVALID_DEVICE_REQUEST && !A.Driver.DriverUnload && !ClientCalls);
    Veto=TRUE; st=FltUnloadFilter(&A.Extension.ServiceKeyName);
    verdict("discretionary veto leaves filter and image committed",st==STATUS_FLT_DO_NOT_DETACH && Membership()==1 && !LastFlags &&
            ClientCalls==1 && !ImageUnloads);
    WorkerAvailable=FALSE; st=FltUnloadFilter(&A.Extension.ServiceKeyName); WorkerAvailable=TRUE;
    verdict("kernel without commit primitive declines before client retirement",st==STATUS_NOT_SUPPORTED &&
            ClientCalls==1 && Membership()==1 && !A.Driver.DriverUnload && A.Named && A.Driver.ObRefs==1);
    A.Driver.DeviceObject=&base;
    st=FltUnloadFilter(&A.Extension.ServiceKeyName);
    verdict("nonempty device list refused without pending bits; claim retryable",st==STATUS_INVALID_DEVICE_REQUEST &&
            !base.Iox.ExtensionFlags && ClientCalls==1 && Membership()==1 && A.Extension.ServiceUnloadState==IopFsReady);
    A.Driver.DeviceObject=NULL;
    A.LookupAs=B.ObjectPath;
    st=ZwUnloadDriver(&A.Service); A.LookupAs=NULL;
    verdict("changed ObjectName cannot stop another loaded service",st==STATUS_OBJECT_NAME_NOT_FOUND &&
            A.Named && B.Named && A.Driver.ObRefs==1 && B.Driver.ObRefs==1 && ClientCalls==1);
    Veto=FALSE; st=FltUnloadFilter(&A.Extension.ServiceKeyName);
    verdict("accepted optional unload self-unregisters; image and previous unload exactly once",st==0 && !Self && !Membership() &&
            ClientCalls==2 && !LastFlags && ImageUnloads==1 && OldCalls==1 && !A.Driver.ObRefs);
    DropExtension(&A); InitService(&A,L"Alpha",L"9.09",FALSE);
    A.Driver.DriverUnload=PriorUnload; r.Flags=0;
    ASSERT(!FltRegisterFilter(&A.Driver,&r,&Self) && !FltStartFiltering(Self));
    Privileged=FALSE; st=ZwUnloadDriver(&A.Service); Privileged=TRUE;
    verdict("unprivileged service stop refused",st==STATUS_PRIVILEGE_NOT_HELD && Membership()==1 && ClientCalls==2);
    st=ZwUnloadDriver(&A.Service);
    verdict("same service reloads and receives mandatory stop",!st && !Self && !Membership() && ClientCalls==3 &&
            LastFlags==FLTFL_FILTER_UNLOAD_MANDATORY && ImageUnloads==2 && OldCalls==2 && !A.Driver.ObRefs);
    /* The optional worker owns the claim before admitting the client. */
    DropExtension(&A);InitService(&A,L"Alpha",L"9.09",FALSE); A.Driver.DriverUnload=PriorUnload;
    ASSERT(!FltRegisterFilter(&A.Driver,&r,&Self));
    InCallback=CreateEvent(NULL,TRUE,FALSE,NULL); AllowUnload=CreateEvent(NULL,TRUE,FALSE,NULL);
    w1=CreateThread(NULL,0,Unload,&A.Extension.ServiceKeyName,0,NULL);
    ASSERT(WaitForSingleObject(InCallback,4000)==WAIT_OBJECT_0);
    w2=CreateThread(NULL,0,Mandatory,&A.Service,0,NULL);
    s2=Join(w2);
    SetEvent(AllowUnload); s1=Join(w1);
    verdict("competing service stop cannot claim an accepted discretionary callback",s1==0 && s2==(DWORD)STATUS_DELETE_PENDING &&
            ClientCalls==4 && ImageUnloads==3 && OldCalls==3 && !A.Driver.ObRefs);
    ResetEvent(AllowUnload); ResetEvent(InCallback);
    DropExtension(&A); InitService(&A,L"Alpha",L"9.09",FALSE); A.Driver.DriverUnload=PriorUnload;
    ASSERT(!FltRegisterFilter(&A.Driver,&r,&Self));
    w2=CreateThread(NULL,0,Mandatory,&A.Service,0,NULL);
    ASSERT(WaitForSingleObject(InCallback,4000)==WAIT_OBJECT_0);
    st=FltUnloadFilter(&A.Extension.ServiceKeyName);
    verdict("SCM claimed first: optional requester cannot restore or run the image callback",
            st==STATUS_DELETE_PENDING && Self && A.Named && ClientCalls==5 && LastFlags==1);
    SetEvent(AllowUnload); ASSERT(!Join(w2) && !A.Named && A.Destroyed==1 && ImageUnloads==4 && OldCalls==4);
    CloseHandle(AllowUnload); CloseHandle(InCallback); AllowUnload=InCallback=NULL;

    DropExtension(&A); InitService(&A,L"Alpha",L"9.09",FALSE); A.Driver.DriverUnload=PriorUnload;
    ASSERT(!FltRegisterFilter(&A.Driver,&r,&Self)); VetoAfterUnregister=TRUE;
    st=FltUnloadFilter(&A.Extension.ServiceKeyName); VetoAfterUnregister=FALSE;
    verdict("veto after self-unregister restores prior routine, never republishes released data",
            st==STATUS_FLT_DO_NOT_DETACH && !Self && !Membership() && A.Named && !A.Destroyed &&
            A.Driver.DriverUnload==PriorUnload && A.Extension.ServiceUnloadState==IopFsReady && !A.Driver.Flags);
    ASSERT(!FltRegisterFilter(&A.Driver,&r,&Self));
    ObReferenceObject(&A.Driver); /* unrelated owner's reference delays real deletion */
    st=ZwUnloadDriver(&A.Service);
    verdict("completed callback removes name but leaves external owner's image reference",
            !st && !A.Named && !A.Destroyed && A.Driver.ObRefs==1 && OldCalls==5 && !Membership());
    ObDereferenceObject(&A.Driver);
    verdict("last owner causes exactly one final image deletion",A.Destroyed==1 && ImageUnloads==5);

    {
        PDRIVER_OBJECT obj;
        DropExtension(&A); InitServiceKey(&A,L"BootMini",L"9.09",FALSE); A.Start=SERVICE_BOOT_START;
        ASSERT(!IopLoadDriver(&A.ServiceKey,&obj,NULL) && A.Driver.ObRefs==2);
        BootRelease(obj);
        A.Driver.DriverUnload=PriorUnload; ASSERT(!FltRegisterFilter(&A.Driver,&r,&Self));
        verdict("boot FS: loader output released; no new manual unload or client retirement",
            A.Named && A.Driver.ObRefs==1 && !A.Driver.Flags &&
            ZwUnloadDriver(&A.Service)==STATUS_INVALID_DEVICE_REQUEST &&
            FltUnloadFilter(&A.Extension.ServiceKeyName)==STATUS_INVALID_DEVICE_REQUEST && Membership()==1 &&
             A.Named && A.Driver.ObRefs==1 && !A.Destroyed && !A.Extension.ServiceUnloadState);
        A.Start=SERVICE_DEMAND_START;
        verdict("changing boot service Start after load does not supply a worker reference",
                ZwUnloadDriver(&A.Service)==STATUS_INVALID_DEVICE_REQUEST && Self && A.Named && A.Driver.ObRefs==1);
        FltUnregisterFilter(Self); Self=NULL;
        /* Explicit fixture shutdown, not a supported boot-FS service stop. */
        ObMakeTemporaryObject(obj); ASSERT(A.Destroyed==1);
        for (i=0;i<2;i++) {
            DropExtension(&A); InitServiceKey(&A,L"Legacy",L"9.09",FALSE);
            A.Type=SERVICE_KERNEL_DRIVER; HostInit(&A.Driver.DriverName,L"\\Driver\\Legacy");
            A.Driver.Flags=DRVO_LEGACY_DRIVER; A.Driver.DriverUnload=PriorUnload;
            if (!i) { ASSERT(!IopLoadDriver(&A.ServiceKey,&obj,NULL)); BootRelease(obj); }
            else ASSERT(!IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL));
            verdict(i ? "legacy demand: loader and lookup owned separately" : "legacy boot: no extra deref at stop",
                    A.Named && A.Driver.ObRefs==(i ? 2 : 1) && A.Extension.ServiceUnloadState==(i ? IopServiceLoadRef : 0) &&
                     !ZwUnloadDriver(&A.Service) && !A.Named && A.Destroyed==1 && !A.Driver.ObRefs);
        }
        /* Only a failed comparison-and-transfer could spend the late load
         * reference twice. Stop an already initialized ordinary legacy service
         * while its load worker still owns the ByHandle output. */
        InitServiceKey(&A,L"EarlyStop",L"9.09",FALSE);
        A.Type=SERVICE_KERNEL_DRIVER; A.Driver.Flags=DRVO_LEGACY_DRIVER;
        HostInit(&A.Driver.DriverName,L"\\Driver\\EarlyStop"); A.Driver.DriverUnload=PriorUnload;
        ASSERT(!IopLoadDriver(&A.ServiceKey,&obj,NULL));
        ASSERT(!ZwUnloadDriver(&A.Service) && !A.Named && !A.Destroyed && A.Driver.ObRefs==1);
        IopFinishServiceLoad(obj,FALSE);
        verdict("ordinary stop before worker handoff: last load owner releases exactly once",
                A.Destroyed==1 && !A.Driver.ObRefs);

        InitServiceKey(&A,L"Custom",L"9.09",FALSE); A.LookupAs=L"\\FileSystem\\LifeObject";
        HostInit(&A.Driver.DriverName,A.LookupAs); A.Driver.DriverUnload=PriorUnload;
        ASSERT(!IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL) && A.Driver.ObRefs==1);
        verdict("demand FS ObjectName may differ from service leaf; stop matches loaded identity",
                !ZwUnloadDriver(&A.Service) && !A.Named && A.Destroyed==1 && !A.Driver.ObRefs);
    }
    r.FilterUnloadCallback=NULL;ASSERT(!FltRegisterFilter(&B.Driver,&r,&g));
    verdict("no client unload routine rejects optional unload",FltUnloadFilter(&B.Extension.ServiceKeyName)==STATUS_FLT_DO_NOT_DETACH && Membership()==1);
    /* A port delete may own the allocation after registration cleanup, but not
     * runtime resources or driver rundown. */
    FltpObjectPointerReference(&g->Base); FltUnregisterFilter(g);
    verdict("allocation-only owner outlives rundown, not the registration",PoolCount==1 && !Membership());
    FltpObjectPointerDereference(&g->Base);
    r.FilterUnloadCallback=ClientUnload;
    ASSERT(!FltRegisterFilter(&C.Driver,&r,&Self));
    SkipUnregister=TRUE; st=FltUnloadFilter(&C.Extension.ServiceKeyName);
    verdict("discretionary request does not retire a still-registered callback",st==STATUS_FLT_DO_NOT_DETACH && Self && Membership()==1);
    SkipUnregister=FALSE; FltUnregisterFilter(Self); Self=NULL;

    DriverData.DriverObject=&mgr; ExInitializeFastMutex(&DriverData.FilterAttachLock);
    HostInit(&fs.DriverName,L"\\FileSystem\\TestFs"); HostInit(&name,L"\\FileSystem\\TestControl");
    base.ObRefs=peer.ObRefs=1; base.DeviceType=peer.DeviceType=FILE_DEVICE_DISK_FILE_SYSTEM;
    base.DriverObject=&fs;peer.DriverObject=&foreign; base.AttachedDevice=&peer; peer.Lower=&base;
    peer.Flags=DO_BUFFERED_IO;peer.Characteristics=FILE_DEVICE_SECURE_OPEN;
    st=FltpAttachToFileSystemDevice(&base,&name);
    verdict("control attachment is above the current top; flags go up",!st && peer.AttachedDevice==&NewDo[0] &&
            NewExt[0].AttachedToDeviceObject==&peer && NewDo[0].Flags==DO_BUFFERED_IO &&
            NewDo[0].Characteristics==FILE_DEVICE_SECURE_OPEN && !base.Flags && peer.ObRefs==1);
    st=FltpAttachToFileSystemDevice(&base,&name);
    verdict("replayed control notification attaches only once",st==STATUS_DEVICE_ALREADY_ATTACHED && Deletes==1 && !NewDo[1].ObRefs);
    FltpDetachFromFileSystemDevice(&base); FltpDetachFromFileSystemDevice(&base);
    verdict("detaches actual lower, preserves peer, releases every traversal ref",!peer.AttachedDevice && base.AttachedDevice==&peer &&
            base.ObRefs==1 && peer.ObRefs==1 && !NewDo[0].ObRefs && Detaches==1 && Deletes==2);
    /* Explicit fixture shutdown of the two idle demand FS names. */
    for(i=0;i<_countof(Table);i++) {
        if(Table[i]->Named) { ASSERT(Table[i]->Driver.ObRefs==1); ObMakeTemporaryObject(&Table[i]->Driver); }
        ASSERT(Table[i]->Destroyed==1 && !Table[i]->Driver.ObRefs);
        DropExtension(Table[i]);
    }
    FltpDeleteFilterList(); ASSERT(!ReaderPackages);
    before=PoolCount+ResCount+KeyCount+ExtensionCount+BadTag;
    verdict("no pool/tag/resource/key/extension imbalance",!before && !CriticalDepth && !ListDepth);
    return summary("filter lifecycle");
}
