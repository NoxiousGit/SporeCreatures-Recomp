# Installation

[Français](INSTALL.fr.md) · [Build from source and FAQ](docs/BUILD.md) · [Technical notes](docs/TECHNICAL.md) · [Issues](https://github.com/NoxiousGit/SporeCreatures-Recomp/issues)

**Original [v1.0 download](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/v1.0)** — Verify `SporeCreatures-Recomp-Builder-1.0-Windows.zip` with the matching release checksum. The Android buttons are **Importer l’IPA**, **Jouer** and **Importer le ZIP**. The original Builder may open in French. Select **English** if needed.

**Multilingual revision** — [Build from the main branch](docs/BUILD.md#from-source) or use the locally prepared Windows x64 ZIP. The revised Windows x64 Builder starts in English. Use your own authorized [IPA 1.0.1](docs/BUILD.md#host-and-target). To update, copy your existing `.private/signing` folder beside the new executable before building. Install over the previous app without clearing data. An existing HD pack needs no rebuild.

The launcher follows Android in English, French, German, Spanish, Italian or Japanese and falls back to English. **Game language** controls only the game. **Automatic** uses the first supported language in Android’s list, or English. You can select a language manually instead.

## Local setup

Use Windows x64 with .NET Framework 4.8 and internet access for the first dependency download. We recommend 16 GB RAM and 20 GB free on an SSD. The target phone needs Android 8.0 or later and **arm64-v8a**. Allow 4 GB free for replacing an HD pack.

1. If using the locally prepared revision, check the Windows ZIP against `SHA256SUMS.txt` in PowerShell, then extract it to a short, writable path.

   ```powershell
   Get-FileHash .\SporeCreatures-Recomp-Builder-1.0-Windows-x64.zip -Algorithm SHA256
   ```

2. Run `SporeCreatures-Recomp-Builder.exe`, select the IPA and an output folder, then choose **Build Android APK 1.0**. The Builder downloads and verifies about 1.69 GB of [dependencies](docs/DEPENDENCIES.md) on first use. Review the [tool terms](CREDITS.md) before building.
3. Back up **`.private/signing`** privately. Keep the same signing key for updates. If Android reports a signature mismatch, preserve the existing installation and recover its signing key. Uninstalling can erase progress.
4. Copy the generated APK and the same IPA to the phone. Install the APK, open it, select **Import IPA**, then **Play**. The launcher imports the original resources directly from your copy.

### Optional HD remaster

In the Builder, select the same IPA and choose **Build HD pack 1.0**. Leave both options unchecked for the reference settings. The first HD run downloads the additional tools and model. Restart with the same cache to resume interrupted work.

Transfer `SporeCreatures-HD-1.0.zip` without extracting it. Choose **Import ZIP** or **Replace**, wait for **HD Pack 1.0**, then enable **HD**. Clear **HD** to return to the original renderer. The [HD guide](docs/HD.md) covers CPU mode, cache recovery and optional lossy ATC compression.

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
