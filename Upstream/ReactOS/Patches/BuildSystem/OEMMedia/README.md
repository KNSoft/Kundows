# OEM media metadata

`version.cmake` gets the upstream revision from the original checkout when the
solution uses a per-build source copy. `boot_images.cmake` optionally invokes
a build-time adapter for the publisher, volume label, legal notices and
localized shortcut names. All three ISO targets still run the upstream
mkisofs, with their original boot options and dependencies. No brand is
selected during solution generation. See [OEM packs](../../../../../Docs/OEM.md).
