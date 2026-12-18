# Spore Creatures Recomp · 1.0

[![Android ARM64](https://img.shields.io/badge/Android-ARM64-3DDC84)](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4) [![Builder](https://img.shields.io/badge/Builder-1.0-r4-blue)](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4)

[English](README.md) · [Windows x64](https://github.com/NoxiousGit/SporeCreatures-Recomp/releases/tag/builder-1.0-r4) · [Installation](INSTALL.fr.md) · [Mises à jour](UPDATE.fr.md) · [SHA-256](SHA256SUMS.txt) · [Crédits](CREDITS.md) · [License](LICENSE)

## ARM64 natif sur Android

Le Builder portable Windows x64 recompile statiquement votre IPA 1.0.1 compatible pour Android ARM64 et signe l’APK localement. Utilisez votre propre exemplaire obtenu légalement. Aucun jeu, APK prêt à installer ou secret de signature fourni.

Le Builder 1.0-r4 intègre Living Launcher LL06 et centre Jouer parmi les réglages lorsque la place le permet. Le jeu 1.0 conserve son moteur natif et ses règles.

## Living Launcher

Faites glisser une des cinq créatures et relâchez-la dans l’eau. Le launcher peut lire un profil local compatible pour afficher votre créature. Il utilise une autre créature si nécessaire et n’écrit jamais dans la progression.

Après import, la scène vise 60 FPS. Sur écran compatible, une interaction demande jusqu’à 120 FPS pendant le geste et trois secondes après, puis la cadence redescend progressivement. Après 30 secondes sans interaction, la cible passe à 30 FPS. La scène s’arrête en arrière-plan, écran éteint et pendant la partie. Android, l’économie d’énergie et les limites thermiques peuvent réduire la cadence. Le plein écran élargi et la fréquence du jeu se règlent séparément.

Le launcher suit Android en anglais, français, allemand, italien, espagnol ou japonais. La langue du jeu se règle séparément.

La simulation conserve ses 36 Hz d’origine. Retour Android revient au launcher LL06 ; Jouer reprend la session native conservée.

## Installation

1. Contrôlez le ZIP avec SHA256SUMS.txt puis extrayez toute l’archive dans un dossier accessible en écriture.
2. Lancez `SporeCreatures-Recomp-Builder.exe` en anglais ou en français. Choisissez l’IPA 1.0.1 et la destination. Les outils manquants peuvent être téléchargés à la première utilisation. Prévoyez plusieurs Go pour le cache réutilisable.
3. Installez l’APK signé localement sur Android ARM64, puis importez le même IPA dans le launcher.
4. Pour le HD facultatif, générez votre pack sur votre ordinateur avec le Builder via Vulkan ou le processeur, puis importez le ZIP dans le launcher. Aucun remaster fourni.

Sauvegardez en privé le répertoire de signature et son mot de passe. Conservez le cache et réutilisez la même clé avant de construire. Android exige le même identifiant, un certificat compatible et un code de version compatible. En cas de refus, conservez l’installation existante sans désinstaller ni effacer le stockage. La version du jeu, les sauvegardes et la recette HD gardent leur format. Une autre clé ne permet pas la mise à jour.

Projet communautaire non officiel. Les droits du jeu appartiennent à leurs titulaires respectifs.
