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

#include <fltKernel.h>

/* Guest-only DDI client. No control device, port, registry writes or private
 * layouts. This test installs an instance with automatic attachment suppressed. */
static PFLT_FILTER Filter;

static NTSTATUS FLTAPI
LifeUnload(_In_ FLT_FILTER_UNLOAD_FLAGS Flags)
{
    DbgPrint("LifeMini: unload flags=%08lx\n", Flags);
    FltUnregisterFilter(Filter);
    Filter = NULL;
    DbgPrint("LifeMini: unregister returned\n");
    return STATUS_SUCCESS;
}

static const FLT_OPERATION_REGISTRATION Operations[] = { { IRP_MJ_OPERATION_END } };
static const FLT_REGISTRATION Registration =
{
    sizeof(FLT_REGISTRATION), FLT_REGISTRATION_VERSION, 0,
    NULL, Operations, LifeUnload
};

#ifdef LIFE_QUERY
static NTSTATUS
CheckPublished(_In_ PCUNICODE_STRING Path)
{
    PFLT_FILTER Found = NULL;
    ULONG Returned;
    union {
        ULONGLONG Alignment;
        UCHAR Bytes[sizeof(FILTER_FULL_INFORMATION) + FILTER_NAME_MAX_BYTES];
    } Record;
    PFILTER_FULL_INFORMATION Info = (PFILTER_FULL_INFORMATION)&Record;
    UNICODE_STRING Name = *Path;
    USHORT i = Path->Length / sizeof(WCHAR);
    NTSTATUS Status;

    while (i && Path->Buffer[i - 1] != L'\\') i--;
    Name.Buffer += i;
    Name.Length -= i * sizeof(WCHAR);
    Name.MaximumLength = Name.Length;
    Status = FltGetFilterFromName(&Name, &Found);
    if (!NT_SUCCESS(Status)) return Status;
    if (Found != Filter)
        Status = STATUS_UNSUCCESSFUL;
    else
    {
        Status = FltGetFilterInformation(Found, FilterFullInformation, Info, sizeof(Record), &Returned);
        if (NT_SUCCESS(Status) &&
            (Returned != FIELD_OFFSET(FILTER_FULL_INFORMATION, FilterNameBuffer) + Name.Length ||
             Info->NextEntryOffset || Info->NumberOfInstances || Info->FilterNameLength != Name.Length ||
             RtlCompareMemory(Info->FilterNameBuffer, Name.Buffer, Name.Length) != Name.Length))
            Status = STATUS_UNSUCCESSFUL;
    }
    FltObjectDereference(Found);
    DbgPrint("LifeMini: registered/pre-start name lookup + Full = %08lx\n", Status);
    return Status;
}
#endif

DRIVER_INITIALIZE DriverEntry;
NTSTATUS NTAPI
DriverEntry(_In_ PDRIVER_OBJECT DriverObject, _In_ PUNICODE_STRING RegistryPath)
{
    NTSTATUS Status;
    UNREFERENCED_PARAMETER(RegistryPath);
    Status = FltRegisterFilter(DriverObject, &Registration, &Filter);
    DbgPrint("LifeMini: register = %08lx\n", Status);
    if (!NT_SUCCESS(Status)) return Status;
#ifdef LIFE_QUERY
    Status = CheckPublished(RegistryPath);
    if (!NT_SUCCESS(Status)) goto Failure;
#endif
    Status = FltStartFiltering(Filter);
    DbgPrint("LifeMini: first start = %08lx\n", Status);
    if (!NT_SUCCESS(Status)) goto Failure;
    Status = FltStartFiltering(Filter);
    DbgPrint("LifeMini: second start = %08lx\n", Status);
    if (Status == STATUS_INVALID_PARAMETER) return STATUS_SUCCESS;
    Status = STATUS_UNSUCCESSFUL;
Failure:
    FltUnregisterFilter(Filter);
    Filter = NULL;
    return Status;
}
