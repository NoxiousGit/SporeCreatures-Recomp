# HD 1.0 on Windows

Use an authorized copy of the supported IPA and only process material you have the right to use. The Windows kit contains recipes. The game files, restored graphics and model weights stay outside the kit. Keep the entire working folder private.

## From the interface

Select the IPA and destination, then choose **Build HD pack 1.0**. Leave both checkboxes clear for the reference settings. The first HD run downloads about 131 MB, or about 113 MB if Python and Pillow are already cached. Keep several GB of free scratch space on a local SSD. The Builder checks the pinned package sizes and SHA-256 digests before use. The APK build is a separate action.

Copy only `SporeCreatures-HD-1.0.zip` from the new output folder to Android for the HD step. Keep the ZIP intact. Use **Importer le ZIP** or **Remplacer**, wait for **Pack HD 1.0**, then enable **HD**. Clearing HD restores the historical renderer. Replacing a pack preserves save data.

## Command line

Run in the executable directory. Preparation is optional.

```powershell
.\SporeCreatures-Recomp-Builder.exe --cli prepare-hd tools.log | Out-Null
.\SporeCreatures-Recomp-Builder.exe --cli hd hd.log .\game.ipa .\result | Out-Null
```

Append `--cpu` to the HD command to force CPU inference. Append `--atc` to either command to include the optional compression tool. The result folder includes SHA256SUMS.txt and hd-receipt.json. Check the SHA-256 against the receipt. The field `reference_zip` reports byte identity to the private reference. A different digest requires separate review. Timing and inference counts in a reused receipt describe its original build.

## Processing and recovery

1. Verify the supported input, extract only required resources and derive texture keys, atlas rectangles, icon and logo locally. Derive the procedural settings from the local inventory.
2. Restore 394 images with the x4plus model. Handle colour separately from alpha, pad periodic sources and protect atlas borders. Historical exclusions use the game's originals.
3. Reconstruct 37 opaque surfaces. Process 166 isolated cells and 21 masks across 120 textures. Refine transitions and connected scenery with 126 rotated inputs. These passes overlap.
4. Package 394 RGBA images, two PNGs and two tables with a private SCH2 manifest. Verify every member before copying to a new output folder.

Auto mode lets Real-ESRGAN select its default Vulkan GPU for batches of at most 96 inputs. Compatible AMD, Intel and NVIDIA drivers are required for GPU use on their respective devices. The Builder does not benchmark or retry every adapter. If the loader or inference fails, pending work switches to CPU with the same model. CPU inference is much slower and can give different pixels. A resumed auto build can mix results from both paths. Different GPU drivers and floating point implementations can change hashes. For a clean comparison use a fresh writable `SPORE_BUILDER_CACHE_ROOT`.

The reference retains RGBA for visual fidelity. **Include ATC** adds 37 lossy GPU texture streams with RGBA fallback and requires an extra 66 MB download. Compression runs through Compressonator CLI. Use this only to test ATC-capable devices. It changes the archive and can affect edge matching.

Reopen the same kit after interruption. Verified stages, inference results and finished packs can be reused. Only completed batches have inference checkpoints. The cache contains private game-derived data. Never share it, logs with local paths, or the resulting ZIP.

## Utilisation en français

Sélectionner la même IPA et cliquer sur **Générer le pack HD 1.0**. Laisser les deux cases décochées pour la référence. Real-ESRGAN choisit automatiquement son GPU Vulkan par défaut. En cas d’échec, le calcul continue sur le CPU. **Forcer le CPU (lent)** utilise les mêmes poids avec une précision différente. **Ajouter ATC (facultatif)** conserve les fichiers RGBA et ajoute des données compressées avec pertes. Le résultat peut donc différer visuellement.

Relancer avec le même cache après interruption. Le fichier `hd-receipt.json` indique l’empreinte du ZIP et sa correspondance exacte avec la référence dans `reference_zip`. Copier le ZIP privé sans le décompresser sur Android, puis choisir **Importer le ZIP** ou **Remplacer**. Vérifier le libellé **Pack HD 1.0** et activer **HD**. Ne diffuser ni le résultat ni le cache.
