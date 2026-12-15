# Spore Creatures Recomp 1.0

[Français](README.fr.md) · [Build guide and FAQ](docs/BUILD.md) · [HD guide](docs/HD.md) · [Technical notes](docs/TECHNICAL.md) · [Report an issue](https://github.com/NoxiousGit/SporeCreatures-Recomp/issues)

Build a **native ARM64 Android APK** on Windows from your own authorized copy of Spore Creatures for iOS. The Builder statically recompiles the original ARMv6 and Thumb instructions ahead of time. The game runs without CPU emulation or a JIT.

**Unofficial community project.** Electronic Arts and its licensors have no affiliation with this project and have not endorsed it. You need the [supported IPA 1.0.1](docs/BUILD.md#host-and-target). The release includes the tools and source code. It contains no IPA, prebuilt APK, game artwork or HD pack.

## Download v1.0

[Windows Builder](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SporeCreatures-Recomp-Builder-1.0-Windows.zip) · [Source ZIP](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SporeCreatures-Recomp-Sources-1.0.zip) · [SHA-256](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SHA256SUMS.txt) · [Release notes](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/v1.0)

For a first build, download the Windows Builder and the checksum file. The named ZIPs are the audited v1.0 files. Their bundled documentation predates publication. Use this README for current instructions.

| What you can change | How it works |
|---|---|
| Frame rate | The original **36 Hz** simulation runs independently of rendering. Choose 36, 60 or 120 FPS. High refresh depends on the display and available performance. |
| Display and controls | Keep the original aspect ratio or use expanded full screen. Steer with tilt or enable the optional touch joystick. |
| Language | Choose automatic selection or one of the six official languages — English, French, German, Spanish, Italian and Japanese. The Android launcher uses French labels. |
| Graphics | Use the original graphics or generate a private HD pack on your PC. Vulkan is selected automatically with CPU fallback. |

## Local setup

Use Windows x64 with .NET Framework 4.8 and internet access for the first dependency download. We recommend 16 GB RAM and 20 GB free on an SSD. The target phone needs Android 8.0 or later and **arm64-v8a**. Allow 4 GB free for replacing an HD pack.

1. Check the Windows ZIP against `SHA256SUMS.txt` in PowerShell, then extract it to a short, writable path.

   ```powershell
   Get-FileHash .\SporeCreatures-Recomp-Builder-1.0-Windows.zip -Algorithm SHA256
   ```

2. Run `SporeCreatures-Recomp-Builder.exe`, select the IPA and an output folder, then choose **Build Android APK 1.0**. The Builder downloads and verifies about 1.69 GB of [dependencies](docs/DEPENDENCIES.md) on first use. Review the [tool terms](CREDITS.md) before building.
3. Back up **`.private/signing`** privately. Keep the same signing key for updates. If Android reports a signature mismatch, preserve the existing installation and recover its signing key. Uninstalling can erase progress.
4. Copy the generated APK and the same IPA to the phone. Install the APK, open it, select **Importer l’IPA**, then **Jouer**. The launcher imports the original resources directly from your copy.

### Optional HD remaster

In the Builder, select the same IPA and choose **Build HD pack 1.0**. Leave both options unchecked for the reference settings. The first HD run downloads the additional tools and model. Restart with the same cache to resume interrupted work.

Transfer `SporeCreatures-HD-1.0.zip` without extracting it. Choose **Importer le ZIP** or **Remplacer**, wait for **Pack HD 1.0**, then enable **HD**. Clear **HD** to return to the original renderer. The [HD guide](docs/HD.md) covers CPU mode, cache recovery and optional lossy ATC compression.

## Measured build times

Windows 11 Pro, AMD Ryzen 7 5700, Radeon RX 6800. These wall times exclude the initial network download.

| Task | Time | Conditions |
|---|---:|---|
| Android APK | 3 min 09 s | Dependency archives cached, fresh tool extraction and AOT compilation |
| Android APK rebuild | 17 s | Export, ARM64 objects and linked library cached |
| HD via Vulkan | 5 min 32 s | Tools ready, 744 fresh inferences on the RX 6800 |
| HD via CPU | 2 h 06 min 38 s | 744 fresh inferences on the Ryzen 7 5700 |
| Verified HD cache hit | 3.84 s | Verification and copy only |

A separate run with automatic GPU selection took 8 min 33 s while the CPU test was also running and tools were being extracted. It reproduced the reference ZIP byte for byte. The CPU pack differs slightly in pixel values. It passed six PC scene comparisons and imported successfully in the Android emulator.

**Compatibility limits.** The RX 6800 was physically tested. NVIDIA and Intel support is based on [upstream Vulkan support](https://github.com/xinntao/Real-ESRGAN-ncnn-vulkan). Neither vendor nor hybrid GPU selection was tested on physical hardware. Tests used isolated directories on an existing Windows installation. A pristine Windows VM was unavailable. See [known limits](docs/RELEASE-1.0.md).

## Rights and support

The [MIT license](LICENSE) covers original contributions controlled by NoxiousGit. [Third-party terms](CREDITS.md) and [game rights](docs/LEGAL.md) remain separate. Keep generated game files, signing keys and caches private. When reporting an issue, share the failing step and a redacted error excerpt. Never attach game files, screenshots containing game artwork or unedited logs.
