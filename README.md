# MU50 Emu

Plugin Audio Unit pour Logic qui émule le comportement et l'ergonomie du Yamaha MU50 (façade, écran, menus, SysEx XG). Projet pédagogique : les sons viennent d'une banque General MIDI libre, aucun échantillon Yamaha.

## Banque de sons

Le plugin joue une banque General MIDI au format SoundFont (.sf2). Il prend le premier fichier .sf2 trouvé dans :

1. `~/Library/Application Support/MU50Emu/`
2. `~/Library/Audio/Sounds/Banks/`

Banque conseillée : [GeneralUser GS](https://github.com/mrbumpy409/GeneralUser-GS) (gratuite, licence libre). Elle n'est pas incluse dans ce dépôt (32 Mo).

## Brancher le plugin dans Logic

Logic ne transmet pas aux instruments logiciels les SysEx placés dans les régions. Pour piloter l'émulateur comme un vrai MU50 :

1. Chargez MU50 Emu sur une piste d'instrument logiciel (c'est elle qui produit le son).
2. Créez une piste **MIDI externe** dont la sortie est **MU50 Emu** (l'entrée MIDI virtuelle créée par le plugin).
3. Mettez notes et SysEx sur cette piste MIDI externe.

## Étape 3 : la façade et le mode PLAY

La fenêtre montre la façade du MU50 : écran LCD, boutons, bouton de volume POWER/VOL.

- **PART – / +** : choisir la partie (1 à 16). Maj + clic sur un bouton PART = les deux boutons ensemble (All Part). EXIT bascule aussi en All Part.
- **SELECT ◀ / ▶** : choisir le paramètre : Rcv CH, BANK, PGM#, Volume, Expresn, Pan, RevSend, ChoSend, VarSend, NoteSft. En All Part : DevNo., M.Volum, RevRtn, ChoRtn, VarRtn, Trans.
- **VALUE – / +** : changer la valeur (maintenir appuyé pour défiler, de plus en plus vite).
- **MUTE/SOLO** : chaque appui fait muet → solo → normal pour la partie choisie.
- **Double-clic sur ENTER** : affiche le message MIDI du paramètre (SysEx XG, ou control change pour l'expression). EXIT revient. Le bouton « Copier » met ce message dans le presse-papiers.
- Chaque réglage fait sur la façade passe par le même message SysEx que celui affiché : la façade et les SysEx externes suivent exactement le même chemin.
- EDIT, EFFECT, UTIL et MODE arrivent à l'étape 4.

## Étape 2 : le son

16 parties multitimbrales, 32 voix de polyphonie. Les messages MIDI (notes, programmes, volume, pan, expression, pitch bend) et les SysEx XG des parties (banque, programme, canal de réception, mode batterie, transposition, volume, pan, envois d'effets) agissent sur le son. XG System On et GM System On réinitialisent tout. Les effets ne sont pas encore émulés.

## Étape 1 : test des SysEx

Cette première version ne fait pas de son. Elle affiche chaque message SysEx reçu, avec sa provenance :

- **Logic** : le SysEx arrive par la piste d'instrument où le plugin est chargé.
- **Port MIDI** : le SysEx arrive par l'entrée MIDI virtuelle « MU50 Emu » que le plugin crée sur le Mac, ou par le bus IAC.

Le bouton « Copier le dernier SysEx » met la chaîne dans le presse-papiers.

## Fabriquer le plugin (sur le Mac)

Il faut Xcode et CMake (`brew install cmake`).

```
cmake -S . -B build -G Xcode
cmake --build build --config Release
```

Le plugin est copié automatiquement dans `~/Library/Audio/Plug-Ins/Components/`. Dans Logic, il apparaît dans les instruments, sous « Venus Audio ».
