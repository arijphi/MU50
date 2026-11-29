# MU50 Emu

Plugin Audio Unit pour Logic qui émule le comportement et l'ergonomie du Yamaha MU50 (façade, écran, menus, SysEx XG). Projet pédagogique : les sons viennent d'une banque General MIDI libre, aucun échantillon Yamaha.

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

Le plugin est copié automatiquement dans `~/Library/Audio/Plug-Ins/Components/`. Dans Logic, il apparaît dans les instruments, sous « MU50Emu ».
