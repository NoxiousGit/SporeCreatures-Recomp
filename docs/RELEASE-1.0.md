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

## Current downloads

Use the [revision 2 files](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/v1.0) and the source commit linked in the GitHub release notes. The [multilingual launcher](../RELEASE-1.0-r2.md) includes the updated HD pack row. The original Git tag is unchanged.

## Original publication

The following historical hashes identify superseded downloads only. The v1.0 tag is still at `b2d6540224caa81d831ca973f2214782347bc2fd`.

### Revision 1 · 0c8ada0

```text
3bc9956f89ad3834661bf77574452f401797cf9cd813ce772908c865f3941e72  SHA256SUMS.txt
90d38a3ce28e1d8535489fc66c966c2864afc849903caf3d08adfe702685c7e4  SporeCreatures-Recomp-Builder-1.0-Sources.zip
c546e10990ad2e09fbd90be63bd01d6c29f3b019abb7eb8444a8caa62cd4399e  SporeCreatures-Recomp-Builder-1.0-Windows-x64.zip
```

### Initial files

```text
ed25f1d06e0249f3af79eef3b81747278e1a7182568476a7b7613171878ff5eb  SHA256SUMS.txt
c40742c8c72cc862b6bf93bfa2e39795c2a166de97ab405470eb2f9739d35d2f  SporeCreatures-Recomp-Builder-1.0-Windows.zip
289885cb246827c3023ecbed24bb922a868a771b8c614120f9d3761570e330e5  SporeCreatures-Recomp-Sources-1.0.zip
```

See [license scope](LEGAL.md).
