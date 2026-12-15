# Spore Creatures Recomp v1.0

This first release provides a portable Windows Builder and source code for an unofficial community Android ARM64 port. Electronic Arts and its licensors are not affiliated with the project and have not endorsed it.

Use [the Windows Builder](../INSTALL.md#local-setup) with your own compatible, authorized IPA 1.0.1 to compile a native APK locally. The optional [HD step](HD.md) creates a private pack using Vulkan or CPU inference. No IPA, APK, model weights, restored artwork or HD pack is included.

The game supports tilt, optional touch steering, expanded landscape, six game languages and independent rendering at 36, 60 or 120 FPS with the historical 36 Hz simulation. The in-game project link opens NoxiousGit in an external browser. There are no ads, donation prompts or telemetry.

## Known limits

- A small wall transition on map 10, some soft feet and occasional aliasing on yellow appendages remain visible. Coverage of arm combinations, atlas cells and editor attachments is partial.
- High refresh requires a compatible display. Sustained 120 FPS is not guaranteed.
- The Radeon RX 6800 passed the full Vulkan build. Physical NVIDIA, Intel, hybrid systems and pristine Windows installations remain untested. See [measurements](../INSTALL.md#measured-build-times).
- The CPU pack passed Android import and six PC scene checks. Its pixels can differ from Vulkan output. Optional ATC compression is lossy.
- Preserve the signing folder for Android updates. A different certificate cannot update an existing installation in place.

## Original publication

The original v1.0 tag remains at `b2d6540224caa81d831ca973f2214782347bc2fd`. The [release downloads](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/v1.0) were replaced on 16 December 2026 with the [multilingual revision](../RELEASE-1.0-r1.md) from [`0c8ada04a2a9a8e629040ad15063d9552c9d260a`](https://github.com/NoxiousGit/SporeCreatures-Recomp/commit/0c8ada04a2a9a8e629040ad15063d9552c9d260a). Use [SHA256SUMS.txt](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SHA256SUMS.txt) to verify current files. The hashes below identify only the superseded files.

```text
ed25f1d06e0249f3af79eef3b81747278e1a7182568476a7b7613171878ff5eb  SHA256SUMS.txt
c40742c8c72cc862b6bf93bfa2e39795c2a166de97ab405470eb2f9739d35d2f  SporeCreatures-Recomp-Builder-1.0-Windows.zip
289885cb246827c3023ecbed24bb922a868a771b8c614120f9d3761570e330e5  SporeCreatures-Recomp-Sources-1.0.zip
```

See [license scope](LEGAL.md).
