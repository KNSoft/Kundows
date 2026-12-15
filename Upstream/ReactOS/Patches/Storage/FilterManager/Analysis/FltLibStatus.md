# FltLib: preserve the manager's result on load and unload

> The joined host fixture runs both pairs of status controls: direct 045 transport and public 050 query/Next. The standalone and RC2 measurements below retain their original scopes.

On the [ReactOS pin][pin], `FilterLoad` and `FilterUnload` translated the request's `NTSTATUS` to a DOS error before building an `HRESULT`. The pin's DOS table does not know the FLT facility: “filter not found” and “client refused” could both become `0x8007013D` (message ID not found). [045](../Development/Layers/023-045-FltLibManagementStatus.diff) keeps the native result until the DLL can distinguish those outcomes.

## Credit and Windows reference

ReactOS [PR #5100][pr], one [commit by Ratin Gao][original] (`a585448721ff23f3c92060b15d821b5483c5c402`), was **closed without merging**. The PR proposed `FilterHResultFromNtStatus` for status conversion and `FilterpDeviceIoControl` for control submission and completion. It did not implement filter enumeration. 045 adapts the FLT-aware mapping and the synchronous completion logic; it does not import the PR's general overlapped or filesystem-control paths. The [original file notice][notice] and the patch credit Ged Murphy and **Copyright 2023 Ratin Gao**, under **GPL-2.0-or-later**.

The static Windows control was the native `fltLib.dll` from Windows 11 x64 build `26300.9974` (DLL fixed version `10.0.26100.1150`, SHA-256 `c66bf3450aae154d5602e92c95fe49d81f3848c9113db607ff2abcaaa4b3bb24`; `fltLib.pdb` `6D469B43-CB6B-5944-A4CB-D9A691A6B7BE`, age 1). IDA observations at RVAs `3C38` and `3A84` distinguish FLT, ordinary DOS and timeout results, and distinguish a successful wait from the completed request's status. `FilterLoad` / [`FilterUnload`][unload] send a counted UTF-16 service name. These are static observations; the status cases below do not send load or unload requests to Windows.

## What 045 changes

* Public load/unload own a synchronous file for one request. On immediate completion they translate the submission result. If pending, they wait on that file and use `IO_STATUS_BLOCK.Status` after a successful wait. A failed open reports `GetLastError()` directly.
* The request contains a two-byte length and exactly that many name bytes, with no terminator. The DLL checks the 255 UTF-16-code-unit limit before narrowing; an overlong name is not submitted.
* The patch also provides a **private** synchronous output-buffer helper, `FilterpManagementControl`. It waits on a request-specific event if pending and returns `Information` separately from the status. No public find/get implementation calls it at this stage. The DLL export list, communication-port path and kernel service implementation are unchanged.

## Reproduce the DLL and the status cases

The standalone instructions and results in this section refer to commit `0fd4cced9fe92537a973d6cbbea57d337a4fe3c9`. In the [RC2 snapshot](../Tests/RC2/README.md) the last two cases use the public 050 functions instead of calling the 045 helper directly.

Use a **disposable clean checkout of this revision** in a path without spaces, with the [build prerequisites](../../../../../../Docs/Building.md). From the checkout root in an x64 Native Tools Command Prompt:

```bat
git submodule update --init -- Upstream/ReactOS/Source
set "T=Upstream\ReactOS\Patches\Storage\FilterManager\Tests\UserMode"
set "B=%CD%\OutDir\FltStatus-%VSCMD_ARG_TGT_ARCH%"
Build\ReactOSSeries.cmd List amd64
Build\ReactOSSeries.cmd Apply amd64
Build\ReactOSSeries.cmd Apply amd64
call "%T%\BuildModule.cmd" "%CD%\Upstream\ReactOS\Source" "%B%"
python "%T%\RunStatus.py" "%B%"
```

Use `i386` for the three loader commands in an x86-target developer prompt. Use a new build directory for each architecture. [BuildModule.cmd](../Tests/UserMode/BuildModule.cmd) builds the real Debug `fltlib` target with MSVC/Ninja. [RunStatus.py](../Tests/UserMode/RunStatus.py) then compiles [StatusHost.c](../Tests/UserMode/StatusHost.c) with that target's headers and definitions. The test calls the actual patched C functions; it substitutes the open, submit, wait and close operations. Its DOS mapper models the pin's unmapped-FLT result and uses the host RTL for ordinary DOS errors.

| Boundary exercised | Supplied outcome | Observed HRESULT (both ABIs) |
|---|---|---|
| Public unload | Unregistered; immediate or pending veto | `801F0013`; `801F0010` for either veto |
| Public unload | Privilege not held; open denied; pending success; I/O completed with timeout | `80070522`; `80070005` without submission; `00000000`; `80070102` |
| Public load | Success; pending then already loaded; service missing | `00000000`; `80070420`; `80070002` |
| Public name packet | 255 units accepted; 256 rejected | `00000000`; `80070057` without submission |
| Private helper only | Pending sizing warning; no more entries | `8007007A` with 38 required bytes; `80070103` with zero bytes |

The amd64 and i386 Debug DLLs both compiled and linked with only **005 and 045** selected for this issue; the shared headers, stubs and export list were those at the pin. Each ABI passed **12 public cases and 2 direct helper cases**. `PASS StatusHost (64-bit)` and `(32-bit)` describe an **offline** check of statuses, submissions, waits and closes. They do not demonstrate enumeration, a client unload callback, an unloaded service or successful reload.

[pin]: https://github.com/reactos/reactos/tree/4fbbefd614b218afd3f0cbf09aa32998ea3ad7a6
[pr]: https://github.com/reactos/reactos/pull/5100
[original]: https://github.com/reactos/reactos/commit/a585448721ff23f3c92060b15d821b5483c5c402
[notice]: https://github.com/reactos/reactos/blob/a585448721ff23f3c92060b15d821b5483c5c402/dll/win32/fltlib/fltlib.c#L1-L7
[unload]: https://learn.microsoft.com/en-us/windows/win32/api/fltuser/nf-fltuser-filterunload
