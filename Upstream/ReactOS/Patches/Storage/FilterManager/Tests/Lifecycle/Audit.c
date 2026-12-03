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
/* User-process normal lifecycle checks. */
#define LIFE_RUNDOWN_AUDIT 1
#include "Final.c"
#undef main

typedef VOID (NTAPI *PDRIVER_REINITIALIZE)(PDRIVER_OBJECT, PVOID, ULONG);
typedef struct
{
    LIST_ENTRY ItemEntry;
    PDRIVER_OBJECT DriverObject;
    PDRIVER_REINITIALIZE ReinitRoutine;
    PVOID Context;
} DRIVER_REINIT_ITEM, *PDRIVER_REINIT_ITEM;
static LIST_ENTRY DriverReinitListHead = {&DriverReinitListHead, &DriverReinitListHead};
static VOID *DriverReinitListLock;
static BOOLEAN PnpSystemInit = TRUE;

static PLIST_ENTRY ExInterlockedRemoveHeadList(PLIST_ENTRY head, PVOID lock)
{
    PLIST_ENTRY first = head->Flink;
    ASSERT(!ListDepth && lock == &DriverReinitListLock);
    if (IsListEmpty(head)) return NULL;
    RemoveEntryList(first);
    return first;
}

static VOID ExInterlockedInsertTailList(PLIST_ENTRY head, PLIST_ENTRY item, PVOID lock)
{
    ASSERT(!ListDepth && lock == &DriverReinitListLock);
    InsertTailList(head, item);
}

#define TAG_REINIT 'iRoI'
#undef ExFreePool
#define ExFreePool(p) ExFreePoolWithTag((p),TAG_REINIT)
#include "reinit.inc"
#undef ExFreePool
#define ExFreePool free
#include "ready.inc"

static VOID CompleteModelLoad(PDRIVER_OBJECT driverObject)
{
#include "legacy-fixup.inc"
#include "load-ready.inc"
}

/* An exact masked operation ledger; testing already-owned and unowned bit
 * states needs neither concurrent writers nor a stop during initialization. */
typedef struct { BOOLEAN Or; ULONG Mask, Before; } FlagStep;
static PLONG FlagWord;
static FlagStep Steps[8];
static ULONG StepCount;

static VOID ProbeFlagOp(PLONG word, BOOLEAN orOp, LONG mask, LONG previous)
{
    if (word != FlagWord) return;
    ASSERT(StepCount < _countof(Steps));
    Steps[StepCount++] = (FlagStep){orOp,(ULONG)mask,(ULONG)previous};
}

static VOID FlagRun(PDRIVER_OBJECT driver)
{
    ASSERT(!FlagWord);
    FlagWord = (PLONG)&driver->Flags;
    StepCount = 0;
}

static VOID Step(ULONG index, BOOLEAN orOp, ULONG mask, ULONG previous)
{
    ASSERT(index < StepCount && Steps[index].Or == orOp &&
           Steps[index].Mask == mask && Steps[index].Before == previous);
}

static VOID NTAPI ObserveReinit(PDRIVER_OBJECT driver, PVOID context, ULONG count)
{
    ASSERT(driver == context && count == 1 && !(driver->Flags & DRVO_REINIT_REGISTERED));
    ASSERT((driver->Flags & DRVO_INITIALIZED) && !ListDepth && ModelIrql == MODEL_PASSIVE);
}

static VOID ReadyComposes(BOOLEAN claimed, BOOLEAN devices)
{
    const ULONG seed = DRVO_LEGACY_DRIVER | DRVO_BOOTREINIT_REGISTERED |
                       (claimed ? DRVO_UNLOAD_INVOKED : 0);
    const ULONG reinit = DRVO_REINIT_REGISTERED, init = DRVO_INITIALIZED;
    ULONG current = seed, step = 0;
    DRIVER_EXTENSION extension = {0};
    DRIVER_OBJECT driver = {0};
    DEVICE_OBJECT first = {0}, next = {0};
    driver.DriverExtension = &extension;
    driver.Flags = seed;
    if (devices)
    {
        driver.DeviceObject = &first;
        first.NextDevice = &next;
        first.Flags = DO_BUFFERED_IO | DO_DEVICE_INITIALIZING;
        next.Flags = DO_DIRECT_IO | DO_DEVICE_INITIALIZING;
    }
    FlagRun(&driver);
    IoRegisterDriverReinitialization(&driver, ObserveReinit, &driver);
    CompleteModelLoad(&driver);
    FlagWord = NULL;

    Step(step++, TRUE, reinit, current); current |= reinit;
    if (!devices)
    {
        Step(step++, FALSE, ~(ULONG)DRVO_LEGACY_DRIVER, current);
        current &= ~DRVO_LEGACY_DRIVER;
    }
    Step(step++, TRUE, init, current); current |= init;
    Step(step++, FALSE, ~reinit, current); current &= ~reinit;
    ASSERT(StepCount == step && driver.Flags == current && extension.Count == 1 && !PoolCount);
    ASSERT(IsListEmpty(&DriverReinitListHead));
    if (devices)
        ASSERT(driver.DeviceObject == &first && first.NextDevice == &next &&
               first.Flags == DO_BUFFERED_IO && next.Flags == DO_DIRECT_IO);
    printf("ready: claim=%u DO-chain=%u atomics=%lu word=%08lX\n", claimed, devices, step, current);
    verdict("actual load-tail masks preserve claim state and unrelated driver/device bits", 1);
}

typedef struct
{
    PFLT_FILTER Filter;
    HANDLE WaitReached;
    ULONG Irql;
    BOOLEAN Callback;
    LONG DriverGets, DriverPuts, Frees, ReaderWaits, CallbackWaits;
    LONG UnregisteredSignals, IdleSignals, CleanupWaits;
} OwnerProbe;
static OwnerProbe Owner;

static VOID ProbeDriverReference(PVOID obj, BOOLEAN get)
{
    if (!Owner.Filter || !ModelUnregister || obj != &A.Driver) return;
    ASSERT(Owner.Callback && !LoadDepth && ModelIrql == Owner.Irql);
    if (get)
    {
        ASSERT(ListDepth == 1 && CriticalDepth == 1);
        Owner.DriverGets++;
    }
    else
    {
        ASSERT(!ListDepth && !CriticalDepth);
        Owner.DriverPuts++;
    }
}

static VOID ProbeWait(PKEVENT event, int reason, int mode, BOOLEAN alertable, PVOID timeout)
{
    PFLT_FILTER f = Owner.Filter;
    ASSERT(ModelIrql <= MODEL_APC && !ListDepth);
    if (!f) return;
    if (!ModelUnregister && !HostSystem) return; /* service worker dispatch */
    ASSERT(!CriticalDepth && reason == Executive && mode == KernelMode && !alertable && !timeout);
    if (event == &f->Unregistered)
    {
        ASSERT(Owner.Callback && HostSystem && !ModelUnregister && ModelIrql == MODEL_PASSIVE);
        ASSERT(Owner.UnregisteredSignals == 1 && f->Unregistered.Set);
        Owner.CleanupWaits++;
        return;
    }
    ASSERT(ModelUnregister && !HostSystem && ModelIrql == Owner.Irql && !event->Set);
    if (Owner.Callback)
    {
        ASSERT(event == &f->UnloadIdle && Owner.DriverGets == 1 && !Owner.DriverPuts);
        ASSERT(f->Base.PointerCount == 4 && A.Driver.ObRefs == 6 &&
               !(f->Base.Flags & FLT_OBFL_DRAINING)); /* registration + delivery + waiter + witness */
        Owner.CallbackWaits++;
    }
    else
    {
        ULONG_PTR value = f->Base.RundownRef.Count;
        ASSERT((value & EX_RUNDOWN_ACTIVE) && value != EX_RUNDOWN_ACTIVE);
        PEX_RUNDOWN_WAIT_BLOCK block = (PEX_RUNDOWN_WAIT_BLOCK)(value & ~EX_RUNDOWN_ACTIVE);
        ASSERT(event == &block->WakeEvent && block->Count == 1);
        ASSERT(f->Base.PointerCount == 1 && A.Driver.ObRefs == 3 &&
               (f->Base.Flags & FLT_OBFL_DRAINING));
        Owner.ReaderWaits++;
    }
    ASSERT(SetEvent(Owner.WaitReached));
}

static VOID ProbeSignal(PKEVENT event)
{
    PFLT_FILTER f = Owner.Filter;
    if (!f || (event != &f->Unregistered && event != &f->UnloadIdle)) return;
    ASSERT(ListDepth == 1 && CriticalDepth == 1 && ModelIrql <= MODEL_APC);
    PFLTP_UNLOAD_STATE state = IoGetDriverObjectExtension(&A.Driver, FltpUnloadKey(&A.Driver));
    ASSERT(!state->Filter && FindUnregisterFilter(&FilterList, f) == NULL);
    if (event == &f->Unregistered)
    {
        Owner.UnregisteredSignals++;
        if (Owner.Callback)
        {
            ASSERT(HostSystem && state->Caller == PsGetCurrentThread() && f->Base.PointerCount == 4);
            ASSERT(FindUnregisterFilter(&UnregisteringFilters, f) == f);
        }
        else
        {
            ASSERT(ModelUnregister && ModelIrql == Owner.Irql &&
                   !state->Caller && f->Base.PointerCount == 1);
            ASSERT(IsListEmpty(&f->Base.PrimaryLink));
        }
    }
    else
    {
        ASSERT(Owner.Callback && HostSystem && !state->Caller && f->Base.PointerCount == 3);
        ASSERT(IsListEmpty(&f->Base.PrimaryLink));
        Owner.IdleSignals++;
    }
}

static VOID ProbeFree(PVOID allocation, ULONG tag)
{
    if (allocation == NULL || allocation != Owner.Filter) return;
    ASSERT(tag == FM_TAG_FILTER && !ListDepth && !CriticalDepth);
    ASSERT(!Owner.Filter->Base.PointerCount && IsListEmpty(&Owner.Filter->Base.PrimaryLink));
    Owner.Frees++;
    Owner.Filter = NULL;
}

static DWORD WINAPI EnterUnregister(PVOID handle)
{
    ASSERT(ModelIrql == MODEL_PASSIVE && !ModelUnregister);
    ModelIrql = Owner.Irql;
    ModelUnregister = TRUE;
    FltUnregisterFilter(handle);
    ASSERT(!ListDepth && !CriticalDepth && ModelIrql == Owner.Irql);
    return 0;
}

static VOID StartReadyOrdinary(BOOLEAN previous)
{
    InitServiceKey(&A,L"ReadyOrdinary",L"399.12",FALSE); A.Type = SERVICE_KERNEL_DRIVER;
    HostInit(&A.Driver.DriverName,L"\\Driver\\ReadyOrdinary");
    A.Driver.Flags = DRVO_LEGACY_DRIVER;
    memset(&Control,0,sizeof(Control));
    Control.Flags = DO_DEVICE_INITIALIZING | DO_BUFFERED_IO;
    A.Driver.DeviceObject = &Control; Control.DriverObject = &A.Driver;
    A.Driver.DriverUnload = previous ? PriorExit : NULL;
    OpenTestService();
    UseActualLoadTail = TRUE;
    ASSERT(!ScmStartDriver(&Svc));
    UseActualLoadTail = FALSE;
    ObReferenceObject(&A.Driver); /* DO reference, independent from the load worker */
    ASSERT(A.Driver.Flags == (DRVO_LEGACY_DRIVER | DRVO_INITIALIZED) &&
           Control.Flags == DO_BUFFERED_IO && A.Driver.ObRefs == 3 &&
           A.Extension.ServiceUnloadState == IopServiceLoadRef && A.Named);
    MiniOwnsDevice = !previous; Reg.FilterUnloadCallback = OwnerExit;
}

static VOID BeginProbe(ULONG irql, BOOLEAN callback)
{
    ASSERT(!Owner.Filter && IsListEmpty(&UnregisteringFilters));
    memset(&Owner,0,sizeof(Owner));
    Owner.Filter = Self; Owner.Irql = irql; Owner.Callback = callback;
    Owner.WaitReached = CreateEvent(NULL,TRUE,FALSE,NULL);
    ASSERT(Owner.WaitReached && Self && Self->Base.PointerCount == 1);
}

static VOID EndProbe(VOID)
{
    ASSERT(!Owner.Filter && Owner.Frees == 1 && Owner.UnregisteredSignals == 1 &&
           IsListEmpty(&UnregisteringFilters));
    CloseHandle(Owner.WaitReached);
}

static VOID PlainOwner(ULONG irql)
{
    PFLT_FILTER reader = NULL;
    SERVICE_STATUS status;
    StartReadyOrdinary(TRUE); Live();
    ASSERT(!FltGetFilterFromName(&A.Extension.ServiceKeyName,&reader) && reader == Self);
    BeginProbe(irql,FALSE);
    HANDLE call = CreateThread(NULL,0,EnterUnregister,Self,0,NULL);
    ASSERT(call && WaitForSingleObject(Owner.WaitReached,5000)==WAIT_OBJECT_0);
    ASSERT(WaitForSingleObject(call,0)==WAIT_TIMEOUT && Owner.ReaderWaits==1);
    Fresh(FALSE);
    LockList();
    ASSERT(FindUnregisterFilter(&UnregisteringFilters,reader)==reader &&
           A.Driver.DriverUnload==FltpMiniFilterDriverUnload);
    UnlockList();
    FltObjectDereference(reader);
    ASSERT(!Join(call)); Self = NULL;
    ASSERT(!Owner.CallbackWaits && !Owner.DriverGets && !Owner.DriverPuts && !Owner.IdleSignals);
    EndProbe();
    ASSERT(A.Driver.ObRefs==3 && A.Driver.DriverUnload==PriorExit);
    ASSERT(Send(SERVICE_CONTROL_STOP,&status) && status.dwCurrentState==SERVICE_STOPPED);
    Finished();
    printf("plain unregister IRQL=%lu: registration reference=1, matching reader WakeEvent, prior restored\n",irql);
    verdict("only cleanup owner drains readers and retires admission outside callback arbitration",1);
}

static BOOLEAN SelfUnregister;
static NTSTATUS NTAPI ObserveClient(ULONG flags)
{
    ASSERT(HostSystem && !ListDepth && !CriticalDepth && ModelIrql==MODEL_PASSIVE &&
           flags==FLTFL_FILTER_UNLOAD_MANDATORY && Self==Owner.Filter &&
           Self->Base.PointerCount==3 && A.Driver.ObRefs==5);
    SetEvent(InCallback);
    ASSERT(WaitForSingleObject(AllowUnload,5000)==WAIT_OBJECT_0);
    if (SelfUnregister)
    {
        FltUnregisterFilter(Self);
        ASSERT(Self->Base.PointerCount==3 && A.Driver.ObRefs==6 && !Membership()); /* reg ref returned */
    }
    Self = NULL;
    MiniCleanup++;
    return STATUS_SUCCESS; /* manager unlinks if the callback has not */
}

static VOID CallbackOwner(ULONG irql, BOOLEAN self)
{
    ULONG mini = MiniCleanup, prior = PriorCleanup;
    StartReadyOrdinary(TRUE); Reg.FilterUnloadCallback = ObserveClient; Live();
    SelfUnregister = self;
    BeginProbe(irql,TRUE);
    PFLT_FILTER f = Self;
    FltpObjectPointerReference(&f->Base); /* explicit witness, not rundown and not the waiter */
    ObReferenceObject(&A.Driver);          /* explicit image witness */
    InCallback = CreateEvent(NULL,TRUE,FALSE,NULL); AllowUnload = CreateEvent(NULL,TRUE,FALSE,NULL);
    ASSERT(InCallback && AllowUnload);
    HANDLE service = CreateThread(NULL,0,Mandatory,&A.Service,0,NULL);
    ASSERT(service && WaitForSingleObject(InCallback,5000)==WAIT_OBJECT_0);
    HANDLE call = CreateThread(NULL,0,EnterUnregister,f,0,NULL);
    /* Let cleanup run only once admission has acquired both references. */
    ASSERT(call && WaitForSingleObject(Owner.WaitReached,5000)==WAIT_OBJECT_0);
    ASSERT(WaitForSingleObject(call,0)==WAIT_TIMEOUT && Owner.CallbackWaits==1);
    ASSERT(SetEvent(AllowUnload) && !Join(call) && !Join(service));
    CloseHandle(InCallback); CloseHandle(AllowUnload); InCallback=AllowUnload=NULL;
    Fresh(FALSE);
    ASSERT(!Owner.ReaderWaits && Owner.CleanupWaits==1 && Owner.IdleSignals==1 &&
           Owner.DriverGets==1 && Owner.DriverPuts==1 && !Owner.Frees &&
           f->Base.PointerCount==1 && A.Driver.ObRefs==1 && !A.Named && !A.Destroyed &&
           MiniCleanup==mini+1 && PriorCleanup==prior+1);
    FltpObjectPointerDereference(&f->Base);
    ObDereferenceObject(&A.Driver);
    EndProbe(); Finished();
    printf("callback unregister IRQL=%lu: %s; UnloadIdle waiter +1/+1, only witnesses remain\n",
           irql,self?"self":"manager");
    verdict("admitted waiter retains exact filter and driver refs; both waits and callback outside list lock",1);
}

static VOID ReadyStop(VOID)
{
    SERVICE_STATUS status;
    ULONG mini = MiniCleanup;
    LONG temps = TempObjects;
    StartReadyOrdinary(FALSE);
    Fresh(FALSE);
    const ULONG flags = A.Driver.Flags;
    FlagRun(&A.Driver);
    ASSERT(!Send(SERVICE_CONTROL_STOP,&status) && GetLastError()==ERROR_INVALID_SERVICE_CONTROL &&
           LastNt==STATUS_INVALID_DEVICE_REQUEST);
    FlagWord = NULL;
    Step(0,TRUE,DRVO_UNLOAD_INVOKED,flags);
    Step(1,FALSE,~(ULONG)DRVO_UNLOAD_INVOKED,flags|DRVO_UNLOAD_INVOKED);
    ASSERT(StepCount==2 && A.Driver.Flags==flags && TempObjects==temps && A.Named &&
           A.Driver.ObRefs==3 && MiniCleanup==mini && !Control.Iox.ExtensionFlags &&
           A.Extension.ServiceUnloadState==IopServiceLoadRef);
    Live();
    ASSERT(Send(SERVICE_CONTROL_STOP,&status) && status.dwCurrentState==SERVICE_STOPPED && LastNt==STATUS_SUCCESS);
    ASSERT(MiniCleanup==mini+1 && TempObjects==temps+1 &&
           A.Driver.Flags==(flags|DRVO_UNLOAD_INVOKED));
    Fresh(FALSE); Finished();
    verdict("real ready through load; no handler STOP refuses and returns its bit; committed retry delivers once",1);
}

int main(void)
{
    ASSERT(!FltpInitializeFilterList()); FltpEnableRegistration();
    for (int i=0;i<4;i++) ReadyComposes(!!(i&1),!!(i&2));
    ReadyStop();
    for (ULONG irql=MODEL_PASSIVE;irql<=MODEL_APC;irql++)
    {
        PlainOwner(irql);
        CallbackOwner(irql, TRUE);
        CallbackOwner(irql, FALSE);
    }
    FltpDeleteFilterList();
    ASSERT(!CriticalDepth && !LoadDepth && !ListDepth && !ResCount && !PoolCount &&
           !BadTag && !KeyCount && !ExtensionCount && MapCount==EntryCount+UnwindMaps);
    return summary("rundown/ready ownership");
}
