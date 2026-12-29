# Filter Manager: registration, start and query on Windows

Registration publishes a minifilter; start offers it volumes; an instance represents a successful attachment to one volume. These are three different events. In particular, zero instances does not mean that a filter is absent. `sfilter.sys` is a legacy driver sample, not a prerequisite for registration or query.

For I/O dispatch, see [Windows callbacks and guest measurements](WindowsIo.md) and [Kundows integration with FastFAT](FastFatIo.md).

## Which binaries?

The static study used IDA disassembly, decompilation, imports and cross-references, read through `ida-pro-mcp` 1.0.0. Both IDA input hashes matched the on-disk **AMD64** images from Windows 11 Enterprise 26H2, OS build **26300.9974**. Both PE fixed file versions were **10.0.26100.9974**. The localized `fltMgr.sys` version string reported a different revision; identify the input by its file hash and CodeView record.

| Image | SHA-256 of the file | CodeView PDB, GUID, age |
|---|---|---|
| `fltMgr.sys` | `5afe3647c4903af4f5d49cad57ee89bb136ab8f44d10db81fa95f85600e85dd8` | `fltMgr.pdb`, `3155AEBA-9797-B598-0D52-4AB5CF3FA01E`, 1 |
| `ntoskrnl.exe` | `f6f275f67c7ef44fc2df2d828658fb31eaffd41018ac5a0fd9440e08d9912c30` | `ntkrnlmp.pdb`, `CE884F70-F5A9-025D-53DB-35D8BE8BFF79`, 1 |

To recheck on matching system files, use `Get-FileHash -Algorithm SHA256` and MSVC `dumpbin /headers`, `/exports` and `/imports`. Match the PDB by GUID **and age** using [Microsoft's public symbols][symbols]. The hexadecimal RVAs below are relative to the named PE, not live kernel addresses. Internal symbol names identify observations on these images, not interfaces for a client to import. The [guest measurements](Runtime.md) used a different Windows revision.

## Registration is not attachment

| Operation | Observation in `fltMgr.sys` | Caller-visible interpretation |
|---|---|---|
| [`FltRegisterFilter`][reg], RVA `73700` | Clears the output on entry. The ordinary path reads the default instance altitude, compares altitudes with `RtlCompareAltitudes`, handles an equal altitude as `STATUS_FLT_INSTANCE_ALTITUDE_COLLISION`, publishes the filter at `74351`–`7435F`, then returns the opaque filter pointer. | The name identifies the registered service. Its configured default instance supplies an ordering altitude; a registry entry is not an attachment. |
| [`FltStartFiltering`][start], `50D30` | Rejects an already started filter with `STATUS_INVALID_PARAMETER`; otherwise calls `FltpDoVolumeNotificationForNewFilter` (`50D70`). That path visits existing eligible volumes and enumerates configured instance definitions. | The driver must be ready for callbacks **before the call returns**. A first start need not produce any instances. |
| [`InstanceSetupCallback`][setup] | The automatic path checks the configured instance flags and reaches setup for an eligible definition. The new-volume path checks filter start state; its notification also distinguishes a newly mounted volume from a volume already present at start. | Filesystem registration, a volume becoming known to the manager and a mini attaching to it are distinct. `STATUS_FLT_DO_NOT_ATTACH` declines that attachment. |

There is also a different registration on the filesystem side: the frame calls `IoRegisterFsRegistrationChangeMountAware` at `fltMgr+4C5AB`. The corresponding `ntoskrnl` routine (`7278E0`) replays existing filesystems to a newly registered notification client; `IoRegisterFileSystem` notifies clients of later registrations. The object reported by that callback is a filesystem device, not a minifilter instance.

The [public NullFilter sample][nullfilter] is a useful control: it registers, starts, and unregisters on start failure. Its INF declares a dependency on **FltMgr** and suppresses automatic attachment for its one instance. A loaded NullFilter with no manual attachment is therefore expected to have zero instances; the sample was **not** installed for this study.

**Inference:** publication during registration and lookup in the registered list imply that a successful registration can be found before start. The static study did not stop a live driver between those calls. The Windows guest independently showed an enumerated filter with zero instances; that observation alone cannot tell when it started.

## What does each query count?

| Interface | Population and units |
|---|---|
| [`FltEnumerateFilters`][enumptr] (`fltMgr+6AA20`), [`FltGetFilterFromName`][byname] (`fltMgr+58480`) | Registered minifilters. Enumeration capacity is in **pointer slots**. Lookup compares the counted name case-insensitively; an absent name gives `STATUS_FLT_FILTER_NOT_FOUND`. The caller releases each successfully returned filter reference with `FltObjectDereference`. |
| [`FltEnumerateFilterInformation`][enuminfo] (`fltMgr+58C80`), [`FltGetFilterInformation`][getinfo] (`fltMgr+59500`) | Copied records in **bytes**. Enumeration selects by zero-based index; get operates on one identified filter. Full enumeration selects the minifilter list; the aggregate classes also consult the legacy list. Querying a specific mini returns the mini arm. |
| [`IoEnumerateRegisteredFiltersList`][legacy] (`ntoskrnl+7274A0`) | Legacy filesystem-registration notification clients, **not** minifilters. The array capacity is in **bytes**, the total is a **count of driver objects**. Returned objects carry references released with `ObDereferenceObject`. FltMgr calls this DDI when assembling the aggregate list and distinguishes its own driver object from a legacy peer. |

On the examined x64 image, `FltGetFilterInformation` calculates `14 + N` bytes for one Full record, `24 + N + A` for one Aggregate Basic **mini** record and `28 + N + A` for Aggregate Standard **mini**. `N` and `A` are the name and altitude lengths in UTF-16 **bytes**, excluding terminators. The [Full record][full] contains the frame, actual instance count and counted name. A short kernel query reports `STATUS_BUFFER_TOO_SMALL` and the required length. Those are static single-record calculations, not sizes measured for every possible provider or for the legacy arms.

The management search is different again: the recorded First/Next filter-list paths increment the open search's index only after successful enumeration. A short Next should therefore leave the row available for retry. [Runtime.md](Runtime.md) checks this prediction through the public Win32 API on two independent handles. That check does not establish private control-request or kernel object layout compatibility.

## SFilter and the upstream baseline

* Microsoft's [IFS Kit inventory][ifs] lists **Sfilter** under *Legacy Filter Driver Samples*, separately from the minifilters. A legacy filter attaches its own devices; FltMgr hosts minifilters in [frames][frames] that can coexist with such filters. Coexistence is not a dependency.
* The examined Windows `fltMgr.sys` imports from `ntoskrnl.exe` and `HAL.dll`; it has no SFilter import. Its installed service was type 2, boot-start, in `FSFilter Infrastructure`, with no service or group dependencies listed. Together with the sample INF this identifies the dependency direction; it is not a census of attached legacy filters.
* At [ReactOS `4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6`][pin], the [FltMgr target][target] imports `ntoskrnl` and `hal`, and the driver tree and [system hive][hive] contain no SFilter driver target or service. The hive configures FltMgr as **demand-start**. FltMgr and [FltLib][libtarget] target `NTDDI_WS03SP1`; the [registration header][regver] selects `0x0200` for that build.
* In the [pinned filter implementation][pinfilt] the ordinary first-start branch has no activation body, and the [exports][spec] omit the filter-information queries and enumerators above. The [stock user library][stubs] returns `E_NOTIMPL` from `FilterFindFirst` before any kernel request. A CLI failure on that build does not measure the kernel enumeration path.

This reference covers normal registration, start and query. It does not establish Windows Server 2003 binary behavior, attachment or teardown timing on a live kernel, or mixed-stack ordering.

[symbols]: https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/microsoft-public-symbols
[reg]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltregisterfilter
[start]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltstartfiltering
[setup]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nc-fltkernel-pflt_instance_setup_callback
[nullfilter]: https://github.com/microsoft/Windows-driver-samples/tree/d5569c08aa2818c6240744bb47a00f67f20fdb54/filesys/miniFilter/nullFilter
[enumptr]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltenumeratefilters
[byname]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetfilterfromname
[enuminfo]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltenumeratefilterinformation
[getinfo]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltkernel/nf-fltkernel-fltgetfilterinformation
[legacy]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntifs/nf-ntifs-ioenumerateregisteredfilterslist
[full]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/fltuserstructures/ns-fltuserstructures-_filter_full_information
[ifs]: https://learn.microsoft.com/en-us/previous-versions/gg463071(v=msdn.10)
[frames]: https://learn.microsoft.com/en-us/windows-hardware/drivers/ifs/filter-manager-concepts
[pin]: https://github.com/reactos/reactos/tree/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6
[target]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/drivers/filters/fltmgr/CMakeLists.txt
[libtarget]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/dll/win32/fltlib/CMakeLists.txt
[regver]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/sdk/include/ddk/fltkernel.h#L712-L721
[hive]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/boot/bootdata/hivesys.inf#L2481-L2485
[pinfilt]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/drivers/filters/fltmgr/Filter.c#L377-L400
[spec]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/drivers/filters/fltmgr/fltmgr.spec
[stubs]: https://github.com/reactos/reactos/blob/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6/dll/win32/fltlib/stubs.c#L109-L121
