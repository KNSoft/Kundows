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
#include "../Aggregate/Guest/RosProduct.h"

static PFLT_FILTER Filter;

static NTSTATUS FLTAPI
Unload(FLT_FILTER_UNLOAD_FLAGS Flags)
{
    FltUnregisterFilter(Filter);
    Filter = NULL;
    DbgPrint("RegIrql: unregister returned flags=%lx\n", Flags);
    return STATUS_SUCCESS;
}

static const FLT_OPERATION_REGISTRATION End[] = {{IRP_MJ_OPERATION_END}};
static const FLT_REGISTRATION Registration = {
    sizeof(FLT_REGISTRATION), FLT_REGISTRATION_VERSION, 0, NULL, End, Unload
};

/* Compare the counted spelling returned by the public DDI with the guest
 * recipe, including leading/trailing zeroes. No private manager structure. */
static NTSTATUS
CheckAltitude(VOID)
{
    static const WCHAR Expected[] =
#ifdef REG_APC
        L"0123456.8120";
#else
        L"0123456.8110";
#endif
    union { FILTER_AGGREGATE_BASIC_INFORMATION Basic; UCHAR Bytes[256]; } info;
    ULONG bytes, off, len;
    NTSTATUS s = FltGetFilterInformation(Filter, FilterAggregateBasicInformation,
                                         &info, sizeof(info), &bytes);
    if (!NT_SUCCESS(s)) return s;
    off = info.Basic.Type.MiniFilter.FilterAltitudeBufferOffset;
    len = info.Basic.Type.MiniFilter.FilterAltitudeLength;
    if (bytes < sizeof(info.Basic) || bytes > sizeof(info) ||
        info.Basic.Flags != FLTFL_AGGREGATE_INFO_IS_MINIFILTER ||
        info.Basic.Type.MiniFilter.NumberOfInstances || off < sizeof(info.Basic) ||
        off > bytes || len > bytes - off || len != sizeof(Expected) - sizeof(WCHAR) ||
        RtlCompareMemory(info.Bytes + off, Expected, len) != len)
        return STATUS_DATA_ERROR;
    return STATUS_SUCCESS;
}

DRIVER_INITIALIZE DriverEntry;
NTSTATUS NTAPI
DriverEntry(PDRIVER_OBJECT Driver, PUNICODE_STRING RegistryPath)
{
    KIRQL before, after;
    NTSTATUS s;
#ifdef REG_APC
    KIRQL saved;
#endif
    UNREFERENCED_PARAMETER(RegistryPath);
    if (!QaIsReactOS()) return STATUS_NOT_SUPPORTED; /* DriverEntry, before raise */
#ifdef REG_APC
    KeRaiseIrql(APC_LEVEL, &saved);
#endif
    before = KeGetCurrentIrql();
    s = FltRegisterFilter(Driver, &Registration, &Filter);
    after = KeGetCurrentIrql();
#ifdef REG_APC
    KeLowerIrql(saved); /* Restore our own raise; no lock or callback. */
#endif
    DbgPrint("RegIrql: register irql=%u/%u status=%08lx handle=%u\n",
             before, after, s, Filter != NULL);
    if (!NT_SUCCESS(s)) return s;
    if (!Filter) return STATUS_INVALID_DEVICE_STATE;
    s = CheckAltitude();
    DbgPrint("RegIrql: pre-start exact altitude=%08lx\n", s);
    if (NT_SUCCESS(s)) s = FltStartFiltering(Filter);
    DbgPrint("RegIrql: start/result=%08lx\n", s);
    if (!NT_SUCCESS(s)) { FltUnregisterFilter(Filter); Filter = NULL; }
    return s;
}
