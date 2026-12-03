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
#include "fltmgr.h"
#include "fltmgrint.h"
#include "Registry.h"
#include <debug.h>
#include <stdlib.h>
#include <stdio.h>

void fail(const char *, int);
void hostLock(void *, int);
void hostUnlock(void *);
int hostDepth(void);
void hostSet(volatile LONG *);
void hostWait(volatile LONG *);
void *hostThread(void (NTAPI *)(void *), void *);
void hostJoin(void *);
void hostJoinOnly(void *);
void hostClose(void *);
void hostExit(void);
void hostEnterLoad(void);
void hostLeaveLoad(void);
int hostOwnsLoad(void);
int hostLoadInUse(void);
void hostInitQueue(void);
void hostInsert(PLIST_ENTRY);
PLIST_ENTRY hostRemove(void);
ULONGLONG hostTicks(void);
void hostSlowRead(void);
#define CHECK(x) do { if (!(x)) fail(#x,__LINE__); } while (0)

static __declspec(thread) KIRQL Irql;
static __declspec(thread) BOOLEAN Guarded, Worker;
static __declspec(thread) LONG Critical;
static __declspec(thread) int ThreadIdentity;
static LONG Blocks, Keys, Res, ManagerRefs, Queues, Waits, ZwInline, ZwWorker;
static LONG FailTag;
static int RequireLoader, Slow, FailCreate;
static volatile LONG Entered, FollowAttempt, FollowEntered, AfterSignal, LetReaderReturn;
static int HoldSignal, Early;
static ULONG Started, Exited, Closed, Joins;
static PKQUEUE OwnQueue;
static HANDLE ThreadHandle;
static PKSTART_ROUTINE ReaderFunction;
static PVOID ReaderContext;
static int Stopping;
static ULONG PreviousCalls;
static DEVICE_OBJECT Control;
DRIVER_DATA DriverData;
typedef struct {
    DRIVER_OBJECT Driver;
    DRIVER_EXTENSION Ext;
    UNICODE_STRING RegistryName;
    PCWSTR Alt;
    BOOLEAN Modern;
    PVOID State;
    LONG Refs;
} CLIENT;
static CLIENT A, B;
static CLIENT *Selected;

static void ConfigBoundary(void)
{
    CHECK(Irql == PASSIVE_LEVEL && !Guarded && !hostDepth() && !Critical);
}
static void CallerLock(void *p)
{
    CHECK(!Worker);
    hostLock(p,0);
}
static void RegistryBoundary(void)
{
    ConfigBoundary();
    if (RequireLoader) CHECK(hostLoadInUse() && (Worker ? !hostOwnsLoad() : hostOwnsLoad()));
    InterlockedIncrement(Worker ? &ZwWorker : &ZwInline);
}
static PVOID Pool(POOL_TYPE t, SIZE_T n, ULONG tag)
{
    SIZE_T *p;
    if ((ULONG)FailTag == tag) return NULL;
    CHECK(t != PagedPool || Irql <= APC_LEVEL);
    p = malloc(sizeof(*p) + n); CHECK(p); *p = tag;
    InterlockedIncrement(&Blocks); return p + 1;
}
static void Free(PVOID v, ULONG tag)
{
    SIZE_T *p = (SIZE_T *)v - 1;
    CHECK(*p == tag); free(p); CHECK(InterlockedDecrement(&Blocks) >= 0);
}
static NTSTATUS InitRes(PERESOURCE r)
{ RtlZeroMemory(r, sizeof(*r)); InterlockedIncrement(&Res); return STATUS_SUCCESS; }
static NTSTATUS DelRes(PERESOURCE r)
{ CHECK(!hostDepth() && InterlockedDecrement(&Res) >= 0); return STATUS_SUCCESS; }
static PLONG Refs(PVOID obj)
{
    if (obj == &Control) return &ManagerRefs;
    CHECK(obj == &A.Driver || obj == &B.Driver);
    return &((CLIENT *)obj)->Refs;
}
static PVOID ExtGet(PDRIVER_OBJECT d, PVOID k)
{
    /* N2's mandatory bridge may look up its driver extension before LockList. */
    CHECK(!Worker && ((hostDepth() && Critical) || (Stopping && d==&B.Driver)));
    return ((CLIENT *)d)->State;
}
static NTSTATUS ExtAlloc(PDRIVER_OBJECT d, PVOID k, ULONG size, PVOID *out)
{
    CLIENT *s = (CLIENT *)d;
    CHECK(!Worker && !s->State && hostDepth() && Critical);
    return (*out = s->State = calloc(1, size)) ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
}

static VOID NTAPI RunReader(PVOID p)
{ Worker = TRUE; CHECK(!hostOwnsLoad()); ReaderFunction(ReaderContext); fail("reader returned",__LINE__); }
static NTSTATUS CreateThreadBoundary(PHANDLE h, ACCESS_MASK acc, POBJECT_ATTRIBUTES a,
                                     HANDLE process, PCLIENT_ID id, PKSTART_ROUTINE start, PVOID context)
{
    CHECK(!Irql && !Worker && !hostDepth() && !ThreadHandle && !process && !id && acc==SYNCHRONIZE);
    CHECK(a && a->Attributes==OBJ_KERNEL_HANDLE && !a->ObjectName);
    if (FailCreate) return STATUS_INSUFFICIENT_RESOURCES;
    ++Started; ReaderFunction=start; ReaderContext=context;
    *h=ThreadHandle=hostThread(RunReader,NULL); return STATUS_SUCCESS;
}
static NTSTATUS Terminate(NTSTATUS s)
{ CHECK(Worker && !Irql && !hostDepth() && s == STATUS_SUCCESS); ++Exited; hostExit(); return s; }
static NTSTATUS WaitThread(HANDLE h, BOOLEAN alert, PLARGE_INTEGER t)
{ CHECK(!Worker && !Irql && !hostDepth() && !alert && !t && h==ThreadHandle); ++Joins; hostJoinOnly(h); return 0; }
static void QueueInit(PKQUEUE q, ULONG n)
{ CHECK(!Worker && n==1 && !ThreadHandle); OwnQueue=q; hostInitQueue(); }
static void Insert(PKQUEUE q, PLIST_ENTRY link)
{
    CHECK(!Worker && q==OwnQueue && !hostDepth() && !Critical && ThreadHandle);
    if (Guarded || Irql==APC_LEVEL) InterlockedIncrement(&Queues); /* exclude the stop marker */
    hostInsert(link);
    if (Early) hostWait(&AfterSignal);
}
static PLIST_ENTRY Take(PKQUEUE q,KPROCESSOR_MODE m,PLARGE_INTEGER t)
{ CHECK(Worker && q==OwnQueue && m==KernelMode && !t && !hostOwnsLoad()); return hostRemove(); }
static void Signal(PVOID e)
{
    int hold=Worker && HoldSignal;
    hostSet(e);
    if (hold) {hostSet(&AfterSignal); hostWait(&LetReaderReturn);}
}
static NTSTATUS WaitDone(PVOID e, KWAIT_REASON why, KPROCESSOR_MODE mode, BOOLEAN alert, PLARGE_INTEGER t)
{
    CHECK(!Worker && !Critical && !hostDepth());
    CHECK(why == Executive && mode == KernelMode && !alert && !t);
    if (Stopping) { CHECK(!Irql && *(volatile LONG *)e); return 0; }
    CHECK(Irql == APC_LEVEL || Guarded);
    if (RequireLoader) CHECK(hostOwnsLoad());
    ++Waits;
    hostWait(e); return STATUS_SUCCESS;
}
static WCHAR Up(WCHAR c) { ConfigBoundary(); return RtlUpcaseUnicodeChar(c); }
static void UnicodePrint(PCSTR fmt, ...)
{ CHECK(Irql == PASSIVE_LEVEL); }
static BOOLEAN Is(PCUNICODE_STRING s, PCWSTR text)
{
    UNICODE_STRING u; RtlInitUnicodeString(&u, text);
    return RtlEqualUnicodeString(s, &u, FALSE);
}
static NTSTATUS Open(PHANDLE out, ACCESS_MASK access, POBJECT_ATTRIBUTES a)
{
    static const WCHAR prefix[] = L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\";
    UNICODE_STRING tail;
    RegistryBoundary();
    CHECK((a->Attributes & (OBJ_KERNEL_HANDLE|OBJ_CASE_INSENSITIVE)) ==
          (OBJ_KERNEL_HANDLE|OBJ_CASE_INSENSITIVE));
    if (a->RootDirectory) {
        CHECK(a->RootDirectory == (HANDLE)1 && Is(a->ObjectName, L"Selected"));
        *out = (HANDLE)2;
    } else {
        ULONG skip = sizeof(prefix)-sizeof(WCHAR), name = Selected->RegistryName.Length;
        CHECK(a->ObjectName->Length > skip + name);
        CHECK(RtlCompareMemory(a->ObjectName->Buffer, prefix, skip) == skip);
        /* The fixture contains an actual counted service path plus subkey. */
        CHECK(RtlCompareMemory((PUCHAR)a->ObjectName->Buffer + skip,
                               Selected->RegistryName.Buffer, name) == name);
        tail.Buffer = (PWCHAR)((PUCHAR)a->ObjectName->Buffer + skip + name);
        tail.MaximumLength = tail.Length = (USHORT)(a->ObjectName->Length - skip - name);
        if (Is(&tail,Selected->Modern ? L"\\Parameters\\Instances" : L"\\Instances")) *out = (HANDLE)1;
        else return STATUS_OBJECT_NAME_NOT_FOUND;
    }
    InterlockedIncrement(&Keys); return STATUS_SUCCESS;
}
static NTSTATUS Query(HANDLE h, PUNICODE_STRING name, KEY_VALUE_INFORMATION_CLASS cls,
                      PKEY_VALUE_PARTIAL_INFORMATION p, ULONG len, PULONG need)
{
    PCWSTR str = NULL;
    ULONG bytes;
    RegistryBoundary(); CHECK(cls == KeyValuePartialInformation);
    if (h == (HANDLE)1 && Is(name,L"DefaultInstance")) str = L"Selected";
    else if (h == (HANDLE)2 && Is(name,L"Altitude")) {
        if (Slow && !Entered) {
            CHECK(Worker && hostLoadInUse() && !hostOwnsLoad());
            hostSet(&Entered); hostWait(&FollowAttempt); hostSlowRead();
            CHECK(!FollowEntered);
        }
        if (!(str = Selected->Alt)) return STATUS_OBJECT_NAME_NOT_FOUND;
    }
    else { fail("unexpected registry value", __LINE__); return STATUS_INVALID_PARAMETER; }
    bytes = (ULONG)(sizeof(WCHAR)*(wcslen(str)+1));
    *need = FIELD_OFFSET(KEY_VALUE_PARTIAL_INFORMATION,Data) + bytes;
    if (len < *need) return STATUS_BUFFER_TOO_SMALL;
    p->Type = REG_SZ; p->DataLength = bytes;
    RtlCopyMemory(p->Data,str,bytes); return STATUS_SUCCESS;
}
static NTSTATUS Enum(HANDLE h, ULONG i, KEY_INFORMATION_CLASS cls, PVOID p, ULONG len, PULONG need)
{ RegistryBoundary(); CHECK(h == (HANDLE)1 && i == 1 && cls == KeyBasicInformation); return STATUS_NO_MORE_ENTRIES; }
static NTSTATUS Close(HANDLE h)
{
    if (h==ThreadHandle && h) {
        CHECK(!Worker && !Irql && Exited==Started && Joins==Started);
        hostClose(h); ThreadHandle=NULL; ++Closed; return STATUS_SUCCESS;
    }
    RegistryBoundary(); CHECK(InterlockedDecrement(&Keys) >= 0); return STATUS_SUCCESS;
}

#undef KeGetCurrentIrql
#define KeGetCurrentIrql() Irql
#define KeAreAllApcsDisabled() (Guarded || Irql >= APC_LEVEL)
#undef PsGetCurrentThread
#define PsGetCurrentThread() ((PETHREAD)&ThreadIdentity)
#define KeEnterCriticalRegion() (++Critical)
#define KeLeaveCriticalRegion() (--Critical)
#define ExInitializeResourceLite InitRes
#define ExDeleteResourceLite DelRes
#define ExAcquireResourceExclusiveLite(p,w) CallerLock(p)
#define ExReleaseResourceLite hostUnlock
#undef ExInitializeFastMutex
#define ExInitializeFastMutex(m) ((void)0)
#define ExAllocatePoolWithTag Pool
#define ExFreePoolWithTag Free
#undef ObReferenceObject
#undef ObDereferenceObject
#define ObReferenceObject(p) InterlockedIncrement(Refs(p))
#define ObDereferenceObject(p) InterlockedDecrement(Refs(p))
#define IoAllocateDriverObjectExtension ExtAlloc
#define IoGetDriverObjectExtension ExtGet
#define KeInitializeEvent(e,t,s) (*(volatile LONG *)(e) = (s))
#define KeSetEvent(e,p,b) Signal(e)
#define KeClearEvent(e) (*(volatile LONG *)(e) = 0)
#define KeWaitForSingleObject WaitDone
#define KeInitializeQueue QueueInit
#define KeInsertQueue Insert
#define KeRemoveQueue Take
#define PsCreateSystemThread CreateThreadBoundary
#define PsTerminateSystemThread Terminate
#define ZwWaitForSingleObject WaitThread
#undef ASSERT
#define ASSERT CHECK
#undef DPRINT1
#define DPRINT1 UnicodePrint
#undef NT_VERIFY
#define NT_VERIFY CHECK

/* No instances, external object references or client calls in this test. */
#undef ExInitializeRundownProtection
#define ExInitializeRundownProtection(r) ((r)->Count = 0)
#undef ExWaitForRundownProtectionRelease
#define ExWaitForRundownProtectionRelease(r) CHECK(!(r)->Count)
#undef ExRundownCompleted
#define ExRundownCompleted(r) ((void)0)
#define FltpExInitializeRundownProtection(r) ExInitializeRundownProtection(r)
static void DropFilter(PFLT_OBJECT o) {
    CHECK(o->PointerCount && FlagOn(o->Flags,FLT_OBFL_DRAINING));
    if (!InterlockedDecrement((PLONG)&o->PointerCount)) Free(o,FM_TAG_FILTER);
}
#define FltpObjectPointerDereference(o) DropFilter(o)
#define FltpObjectPointerReference(o) InterlockedIncrement((PLONG)&(o)->PointerCount)
#define FltObjectReference(o) (InterlockedIncrement((PLONG)&((PFLT_OBJECT)(o))->RundownRef.Count),STATUS_SUCCESS)
#define FltObjectDereference(o) InterlockedDecrement((PLONG)&((PFLT_OBJECT)(o))->RundownRef.Count)
#define MmGetSystemRoutineAddress(n) (fail("unexpected unload",__LINE__),(PVOID)NULL)
#define ZwOpenKey Open
#define ZwClose Close
#define ZwQueryValueKey Query
#define ZwEnumerateKey Enum
#include "Registry.c"
#include "Context.c"
#include "Lib.c"
#define RtlUpcaseUnicodeChar Up
#define RtlEqualUnicodeString(a,b,c) (CHECK_PASSIVE(),RtlEqualUnicodeString(a,b,c))
#define RtlCompareUnicodeString(a,b,c) (CHECK_PASSIVE(),RtlCompareUnicodeString(a,b,c))
#define CHECK_PASSIVE() ((void)(Irql == PASSIVE_LEVEL || (fail("unicode at APC",__LINE__),0)))
#include "Filter.c"
#include "Unload.c"

static VOID NTAPI Previous(PDRIVER_OBJECT d)
{ CHECK(Stopping && !Worker && !hostDepth() && !Critical && d==&B.Driver); ++PreviousCalls; }
static PFLT_FILTER AtUnload;
static ULONG Unloads;
static NTSTATUS FLTAPI ClientUnload(FLT_FILTER_UNLOAD_FLAGS f)
{
    CHECK(!Irql && !Worker && !Critical && !hostDepth() && AtUnload);
    CHECK(f == FLTFL_FILTER_UNLOAD_MANDATORY);
    FltUnregisterFilter(AtUnload); AtUnload=NULL; ++Unloads; return STATUS_SUCCESS;
}
static void InitClient(CLIENT *c, PCWSTR name, PCWSTR alt, BOOLEAN modern)
{
    c->Driver.DriverExtension = &c->Ext;
    c->Driver.DriverUnload = Previous;
    RtlInitUnicodeString(&c->Ext.ServiceKeyName, name);
    c->RegistryName = c->Ext.ServiceKeyName;
    c->Alt = alt; c->Modern = modern;
}
static NTSTATUS Register(CLIENT *c, KIRQL level, BOOLEAN guarded, PFLT_FILTER *f)
{
    /* Caller-allocated descriptors (including the op table) do not escape. */
    FLT_OPERATION_REGISTRATION ops[] = {{IRP_MJ_OPERATION_END},{IRP_MJ_OPERATION_END}};
    FLT_CONTEXT_REGISTRATION contexts[] = {{FLT_STREAM_CONTEXT,0,NULL,16,'ctxT'}, {FLT_CONTEXT_END}};
    FLT_REGISTRATION reg = {sizeof(reg),FLT_REGISTRATION_VERSION,0,contexts,ops,ClientUnload};
    NTSTATUS status;
    Selected = c; Irql = level; Guarded = guarded;
    status = FltRegisterFilter(&c->Driver,&reg,f);
    CHECK(Irql == level && Guarded == guarded && !hostDepth() && !Critical);
    Irql = PASSIVE_LEVEL; Guarded = FALSE;
    RtlFillMemory(ops,sizeof(ops),0xcc);
    return status;
}
static void Balanced(void)
{
    CHECK(Blocks==1 && Res == 2 && !Keys && IsListEmpty(&FilterList));
    CHECK(!ManagerRefs && !A.Refs && !B.Refs && A.Driver.DriverUnload == Previous);
}
/* One other ordinary service load uses the remaining shared lane. Its lock
 * acquisition can finish as soon as the first DriverEntry returns. */
static VOID NTAPI NextLoad(PVOID p)
{
    PFLT_FILTER f;
    hostWait(&Entered); hostSet(&FollowAttempt);
    hostEnterLoad(); hostSet(&FollowEntered);
    CHECK(Register(&A,PASSIVE_LEVEL,FALSE,&f)==0 && Is(&f->DefaultAltitude,A.Alt));
    CHECK(FltStartFiltering(f)==0); hostLeaveLoad();
    FltUnregisterFilter(f);
}
int main(void)
{
    PFLT_FILTER f=NULL, other=NULL;
    PVOID next;
    ULONGLONG begin, elapsed;
    InitClient(&A,L"Mini-\x00e4",L"009.900",TRUE);
    InitClient(&B,L"mini-\x00c4",L"10.01",FALSE);
    DriverData.DeviceObject = &Control;
    hostEnterLoad(); FailTag=FLTP_READER_TAG;
    CHECK(FltpInitializeFilterList()==STATUS_INSUFFICIENT_RESOURCES && !Res && !Blocks && !ThreadHandle);
    FailTag=0; FailCreate=1;
    CHECK(FltpInitializeFilterList()==STATUS_INSUFFICIENT_RESOURCES && !Res && !Blocks && !FltpRegistrationReady());
    FailCreate=0;
    CHECK(FltpInitializeFilterList()==0);
    FltpDeleteFilterList(); /* DriverEntry rollback before registration is enabled */
    CHECK(!Res && Closed==1 && Exited==1 && !ThreadHandle);
    CHECK(FltpInitializeFilterList()==0); FltpEnableRegistration(); hostLeaveLoad();
    RequireLoader=1; hostEnterLoad();
    CHECK(Register(&A,PASSIVE_LEVEL,FALSE,&f)==0 && Is(&f->DefaultAltitude,A.Alt));
    CHECK(!Queues && !Waits && ZwInline && !ZwWorker && FltStartFiltering(f)==0);
    FailTag=FLTP_READER_TAG;
    CHECK(Register(&B,APC_LEVEL,FALSE,&other)==STATUS_INSUFFICIENT_RESOURCES && !other && !Queues && !Waits);
    FailTag=0;
    CHECK(Register(&B,APC_LEVEL,FALSE,&other)==STATUS_FLT_INSTANCE_ALTITUDE_COLLISION && !other);
    InitClient(&B,L"Another",L"9.90",FALSE);
    CHECK(Register(&B,APC_LEVEL,FALSE,&other)==STATUS_FLT_INSTANCE_ALTITUDE_COLLISION && !other);
    B.Alt=L"09.9010"; HoldSignal=Early=1;
    CHECK(Register(&B,APC_LEVEL,FALSE,&other)==0 && Is(&other->DefaultAltitude,B.Alt));
    CHECK(FilterList.Flink==&other->Base.PrimaryLink && FilterList.Blink==&f->Base.PrimaryLink);
    CHECK(other->SupportedContextsListHead && other->Operations->MajorFunction==IRP_MJ_OPERATION_END);
    FltUnregisterFilter(other); /* Reader has signalled but not yet returned from SetEvent. */
    HoldSignal=Early=0; hostSet(&LetReaderReturn);
    FltUnregisterFilter(f); Balanced();
    A.Alt=NULL;
    CHECK(Register(&A,APC_LEVEL,FALSE,&f)==STATUS_OBJECT_NAME_NOT_FOUND && !f); Balanced();
    A.Alt=L"00013.00"; CHECK(Register(&A,PASSIVE_LEVEL,TRUE,&f)==0 && Is(&f->DefaultAltitude,A.Alt));
    FltUnregisterFilter(f); Balanced();
    printf("PASS direct/no-queue, guarded PASSIVE, APC real config/order/collisions, early signal + immediately unregister, missing key rollback\n");
    /* The FIRST workload's exact counted values, using registry shims. */
    InitClient(&A,L"RegPassive",L"0123456.8110",FALSE);
    InitClient(&B,L"RegApc",L"0123456.8120",TRUE);
    CHECK(Register(&A,PASSIVE_LEVEL,FALSE,&f)==0 && f && Is(&f->Name,L"RegPassive") &&
          Is(&f->DefaultAltitude,L"0123456.8110") && FltStartFiltering(f)==0);
    CHECK(Register(&B,APC_LEVEL,FALSE,&other)==0 && other && Is(&other->Name,L"RegApc") &&
          Is(&other->DefaultAltitude,L"0123456.8120") && FltStartFiltering(other)==0);
    CHECK(FilterList.Flink==&other->Base.PrimaryLink && FilterList.Blink==&f->Base.PrimaryLink);
    FltUnregisterFilter(other);
    CHECK(FilterList.Flink==&f->Base.PrimaryLink && FilterList.Blink==&f->Base.PrimaryLink);
    FltUnregisterFilter(f); Balanced();
    printf("PASS FIRST values in process: RegPassive IRQL=0/0 Instances 0123456.8110; RegApc IRQL=1/1 Parameters\\Instances 0123456.8120; original callers publish, both stop\n");
    /* Two ordinary loading lanes occupied. The private reader already exists;
     * neither caller services a config work item. The registry stub makes a
     * finite slow read and NEVER waits for the follower to acquire the lock. */
    Slow=1; next=hostThread(NextLoad,NULL); begin=hostTicks();
    CHECK(Register(&B,APC_LEVEL,FALSE,&AtUnload)==0 && Is(&AtUnload->DefaultAltitude,B.Alt));
    elapsed=hostTicks()-begin;
    CHECK(elapsed>=10000 && FollowAttempt && !FollowEntered && FltStartFiltering(AtUnload)==0);
    Slow=0; hostLeaveLoad(); hostJoin(next); CHECK(FollowEntered);
    Stopping=1; B.Driver.DriverUnload(&B.Driver); Stopping=0;
    CHECK(!AtUnload && Unloads==1 && PreviousCalls==1); Balanced();
    /* No published teardown contract in this pin. Test process is now
     * quiescent; close admission and join rather than abandon a host thread. */
    InterlockedExchange(&RegistrationReady,FALSE); FltpDeleteFilterList();
    CHECK(!Blocks && !Res && Started==2 && Exited==2 && Joins==2 && Closed==2 && !ThreadHandle && Queues==Waits);
    free(A.State); free(B.State);
    printf("PASS loader held; next load entered after return; slow config %llu ms, start/unload, private enqueues/waits=%ld/%ld Zw(inline/reader)=%ld/%ld; created/joined/closed=2/2/2; no outstanding storage\n",
           elapsed,Queues,Waits,ZwInline,ZwWorker);
    return 0;
}
