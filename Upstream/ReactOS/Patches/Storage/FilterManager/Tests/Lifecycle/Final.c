/*
 * Copyright (c) 2026 Kundows contributors
 * SPDX-License-Identifier: MIT
 * This fixture incorporates Host.c below, which carries the full MIT terms.
 * Normal lifecycle and source-bound SCM in a user process. No host SCM calls.
 */
#define main original_lifecycle_main
#include "Host.c"
#undef main
#pragma comment(lib,"ntdll.lib") /* RtlNtStatusToDosError only */

typedef struct { HANDLE hControlPipe; } HOST_IMAGE;
typedef struct { PWSTR lpServiceName,lpDisplayName; SERVICE_STATUS Status; HOST_IMAGE *lpImage; } HOST_SERVICE,*PSERVICE;
typedef struct { struct { ACCESS_MASK DesiredAccess; } Handle; PSERVICE ServiceEntry; } HOST_HANDLE,*PSERVICE_HANDLE;
typedef PVOID SC_RPC_HANDLE;
typedef struct { UNICODE_STRING Name,TypeName; } OBJECT_DIRECTORY_INFORMATION,*POBJECT_DIRECTORY_INFORMATION;
#ifndef DIRECTORY_QUERY
#define DIRECTORY_QUERY 1
#define DIRECTORY_TRAVERSE 2
#endif
#define SE_LOAD_DRIVER_PRIVILEGE 10
static ULONG Directories, SendEvents;
static NTSTATUS LastNt;
static NTSTATUS TestPrivilege(ULONG p,BOOLEAN enable,BOOLEAN thread,PBOOLEAN old) {
    ASSERT(!thread && p==10); *old=FALSE; return 0;
}
static NTSTATUS OpenDirectory(PHANDLE h,ULONG access,POBJECT_ATTRIBUTES attr) {
    ASSERT(Is(attr->ObjectName,A.Type==SERVICE_KERNEL_DRIVER ? L"\\Driver" : L"\\FileSystem"));
    *h=(HANDLE)8; Directories++; return 0;
}
static NTSTATUS NextDirectory(HANDLE h,PVOID buf,ULONG cap,BOOLEAN one,BOOLEAN again,PULONG cursor,PULONG bytes) {
    POBJECT_DIRECTORY_INFORMATION d=buf;
    ASSERT(h==(HANDLE)8 && one && !again && cap>=sizeof(*d));
    if ((*cursor)++ || !A.Named) return (NTSTATUS)0x8000001a;
    d->Name=A.Extension.ServiceKeyName; *bytes=sizeof(*d); return 0;
}
#ifndef STATUS_NO_MORE_ENTRIES
#define STATUS_NO_MORE_ENTRIES ((NTSTATUS)0x8000001a)
#endif
#define RtlAdjustPrivilege TestPrivilege
#define NtUnloadDriver(p) (LastNt=ZwUnloadDriver(p))
#define NtLoadDriver(p) (LastNt=IopDoLoadUnloadDriver((p),NULL,NULL,NULL,NULL))
#define NtOpenDirectoryObject OpenDirectory
#define NtQueryDirectoryObject NextDirectory
#define NtClose(h) ((void)(h))
#include "scm.inc"

static HOST_HANDLE Handle;
static HOST_SERVICE Svc;
static BOOL ScmShutdown=FALSE;
#define ScmGetServiceFromHandle(h) ((h)==&Handle ? &Handle : NULL)
#define RtlAreAllAccessesGranted(a,r) (((a)&(r))==(r))
#define RegOpenKeyExW(r,p,o,a,h) (*(h)=(HKEY)1,ERROR_SUCCESS)
#define Int_EnumDependentServicesW(h,s,f,b,n,c) (*(n)=0,*(c)=0)
#define RegCloseKey(h) ((void)(h))
#define ScmControlService(h,n,c,s) (ASSERT_UNUSED_USER_PROCESS_BRANCH())
static DWORD ASSERT_UNUSED_USER_PROCESS_BRANCH(VOID) { ASSERT(0); return 0; }
#define IDS_SERVICE_STOP 1
#define IDS_SERVICE_PAUSE 2
#define IDS_SERVICE_RESUME 3
#define LoadStringW(m,u,b,n) ((b)[0]=L'\0')
#define ScmLogEvent(e,l,n,v) (++SendEvents)
#include "rpc.inc"
#define ControlService TestControlService
#define TRACE(...) ((void)0)
#define ScmRpcStatusToWinError(s) (s)
#include "api.inc"

static FLT_REGISTRATION Reg={sizeof(Reg),0x200,0,NULL,NULL,ClientUnload};
static VOID OpenTestService(void) {
    memset(&Svc,0,sizeof(Svc)); Svc.lpServiceName=Svc.lpDisplayName=(PWSTR)A.Name;
    Svc.Status.dwServiceType=A.Type; Svc.Status.dwCurrentState=SERVICE_STOPPED;
    Handle.ServiceEntry=&Svc; Handle.Handle.DesiredAccess=SERVICE_STOP|SERVICE_INTERROGATE;
}
static BOOL Send(DWORD code,SERVICE_STATUS *status) {
    return TestControlService((SC_HANDLE)&Handle,code,status);
}
static VOID Fresh(BOOLEAN present) {
    ASSERT(Membership()==!!present);
#ifdef LIFE_COMBINED
    PFLT_FILTER f=NULL;
    NTSTATUS s=FltGetFilterFromName(&A.Extension.ServiceKeyName,&f);
    ASSERT(s==(present ? STATUS_SUCCESS : STATUS_FLT_FILTER_NOT_FOUND));
    if (f) { ASSERT(f==Self && f->DriverObject==&A.Driver); FltObjectDereference(f); }
#endif
}
static VOID Live(void) {
    ASSERT(!FltRegisterFilter(&A.Driver,&Reg,&Self) && !FltStartFiltering(Self));
    Fresh(TRUE);
}
static VOID EndImage(void) {
    ASSERT(!Self && !A.Named && !A.Driver.ObRefs && A.Destroyed==1);
    DropExtension(&A);
    ASSERT(!ExtensionCount && !KeyCount && !PoolCount && ResCount==2);
}
static VOID ReferenceCleanup(void) {
    /* Controlled teardown for *negative* qualification controls. Do not call
     * this to "fix" an accepted service stop. The name and output are distinct. */
    ASSERT(!Membership() && A.Named && A.Driver.ObRefs==2 && A.Extension.ServiceUnloadState==IopServiceLoadRef);
    ObMakeTemporaryObject(&A.Driver); ObDereferenceObject(&A.Driver); EndImage();
}
static VOID Gates(ULONG type,ULONG start,BOOLEAN wdm,BOOLEAN add,BOOLEAN dev,BOOLEAN eligible) {
    DEVICE_OBJECT control={0};
    InitServiceKey(&A,L"ClassTest",L"399.12",FALSE); A.Type=type; A.Start=start;
    if (type==SERVICE_KERNEL_DRIVER) HostInit(&A.Driver.DriverName,L"\\Driver\\ClassTest");
    if (wdm) A.Header.OptionalHeader.DllCharacteristics |= IMAGE_DLLCHARACTERISTICS_WDM_DRIVER;
    if (add) A.Extension.AddDevice=&A;
    if (dev) A.Driver.DeviceObject=&control;
    A.Driver.DriverUnload=PriorUnload;
    LONG calls=OldCalls;
    ASSERT(!IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL));
    ASSERT(A.TypeReads==1 && A.StartReads==(type==2 && !wdm));
    ASSERT(A.Driver.ObRefs==(eligible?1:2));
    ObReferenceObject(&A.Driver);
    NTSTATUS st=IopUnloadDemandFsDriver(&A.Driver,NULL,NULL);
    ObDereferenceObject(&A.Driver);
    ASSERT(st==(eligible?0:STATUS_INVALID_DEVICE_REQUEST) && OldCalls==calls+!!eligible && !control.Iox.ExtensionFlags);
    if (eligible) EndImage(); else ReferenceCleanup();
    printf("Type=%lu Start=%lu WDM=%u Add=%u DO=%u direct=%08lX\n",type,start,wdm,add,dev,(ULONG)st);
    verdict("worker eligibility and reference owner",1);
}
static VOID Reads(PCWSTR value,BOOLEAN after,BOOLEAN custom) {
    ULONG entries=EntryCount, unwinds=UnwindMaps, misses=FailReadCount;
    InitServiceKey(&A,L"Retry",L"399.12",FALSE);
    if (custom) { A.LookupAs=L"\\FileSystem\\RetryObject"; HostInit(&A.Driver.DriverName,A.LookupAs); }
    A.Driver.DriverUnload=PriorUnload;
    if (after) FailAfterEntry=value;
    else {
        FailReadOnce=value;
        ASSERT(IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL)==STATUS_INSUFFICIENT_RESOURCES);
        ASSERT(!FailReadOnce && FailReadCount==++misses && UnwindMaps==++unwinds && EntryCount==entries &&
               !A.Named && !A.Driver.ObRefs && !A.Driver.Client && !A.Extension.ServiceUnloadState && !PoolCount && !KeyCount);
        A.TypeReads=A.StartReads=0;
    }
    ASSERT(!IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL) && EntryCount==entries+1 && UnwindMaps==unwinds);
    /* A failure armed at entry must *still* be unconsumed at successful return. */
    ASSERT(!FailAfterEntry && FailReadOnce==(after?value:NULL) && FailReadCount==misses);
    ASSERT(A.TypeReads==1 && A.StartReads==1 && A.Extension.ServiceUnloadState==IopFsReady && A.Driver.ObRefs==1);
    FailReadOnce=NULL;
    Live(); Veto=TRUE;
    ASSERT(FltUnloadFilter(&A.Extension.ServiceKeyName)==STATUS_FLT_DO_NOT_DETACH); Fresh(TRUE);
    ASSERT(!ZwUnloadDriver(&A.Service)); Veto=FALSE; Fresh(FALSE); EndImage();
    printf("%ls %s, %s name: entry=%lu unwind=%lu veto/retry=OK\n",value,
           after?"armed after entry, unused":"transient before entry, reload",custom?"custom":"default",EntryCount-entries,UnwindMaps-(after?unwinds:unwinds-1));
    verdict("no successful load is stranded by the classification read",1);
}
static VOID Snapshot(BOOLEAN demand) {
    InitServiceKey(&A,L"Snap",L"399.12",FALSE); A.Start=demand ? SERVICE_DEMAND_START : SERVICE_BOOT_START;
    A.Driver.DriverUnload=PriorUnload; FlipStartAtEntry=TRUE;
    ASSERT(!IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL)); FlipStartAtEntry=FALSE;
    ASSERT(A.Start==(demand ? SERVICE_BOOT_START : SERVICE_DEMAND_START));
    if (demand) { ASSERT(!ZwUnloadDriver(&A.Service)); EndImage(); }
    else { ASSERT(ZwUnloadDriver(&A.Service)==STATUS_INVALID_DEVICE_REQUEST); ReferenceCleanup(); }
    verdict("worker uses the original Start, not a post-entry edit",1);
}
static VOID NonWorkers(void) {
    PDRIVER_OBJECT obj;
    InitServiceKey(&A,L"PnpAction",L"399.12",FALSE); A.Driver.DriverUnload=PriorUnload;
    ASSERT(!IopLoadDriver(&A.ServiceKey,&obj,NULL) && !A.StartReads && A.TypeReads==1);
    ASSERT(obj==&A.Driver && A.Driver.ObRefs==2 && !A.Extension.ServiceUnloadState);
    ASSERT(ZwUnloadDriver(&A.Service)==STATUS_INVALID_DEVICE_REQUEST && A.Driver.ObRefs==2);
    ObDereferenceObject(obj); /* device action returns its own reference */
    ObMakeTemporaryObject(obj); EndImage();
    verdict("non-service load has no new eligibility or transferable manual reference",1);
}
static VOID OptionalValue(BOOLEAN custom,BOOLEAN missing) {
    InitServiceKey(&A,L"OldConfig",L"399.12",FALSE); A.Driver.DriverUnload=PriorUnload;
    PCWSTR value=custom ? L"Type" : L"Start";
    if (custom) { A.LookupAs=L"\\FileSystem\\OtherName"; HostInit(&A.Driver.DriverName,A.LookupAs); }
    if (missing) AbsentValue=value; else WrongFormat=value;
    ASSERT(!IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL));
    AbsentValue=WrongFormat=NULL;
    ReferenceCleanup(); verdict("absent/malformed nonrequired value: no new eligibility",1);
}
static VOID Combined(void) {
    SERVICE_STATUS status;
    InitServiceKey(&A,L"ScmTest",L"399.12",FALSE); A.Driver.DriverUnload=PriorUnload;
    OpenTestService(); ASSERT(!ScmStartDriver(&Svc)); Live();
    ULONG sends=SendEvents, dirs=Directories;
    LONG calls=ClientCalls, previous=OldCalls;
    Veto=TRUE; InCallback=CreateEvent(NULL,TRUE,FALSE,NULL); AllowUnload=CreateEvent(NULL,TRUE,FALSE,NULL);
    HANDLE caller=CreateThread(NULL,0,Unload,&A.Extension.ServiceKeyName,0,NULL);
    ASSERT(WaitForSingleObject(InCallback,5000)==WAIT_OBJECT_0);
    BOOL sent=Send(SERVICE_CONTROL_STOP,&status);
    DWORD error=GetLastError();  /* never consume status returned with error 5 */
    ASSERT(!sent && error==ERROR_ACCESS_DENIED && LastNt==STATUS_DELETE_PENDING && dirs+1==Directories);
    ASSERT(SendEvents==sends && Svc.Status.dwControlsAccepted==SERVICE_ACCEPT_STOP && ClientCalls==calls+1 && !LastFlags);
    SetEvent(AllowUnload); NTSTATUS veto=(NTSTATUS)Join(caller);
    CloseHandle(InCallback); CloseHandle(AllowUnload); InCallback=AllowUnload=NULL;
    ASSERT(veto==STATUS_FLT_DO_NOT_DETACH && OldCalls==previous && A.Named && !A.Driver.Flags);
    ASSERT(Send(SERVICE_CONTROL_INTERROGATE,&status) && status.dwCurrentState==SERVICE_RUNNING &&
           status.dwControlsAccepted==SERVICE_ACCEPT_STOP); Fresh(TRUE);
    printf("overlap: NT=%08lX ControlService=%d LastError=%lu optional=%08lX fresh-state=%lu mandatory-count=0\n",
           (ULONG)LastNt,sent,error,(ULONG)veto,status.dwCurrentState);
    ASSERT(Send(SERVICE_CONTROL_STOP,&status) && LastNt==0 && status.dwCurrentState==SERVICE_STOPPED && SendEvents==sends+1 &&
           ClientCalls==calls+2 && LastFlags==1 && OldCalls==previous+1); Veto=FALSE;
    Fresh(FALSE); EndImage();
    InitServiceKey(&A,L"ScmTest",L"399.12",FALSE); A.Driver.DriverUnload=PriorUnload;
    ASSERT(!ScmStartDriver(&Svc)); Live();
    ASSERT(!FltUnloadFilter(&A.Extension.ServiceKeyName) && !LastFlags && ClientCalls==calls+3 && OldCalls==previous+2);
    ASSERT(Send(SERVICE_CONTROL_INTERROGATE,&status) && status.dwCurrentState==SERVICE_STOPPED); Fresh(FALSE); EndImage();
    verdict("undelivered STOP survives Win32/RPC, optional veto remains searchable, mandatory retry and fresh reload complete",1);
}
static NTSTATUS NTAPI DeclineMandatory(ULONG flags) {
    ASSERT(flags==1 && HostSystem); ASSERT(!ClientUnload(flags)); return STATUS_FLT_DO_NOT_DETACH;
}
static VOID Delivered(void) {
    SERVICE_STATUS status;
    InitServiceKey(&A,L"Delivered",L"399.12",FALSE); A.Driver.DriverUnload=PriorUnload;
    OpenTestService(); ASSERT(!ScmStartDriver(&Svc)); Reg.FilterUnloadCallback=DeclineMandatory; Live();
    LONG calls=ClientCalls, previous=OldCalls; OpenNameHandle=&A.Driver; ObReferenceObject(OpenNameHandle);
    BOOL sent=Send(SERVICE_CONTROL_STOP,&status);
    ASSERT(sent && LastNt==0 && status.dwCurrentState==SERVICE_RUNNING && ClientCalls==calls+1 && LastFlags==1 &&
           OldCalls==previous+1 && A.Named && !A.Destroyed && A.Driver.ObRefs==2);
    printf("delivered: NT=%08lX ControlService=%d state=%lu mandatory-count=1 temporary name held by open handle\n",
           (ULONG)LastNt,sent,status.dwCurrentState); Fresh(FALSE);
    OpenNameHandle=NULL; A.Named=FALSE; ObDereferenceObject(&A.Driver); ObDereferenceObject(&A.Driver);
    ASSERT(Send(SERVICE_CONTROL_INTERROGATE,&status) && status.dwCurrentState==SERVICE_STOPPED);
    EndImage(); Reg.FilterUnloadCallback=ClientUnload;
    verdict("accepted mandatory callback can precede disappearance (mandatory callback status is not a veto)",1);
}
static VOID Suppressed(void) {
    SERVICE_STATUS status;
    InitServiceKey(&A,L"NoStop",L"399.12",FALSE); A.Driver.DriverUnload=PriorUnload;
    OpenTestService(); ASSERT(!ScmStartDriver(&Svc)); Reg.Flags=FLTFL_REGISTRATION_DO_NOT_SUPPORT_SERVICE_STOP; Live();
    LONG calls=ClientCalls;
    ASSERT(!Send(SERVICE_CONTROL_STOP,&status) && GetLastError()==ERROR_INVALID_SERVICE_CONTROL && ClientCalls==calls);
    ASSERT(Send(SERVICE_CONTROL_INTERROGATE,&status) && status.dwCurrentState==SERVICE_RUNNING && !status.dwControlsAccepted);
    Fresh(TRUE); ASSERT(!FltUnloadFilter(&A.Extension.ServiceKeyName) && ClientCalls==calls+1 && !LastFlags);
    Reg.Flags=0; EndImage(); verdict("invalid-control retains existing non-stoppable policy; optional still works",1);
}
static DEVICE_OBJECT Control;
static PDRIVER_UNLOAD Want;
static ULONG WorkerVisits;
static BOOLEAN UnregisterBeforeWork;
static VOID NTAPI DeviceUnload(PDRIVER_OBJECT d) {
    ASSERT(HostSystem && !ListDepth && d==&A.Driver && d->DeviceObject==&Control && (d->Flags&DRVO_UNLOAD_INVOKED));
    ASSERT(Control.Iox.ExtensionFlags & DOE_UNLOAD_PENDING);
    Fresh(FALSE); d->DeviceObject=NULL; OldCalls++;
}
static VOID Publish(void) { Live(); }
static VOID Withdraw(void) { FltUnregisterFilter(Self); Self=NULL; }
static VOID InspectWorker(PLOAD_UNLOAD_PARAMS p) {
    ASSERT(p->DriverObject==&A.Driver && (A.Driver.Flags&DRVO_UNLOAD_INVOKED) && A.Named && A.Driver.ObRefs==3);
    if (p->Notify) ASSERT(p->Notify==FltpMandatoryUnload && !p->Unload &&
                          p->Context==IopMarkUnloadPending && A.Driver.DriverUnload==Want);
    else ASSERT(p->Unload==Want && !p->Context);
    if (UnregisterBeforeWork) Withdraw();
    if (!Self) {
        PFLT_FILTER late=NULL;
        ASSERT(FltRegisterFilter(&A.Driver,&Reg,&late)==STATUS_FLT_DELETING_OBJECT && !late);
    }
    WorkerVisits++; BeforeWork=NULL;
}
static VOID Legacy(int which) {
    InitServiceKey(&A,L"Legacy",L"399.12",FALSE); A.Type=SERVICE_KERNEL_DRIVER;
    HostInit(&A.Driver.DriverName,L"\\Driver\\Legacy"); A.Driver.Flags=DRVO_LEGACY_DRIVER;
    memset(&Control,0,sizeof(Control)); Control.DriverObject=&A.Driver; A.Driver.DeviceObject=&Control;
    A.Driver.DriverUnload=DeviceUnload; ASSERT(!IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL));
    LONG previous=OldCalls,calls=ClientCalls; ULONG visits=WorkerVisits;
    Want=DeviceUnload; BeforeWork=InspectWorker;
    switch (which) {
        case 0: BeforeClaim=Publish; Want=FltpMiniFilterDriverUnload; break;
        case 1:
            BeforeWork=NULL;
            Reg.Flags=FLTFL_REGISTRATION_DO_NOT_SUPPORT_SERVICE_STOP; BeforeClaim=Publish;
            ASSERT(ZwUnloadDriver(&A.Service)==STATUS_INVALID_DEVICE_REQUEST && !BeforeClaim &&
                   !Control.Iox.ExtensionFlags && A.Driver.Flags==DRVO_LEGACY_DRIVER && OldCalls==previous &&
                   ClientCalls==calls && A.Named && A.Driver.ObRefs==2 && !A.Driver.DriverUnload);
            Fresh(TRUE); Withdraw(); Reg.Flags=0; BeforeWork=InspectWorker; break; /* ordinary retry */
        case 2: Live(); BeforeClaim=Withdraw; break;
        case 3: Live(); UnregisterBeforeWork=TRUE; Want=FltpMiniFilterDriverUnload; break;
        case 4: Control.ReferenceCount=1;
            ASSERT(!ZwUnloadDriver(&A.Service) && BeforeWork && A.Named && A.Driver.ObRefs==2 &&
                   (Control.Iox.ExtensionFlags&DOE_UNLOAD_PENDING) && A.Driver.Flags==DRVO_LEGACY_DRIVER);
            Control.ReferenceCount=0; break;
        case 5: Reg.Flags=FLTFL_REGISTRATION_DO_NOT_SUPPORT_SERVICE_STOP; Live();
            ASSERT(!A.Driver.DriverUnload); BeforeClaim=Withdraw; Reg.Flags=0; break;
    }
    ASSERT(!ZwUnloadDriver(&A.Service) && WorkerVisits==visits+1 && !BeforeClaim && !BeforeWork &&
           OldCalls==previous+1 && ClientCalls==calls+(which==0) && (!which ? LastFlags==1 : TRUE));
    UnregisterBeforeWork=FALSE; EndImage();
    static const char *labels[]={"registration before claim: current trampoline/mandatory",
        "suppression before claim: no pending DO or stale callback, retry succeeds",
        "withdrawal before claim: current previous routine", "withdrawal after claim: selected trampoline delegates once",
        "busy legacy DO: old pending result, later retry spends actual loader ref",
        "withdrawal of suppression before claim: restored callback is usable"};
    verdict(labels[which],1);
}

/* The fixture DO holds its own driver reference. Only its named cleanup
 * owner can release it. A false success cannot be hidden by fixture teardown. */
static ULONG MiniCleanup, PriorCleanup;
static VOID DropControl(PDRIVER_OBJECT d) {
    ASSERT(!ListDepth && HostSystem && d==&A.Driver && d->DeviceObject==&Control &&
           Control.DriverObject==d && (Control.Iox.ExtensionFlags&DOE_UNLOAD_PENDING));
    d->DeviceObject=NULL; Control.DriverObject=NULL; ObDereferenceObject(d);
}
static VOID NTAPI PriorExit(PDRIVER_OBJECT d) {
    ASSERT(!Membership() && !ListDepth && HostSystem);
    DropControl(d); PriorCleanup++;
}
static BOOLEAN MiniOwnsDevice;
static NTSTATUS NTAPI OwnerExit(ULONG flags) {
    ASSERT(flags==FLTFL_FILTER_UNLOAD_MANDATORY && HostSystem && !ListDepth);
    ASSERT(Self && Self->DriverObject==&A.Driver);
    if (InCallback) { SetEvent(InCallback); ASSERT(WaitForSingleObject(AllowUnload,5000)==WAIT_OBJECT_0); }
    FltUnregisterFilter(Self); Self=NULL;
    if (MiniOwnsDevice) DropControl(&A.Driver);
    MiniCleanup++; return 0;
}
static VOID StartOrdinary(BOOLEAN previous) {
    InitServiceKey(&A,L"Owners",L"399.12",FALSE); A.Type=SERVICE_KERNEL_DRIVER;
    HostInit(&A.Driver.DriverName,L"\\Driver\\Owners"); A.Driver.Flags=DRVO_LEGACY_DRIVER;
    memset(&Control,0,sizeof(Control)); A.Driver.DeviceObject=&Control; Control.DriverObject=&A.Driver;
    A.Driver.DriverUnload=previous?PriorExit:NULL;
    ASSERT(!IopDoLoadUnloadDriver(&A.Service,NULL,NULL,NULL,NULL)); ObReferenceObject(&A.Driver);
    MiniOwnsDevice=!previous; Reg.FilterUnloadCallback=OwnerExit;
}
static VOID Intact(void) {
    ASSERT(A.Named && A.Driver.ObRefs==3 && A.Driver.DeviceObject==&Control && Control.DriverObject==&A.Driver &&
           !A.Destroyed && !Control.Iox.ExtensionFlags && A.Driver.Flags==DRVO_LEGACY_DRIVER &&
           A.Extension.ServiceUnloadState==IopServiceLoadRef);
}
static VOID Finished(void) {
    ASSERT(!Control.DriverObject && !A.Driver.DeviceObject && A.Extension.ServiceUnloadState==IopManualRetired);
    EndImage(); Reg.FilterUnloadCallback=ClientUnload;
}
static VOID FailedRegistration(BOOLEAN previous,BOOLEAN atDecision) {
    ULONG mini=MiniCleanup,prior=PriorCleanup; LONG temps=TempObjects;
    StartOrdinary(previous); CountPublications=TRUE; PublicWrites=0;
    ClaimAtDecision=atDecision; FailExtension=!atDecision;
    NTSTATUS s=FltRegisterFilter(&A.Driver,&Reg,&Self);
    FailExtension=CountPublications=FALSE;
    ASSERT(s==(atDecision?STATUS_FLT_DELETING_OBJECT:STATUS_INSUFFICIENT_RESOURCES));
    ASSERT(!Self && !ClaimAtDecision && !PublicWrites && A.Driver.DriverUnload==(previous?PriorExit:NULL));
    ASSERT(!!A.Driver.Client==atDecision && !PoolCount && !KeyCount && ResCount==2);
    if (atDecision) {
        ASSERT(A.Driver.Flags==(DRVO_LEGACY_DRIVER|DRVO_UNLOAD_INVOKED));
        InterlockedAnd((PLONG)&A.Driver.Flags,~DRVO_UNLOAD_INVOKED); /* modeled owner relinquishes */
    }
    Fresh(FALSE); Intact();
    s=ZwUnloadDriver(&A.Service);
    if (!previous) {
        ASSERT(s==STATUS_INVALID_DEVICE_REQUEST && MiniCleanup==mini && PriorCleanup==prior && TempObjects==temps);
        Intact(); Fresh(FALSE); Live(); ASSERT(!ZwUnloadDriver(&A.Service));
    } else ASSERT(!s);
    ASSERT(MiniCleanup==mini+!previous && PriorCleanup==prior+previous && TempObjects==temps+1); Finished();
    printf("rollback=%s previous=%s slot-writes=0 first-stop=%08lX cleanup mini=%lu previous=%lu\n",
           atDecision?"claim":"extension",previous?"present":"NULL",(ULONG)s,MiniCleanup-mini,PriorCleanup-prior);
    verdict("aborted registration never writes the policy slot; original policy or committed retry owns cleanup",1);
}
static VOID WithdrawQueued(PLOAD_UNLOAD_PARAMS p) {
    ASSERT(!ListDepth && p->DriverObject==&A.Driver && (A.Driver.Flags&DRVO_UNLOAD_INVOKED) &&
           !Control.Iox.ExtensionFlags && A.Driver.ObRefs==4);
    Withdraw(); BeforeWork=NULL;
}
static VOID OrdinaryOwner(BOOLEAN previous,BOOLEAN withdraw) {
    ULONG mini=MiniCleanup,prior=PriorCleanup; LONG temps=TempObjects;
    StartOrdinary(previous); Live();
    if (withdraw) BeforeWork=WithdrawQueued;
    NTSTATUS s=ZwUnloadDriver(&A.Service);
    ASSERT(!Self && !BeforeWork); Fresh(FALSE);
    if (withdraw && !previous) {
        ASSERT(s==STATUS_INVALID_DEVICE_REQUEST && TempObjects==temps && MiniCleanup==mini && PriorCleanup==prior);
        Intact(); Live(); ASSERT(!ZwUnloadDriver(&A.Service));
    } else ASSERT(!s);
    ASSERT(PriorCleanup==prior+previous && MiniCleanup==mini+(!withdraw || !previous) && TempObjects==temps+1);
    Finished(); printf("commit previous=%s withdrawn=%u stop=%08lX cleanup mini=%lu previous=%lu\n",
                       previous?"present":"NULL",withdraw,(ULONG)s,MiniCleanup-mini,PriorCleanup-prior);
    verdict("only committed client/actual previous may accept; losing last policy declines before device admission",1);
}
static VOID UnlinkFirst(void) {
    ULONG mini=MiniCleanup; LONG temps=TempObjects;
    StartOrdinary(FALSE); Live(); PFLT_FILTER f=Self;
    ASSERT(!FltObjectReference(f)); AtRundown=CreateEvent(NULL,TRUE,FALSE,NULL);
    HANDLE h=CreateThread(NULL,0,End,f,0,NULL); ASSERT(WaitForSingleObject(AtRundown,5000)==WAIT_OBJECT_0);
    ASSERT(ZwUnloadDriver(&A.Service)==STATUS_DELETE_PENDING && MiniCleanup==mini && TempObjects==temps);
    Intact(); Fresh(FALSE); FltObjectDereference(f); ASSERT(!Join(h));
    CloseHandle(AtRundown); AtRundown=NULL; Self=NULL;
    ASSERT(!A.Driver.DriverUnload && ZwUnloadDriver(&A.Service)==STATUS_INVALID_DEVICE_REQUEST);
    Intact(); Live(); ASSERT(!ZwUnloadDriver(&A.Service) && MiniCleanup==mini+1); Finished();
    verdict("ordinary unlink holds draining registration during reader rundown: stop declines; later retry delivers",1);
}
static VOID CallbackFirst(void) {
    ULONG mini=MiniCleanup;
    StartOrdinary(FALSE); Live();
    InCallback=CreateEvent(NULL,TRUE,FALSE,NULL); AllowUnload=CreateEvent(NULL,TRUE,FALSE,NULL);
    HANDLE stop=CreateThread(NULL,0,Mandatory,&A.Service,0,NULL);
    ASSERT(WaitForSingleObject(InCallback,5000)==WAIT_OBJECT_0);
    AtRundown=CreateEvent(NULL,TRUE,FALSE,NULL); HANDLE normal=CreateThread(NULL,0,End,Self,0,NULL);
    ASSERT(WaitForSingleObject(AtRundown,5000)==WAIT_OBJECT_0 && WaitForSingleObject(normal,0)==WAIT_TIMEOUT);
    Fresh(TRUE); ASSERT(A.Named && MiniCleanup==mini);
    SetEvent(AllowUnload); ASSERT(!Join(normal) && !Join(stop));
    CloseHandle(InCallback); CloseHandle(AllowUnload); CloseHandle(AtRundown);
    InCallback=AllowUnload=AtRundown=NULL;
    Fresh(FALSE); ASSERT(MiniCleanup==mini+1); Finished();
    verdict("delivered callback owns cleanup outside list lock; ordinary unregister waits; self-unregister completes",1);
}
static VOID RegisterDuringClaim(PLOAD_UNLOAD_PARAMS p) {
    ASSERT(!Self && !ListDepth && p->Notify && !Control.Iox.ExtensionFlags && A.Driver.ObRefs==4);
    ULONG old=PublicWrites; CountPublications=TRUE;
    ASSERT(FltRegisterFilter(&A.Driver,&Reg,&Self)==STATUS_FLT_DELETING_OBJECT && !Self && PublicWrites==old);
    CountPublications=FALSE; Fresh(FALSE); BeforeWork=NULL;
}
static VOID ClaimFirst(BOOLEAN previous) {
    ULONG mini=MiniCleanup,prior=PriorCleanup; LONG temps=TempObjects;
    StartOrdinary(previous); Live(); Withdraw(); BeforeWork=RegisterDuringClaim;
    NTSTATUS s=ZwUnloadDriver(&A.Service);
    ASSERT(!BeforeWork && MiniCleanup==mini);
    if (!previous) {
        ASSERT(s==STATUS_INVALID_DEVICE_REQUEST && TempObjects==temps); Intact();
        Live(); ASSERT(!ZwUnloadDriver(&A.Service));
    } else ASSERT(!s);
    ASSERT(PriorCleanup==prior+previous && MiniCleanup==mini+!previous && TempObjects==temps+1);
    Finished(); verdict("same actual claimant: late registration is refused; stop uses original policy or declines",1);
}
static VOID ManagedBusy(void) {
    ULONG mini=MiniCleanup; LONG temps=TempObjects;
    StartOrdinary(FALSE); Live(); Control.ReferenceCount=1;
    ASSERT(!ZwUnloadDriver(&A.Service) && TempObjects==temps && MiniCleanup==mini && A.Named && A.Driver.ObRefs==3 &&
           A.Driver.Flags==DRVO_LEGACY_DRIVER && (Control.Iox.ExtensionFlags&DOE_UNLOAD_PENDING) &&
           A.Extension.ServiceUnloadState==IopServiceLoadRef);
    Fresh(TRUE); Control.ReferenceCount=0; ASSERT(!ZwUnloadDriver(&A.Service) && MiniCleanup==mini+1);
    Finished(); verdict("managed busy DO: pending only; subsequent immediate stop calls the owner",1);
}
static VOID WithdrawFs(PLOAD_UNLOAD_PARAMS p) {
    ASSERT(p->Notify && p->DriverObject==&A.Driver && !p->Context && A.Extension.ServiceUnloadState==IopFsClaimed);
    Withdraw(); BeforeWork=NULL;
}
static VOID ReadyWithdrawal(void) {
    LONG calls=ClientCalls,temps=TempObjects;
    InitService(&A,L"ReadyWithdrawal",L"399.12",FALSE); ASSERT(!A.Driver.DriverUnload);
    Live(); BeforeWork=WithdrawFs;
    ASSERT(ZwUnloadDriver(&A.Service)==STATUS_INVALID_DEVICE_REQUEST && !BeforeWork && !Self && !A.Driver.Flags &&
           A.Named && A.Driver.ObRefs==1 && TempObjects==temps && ClientCalls==calls && A.Extension.ServiceUnloadState==IopFsReady);
    Fresh(FALSE); Live(); ASSERT(!ZwUnloadDriver(&A.Service) && LastFlags==1 && ClientCalls==calls+1);
    EndImage(); verdict("device-less mandatory selection also declines without a handler and returns Ready before retry",1);
}
#ifdef LIFE_RUNDOWN_AUDIT
#define main final_lifecycle_main
#endif
int main(void) {
    ASSERT(!FltpInitializeFilterList()); FltpEnableRegistration();
    Gates(2,3,0,0,0,1); Gates(1,3,0,0,0,0); Gates(8,3,0,0,0,0);
    Gates(2,0,0,0,0,0); Gates(2,1,0,0,0,0); Gates(2,2,0,0,0,0);
    Gates(2,3,1,0,0,0); Gates(2,3,0,1,0,0); Gates(2,3,0,0,1,0);
    for (int name=0;name<2;name++) for (int v=0;v<2;v++) for(int a=0;a<2;a++)
        Reads(v ? L"Start" : L"Type",(BOOLEAN)a,(BOOLEAN)name);
    Snapshot(TRUE); Snapshot(FALSE); NonWorkers();
    for (int i=0;i<4;i++) OptionalValue(!!(i&1),!!(i&2));
    Combined(); Delivered(); Suppressed();
    for (int i=0;i<6;i++) Legacy(i);
    for (int i=0;i<4;i++) FailedRegistration(!!(i&1),!!(i&2));
    for (int i=0;i<4;i++) OrdinaryOwner(!!(i&1),!!(i&2));
    UnlinkFirst(); CallbackFirst();
    ClaimFirst(FALSE); ClaimFirst(TRUE); ManagedBusy(); ReadyWithdrawal();
    FltpDeleteFilterList(); ASSERT(!ReaderPackages);
    ASSERT(!BeforeWork && !BeforeClaim && !CriticalDepth && !LoadDepth && !ListDepth && !ResCount && !PoolCount &&
           !BadTag && !ExtensionCount && !KeyCount && MapCount==EntryCount+UnwindMaps && Queues>0);
    printf("source-bound load/dispatch: mapped=%lu entered=%lu pre-entry unwind=%lu host system work items=%ld\n",
           MapCount,EntryCount,UnwindMaps,Queues);
    return summary("final lifecycle/SCM");
}
