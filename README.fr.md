# Spore Creatures Recomp

[English](README.md) · [Builder 1.0-r4](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4) · [Installation](INSTALL.fr.md) · [Crédits / Credits](CREDITS.fr.md) · [Licence / License](LICENSE)

Recompilation statique native Android ARM64 de Spore Creatures. Le Builder Windows x64 portable génère et signe l’APK localement depuis votre IPA compatible.

Living Launcher LL06 avec cinq créatures interactives. Simulation originale à 36 Hz et présentation indépendante. Retour Android revient au launcher ; Jouer reprend la même session.

## Installation

1. Télécharger [le Builder Windows x64 et les sources](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4), puis vérifier [SHA256SUMS.txt](SHA256SUMS.txt).
2. Extraire entièrement l’archive et ouvrir `SporeCreatures-Recomp-Builder.exe`.
3. Choisir l’IPA 1.0.1 et un dossier de sortie. Les dépendances manquantes sont préparées par le Builder.
4. Installer l’APK généré sur Android 8+ ARM64, puis importer la même IPA dans le launcher.

Conserver le cache, le répertoire de signature et son mot de passe pour les mises à jour. Android exige la même clé pour mettre à jour une installation existante sans perdre ses données.

## HD

Générer le pack HD facultatif localement dans le Builder, avec Vulkan ou CPU, puis importer son ZIP dans le launcher.

## Compatibilité

Les cadences proposées dépendent de l’écran et du pilote. Le launcher suspend son animation pendant le jeu et en arrière-plan.

Les sources de recompilation et du Builder sont disponibles dans [Builder](Builder). Aucun fichier du jeu ni clé de signature n’est fourni. Projet communautaire non officiel ; les droits du jeu appartiennent à leurs ayants droit.
