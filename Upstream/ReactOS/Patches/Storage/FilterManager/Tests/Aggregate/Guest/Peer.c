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
#include "RosProduct.h"

DRIVER_INITIALIZE DriverEntry;
static DRIVER_FS_NOTIFICATION PeerNotify;
static DRIVER_UNLOAD PeerUnload;

/* Can be called synchronously before registration returns. No state, device
 * references, queued work, device creation/attachment or dispatch routines. */
static VOID
PeerNotify(PDEVICE_OBJECT DeviceObject, BOOLEAN Active)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    UNREFERENCED_PARAMETER(Active);
}

static VOID NTAPI
PeerUnload(PDRIVER_OBJECT Driver)
{
    IoUnregisterFsRegistrationChange(Driver, PeerNotify);
    DbgPrint("QAAGPEER: unregister returned\n");
}

NTSTATUS NTAPI
DriverEntry(PDRIVER_OBJECT Driver, PUNICODE_STRING RegistryPath)
{
    NTSTATUS Status;
    UNREFERENCED_PARAMETER(RegistryPath);
    if (!QaIsReactOS())
        return STATUS_NOT_SUPPORTED;

    Status = IoRegisterFsRegistrationChange(Driver, PeerNotify);
    DbgPrint("QAAGPEER: register %wZ = %08lx\n", &Driver->DriverName, Status);
    if (NT_SUCCESS(Status))
        Driver->DriverUnload = PeerUnload; /* exactly one matching unregister */
    return Status;
}
