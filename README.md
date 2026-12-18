# Spore Creatures Recomp

[Français](README.fr.md) · [Builder 1.0-r4](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4) · [Installation](INSTALL.md) · [Crédits / Credits](CREDITS.md) · [Licence / License](LICENSE)

Native Android ARM64 static recompilation of Spore Creatures. The portable Windows x64 Builder generates and signs the APK locally from your compatible IPA.

Living Launcher LL06 with five interactive creatures. Original 36 Hz simulation and independent presentation. Android Back returns to the launcher; Play resumes the same session.

## Installation

1. Download the [Windows x64 Builder and sources](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4), then verify [SHA256SUMS.txt](SHA256SUMS.txt).
2. Fully extract the archive and run `SporeCreatures-Recomp-Builder.exe`.
3. Select the 1.0.1 IPA and an output directory. The Builder prepares missing dependencies.
4. Install the generated APK on Android 8+ ARM64, then import the same IPA in the launcher.

Keep the cache, signing directory and password for updates. Android requires the same key to update an existing installation while preserving its data.

## HD

Generate the optional HD pack locally with the Builder, using Vulkan or CPU, then import its ZIP in the launcher.

## Compatibility

Available refresh rates depend on the display and driver. Launcher animation stops during gameplay and backgrounding.

Recompilation and Builder sources are available in [Builder](Builder). No game files or signing key are supplied. Unofficial community project; original game rights belong to their respective holders.
