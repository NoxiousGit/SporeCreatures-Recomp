# Build and FAQ

## Host and target

Use Windows x64 with .NET Framework 4.8, PowerShell and HTTPS access to the dependency publishers on first use. A short writable SSD path, 16 GB RAM and 20 GB free including HD are recommended, not measured minimums. Android requires API 26 or later and arm64-v8a. Allow 4 GB free for a staged pack replacement. High refresh requires a compatible display mode.

The one supported IPA is 75,922,360 bytes. Its SHA-256 is `1d2e54ecc5a109ab98ba1231558b939511bf9915d43c18200d2dc8be7721c21a`. Both the container and the executable must match the profile in `native-kit/recipe.json` beside the executable. A matching file next to the EXE is detected automatically. Other inputs must be picked explicitly and pass the same checks.

## From source

Download [SporeCreatures-Recomp-Builder-1.0-Sources.zip](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SporeCreatures-Recomp-Builder-1.0-Sources.zip) and verify it with [SHA256SUMS.txt](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SHA256SUMS.txt). To build the same code with Git, check out [`0c8ada04a2a9a8e629040ad15063d9552c9d260a`](https://github.com/NoxiousGit/SporeCreatures-Recomp/commit/0c8ada04a2a9a8e629040ad15063d9552c9d260a). GitHub’s automatic v1.0 snapshots point to the original tag. Extract the named ZIP or open the checkout and run these commands from the folder containing `Builder` in PowerShell.

```powershell
powershell -NoProfile -File .\Builder\Build.ps1
.\Builder\SporeCreatures-Recomp-Builder.exe
```

The source build uses the .NET Framework x64 C# compiler. Use the following optional console commands from the folder containing the executable. The APK command also prepares the tools if necessary.

```powershell
.\SporeCreatures-Recomp-Builder.exe --cli prepare prepare.log | Out-Null
.\SporeCreatures-Recomp-Builder.exe --cli validate-ipa check.log .\game.ipa | Out-Null
.\SporeCreatures-Recomp-Builder.exe --cli apk build.log .\game.ipa .\result --isolated | Out-Null
```

Success produces SporeCreatures-Android.apk, native-receipt.json and SHA256SUMS.txt under a new android-apk folder. Copy the APK and IPA privately to Android. Check your local receipt, then follow the [launcher steps](../INSTALL.md#local-setup).

See [optional HD generation](HD.md) for the separate local graphics step.

## Common issues

**Why is the IPA needed twice?** The desktop translates code and derives the icon. Android verifies and imports the game files locally. The archives contain neither input nor generated output.

**Interrupted build?** Reopen the same kit. The downloader checks partial ranges, lengths and archive hashes. Verified exports, LLVM files, objects and linked output can be reused. If the source or tool profile changes, a new checkpoint directory is expected. See the local log for the last stage. Never attach unredacted logs or private files to reports.

**Where is my key?** Keep both files under .private/signing beside the executable together and backed up privately. A new key cannot update a differently signed installation. Preserve the installed app and restore its own original signing identity. Avoid clearing Android storage.

**Where is the cache?** Short paths use portable-cache next to the executable. Longer paths use a per-installation subfolder of local application data under SporeRecomp. SPORE_BUILDER_CACHE_ROOT selects a short absolute writable directory. Cache contents are private. The signing folder has a separate lifetime.

**Pack import failed?** Verify free space, game ID, SCH2 version, ZIP and member hashes. Leave the original ZIP intact. Disable HD to isolate graphics problems. 120 fps can be unavailable or unsustained even on a high-refresh display.

**ZIP missing in Downloads?** Browse internal storage and open Download directly. A recently copied ZIP may be missing from the indexed view.
