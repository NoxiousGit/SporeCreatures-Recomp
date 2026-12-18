# Spore Creatures Recomp · 1.0

[![Android ARM64](https://img.shields.io/badge/Android-ARM64-3DDC84)](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4) [![Builder](https://img.shields.io/badge/Builder-1.0-r4-blue)](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4)

[Français](README.fr.md) · [Windows x64](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4) · [Installation](INSTALL.md) · [Updates](UPDATE.md) · [SHA-256](SHA256SUMS.txt) · [Crédits](CREDITS.md) · [License](LICENSE)

## Native ARM64 for Android

The portable Windows x64 Builder statically recompiles your supported 1.0.1 IPA for Android ARM64 and signs the APK on your PC. Supply your own legally obtained copy. No game download, ready-made APK or personal signing material is supplied.

Builder 1.0-r4 adds Living Launcher LL06 and centers Play among the settings where space allows. Game 1.0 retains its native engine and game logic.

## Living Launcher

Drag one of the five creatures across the water and let go. A compatible local save can supply one swimmer. The launcher only reads it and uses a fallback if needed.

The scene targets 60 FPS after import. On compatible screens, interaction requests up to 120 FPS, holds for three seconds, then eases back. After 30 seconds without input the target is 30 FPS. The animation stops in the background, with the screen off and during play. Android, battery saver and thermal limits can reduce the rate. Expanded fullscreen and game frame rate are separate options.

The launcher follows Android in English, French, German, Italian, Spanish or Japanese. The game language can be selected separately.

The simulation retains its original 36 Hz rate. Android Back returns to LL06 through the native suspension path; Play resumes the retained session. Import and display settings remain locked while that session is held.

## Installation

1. Verify the release ZIP against SHA256SUMS.txt and extract the entire archive into a writable folder.
2. Run `SporeCreatures-Recomp-Builder.exe` in English or French. Choose the supported IPA 1.0.1 and a destination. Missing tools may download on first use. Allow several GB for the reusable cache.
3. Install the locally signed APK on an ARM64 Android device and import the same IPA in the launcher.
4. Generate an optional personal HD pack locally in the Builder using Vulkan or CPU, then import the ZIP in the launcher. No remaster is bundled.

Keep a private backup of the entire signing directory and its password. Reuse the existing cache and the same key before building. Android requires the same package, a compatible signing certificate and a compatible version code. If it refuses an update, keep the installed app and its data. Do not uninstall or clear storage. This release keeps the game version, save format and HD recipe. A build signed with a different key cannot update the installed copy.

Unofficial community project. Game rights belong to their respective holders.
