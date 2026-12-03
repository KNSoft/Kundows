/* Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
 * Isolated ROS guest, one fixed, demand-start, zero-instance QA service.
 * No control device, port, attachment, I/O handlers or client threads. */
#include <fltKernel.h>
#include "../Aggregate/Guest/RosProduct.h"

static PFLT_FILTER Self;
static HANDLE ResultKey;
static LONG Calls;

/* Like Tests/ReactOSGuest/EnumPhase.c, keep the actual callback evidence
 * even if the guest has no debug log. This handle is only to our service. */
enum QA_STAGE { Started = 1, Vetoed, Unregistered };

static NTSTATUS
Witness(enum QA_STAGE Stage, ULONG Flags, ULONG Call)
{
    UNICODE_STRING Name = RTL_CONSTANT_STRING(L"QAWitness");
    ULONG Data[] = { (ULONG)Stage, Flags, Call };
    return ZwSetValueKey(ResultKey, &Name, 0, REG_BINARY, Data, sizeof(Data));
}

static NTSTATUS FLTAPI
Unload(_In_ FLT_FILTER_UNLOAD_FLAGS Flags)
{
    ULONG Call = (ULONG)InterlockedIncrement(&Calls);
    if (!(Flags & FLTFL_FILTER_UNLOAD_MANDATORY) && Call == 1)
    {
        (VOID)Witness(Vetoed, Flags, Call);
        return STATUS_FLT_DO_NOT_DETACH; /* unchanged registration */
    }
    FltUnregisterFilter(Self);
    Self = NULL;
    /* Successful retirement cannot be undone by a failed diagnostic write.
     * Such a write results in a missing witness and no QA pass. */
    (VOID)Witness(Unregistered, Flags, Call);
    ZwClose(ResultKey);
    return STATUS_SUCCESS;
}

static const FLT_OPERATION_REGISTRATION Ops[] = { { IRP_MJ_OPERATION_END } };
static const FLT_REGISTRATION Reg = {
    sizeof(FLT_REGISTRATION), FLT_REGISTRATION_VERSION, 0, NULL, Ops, Unload
};

DRIVER_INITIALIZE DriverEntry;
NTSTATUS NTAPI
DriverEntry(_In_ PDRIVER_OBJECT Driver, _In_ PUNICODE_STRING Path)
{
    const UNICODE_STRING Object = RTL_CONSTANT_STRING(L"\\FileSystem\\QAUNMINI");
    const UNICODE_STRING Suffix = RTL_CONSTANT_STRING(L"\\Services\\QAUNMINI");
    UNICODE_STRING Tail = *Path;
    OBJECT_ATTRIBUTES Attr;
    NTSTATUS Status;
    if (Tail.Length < Suffix.Length) return STATUS_NOT_SUPPORTED;
    Tail.Buffer += (Tail.Length - Suffix.Length) / sizeof(WCHAR);
    Tail.Length = Tail.MaximumLength = Suffix.Length;
    if (!QaIsReactOS() || !RtlEqualUnicodeString(&Object, &Driver->DriverName, TRUE) ||
        !RtlEqualUnicodeString(&Suffix, &Tail, TRUE))
        return STATUS_NOT_SUPPORTED;

    InitializeObjectAttributes(&Attr, Path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    Status = ZwOpenKey(&ResultKey, KEY_SET_VALUE, &Attr);
    if (!NT_SUCCESS(Status)) return Status;
    Status = FltRegisterFilter(Driver, &Reg, &Self);
    if (NT_SUCCESS(Status))
    {
        Status = FltStartFiltering(Self);
        if (NT_SUCCESS(Status)) Status = Witness(Started, 0, 0);
        if (NT_SUCCESS(Status)) return Status;
        FltUnregisterFilter(Self);
        Self = NULL;
    }
    ZwClose(ResultKey);
    return Status;
}
