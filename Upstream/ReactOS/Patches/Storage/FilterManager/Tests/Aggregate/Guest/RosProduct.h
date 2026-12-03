/* Copyright (c) 2026 Kundows contributors. SPDX-License-Identifier: MIT
 * DriverEntry-only guard shared by the guest fixtures. No registry writes. */
#pragma once
#include <ntifs.h>

static RTL_QUERY_REGISTRY_ROUTINE QaCheckProduct;
static NTSTATUS NTAPI
QaCheckProduct(PWSTR Name, ULONG Type, PVOID Data, ULONG Size, PVOID Context, PVOID EntryContext)
{
    static const WCHAR Product[] = L"ReactOS";
    UNREFERENCED_PARAMETER(Name);
    UNREFERENCED_PARAMETER(EntryContext);
    *(PBOOLEAN)Context = Type == REG_SZ && Size == sizeof(Product) && Data &&
                         RtlCompareMemory(Data, Product, sizeof(Product)) == sizeof(Product);
    return STATUS_SUCCESS;
}

static BOOLEAN
QaIsReactOS(VOID)
{
    BOOLEAN Match = FALSE;
    RTL_QUERY_REGISTRY_TABLE Query[] = {
        { QaCheckProduct, RTL_QUERY_REGISTRY_REQUIRED | RTL_QUERY_REGISTRY_NOEXPAND, L"ProductName" },
        { 0 }
    };
    NTSTATUS Status = RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE,
                   L"\\Registry\\Machine\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                   Query, &Match, NULL);
    return NT_SUCCESS(Status) && Match;
}
