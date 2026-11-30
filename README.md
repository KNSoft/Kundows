# Kundows

Kundows builds on [ReactOS](https://reactos.org/) to match the binary interfaces and observable behavior of Windows.

## Build

On x64 Windows with Git, Python 3.9+, RosBE and Visual Studio 2026 installed, open `cmd.exe`
at the root of a checkout whose path has no spaces:

```bat
Configure.cmd
Build.cmd
MakeISO.cmd
```

The default is **x64 Debug**. Open the solution printed by `Configure.cmd` to build in Visual Studio (on a fresh tree, `OutDir\amd64\Debug\REACTOS.slnx`). The ISO is `OutDir\bootcd-x64-Debug.iso`.

To build the branded distribution, use `Build.cmd -OEM=Kundows` instead of `Build.cmd`.
`MakeISO.cmd` then publishes `OutDir\bootcd-x64-Debug-Kundows.iso`. See [OEM packs](Docs/OEM.md).

[Build guide](Docs/Building.md) · [ReactOS issues and patches](Upstream/ReactOS/Patches/) · [Documentation](Docs/README.md)
