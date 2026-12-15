# Spore Creatures Recomp 1.0

[English](README.md) · [Compilation et dépannage](docs/BUILD.md) · [Technique](docs/TECHNICAL.md) · [Droits](docs/LEGAL.md)

**Candidat local v1.0 en attente de validation des droits.** Ce portage communautaire non officiel n’est ni affilié à Electronic Arts ou à ses concédants ni approuvé par eux. Aucune version n’est publiée.

## Installation

Prévoir Windows x64 avec .NET Framework 4.8, idéalement 16 Go de RAM et 20 Go libres avec HD sur SSD. Le jeu exige Android 8.0 ou plus récent avec prise en charge ARM64. Prévoir 4 Go libres sur l’appareil si vous souhaitez remplacer un pack en conservant la génération précédente. Ces marges sont des recommandations.

1. Une fois la diffusion autorisée, télécharger le Builder Windows 1.0 et son fichier SHA256SUMS.txt depuis la version v1.0 de NoxiousGit/SporeCreatures-Recomp. Pour le moment, utiliser uniquement une copie locale autorisée. Comparer le résultat de `Get-FileHash .\SporeCreatures-Recomp-Builder-1.0-Windows.zip` à la ligne correspondante.
2. Extraire dans un dossier accessible en écriture. Lancer `SporeCreatures-Recomp-Builder.exe`. Indiquer votre IPA 1.0.1 compatible et le dossier de destination. Cliquer sur **Générer l’APK Android 1.0**. Le premier démarrage télécharge et contrôle sept dépendances. Relancer après interruption pour reprendre les étapes validées.
3. Sauvegarder en privé **.private/signing** à côté du Builder. La perte de cette clé empêche les mises à jour signées à l’identique. Ne pas désinstaller le jeu ni effacer ses données en cas de conflit de signature.
4. Copier sur Android l’APK généré et la même IPA. Installer l’APK, puis choisir **Importer l’IPA** et **Jouer**. L’IPA fournit aussi les ressources originales à l’appareil. Elle reste à votre charge.
5. Pour obtenir le pack facultatif, cliquer sur **Générer le pack HD 1.0** dans le Builder avec la même IPA. Laisser ATC décoché pour reproduire la référence. Le Builder télécharge les outils et le modèle, puis utilise Vulkan ou le CPU. Copier le ZIP obtenu sur Android. Voir [la procédure HD](docs/HD.md). Dans le lanceur, choisir **Importer le ZIP**, sélectionner `SporeCreatures-HD-1.0.zip` sans le décompresser et attendre **Pack HD 1.0**. Cocher **HD** pour l’activer. **Vérifier**, **Remplacer** et **Supprimer** agissent sur le pack. Décocher HD rétablit le rendu historique.

## Réglages et dépannage

La simulation reste à 36 Hz. Les choix 60 et 120 i/s dépendent de l’écran et des performances. Le plein écran élargi et le joystick sont facultatifs. La langue automatique retient la première langue compatible puis l’anglais par défaut. Français, anglais, allemand, espagnol, italien et japonais sont aussi disponibles manuellement. Le lien **Projet Recomp** ouvre NoxiousGit dans le navigateur.

Pour compiler les sources, lancer `powershell -NoProfile -File .\Builder\Build.ps1` à la racine extraite. Une IPA refusée doit être comparée à l’empreinte indiquée dans [le guide](docs/BUILD.md). Un pack refusé laisse la génération précédente disponible. Vérifier l’espace libre et l’intégrité du ZIP. En cas d’erreur, consulter le journal local et masquer les chemins avant tout partage.

Si le ZIP manque dans Téléchargements, ouvrir directement le dossier Download depuis le stockage interne.
