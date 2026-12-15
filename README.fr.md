# Spore Creatures Recomp 1.0

[English](README.md) · [Compilation et dépannage](docs/BUILD.md) · [Guide HD](docs/HD.md) · [Documentation technique](docs/TECHNICAL.md) · [Signaler un problème](https://github.com/NoxiousGit/SporeCreatures-Recomp/issues)

Créez sur Windows un **APK Android natif ARM64** à partir de votre propre copie autorisée de Spore Creatures pour iOS. Le Builder recompile statiquement les instructions ARMv6 et Thumb avant l’installation. Le jeu fonctionne sans émulation du processeur ni compilation à la volée (JIT).

**Portage communautaire non officiel, sans affiliation ni approbation d’Electronic Arts ou de ses concédants.** Vous devez disposer de l’[IPA 1.0.1 compatible](docs/BUILD.md#host-and-target). La distribution fournit les outils et les sources. Elle ne contient aucune IPA, aucun APK précompilé, aucune image du jeu et aucun pack HD.

## Télécharger la version 1.0

[Builder Windows](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SporeCreatures-Recomp-Builder-1.0-Windows.zip) · [Sources ZIP](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SporeCreatures-Recomp-Sources-1.0.zip) · [SHA-256](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/download/v1.0/SHA256SUMS.txt) · [Notes de version](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/v1.0)

Pour une première installation, téléchargez le Builder et le fichier d’empreintes. Les deux ZIP nommés sont les archives auditées de la 1.0. Leur documentation intégrée date d’avant la publication. Les instructions à jour figurent sur cette page.

| Fonction | Options |
|---|---|
| Fréquence d’affichage | La simulation historique reste à **36 Hz**. Le rendu indépendant vise 36, 60 ou 120 images/s selon l’écran et les performances disponibles. |
| Affichage et commandes | Ratio d’origine ou plein écran élargi. Pilotage par inclinaison ou joystick tactile facultatif. |
| Langue du jeu | Sélection automatique ou l’une des six langues officielles — français, anglais, allemand, espagnol, italien et japonais. Le lanceur Android est en français. |
| Graphismes | Rendu historique ou remaster HD facultatif généré sur votre PC. Sélection automatique du GPU Vulkan et repli sur le CPU. |

## Installation locale

Prévoyez Windows x64 avec .NET Framework 4.8 et une connexion Internet pour le premier téléchargement des dépendances. Nous recommandons 16 Go de RAM et 20 Go libres sur SSD. Le téléphone doit prendre en charge **arm64-v8a** sous Android 8.0 ou plus récent. Réservez 4 Go libres pour remplacer un pack HD.

1. Dans PowerShell, comparez l’empreinte du ZIP à la ligne correspondante de `SHA256SUMS.txt`. Extrayez ensuite le Builder dans un dossier accessible en écriture avec un chemin court.

   ```powershell
   Get-FileHash .\SporeCreatures-Recomp-Builder-1.0-Windows.zip -Algorithm SHA256
   ```

2. Ouvrez `SporeCreatures-Recomp-Builder.exe`, choisissez votre IPA et le dossier de destination puis cliquez sur **Générer l’APK Android 1.0**. Le Builder télécharge et vérifie environ 1,69 Go de [dépendances](docs/DEPENDENCIES.md) à la première utilisation. Consultez les [conditions des outils](CREDITS.md) avant la compilation.
3. Sauvegardez en privé **`.private/signing`**. La même clé est nécessaire pour les mises à jour. En cas de conflit de signature, conservez l’installation existante et retrouvez sa clé. Une désinstallation peut effacer la progression.
4. Copiez sur le téléphone l’APK généré et la même IPA. Installez l’APK puis choisissez **Importer l’IPA** et **Jouer**. Le lanceur récupère les ressources d’origine depuis votre copie.

### Remaster HD facultatif

Dans le Builder, choisissez la même IPA puis **Générer le pack HD 1.0**. Laissez les deux cases décochées pour les réglages de référence. La première génération télécharge les outils et le modèle supplémentaires. En cas d’interruption, relancez avec le même cache.

Transférez `SporeCreatures-HD-1.0.zip` sans le décompresser. Choisissez **Importer le ZIP** ou **Remplacer**, attendez **Pack HD 1.0**, puis cochez **HD**. Décochez **HD** pour revenir au rendu historique. Le [guide HD](docs/HD.md) détaille le mode CPU, la reprise et la compression ATC facultative avec pertes.

## Temps de génération mesurés

Windows 11 Professionnel, AMD Ryzen 7 5700 et Radeon RX 6800. Les durées excluent le téléchargement initial.

| Opération | Durée | Conditions |
|---|---:|---|
| APK Android | 3 min 09 s | Archives des dépendances en cache, extraction et recompilation intégrales |
| Reconstruction de l’APK | 17 s | Export, objets ARM64 et bibliothèque liée en cache |
| HD avec Vulkan | 5 min 32 s | Outils prêts, 744 inférences sur la RX 6800 |
| HD avec le CPU | 2 h 06 min 38 s | 744 inférences sur le Ryzen 7 5700 |
| Pack HD déjà en cache | 3,84 s | Vérification et copie uniquement |

Un autre essai avec sélection automatique du GPU a pris 8 min 33 s, extraction des outils comprise, pendant que le test CPU tournait également. Le ZIP obtenu était identique à la référence. Le pack CPU présente de légers écarts de pixels. Il a réussi les comparaisons sur six scènes PC et l’import sur émulateur Android.

**Limites de compatibilité.** Seule la RX 6800 a été testée physiquement. La compatibilité NVIDIA et Intel repose sur la [prise en charge Vulkan annoncée par le projet amont](https://github.com/xinntao/Real-ESRGAN-ncnn-vulkan). Aucun essai physique sur ces marques ni sur PC hybride. Les tests Windows ont utilisé des dossiers isolés sur un système existant. Aucune machine virtuelle Windows vierge n’était disponible. Voir les [limites connues](docs/RELEASE-1.0.md).

## Droits et assistance

La [licence MIT](LICENSE) couvre les contributions originales dont NoxiousGit maîtrise les droits. Les [conditions des tiers](CREDITS.md) et les [droits sur le jeu](docs/LEGAL.md) restent distincts. Conservez en privé les fichiers générés, les clés et les caches. Pour signaler un problème, indiquez l’étape en échec et un extrait anonymisé de l’erreur. Ne joignez ni fichiers du jeu, ni captures contenant ses graphismes, ni journaux bruts.
