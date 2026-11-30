# Building an OEM distribution

On the usual Windows build host add **Python 3.9+** (`python` on `PATH`). No
image library or network access is needed to build the checked-in pack.

```bat
Configure.cmd
Build.cmd -OEM=Kundows
MakeISO.cmd
```

The default output is `OutDir\bootcd-x64-Debug-Kundows.iso`. Only **Build**
selects the pack. For example, `Build.cmd Win32 Release -OEM=Acme` selects
`OEM\Acme` for that configuration; use `MakeISO.cmd Win32 Release` to publish
it. To switch back, run `Build.cmd` without `-OEM`, then `MakeISO.cmd`.

1. **Configure** checks the pin and applies the functional patch series as
   before. It copies the tracked and non-ignored untracked source inputs into
   `OutDir\S\<arch>-<configuration>` and generates **one** VS solution for the
   pair. This includes new source files created by the patches. A checkout
   with an existing pre-OEM solution gets a sibling build inside `VS\` under
   the configuration directory; the command prints the exact solution path.
   Run Configure once to adopt the new graph, and as usual when changing
   patches, architectures or the CMake configuration.
2. **Build** reads the post-patch working files as the baseline each time.
   It materializes display literals and resources in this configuration's
   private source copy and runs `devenv.com /Build` on its existing solution.
   Only different bytes are written; switching A → B → unbranded cannot carry
   A's strings or image files forward. Edit the original checkout, not the
   generated copy. Build records the pack only after the solution succeeds.
3. **MakeISO** uses the successful selection and the same prepared inputs.
   The upstream `bootcd` target still makes the CAB, hives and BIOS/EFI media.
   The mkisofs adapter supplies the volume label, publisher, visible shortcut
   names and license files at build time. `licenses/` on branded media contains
   the upstream COPYING files, CREDITS, original README and OEM change list.
   A full matching source distribution (including local patches and scripts)
   must also be provided as required when distributing binaries.

### Authoring another pack

Create `OEM/<id>/oem.json` following the Kundows example. `name` is the display
name, `publisher` identifies the distributor, `homepage`/`issues` are HTTPS
URLs, `modified` is an ISO date, and `volume` is a 1–32 character uppercase
ASCII ISO identifier. The display name is 1–20 safe ASCII characters because
it also goes into early-boot strings and OEM-code-page text setup. The package
directory is a separate ASCII identifier.

Add `Avatar.png` and generate the production assets once (requires Pillow):

```bat
python -m pip install Pillow
python Build\OEM\render.py Acme
```

Check the artwork into the pack or supply custom assets with the same format,
dimensions and ICO frame layouts. List hand-authored files in `customAssets`
to keep them verbatim when rerunning the renderer. [`assets.py`](../Build/OEM/assets.py) maps
39 logical assets (38 active; Lautus selects PNG or BMP) to the upstream destinations, including duplicate resources.
Images are required: missing or incompatible resources stop the build.

### Audit

The source-wide case-insensitive scan writes `<solution dir>\.oem\remaining.tsv`
with path, line number, reason/category and text. Examine `review` when the
pin or patches change. Don't rename loader keys, install paths, driver
providers, registry interfaces, resource identifiers, service URLs or
upstream author/license notices just because they contain the search term.
In particular, Setup recognizes the `CompanyName` of the kernel and NTDLL;
their upstream vendor is preserved even when generic PE product metadata and
the ISO publisher have the OEM's name.
Previews, icons and compressed media need a separate artifact check.

`python Build\OEM\test_oem.py` checks pack switching, UTF-16 and untracked patch
inputs, original notices, boot contracts and ISO grafts.

For an x64 image run `python Build\OEM\verify.py OutDir\bootcd-x64-Debug-Kundows.iso Kundows`
on Windows with `pycdlib`, `pefile` and `python-registry` installed. This reads
the ISO filesystem, embedded images, fresh registry, CAB and legal notices.
`python Build\OEM\audit_ui.py <iso> <report.tsv>` independently enumerates
menus, dialogs, string tables and message tables in the ISO's PE files
and installer CAB, and flags remaining upstream strings for review.
