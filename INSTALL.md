# Spore Creatures Recomp · 1.0

1. Verify the release ZIP against SHA256SUMS.txt and extract the entire archive into a writable folder.
2. Run `SporeCreatures-Recomp-Builder.exe` in English or French. Choose the supported IPA 1.0.1 and a destination. Missing tools may download on first use. Allow several GB for the reusable cache.
3. Install the locally signed APK on an ARM64 Android device and import the same IPA in the launcher.
4. Generate an optional personal HD pack locally in the Builder using Vulkan or CPU, then import the ZIP in the launcher. No remaster is bundled.

## Updating

Keep a private backup of the entire signing directory and its password. Reuse the existing cache and the same key before building. Android requires the same package, a compatible signing certificate and a compatible version code. If it refuses an update, keep the installed app and its data. Do not uninstall or clear storage. This release keeps the game version, save format and HD recipe. A build signed with a different key cannot update the installed copy.

[Français](README.fr.md) · [Windows x64](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases) · [Installation](INSTALL.md) · [Updates](UPDATE.md) · [SHA-256](SHA256SUMS.txt) · [Crédits](CREDITS.md) · [License](LICENSE)
