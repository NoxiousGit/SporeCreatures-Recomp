# Spore Creatures Recomp v1.0

This first release provides a portable Windows Builder and source code for an unofficial community Android ARM64 port. Electronic Arts and its licensors are not affiliated with the project and have not endorsed it.

Use [the Windows Builder](../README.md#local-setup) with your own compatible, authorized IPA 1.0.1 to compile a native APK locally. The optional [HD step](HD.md) creates a private pack using Vulkan or CPU inference. No IPA, APK, model weights, restored artwork or HD pack is included.

The game supports tilt, optional touch steering, expanded landscape, six game languages and independent rendering at 36, 60 or 120 FPS with the historical 36 Hz simulation. The in-game project link opens NoxiousGit in an external browser. There are no ads, donation prompts or telemetry.

## Known limits

- A small wall transition on map 10, some soft feet and occasional aliasing on yellow appendages remain visible. Coverage of arm combinations, atlas cells and editor attachments is partial.
- High refresh requires a compatible display. Sustained 120 FPS is not guaranteed.
- The Radeon RX 6800 passed the full Vulkan build. Physical NVIDIA, Intel, hybrid systems and pristine Windows installations remain untested. See [measurements](../README.md#measured-build-times).
- The CPU pack passed Android import and six PC scene checks. Its pixels can differ from Vulkan output. Optional ATC compression is lossy.
- Preserve the signing folder for Android updates. A different certificate cannot update an existing installation in place.

The three named downloads preserve the audited files from the v1.0 tag. Use the current repository instructions in preference to the pre-publication status text inside the ZIPs. See [license scope](LEGAL.md).
