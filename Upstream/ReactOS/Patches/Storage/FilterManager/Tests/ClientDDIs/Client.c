/* SPDX-License-Identifier: MIT
 * Public DDI client. Built as a WDK driver for the import/ABI check; the
 * same checks run in-process against the candidate. No port or device. */
#include <fltkernel.h>

NTSTATUS
ClientCheck(VOID)
{
#ifdef TEST_LOCKS
    EX_PUSH_LOCK Lock;
    BOOLEAN Before, Held, Restored;

    RtlFillMemory(&Lock, sizeof(Lock), 0xa5);
    FltInitializePushLock(&Lock);
    Before = KeAreApcsDisabled();
    FltAcquirePushLockExclusive(&Lock);
    Held = KeAreApcsDisabled();
    FltReleasePushLock(&Lock);
    Restored = (KeAreApcsDisabled() == Before);
    FltAcquirePushLockShared(&Lock);
    Held = Held && KeAreApcsDisabled();
    FltReleasePushLock(&Lock);
    FltDeletePushLock(&Lock);
    if (!Held || !Restored || KeAreApcsDisabled() != Before)
        return STATUS_UNSUCCESSFUL;
#endif
#ifdef TEST_SD
    {
        PSECURITY_DESCRIPTOR Sd;
        PACL Dacl;
        BOOLEAN Present, Defaulted;
        NTSTATUS Status = FltBuildDefaultSecurityDescriptor(&Sd, FLT_PORT_CONNECT);
        if (!NT_SUCCESS(Status)) return Status;
        if (!Sd) return STATUS_UNSUCCESSFUL;
        Status = RtlGetDaclSecurityDescriptor(Sd, &Present, &Dacl, &Defaulted);
        if (NT_SUCCESS(Status) && (!Present || !Dacl || !Dacl->AceCount))
            Status = STATUS_UNSUCCESSFUL;
        FltFreeSecurityDescriptor(Sd);
        if (!NT_SUCCESS(Status)) return Status;
    }
#endif
    return STATUS_SUCCESS;
}

#ifndef HOST_CLIENT
static DRIVER_UNLOAD Unload;
static VOID NTAPI
Unload(PDRIVER_OBJECT Driver)
{
    UNREFERENCED_PARAMETER(Driver);
}

DRIVER_INITIALIZE DriverEntry;
NTSTATUS NTAPI
DriverEntry(PDRIVER_OBJECT Driver, PUNICODE_STRING Path)
{
    UNREFERENCED_PARAMETER(Path);
    Driver->DriverUnload = Unload;
    return ClientCheck();
}
#endif
