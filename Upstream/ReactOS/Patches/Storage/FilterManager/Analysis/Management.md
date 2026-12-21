# Registered-filter management

[`030-RegisteredFilterQueries.patch`](../Development/Layers/022-030-RegisteredFilterQueries.diff)
implements the **registered minifilter list** and **named minifilter
properties**. A registered filter need not be started or have an attached
instance to appear. The [lifecycle patch](Lifecycle.md) supplies the objects;
045/050 supply the [FltLib callers](UserMode.md).

| R0 operation | Implemented result |
|---|---|
| `FltEnumerateFilters` | Array of opaque **referenced pointers**. Capacity and count are slots. Empty list succeeds with zero. Insufficient capacity returns `STATUS_BUFFER_TOO_SMALL` and the required count. No references are transferred on failure. |
| `FltGetFilterFromName` | Case-insensitive counted service name; one rundown reference on success. Fresh lookup after unlink → `STATUS_FLT_FILTER_NOT_FOUND`. A previously bound user handle to that retired registration gets `STATUS_FLT_DELETING_OBJECT` on GET. |
| `FltEnumerateFilterInformation`, FIND_FIRST / NEXT | `FilterFullInformation`, one minifilter per index, highest altitude first within the supported single frame. An exhausted or empty search returns `STATUS_NO_MORE_ENTRIES`. Independent file objects have independent cursors. |
| `FltGetFilterInformation`, named GET_INFO | `FilterFullInformation` and `FilterAggregateBasicInformation` (mini arm): service name, frame, current instance count; Basic also returns the default altitude. A user handle is bound to one registration, even across an unload/reload of the same service. |

The pinned `fltmc filters` tries `FilterAggregateStandardInformation`, then
`FilterFullInformation` on First failure. **The pin CLI uses the Full fallback with RC2.** Its
WS03 SP1 driver rejects the Vista-only Standard class with
`STATUS_INVALID_PARAMETER`. Indexed **Basic** requires a mixed list of mini
and legacy filters: 030 reports `STATUS_NOT_SUPPORTED` for that enumeration,
rather than silently omitting legacy rows. The complete RC2 series adds this global Basic operation in [060](Aggregate.md). Direct Basic on an identified mini
does not have this restriction. There is no generic “all classes succeeded”
fallback. `fltmc volumes`, per-volume/per-filter instance enumeration,
multi-frame ordering, and message or attach operations are outside this patch.

## Why these changes are needed at the pin

Reference: [ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`](https://github.com/reactos/reactos/tree/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6).

* `dll/win32/fltlib/{fltlib.c,stubs.c,fltlib.spec}`: load/unload send
  requests; filter First/Next/Close, Create/Close and GetInformation have
  named entries but return `E_NOTIMPL`.
  `base/applications/fltmc/fltmc.cpp:265–332` consumes one record per call.
  `modules/rostests/apitests/fltlib/{filter_find,handles,info}.c` contain empty
  `test_FIXME` bodies. `modules/rostests/kmtests/fltmgr/fltmgr_register/`
  checks a service name and altitude, but inspects private filter fields.
* `drivers/filters/fltmgr/{Dispatch,Interface}.c`: the control-device create
  already opens a file object. The device-control switch rejects bind, find
  and get-info; the outer completion sets `Information=0`. The filter-list
  control path and the communication device use different dispatchers.
  `sdk/include/reactos/drivers/fltmgr/fltmgr_shared.h` at the pin defines
  the four control numbers, not the find/open layouts. ReactOS commits
  `4baf3f8e4fb` and `68bca6631d8` added the numbers/cases.
* `drivers/filters/fltmgr/{Filter,Object,Volume}.c`, `fltmgrint.h` and
  `fltmgr.spec`: reference/release use rundown. At the pin the global list is
  not populated, the rundown wait is unfinished, name lookup is a stub, and
  the four public filter-query DDIs above are missing from the export list.
  Volume enumeration already uses **slots** and releases provisional refs on
  short capacity; it is not the membership list for this API.
* `sdk/include/ddk/{fltkernel,fltuser,fltuserstructures}.h` and the installed
  Windows kit `10.0.26100.0/shared/fltUserStructures.h`: Basic and its two
  flag constants apply before Vista. Move the misplaced Longhorn guard over
  just the newer definitions, without changing structure layouts.

## Ownership, record boundaries and order

`FilterListLock` protects `FilterList`, linked by `FLT_FILTER.Base.PrimaryLink`.
Registration must publish a fully initialized filter in descending numeric
altitude order. Unregister must unlink under the exclusive lock and wait for
rundown **outside** it. The frame and counted name/altitude must outlive every
reference. `Filter->InstanceList.rLock` protects its live count; no registry
subkey, mounted-volume count, caller identity or input drive letter enters
the calculation. When instance attachment is implemented, its writers must
update that count under the same lock. These are required interfaces to
the lifecycle/attach work. Verified in `010-FilterLifetime.patch`:
`CompareAltitude`/ordered insertion before the first lower mini; exclusive
unlink followed by `ExWaitForRundownProtectionRelease`; frame zero. The
public list readers check its `FltpRegistrationReady()` gate before using
the membership resource. The per-filter `QueryId` starts zero as part of
registration's zero-initialized allocation.

The pointer APIs take rundown under the membership lock. The indexed query
takes a temporary reference then releases the list lock before fetching
instance count and formatting. The array API counts and acquires under one
shared lock and rolls back on a failed reference. Callers match each
successful returned pointer with `FltObjectDereference`. The 030 patch (layer 22)
incorrectly assumed that `FltGetFilterFromName` could compare names with
`RtlUpcaseUnicodeChar` at `APC_LEVEL`. WDK 26100 and the project headers
require `PASSIVE_LEVEL` for both `RtlUpcaseUnicodeChar` and
`RtlEqualUnicodeString` (see the [layer reviews](../Development/ReviewIndex.md)).

Each management file object owns a CCB, freed on final `IRP_MJ_CLOSE`.
A search holds a serialized **index**, not a list entry, iterator pointer
or registration reference between requests. Only successful reads advance
the cursor. As with the documented indexed DDI, a membership change between
calls can change the row at an index; this is not a snapshot. A named handle
holds a private 64-bit registration identifier (assigned once under the list
lock; exhaustion fails, no wrap). A get takes a fresh reference to that same
registration. An idle handle neither blocks unregister nor starts describing
another filter after memory/name reuse. The identifier is never passed to R3.

For name length `N` and altitude length `A` (UTF-16 **bytes**, no terminal
NUL), Full is `FIELD_OFFSET(FILTER_FULL_INFORMATION, FilterNameBuffer) + N`
(`14+N`); mini Basic is `24+N+A`, name at 24 and altitude at `24+N`.
Those offsets are relative to the record. Offsets must fit the public
`USHORT`; an unrepresentable one is rejected, not truncated. Use an
8-byte-aligned record buffer. There is only **one** record, `NextEntryOffset=0`;
no next-entry padding, trailing NUL, pointer-sized fields or uninitialized
pointer data is copied. Short **kernel DDI** results use
`STATUS_BUFFER_TOO_SMALL` with required bytes, without a partial record.

## R3 handoff: ordinary manager requests

The wire declarations live **only** in the shared `fltmgr_shared.h`. The
following were observed by running a small user program calling only
`FilterFindFirst/Next/Close`, `FilterCreate`, `FilterGetInformation` and
`FilterClose`. CDB recorded the calls to and returns from NTDLL in that
process; no driver debugger, raw request generator or VM was needed.
Native System32 `fltLib.dll`: fixed PE file version `10.0.26100.1150`, SHA-256
`c66bf3450aae154d5602e92c95fe49d81f3848c9113db607ff2abcaaa4b3bb24`.
[UserMode.md](UserMode.md) and [KernelReference.md](KernelReference.md)
provide independent static observations and public references.

| Operation | Observed open/request |
|---|---|
| Global filter search bind | `\\.\FltMgr`, generic read/share read, synchronous `OPEN_EXISTING`, no EA. `IOCTL_FILTER_CREATE` (`0x8400c`) in: `FLT_CTL_OPEN { Type=FLT_CTL_FILTER_SEARCH (3), DataOffset=0 }`, exactly 8 bytes. No output. |
| Find a row | FIRST (`0x84024`) / NEXT (`0x84028`) in: one 4-byte `FILTER_INFORMATION_CLASS`. Out: public record. No index or name in the request. |
| Named minifilter bind | Same device, generic read/write, sharing both, overlapped `OPEN_EXISTING`, no EA. CREATE in: `FLT_CTL_OPEN { Type=FLT_CTL_NAMED_FILTER (0), DataOffset=8 }`, then `FLT_CTL_NAME { Length=N, Offset=4 }`, then exactly `N` bytes. `Offset` is relative to `FLT_CTL_NAME`; no placeholder or terminator. No output. |
| Named get | `IOCTL_FILTER_GET_INFO` (`0x8402c`); same class input and record output as a find. |

Use `sizeof(FLT_CTL_OPEN)` / `sizeof(FLT_CTL_NAME)`; both sizes are asserted
in the shared header. R0 validates all input lengths/offsets before reading,
captures the class before overwriting the METHOD_BUFFERED input, and
uses only the output capacity for formatting. No new IOCTL is introduced.

`FltpOpenQuery` limits **only the named bind** to `FILTER_NAME_MAX_BYTES`
(510 bytes, excluding the two headers). A well-formed 255-unit name reaches
lookup: a match binds, absence gives `STATUS_FLT_FILTER_NOT_FOUND` →
`0x801F0013`. A 256-unit name gives `STATUS_INVALID_PARAMETER` → `0x80070057`
before CCB allocation or lookup. An empty counted name still reaches lookup;
bad offsets, odd byte counts and inconsistent packet lengths are still invalid.
The 8-byte search bind and the kernel pointer lookup DDI are unchanged.

With a one-byte output on Windows, the returned `NTSTATUS` and IOSB status
were both `STATUS_FLT_BUFFER_TOO_SMALL` (`801C0001`); `Information` was the
required length. On this path ReactOS must **clear `IRP_INPUT_OPERATION`**:
pin `ntoskrnl/io/iomgr/irp.c:IopCompleteRequest` otherwise copies
`Information` bytes on a warning. `IRP_DEALLOCATE_BUFFER` remains set; the
I/O manager still owns the system buffer. No bytes are copied on this
sizing warning. Other requests start with `Information=0`.

On the reference **public API**, zero/one-byte Full First → `8007007A`,
invalid handle, 28 required; retry → `S_OK`, `bindflt` (14 name bytes).
Short Next → `8007007A`, 32 required; retry on the same handle → `S_OK`,
`FsDepends` (18 name bytes). Basic mini on the first row: 50 bytes,
name at 24 (14 bytes), altitude at 38 (12 bytes). Missing named mini →
`801F0013`; invalid class → `80070057`, zero bytes; final Next →
`80070103`, zero bytes. These are actual calls as an elevated user, not
a fixed inventory or an assertion about a different user. 030 uses the
normal access checks on `\\.\FltMgr` and the existing read-access IOCTLs.
At the pin, `IoCreateDevice(FILE_DEVICE_DISK_FILE_SYSTEM,...)` selects the
`UnrestrictedPublic` descriptor (`ntoskrnl/io/iomgr/device.c`); in
`ntoskrnl/se/acl.c` its World ACE grants execute, not generic read, while
System/Admins get all. The separate [Windows guest comparison](Runtime.md)
observed `80070005` on Full First with a restricted basic-user token. Recheck
the equivalent token on the integration image; a query should not elevate
the caller or select a different global list by user/volume.


## Verification

The seven-layer [aggregate host runner](../Tests/Aggregate/README.md) includes the 376 management checks. The [RC2 guest](RC2Guest.md) exercised the same-handle retry, two independent searches, and the named 255/256-unit boundary using the installed provider.
