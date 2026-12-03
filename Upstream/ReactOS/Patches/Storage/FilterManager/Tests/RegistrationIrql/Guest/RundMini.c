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
/* Isolated ReactOS QA only. The logger runs at PASSIVE, never around the measured call. */
#include <fltKernel.h>
#include "../../Aggregate/Guest/RosProduct.h"
#include "Witness.h"

#ifdef RUND_APC
#define WKEY L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\QaRundA\\Parameters\\Witness"
static const WCHAR Expected[] = L"0123456.8120";
#else
#define WKEY L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\QaRundP\\Parameters\\Witness"
static const WCHAR Expected[] = L"0123456.8110";
#endif
static PFLT_FILTER Filter;

static NTSTATUS OpenWitness(ACCESS_MASK Access, PHANDLE Key)
{
    UNICODE_STRING Path = RTL_CONSTANT_STRING(WKEY);
    OBJECT_ATTRIBUTES Attr;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL)
        return STATUS_INVALID_DEVICE_STATE;
    InitializeObjectAttributes(&Attr, &Path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    return ZwOpenKey(Key, Access, &Attr);
}

static NTSTATUS Record(PCWSTR Label, PVOID Data, ULONG Size)
{
    HANDLE Key;
    UNICODE_STRING Name;
    NTSTATUS Status = OpenWitness(KEY_SET_VALUE, &Key);
    if (!NT_SUCCESS(Status))
        return Status;
    RtlInitUnicodeString(&Name, Label);
    Status = ZwSetValueKey(Key, &Name, 0, REG_BINARY, Data, Size);
    ZwClose(Key);
    return Status;
}

static BOOLEAN OptionalAllowed(VOID)
{
    UNICODE_STRING Name = RTL_CONSTANT_STRING(L"AllowOptional");
    union { KEY_VALUE_PARTIAL_INFORMATION Info; UCHAR Bytes[32]; } u;
    ULONG Got, Value;
    HANDLE Key;
    NTSTATUS Status = OpenWitness(KEY_QUERY_VALUE, &Key);
    if (!NT_SUCCESS(Status))
        return FALSE;
    Status = ZwQueryValueKey(Key, &Name, KeyValuePartialInformation,
                             &u, sizeof(u), &Got);
    ZwClose(Key);
    if (!NT_SUCCESS(Status) || Got < FIELD_OFFSET(KEY_VALUE_PARTIAL_INFORMATION, Data) + sizeof(Value) ||
        u.Info.Type != REG_DWORD || u.Info.DataLength != sizeof(Value))
        return FALSE;
    RtlCopyMemory(&Value, u.Info.Data, sizeof(Value));
    return Value == 1;
}

static NTSTATUS FLTAPI Unload(FLT_FILTER_UNLOAD_FLAGS Flags)
{
    RundStop r = {RUND_TAG, 0, 0, 0, 0};
    PCWSTR label;
    r.Irql = KeGetCurrentIrql();
    r.Flags = Flags;
    if (Flags & FLTFL_FILTER_UNLOAD_MANDATORY) {
        label = L"Mandatory";
    } else if (!OptionalAllowed()) {
        r.Decision = (ULONG)STATUS_FLT_DO_NOT_DETACH;
        Record(L"OptionalVeto", &r, sizeof(r));
        return STATUS_FLT_DO_NOT_DETACH;
    } else {
        label = L"OptionalAllow";
    }
    FltUnregisterFilter(Filter);
    Filter = NULL;
    r.Returned = 1;
    Record(label, &r, sizeof(r));
    return STATUS_SUCCESS;
}

static const FLT_OPERATION_REGISTRATION End[] = {{IRP_MJ_OPERATION_END}};
static const FLT_REGISTRATION Registration = {
    sizeof(FLT_REGISTRATION), FLT_REGISTRATION_VERSION, 0, NULL, End, Unload
};

static NTSTATUS CheckAltitude(RundRegistration *r)
{
    union { FILTER_AGGREGATE_BASIC_INFORMATION Info; UCHAR Bytes[256]; } u;
    ULONG got, off, len;
    NTSTATUS s = FltGetFilterInformation(Filter, FilterAggregateBasicInformation, &u, sizeof(u), &got);
    if (!NT_SUCCESS(s))
        return s;
    if (got < sizeof(u.Info) || got > sizeof(u) || u.Info.Flags != FLTFL_AGGREGATE_INFO_IS_MINIFILTER)
        return STATUS_DATA_ERROR;
    off = u.Info.Type.MiniFilter.FilterAltitudeBufferOffset;
    len = u.Info.Type.MiniFilter.FilterAltitudeLength;
    if (u.Info.Type.MiniFilter.NumberOfInstances || off < sizeof(u.Info) || off > got ||
        len > got - off || (len & 1) || len >= sizeof(r->Altitude))
        return STATUS_DATA_ERROR;
    RtlCopyMemory(r->Altitude, u.Bytes + off, len);
    r->AltBytes = len;
    return len == sizeof(Expected) - sizeof(WCHAR) &&
        RtlCompareMemory(r->Altitude, Expected, len) == len ? STATUS_SUCCESS : STATUS_DATA_ERROR;
}

DRIVER_INITIALIZE DriverEntry;
NTSTATUS NTAPI DriverEntry(PDRIVER_OBJECT Driver, PUNICODE_STRING RegistryPath)
{
    RundRegistration r = {0};
    NTSTATUS s, trace;
#ifdef RUND_APC
    KIRQL saved;
#endif
    UNREFERENCED_PARAMETER(RegistryPath);
    r.Tag = RUND_TAG;
    r.Entry = KeGetCurrentIrql();
    if (r.Entry != PASSIVE_LEVEL || !QaIsReactOS())
        return STATUS_NOT_SUPPORTED;
    r.Query = r.Start = (ULONG)STATUS_UNSUCCESSFUL;
#ifdef RUND_APC
    KeRaiseIrql(APC_LEVEL, &saved);
#endif
    r.CallIn = KeGetCurrentIrql();
    s = FltRegisterFilter(Driver, &Registration, &Filter);
    r.CallOut = KeGetCurrentIrql();
#ifdef RUND_APC
    KeLowerIrql(saved);
#endif
    r.Restored = KeGetCurrentIrql();
    r.Status = (ULONG)s;
    r.HasHandle = Filter != NULL;
    if (NT_SUCCESS(s) && !Filter)
        s = STATUS_INVALID_DEVICE_STATE;
    if (NT_SUCCESS(s)) {
        s = CheckAltitude(&r);
        r.Query = (ULONG)s;
    }
    if (NT_SUCCESS(s)) {
        s = FltStartFiltering(Filter);
        r.Start = (ULONG)s;
    }
    trace = Record(L"Registration", &r, sizeof(r));
    if (NT_SUCCESS(s) && !NT_SUCCESS(trace))
        s = trace;
    if (!NT_SUCCESS(s) && Filter) {
        FltUnregisterFilter(Filter);
        Filter = NULL;
    }
    return s;
}
