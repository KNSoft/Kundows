# Filter registration, start and retirement

## Ordinary eleven-layer series

Independent review closed the known 010/020 ownership and 012 reader issues on the [identified source and builds](OrdinaryEleven.md). The earlier RC2 contract below explains the starting point. Registration makes a zero-instance filter visible before first start; start does not publish it twice or create an instance.

* **Prepare, then publish.** Only the original caller commits a fully prepared candidate. The [PASSIVE configuration reader](RegistrationIrql.md) prepares the service-specific name key and altitude outside the publication lock. Failure leaves the output empty. Under the lock, collision and stop-policy arbitration precede hook, handle and list publication.
* **Select the actual stop policy.** A selector can exist before registration commits; an uncommitted slot is not an exit policy. The winner claims the driver and selects a committed client or the actual prior routine. No handler means rejection before setting device-pending or spending the load reference. An ordinary busy DO can still report pending/success under the pin's rules without delivering a callback. A losing caller does not return the winner's claim.
* **010 unregister ownership.** Under `FilterListLock` match the opaque handle to a manager-owned live or unregistering record before dereferencing it. The first unlinker inherits the registration's allocation reference and sole cleanup responsibility. An admitted caller waiting on another thread's callback takes one allocation reference **and** one driver reference under that lock, waits outside it on this registration's `UnloadIdle`, rechecks, and returns both references once. `UnloadIdle`, completion of unregister (`Unregistered`) and the reader rundown wait block's `WakeEvent` have different owners. This does not validate stale handles. Callbacks, blocking waits and final dereferences stay outside the list lock.
* **020 driver flags.** After naming the object, ready sets only `DRVO_INITIALIZED`, the no-device legacy correction clears only `DRVO_LEGACY_DRIVER`, and ordinary reinit changes only `DRVO_REINIT_REGISTERED`, with interlocked masks. None loses an active stop claim or restores a returned one. Boot/PnP references remain distinct from demand-load ownership.
* **SCM delivery and load eligibility.** An undelivered STOP remains a failed control (`FALSE/5` here); an otherwise successful state query cannot erase the error. After an optional veto the filter is still visible and a mandatory retry can deliver. Conversely, a delivered stop may be observed as `TRUE/RUNNING` while a handle retains the name. A transient required Type/Start read fails before `DriverEntry`, unwinds the mapping and permits retry. Successful handoff consumes the saved eligibility; it does not reread the keys.

[Host / Final / Audit](../Tests/Lifecycle/Run.cmd) passed **55/55, 47/47, 11/11** on both work ABIs and the matched AMD64 deployment source. Audit checks four mask ledgers, one no-handler/valid retry, two ordinary reader waits and four in-flight callback handoffs (modeled PASSIVE/APC, client self-unregister or manager-driven unregister). Exact wait objects, references, lock depth and restoration are checked in a user process. The [matched AMD64 derivative](RegistrationRundownGuest.md) verified stop, absence, reload and serial veto/allow. The separate [OEM blank-disk installation](OrdinaryOemGuest.md) verified demand-start and the public rows before and after a normal stop.

## Historical seven-layer contract

The following sections describe the implementation at `d4a4a07cdc4318dd4a8301e824de51276739fe45`. Use that checkout for the seven-layer receipts and fixtures.

[010-FilterLifetime.patch](../Development/Layers/019-010-FilterLifetime.diff) implements the lifecycle
of a **zero-instance, NullFilter-style minifilter**. [020-FilesystemServiceUnload.patch](../Development/Layers/021-020-FilesystemServiceUnload.diff)
fixes the independent I/O-manager dependency for actually unloading its Type 2
service. The filter is visible before start; first start succeeds, a second
start returns `STATUS_INVALID_PARAMETER`, and unregister waits for referenced
readers. The manager can attach its control device above a filesystem control
device. There is **no volume/instance publisher or minifilter I/O dispatcher** in
this revision. In particular, first start by itself is not a test of attachment.

**Integration contract.** A published filter is linked by `FLT_FILTER.Base.PrimaryLink`
in the pin's `LIST_ENTRY FilterList`, protected by its `ERESOURCE FilterListLock`.
Registration publishes; start does not publish a second time. Take a rundown
reference under the shared lock before returning a pointer. Unregister unlinks
under the exclusive lock and waits outside it. `Filter->Frame` points to frame
zero, `Filter->InstanceList` and `Frame->AttachedVolumes` have initialized
heads and resources. Never invent instances to count a registered filter.

## Evidence and implementation

The parent gitlink and the local submodule HEAD both identify [ReactOS
4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6](https://github.com/reactos/reactos/tree/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6).
The manager and its kmtests target `NTDDI_WS03SP1`; `fltkernel.h` selects the
`0x0200` registration prefix. The separate [Windows 10.0.26100.9974 x64
static reference](KernelReference.md) supports
publish at registration, decimal altitude collision/order, repeat-start status
and retirement of references. The [Windows guest record](Runtime.md) includes
real registered filters with zero instances. It did not load this test mini.

| Boundary | Observable problem at the pin | Change |
|---|---|---|
| Registration (`drivers/filters/fltmgr/Filter.c`, `Context.c`, `Registry.c`) | Already copied the service name and operation callbacks. A success from context registration jumped past publication; the context builder repeatedly linked the same header. Both frame helpers returned success with a null frame. No insertion or collision check. `REG_SZ` byte count included the terminator in the altitude. | Initialize frame-zero's volume list before FS registration replay; admit registrations only after setup succeeds. Retain owned context **descriptions** and operation copies. Read the default instance and its altitude using counted data; a failure leaves no visible filter or changed driver callback. Sort highest first by significant integer length, integer digits, then fractional digits; preserve the original spelling for queries. `0009.09000` and `9.09` collide; `10.001` precedes `9.09`. No floating point or integer truncation. |
| Start/unregister (`Filter.c`, `Object.c`) | Start acquired/released a ref but never set its flag. Unregister did not unlink; its rundown wait was a stub. The completion helper wrote only 32 bits of a pointer-sized rundown word. The independent pointer counter used a pointer-width interlock on an `ULONG`. | Serialize the start transition and membership changes. Set draining, unlink, then use the exported executive wait/completion routines outside the list lock. Free name/altitude, registration data and resource owners only after the last public reference. Use the 32-bit interlock on the separate allocation count. No public pointer to an object can outlive its caller's own reference. |
| Service request (`Unload.c`, load/unload arm of `Dispatch.c`) | `DriverUnload` was an incorrectly typed breakpoint. The registration flag was tested against the internal start flags. `FltUnloadFilter` sent an unconditional `ZwUnloadDriver` without asking the registered client. | The I/O manager claims the referenced image **before** invoking either a discretionary (`0`) or mandatory (`FLTFL_FILTER_UNLOAD_MANDATORY`) callback. An allocation reference, not a rundown reference, protects the registration across self-unregister. The saved driver unload runs once on acceptance. The dedicated kernel path reports a competing claim; this is not a guarantee of what SCM returns for a concurrent STOP. Both manager IOCTLs check the captured extent and caller's privilege. |
| PE exports | The pin already exports `FltRegisterFilter`, `FltUnregisterFilter`, `FltStartFiltering` and `FltObjectDereference`. Other implemented/internal routines were not automatically linkable by clients. | Export `FltLoadFilter`, `FltUnloadFilter`, `FltObjectReference` by name. The baseline 23 name/ordinal pairs are retained (new entries 24–26); [030](Management.md) owns the query DDIs. These are ReactOS ordinal assignments, not claimed Windows ordinal matches. |

The legacy key is `Services\<service>\Instances`; newer public INFs use
`Parameters\Instances` starting with Windows 11 24H2. This implementation tries
the modern key first and falls back **only when the key is absent**. That is a
compatibility choice, not a measured precedence rule for all Windows builds.
Both registration arrays may be null, or end with their documented sentinel.
Context allocation, lookasides, set/get and cleanup of client **objects** are not
implemented by registering their descriptions. Client lifetime requirements
still apply: release query results, close server ports, and call unregister
before the driver's own code/resources go away. Mixed client queues and port
rundown are not a verified feature.

### Which driver reference does `020` release?

The new service-stop path covers a **completed NtLoadDriver worker**, Type 2,
Start 3, non-WDM image, no `AddDevice`, no devices. Boot initialization and
PnP classification in `IopInitializeDriverModule` are unchanged. For an SCM
request, `IopTryUnloadFsService` resolves the Type 2 `ObjectName` (by default
`\FileSystem\<service>`) with `IopGetDriverNames`, and compares the loaded
`ServiceKeyName`. Editing `Start` after a boot load does not confer eligibility;
redirecting the name to another service does not grant a claim on it.

| Owner at the pin | Acquisition and disposition |
|---|---|
| Namespace | The object is inserted permanent. Closing the temporary init handle does not remove the name. `ObMakeTemporaryObject` clears permanence; the object manager drops its own directory reference when it can remove the name (`oblife.c:ObMakeTemporaryObject`, `obname.c:ObpDeleteNameCheck`). No explicit unload-side dereference pays for the name. |
| Successful initialization | `IopInitializeDriverModule` obtains an independent `ObReferenceObjectByHandle` and returns that pointer. Failed `DriverEntry` takes its own make-temporary/drop path and publishes no worker handoff. |
| Builtin/boot | `IopInitializeBuiltinDriver:Cleanup` drops that output itself. A zero-device boot FS receives **no** capability and cannot take this new stop path. An already eligible ordinary boot `\Driver` stop spends only its lookup, never a demand-load reference. |
| NtLoadDriver | For the new FS path `IopFinishServiceLoad` publishes `IopFsReady` and returns the init reference. Other services keep the pin's load reference; a one-time `IopServiceLoadRef` handoff, not a guessed second dereference, authorizes its release on a completed ordinary manual stop. If that stop won before the handoff, the returning worker itself drops the outstanding ref. The old namespace, `ImagePath`, legacy/PnP and device-pending checks remain on the ordinary path. |
| Other load callers | `PiAttachFilterDriversCallback` gives its successful load/lookup output to the device action, not to manual stop. `IoCreateDriver` does not publish a demand-worker handoff. This change does not redefine PnP automatic unload or grant manual stop to arbitrary filesystem objects. |
| Current request | SCM owns one temporary by-name reference; `FltUnloadFilter` owns a direct driver reference and a private filter allocation reference acquired under `FilterListLock`. Each requester releases its own refs on return, including failure and losing a claim. None of them supplies the loader's reference. |

**Discretionary request vs. image unload.** `IopUnloadDemandFsDriver` is a
private ReactOS kernel export, not a public Windows DDI or an FltMgr ordinal.
010 resolves it before invoking client code; without 020 it returns
`STATUS_NOT_SUPPORTED` rather than retiring the filter first. The worker
claims `Ready → Claimed`, checks devices/section, and selects the callback
before entering client code in the system process. The kernel unload bit
also gates a new registration while the callback is in flight. No manager
list lock or client rundown is held across a callback or wait.

* A veto is returned to the caller. Success from a discretionary client
  **without unregister** is `STATUS_FLT_DO_NOT_DETACH`. The kernel releases its
  claim and the registration keeps its service-stop policy (including a NULL
  `DriverUnload`). If the client already unregistered and then returned failure,
  the previous routine is restored; a fresh registration is allowed. The old
  filter is never republished.
* On acceptance the worker has already been secured for **this driver**.
  Unregister finishes, the previous driver unload runs if present, and the
  I/O manager makes the object temporary. There is no second name lookup,
  allocation or fallible `ZwUnloadDriver` handoff after client retirement.
  A busy/new device list is declined **before** the callback, without setting
  `DOE_UNLOAD_PENDING`. A competing SCM/explicit caller cannot complete or
  roll back the winner's claim.
* Success denotes completed callbacks and the make-temporary handoff.
  Unregistration, removal of the permanent name, `IopDeleteDriver`, and final
  image unmapping are distinct. Other references/handles can delay deletion;
  the I/O manager calls `MmUnloadSystemImage` from the driver object's delete
  procedure. This slice is for drivers that remain device-less during normal
  retirement; it is not a protocol for dynamic DO creation/removal during a stop.

### Initialization failure and retry

`DriverEntry` initializes the lists before notification replay and enables
registrations only after the last fallible stage. On failure it removes the
communication link/device if setup succeeded, clears the driver's Fast I/O
pointer before freeing the table, removes its own management link/device,
deletes initialized resources, and releases the service-key copy. If either
link creation collides, that link was not acquired and must not be removed.
`IoRegisterFsRegistrationChange` leaves its critical region on both early
errors. After successful insertion no remaining initialization step can fail.

`FsRtlRegisterFileSystemFilterCallbacks` allocates the `'gmSF'` copy and
transfers it to the **driver extension**. `IopDeleteDriver`, not FltMgr,
releases it, including following failed entry. The two port **types** are
different: `ObCreateObjectType` creates permanent types and publishes them
in the object-type directory/array, without a symmetric unregister DDI.
Fail-able manager startup no longer creates either. First server-port creation
after startup initializes them under a mutex; a successfully returned first
type is retained if creating the second fails. Retry creates only the missing
type. Before both are ready there is no server to connect to. This is a
resident-manager lifetime, not a general type-destruction or messaging implementation.

### Filesystem control devices versus mounted volumes

`drivers/filters/CMakeLists.txt` builds FltMgr; the driver's imports are
`ntoskrnl` and `hal`. `Interface.c:DriverEntry` registers for filesystem changes
and separately handles RAW. [`ntoskrnl/fsrtl/fsfilter.c`](https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/ntoskrnl/fsrtl/fsfilter.c)
is kernel FSRTL code. The legacy **SFilter** sample is not a dependency (see
[evidence](KernelReference.md)).

010 retains the existing **filesystem control** attachment. Driver-owned state
is initialized before the safe stack attach. Preserve the lower stack's I/O
flags on the new manager device, skip duplicates, keep the actual lower object
returned by `IoAttachDeviceToDeviceStackSafe`, and detach from *that* object.
The referenced stack walk transfers a reference explicitly or drops it. Inactive
notifications need no name allocation. Fast-detach no longer queues work with
uninitialized source/target pointers. The host control includes a peer beneath
the manager. It doesn't prove arbitrary mixed stacks or concurrent dismounts.

For the 20 Boolean [Fast I/O](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/wdm/ns-wdm-_fast_io_dispatch)
forwarders, check the lower table, its declared extent **through the requested
member**, then the member. Missing support is `FALSE` (not handled); it does
not assert or manufacture a completed I/O. A real lower handler's result is
propagated, including `FALSE`, and query-open restores the incoming stack
device. Ordinary control I/O can then go down the IRP path. An MDL or
compressed operation need not have an equivalent IRP retry: don't originate
a fast chain without its matching completion or free an unknown MDL.
`FastIoDetachDevice` is a **void notification**, not one of these probes.
The two manager-owned endpoints have no lower DO; communication-device
controls use the messaging dispatcher instead of interpreting a NULL extension.

The pin's purported mounted-volume path was **not a working implementation**:
`Interface.c:FltpEnumerateFileSystemVolumes` skipped unattached devices, then
required that same device be unattached at a second test. In the attach call it
passed the filesystem's device as the *source*. On ordinary stable stacks no
mount was admitted; each enumeration leaked `IoGetDeviceAttachmentBaseRef`'s
reference. It allocated no `FLT_VOLUME` or `FLT_INSTANCE` and had no balanced
retirement. The new control path does not run that scan.

Two distinct dependencies need implementation and guest verification before
enabling volume attachment:

* **Start after mount:** discover eligible mounted FS volume DOs, distinguish
  them from control and storage devices, and maintain a real frame-volume
  registration with a removal owner. `IoGetDiskDeviceObject` at this pin
  checks the public `FileSystemDeviceObject->Vpb` as well as the extended
  device's VPB. FastFAT sets `Vpb->DeviceObject` at mount; that is not evidence
  that every FS sets the *reverse* public pointer. Check DDI results on the
  particular FAT volume. `IopUnloadDevice` returns when a delete-pending
  device has an attachment; there is no `FastIoDetachDevice` invocation in the
  pinned kernel. Simply turning the first list test around would leave a
  mounted stack without a verified removal path.
* **Mount after start:** `FltpFsControl` passes mount IRPs through. In
  `ntoskrnl/io/iomgr/volume.c:IopMountVolume`, `IopMountInitializeVpb` sets
  `VPB_MOUNTED` and installs the extended VPB **after** the lower mount call
  returns. Do not equate notification of a filesystem driver with arrival of
  an already usable volume. Test pending and synchronous mount completions,
  then first file open; use referenced FS/disk objects and release them on
  every decline, failure and dismount. Only a successful, permitted setup
  callback (or permitted default setup) may create/count an instance.

Neither path, manual attach/detach, instance teardown nor pre/post I/O dispatch
is part of this lifecycle result. `FltEnumerateVolumes` now has an initialized
frame/list to inspect, but the empty list does not enumerate the guest's disk
inventory. The retained start flag is the gate a future volume publisher must
use. Do not treat a mini that requires I/O callbacks as a functional filter
with this revision.


## What RC2 verified

On that RC2 checkout the host lifecycle case passed 55/55 and the [initialization and forwarding case](../Tests/Lifecycle/RunInterface.py) passed 331 checks on amd64. The [installed guest](RC2Guest.md) covered serial, not competing, stops. B4, N1 and N2 were still open for those bytes. The later review and runs at the top of this page are separately identified.
