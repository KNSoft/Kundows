/* SPDX-License-Identifier: MIT
 * Use the applied manager and pin's push-lock code. Only the scheduler,
 * APC/IRQL bookkeeping, pool, and SID catalogue have host boundaries. */
#include "fltmgr.h"
#include "fltmgrint.h"
#include <stdlib.h>
#include <stdio.h>

void Fail(const char *, int);
#define CHECK(e) do { if (!(e)) Fail(#e, __LINE__); } while (0)
void Set(volatile LONG *);
void Wait(volatile LONG *);
void *Start(void (NTAPI *)(void *), void *);
void Join(void *);
void GetSids(PSID *, PSID *);
void CheckAccess(PSECURITY_DESCRIPTOR, ACCESS_MASK);

/* Positive nesting depths model the two halves of CombinedApcDisable.
 * Raising IRQL can prevent delivery without entering either region. */
static __declspec(thread) LONG Critical, Guarded;
static __declspec(thread) KIRQL Irql;
#undef PAGED_CODE
#define PAGED_CODE() CHECK(Irql <= APC_LEVEL)
#undef FLT_ASSERT
#define FLT_ASSERT CHECK
#define KeEnterCriticalRegion() (++Critical)
#define KeLeaveCriticalRegion() do { CHECK(Critical > 0); --Critical; } while (0)
#define KeEnterGuardedRegion() (++Guarded)
#define KeLeaveGuardedRegion() do { CHECK(Guarded > 0); --Guarded; } while (0)
#define KeAreApcsDisabled() (Critical != 0 || Guarded != 0)

#ifdef TEST_LOCKS
void *ScratchCreate(void);
void *ScratchRetain(void *);
void ScratchRead(void *);
void ScratchClose(void *);
void ScratchGone(void);
static PVOID FileSlot;
static volatile LONG FileRetired;
static volatile LONG ReaderReady, ReleaseReader, WriterReady, ReleaseWriter;
static volatile LONG WriterParked, ReaderParked, LateReaderDone;
static volatile LONG Signals;
static __declspec(thread) volatile LONG *Parked;
static EX_PUSH_LOCK Lock;
static LONG Protected;

/* Host gate storage is scoped to the pin's own aligned waiter block. Wait
 * and Set synchronize predicate changes with Win32 address-based waits. */
#define KeInitializeGate(g) (*(volatile LONG *)(g) = 0)
#define KeSignalGateBoostPriority(g) do { InterlockedIncrement(&Signals); Set((volatile LONG *)(g)); } while (0)
#define KeWaitForGate(g,r,m) do { CHECK(Parked && Critical); Set(Parked); Wait((volatile LONG *)(g)); } while (0)
#undef KeRaiseIrql
#undef KeLowerIrql
#define KeRaiseIrql(k, p) do { *(p) = Irql; Irql = (k); } while (0)
#define KeLowerIrql(k) (Irql = (k))
#ifdef _WIN64
#define InterlockedAndPointer(p,v) InterlockedAnd64((PLONGLONG)(p), (LONGLONG)(v))
#else
#define InterlockedAndPointer(p,v) InterlockedAnd((PLONG)(p), (LONG)(v))
#endif
#define ExfAcquirePushLockExclusive PinAcquireExclusive
#define ExfAcquirePushLockShared PinAcquireShared
#define ExfReleasePushLock PinRelease
#include "executive.inc"
#include "locks.inc"

static void CheckThreadState(KIRQL level, LONG normal, LONG guarded)
{
    CHECK(Irql == level);
    CHECK(Critical == normal);
    CHECK(Guarded == guarded);
    CHECK(KeAreApcsDisabled() == (normal != 0 || guarded != 0));
}

static void CheckAcquisition(KIRQL level, LONG outer, LONG guard, BOOLEAN exclusive)
{
    EX_PUSH_LOCK lock;
    LONG before, held;

    CheckThreadState(PASSIVE_LEVEL, 0, 0);
    Irql = level;
    if (outer) KeEnterCriticalRegion();
    if (guard) KeEnterGuardedRegion();
    CheckThreadState(level, outer, guard);
    FltInitializePushLock(&lock);
    CheckThreadState(level, outer, guard);
    before = Critical;
    if (exclusive) FltAcquirePushLockExclusive(&lock);
    else FltAcquirePushLockShared(&lock);
    CheckThreadState(level, outer + 1, guard);
    held = Critical;
    FltReleasePushLock(&lock);
    CheckThreadState(level, outer, guard);
    FltDeletePushLock(&lock);
    CheckThreadState(level, outer, guard);
    printf("APC irql=%u guarded=%ld %s normal=%ld->%ld->%ld\n",
           (unsigned)Irql, Guarded, exclusive ? "exclusive" : "shared", before, held, Critical);

    if (guard) KeLeaveGuardedRegion();
    if (outer) KeLeaveCriticalRegion();
    CheckThreadState(level, 0, 0);
    Irql = PASSIVE_LEVEL;
}

static void CheckNesting(void)
{
    KIRQL level;
    LONG outer, guard;
    for (level = PASSIVE_LEVEL; level <= APC_LEVEL; ++level)
        for (outer = 0; outer <= 1; ++outer)
            for (guard = 0; guard <= 1; ++guard)
            {
                CheckAcquisition(level, outer, guard, FALSE);
                CheckAcquisition(level, outer, guard, TRUE);
            }
    puts("PASS 16 acquisitions: normal depth restored; guarded depth and IRQL unchanged");
}

static VOID NTAPI Reader(PVOID Ignored)
{
    PVOID file;
    FltAcquirePushLockShared(&Lock);
    CHECK(Critical == 1 && Protected == 0 && FileSlot);
    file = ScratchRetain(FileSlot);
    Set(&ReaderReady);
    Wait(&ReleaseReader);
    CHECK(Protected == 0);
    FltReleasePushLock(&Lock);
    CHECK(Critical == 0);
    Wait(&FileRetired);
    ScratchRead(file); /* Slot and its handle are gone; this reader owns its own. */
    ScratchClose(file);
}
static VOID NTAPI Writer(PVOID Ignored)
{
    PVOID file;
    Parked = &WriterParked;
    FltAcquirePushLockExclusive(&Lock);
    CHECK(Critical == 1 && Protected == 0 && FileSlot);
    file = FileSlot;
    FileSlot = NULL;
    Protected = 42;
    Set(&WriterReady);
    Wait(&ReleaseWriter);
    FltReleasePushLock(&Lock);
    CHECK(Critical == 0);
    ScratchClose(file);
    Set(&FileRetired);
}
static VOID NTAPI LateReader(PVOID Ignored)
{
    Parked = &ReaderParked;
    FltAcquirePushLockShared(&Lock);
    CHECK(Critical == 1 && Protected == 42 && !FileSlot);
    FltReleasePushLock(&Lock);
    CHECK(Critical == 0);
    Set(&LateReaderDone);
}
static void CheckContention(void)
{
    void *r, *w, *late;
    FltInitializePushLock(&Lock);
    FileSlot = ScratchCreate(); /* No readers have been published yet. */
    KeEnterCriticalRegion(); /* Caller already has normal APCs disabled. */
    FltAcquirePushLockShared(&Lock);
    CHECK(Critical == 2);
    r = Start(Reader, NULL);
    Wait(&ReaderReady); /* Two independent owners. */
    w = Start(Writer, NULL);
    Wait(&WriterParked); /* Reached the actual pin slow path. */
    CHECK(!WriterReady);
    FltReleasePushLock(&Lock);
    CHECK(!Signals && !WriterReady && Critical == 1);
    KeLeaveCriticalRegion();
    Set(&ReleaseReader);
    Wait(&WriterReady);
    late = Start(LateReader, NULL);
    Wait(&ReaderParked);
    CHECK(Signals == 1 && !LateReaderDone);
    Set(&ReleaseWriter);
    Join(late); Join(w); Join(r);
    CHECK(Signals == 2 && LateReaderDone && Critical == 0);
    FltDeletePushLock(&Lock);
    ScratchGone();
    puts("PASS two shared owners -> waiting writer -> waiting reader; APC depth restored");
    puts("PASS retained file handle read after retirement; last close removed temporary file");
}
#endif

#ifdef TEST_SD
static SE_EXPORTS Sids;
static PVOID Live;
static ULONG Tag, FailPool, AceCalls, FailAce;
static SIZE_T Length;
static PVOID Pool(POOL_TYPE Type, SIZE_T Bytes, ULONG PoolTag)
{
    CHECK(Type == PagedPool && !Live && PoolTag && Irql <= APC_LEVEL);
    if (FailPool) return NULL;
    Live = malloc(Bytes + 1);
    CHECK(Live);
    RtlFillMemory(Live, Bytes + 1, 0xad);
    Tag = PoolTag;
    Length = Bytes;
    return Live;
}
static void Free(PVOID Memory, ULONG PoolTag)
{
    CHECK(Live && Memory == Live && PoolTag == Tag && ((PUCHAR)Live)[Length] == 0xad);
    free(Live);
    Live = NULL;
}
static NTSTATUS AddAce(PACL Acl, ULONG Rev, ACCESS_MASK Mask, PSID Sid)
{
    if (++AceCalls == FailAce) return STATUS_ALLOTTED_SPACE_EXCEEDED;
    return RtlAddAccessAllowedAce(Acl, Rev, Mask, Sid);
}
#define SeExports (&Sids)
#define ExAllocatePoolWithTag Pool
#define ExFreePoolWithTag Free
#define RtlAddAccessAllowedAce AddAce
#include "descriptor.inc"

static void CheckDescriptors(void)
{
    ACCESS_MASK masks[] = {FLT_PORT_CONNECT, FLT_PORT_ALL_ACCESS};
    ULONG i;
    PSECURITY_DESCRIPTOR sd;
    for (i = 0; i < RTL_NUMBER_OF(masks); i++)
    {
        sd = NULL;
        CHECK(FltBuildDefaultSecurityDescriptor(&sd, masks[i]) == STATUS_SUCCESS && sd);
        CheckAccess(sd, masks[i]);
        FltFreeSecurityDescriptor(sd);
        CHECK(!Live);
    }
    FailPool = TRUE;
    sd = (PVOID)1;
    CHECK(FltBuildDefaultSecurityDescriptor(&sd, masks[0]) == STATUS_INSUFFICIENT_RESOURCES);
    CHECK(!sd && !Live);
    FailPool = FALSE;
    AceCalls = 0;
    FailAce = 2;
    sd = (PVOID)1;
    CHECK(FltBuildDefaultSecurityDescriptor(&sd, masks[0]) == STATUS_ALLOTTED_SPACE_EXCEEDED);
    CHECK(!sd && !Live);
    puts("PASS descriptor masks, allocation failure and partial ACL rollback");
}
#endif

#define HOST_CLIENT
#include "Client.c"
int main(void)
{
#ifdef TEST_SD
    GetSids(&Sids.SeLocalSystemSid, &Sids.SeAliasAdminsSid);
#endif
    CHECK(ClientCheck() == STATUS_SUCCESS);
    Irql = APC_LEVEL;
    CHECK(ClientCheck() == STATUS_SUCCESS);
    Irql = PASSIVE_LEVEL;
#ifdef TEST_LOCKS
    CheckNesting();
    CheckContention();
#endif
#ifdef TEST_SD
    CheckDescriptors();
#endif
    return 0;
}
