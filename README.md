# Spore Creatures Recomp 1.0

[Français](README.fr.md) · [Build and troubleshooting](docs/BUILD.md) · [Technical notes](docs/TECHNICAL.md) · [Credits](CREDITS.md) · [Release notes](docs/RELEASE-1.0.md)

**Local review candidate for v1.0. No release is published.** This unofficial community port is not endorsed by or affiliated with Electronic Arts or its licensors. Distribution is on hold pending rights review.

Build an ARM64 Android application on Windows from your own authorized Spore Creatures 1.0.1 IPA. The Windows program translates the supported ARMv6/Thumb code ahead of time. The game uses local files and requests no Android permissions. The optional project link opens [NoxiousGit](https://github.com/NoxiousGit) in an external browser.

## What you can choose

- Historical aspect ratio or expanded landscape, tilt or a touch joystick.
- A 36 Hz simulation with presentation targets of 36, 60 or 120 fps where supported.
- Automatic language selection or English, French, German, Spanish, Italian or Japanese. The launcher controls are in French.
- Original graphics or one locally supplied HD pack. The imported artwork stays separate from saves.

## Local setup

1. If publication is authorized, obtain `SporeCreatures-Recomp-Builder-1.0-Windows.zip` and `SHA256SUMS.txt` from the v1.0 release of `NoxiousGit/SporeCreatures-Recomp`. Until then use only an authorized local kit. Check the ZIP with `Get-FileHash -Algorithm SHA256` and extract to a writable Windows x64 directory.
2. Run `SporeCreatures-Recomp-Builder.exe`. Select the IPA and an output folder. Click **Build Android APK 1.0**. Allow about 1.69 GB of first-run downloads. Keep a private backup of the Builder's **.private/signing** folder before moving or updating.
3. Transfer the generated APK and the same IPA to your ARM64 device. Install the APK with the Android package installer, open the app and use **Importer l’IPA**. Choose **Jouer** once verified. Never uninstall an existing copy to bypass a certificate mismatch.
4. Optionally click **Build HD pack 1.0** in the Windows Builder with the same IPA. Leave ATC unchecked for the reference profile. Transfer the generated ZIP privately. See [HD generation](docs/HD.md). In the launcher select **Importer le ZIP**. Wait for **Pack HD 1.0** and check **HD**. Use **Vérifier**, **Remplacer** or **Supprimer** as needed. Clear HD to return to historical graphics.

The source kit includes build instructions and synthetic tests. No IPA, game APK, generated guest code, graphics pack, signing material or screenshots are included. See [legal status](docs/LEGAL.md) before sharing anything.
