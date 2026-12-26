# MU50

Plugin Audio Unit pour Logic qui émule le comportement et l'ergonomie du Yamaha MU50 (façade, écran, menus, SysEx XG). Projet pédagogique : les sons viennent d'une banque General MIDI libre, aucun échantillon Yamaha.

## Banque de sons

Le plugin joue une banque General MIDI au format SoundFont (.sf2). Il prend le premier fichier .sf2 trouvé dans :

1. `~/Library/Application Support/MU50Emu/`
2. `~/Library/Audio/Sounds/Banks/`

Banque conseillée : [GeneralUser GS](https://github.com/mrbumpy409/GeneralUser-GS) (gratuite, licence libre). Elle n'est pas incluse dans ce dépôt (32 Mo).

## Brancher le plugin dans Logic

Logic ne transmet pas aux instruments logiciels les SysEx placés dans les régions. Pour piloter l'émulateur comme un vrai MU50 :

1. Chargez MU50 sur une piste d'instrument logiciel (c'est elle qui produit le son).
2. Créez une piste **MIDI externe** dont la sortie est **MU50** (l'entrée MIDI virtuelle créée par le plugin).
3. Mettez notes et SysEx sur cette piste MIDI externe.

## Icône de l'application autonome (1.7.3)

L'application MU50 (Standalone) a sa propre icône : le logo Venus Audio en haut, la façade beige du MU50 (écran et touches) occupe tout le bas, jusqu'aux bords. Le fichier est `Resources/logo/MU50-app-icon.png`.

## Code fabricant Vnus (1.7.2)

Le code fabricant passe de « Mu5e » à « Vnus » (Venus Audio), celui déclaré à PACE pour la signature AAX et commun à tous les futurs plugins. Logic voit le MU50 comme un nouveau plugin (aumu Mu50 Vnus) : dans les anciens projets, il faut le réinsérer.

## Logo Venus Audio (1.7.0)

Le logo Venus Audio remplace le texte en haut à gauche de la façade, et figure en tête des deux manuels. L'icône carrée sert d'icône à l'application autonome (Standalone) et d'icône d'onglet du manuel. Les fichiers sont dans `Resources/logo/`.

## Lecture des SoundFonts (1.6.3)

Correction d'une opération non conforme au C++ dans la lecture des SoundFonts (chargement de GeneralUser-GS), sans effet audible.

## Changement de banque sans bruit (1.6.2)

Quand on passe de XG à TG300B (ou l'inverse) pendant que des notes sonnent, elles sont maintenant coupées net. Avant, elles restaient figées dans l'autre banque et ressortaient d'un coup, en un petit bruit, au retour dans ce mode.

## Corrections (1.6.1)

Le manuel liste maintenant les deux banques (XG et GS), même s'il est ouvert en mode TG300B ; avant, il pouvait afficher les sons GS sous le nom de la banque XG. En mode 14 bits, la bulle d'aide des curseurs horizontaux donne la bonne valeur par défaut (8192 au lieu de 64).

## Banque GS pour TG300B et C/M, marque GS (1.6.0)

Si le dossier MU50Emu contient aussi une banque rangée à la façon GS (par exemple GeneralUser-GS.sf2), le plugin la charge en plus de la banque XG et la joue dans les modes TG300B et C/M : les variations GS, les kits GS et le kit CM-64 sont justes. Les autres modes gardent la banque XG. Le moniteur MIDI affiche les deux banques. Une marque « GS » (TG300B) rejoint GM et XG à droite de l'écran.

## TG300B et moniteur MIDI (1.5.4)

En mode TG300B avec une banque .sf2 au format XG, une variation GS joue le son de base au lieu d'une variation XG sans rapport. Le moniteur MIDI n'affiche plus que deux lignes d'état utiles : les ports MIDI écoutés et la banque de sons chargée (ou l'endroit où la mettre).

## Bouton CC des horizontaux ajusté (1.5.3)

Le bouton CC de HORIZONTAL 1 et 2 prend la largeur de son texte, avec la même marge que les boutons CC voisins. Le bouton 14 BITS reste à sa place.

## Bouton 14 BITS fixe (1.5.2)

Le bouton 14 BITS et l'afficheur de valeur ne bougent plus quand on active le mode 14 bits : leur place est réservée dès le départ.

## Clavier, contrôleurs, CC 14 bits (1.5.1)

Les volets s'appellent maintenant KEYBOARD et CONTROLLERS. Les curseurs HORIZONTAL 1 et 2 ont un bouton **14 BITS** (CC 0 à 31) : MSB sur le CC choisi, LSB sur CC + 32, l'étiquette affiche la paire (par exemple CC 1+33). Le bouton Copy de la façade copie ce que montre l'écran (le message MIDI après un double ENTER, le SysEx sur la page SysEx) et affiche « Copied ». Les lignes d'état du moniteur MIDI sont alignées sur deux colonnes.

## Interface en anglais, manuel bilingue (1.5.0)

Toute l'interface est en anglais : onglets (KEYBOARD, CONTROLLERS, MIDI MONITOR, MANUAL), titres, boutons, bulles d'aide, moniteur MIDI et ses explications des SysEx, messages de l'écran. Les accords par degrés utilisent la notation anglaise (C, D, Eb…, Ionian, Dorian…, Triads / 7ths). Le bouton MANUAL ouvre le manuel en anglais, avec un lien vers la version française (les deux sont fournis). Les réglages enregistrés dans les projets ne changent pas.

## Graphisme fidèle à la maquette (1.4.0)

L'interface reprend au plus près la maquette « vieillie » : métal sombre patiné avec ses vis cruciformes, plaque dorée brossée du Tone Generator, écran LCD vert à cadre bronze, boutons ronds nacrés et noirs dans leur collerette, prises jack INPUT / PHONES et molettes à crans du bloc de gauche, inserts gravés, barre d'onglets en bronze avec ses touches à LED, et la police Nunito Sans partout. Les volets (clavier, mixeur, RPN / NRPN, moniteur) sont recalés sur la maquette. Les noms d'accords longs (septièmes en mineur harmonique) s'écrivent en abrégé (maj7 → M7) au lieu d'être coupés. La disposition des commandes et les réglages enregistrés ne changent pas.

- 1.4.1 : le mot « TYPE » du moniteur ne touche plus la ligne Side Chain, la boule du curseur AFTERTOUCH ne cache plus son titre.
- 1.4.2 : GM et XG, à droite de l'écran, sont de simples logos imprimés sur la plaque, plus des boutons.

Police : Nunito Sans, © The Nunito Sans Project Authors, sous licence SIL Open Font License 1.1 (texte complet dans `Resources/fonts/OFL.txt`).

## Nouveau graphisme (1.3.0)

Boîtier en métal brossé presque noir, chaque volet dans son propre panneau avec un biseau et des vis bronze, plaque champagne, écrans LCD plus vifs avec un cadre bronze, titres en italique embossés, boutons noirs brillants à liseré bronze et LED ronde, curseurs à piste verte lumineuse et bille nacrée. La disposition et les commandes ne changent pas.
- 1.3.1 : métal brossé plus régulier et plus neutre, boutons de la plaque nacrés, LCD vert jusqu'aux bords, touches ivoire, LED qui ne touchent plus le texte, libellés éteints plus lisibles, petits chevauchements corrigés (Quick SysEx, GM/XG, onglets).
- 1.3.2 : texte du Quick SysEx décollé du bord de l'écran.
- 1.3.3 : les réglages des volets (affectations CC et canal du MIXEUR, canaux et batteries du volet RPN / NRPN, canal, vélocité, octave et POLY du clavier, filtres du moniteur) ne sont plus perdus quand on ferme la fenêtre, et sont gardés avec le projet ; lecture sûre de ces réglages quand Logic recharge un projet.
- 1.3.4 : un projet enregistré avec une version plus ancienne, rechargé fenêtre ouverte, remet les volets à leurs réglages d'origine au lieu de garder ceux du projet précédent.

## Accords par degrés (1.2.0)

Au-dessus du clavier maître, la mémoire d'accords est remplacée par les sept accords d'une gamme : on choisit la tonalité et le mode (ionien, dorien, phrygien, lydien, mixolydien, éolien, locrien, mineur harmonique, mineur mélodique), en 3 sons ou 4 sons, et chaque touche joue l'accord du degré (I à VII) avec sa qualité et son nom (Do dorien, 4 sons : Cm7 Dm7 Ebmaj7 F7 Gm7 Am7b5 Bbmaj7).

## Chasse aux bugs (1.1.2 à 1.1.5)

Tests automatiques (MIDI et SysEx aléatoires, tous les boutons, sauvegardes corrompues, détecteurs d'erreurs mémoire et d'accès simultanés), puis corrections :
- **Sauvegarde du projet** : les pages AftTouch, AC1, AC2 (et les autres paramètres de partie) sont maintenant sauvegardées ; un gros réglage de batterie n'est plus tronqué au rechargement ; un projet rechargé deux fois avant que l'audio démarre, enregistré avant que l'audio démarre, ou enregistré MU50 éteint, garde ses réglages.
- **PERFORM** : les menus Copy et Store ne débordent plus sur le curseur d'autres menus.
- **Deux MU50 ouverts** : enregistrer une performance relit d'abord le fichier, pour ne pas effacer celle de l'autre.
- **Part Mode** Drum / DrumS1 / DrumS2 réglé par SysEx sur une partie normale prend bien effet (banque 127).
- Le menu EFFECT suit toujours le type d'effet (calcul qui débordait).
- MU50 éteint : les mouvements de faders sont ignorés comme le MIDI (au lieu d'être gardés pour plus tard).
- Audio en pause : les réglages s'appliquent même fenêtre fermée ; MODE et UTIL > Init aussi.
- 1.1.3 : un fichier de performances abîmé n'est plus écrasé par Store (copie de sécurité « Performances (damaged …).xml ») ; enregistrer pendant un rechargement ne mélange plus deux états et garde les réglages faits entre-temps ; un état sans réglages remplace bien le précédent ; une modification en attente ne passe plus par-dessus un rechargement ; un projet sans accords remet les accords d'origine.
- 1.1.4 : une modification faite au panneau juste après un rechargement de projet est gardée ; un enregistrement pendant des rechargements répétés ne mélange plus jamais deux états.
- 1.1.5 : deux fichiers de performances abîmés dans la même seconde gardent chacun leur copie de sécurité.
- Un preset rechargé fenêtre ouverte met à jour la mémoire d'accords et le Quick SysEx ; FactSet remet Local On ; un clavier MIDI dont on a raté les relâchements pendant que le volet était fermé ne laisse plus de note fantôme pour MEM.

## Mémoire d'accords (1.1.0, 1.1.1, remplacée en 1.2.0 par les accords par degrés)

- Au-dessus des touches du CLAVIER MAITRE : MEM et huit touches d'accords. Maintenir = jouer l'accord ; avec HOLD, clic = tenir / relâcher. MEM puis une touche = mémoriser les notes tenues (à l'écran avec HOLD, ou sur un clavier MIDI) ; Alt-clic = vider. Le nom de l'accord est reconnu (C, Am7, G7/B…).
- Accords d'origine : C, Am, F, G7, Dm7, Cmaj9, 16 notes, 32 notes (test de polyphonie). Sauvegardés avec le projet.
- Une note commune à un accord et à une touche ne se coupe qu'au relâchement des deux, et n'est pas jouée deux fois.
- 1.1.1 : mémoriser sur la touche d'accord en train de sonner ne laisse plus de notes bloquées ; fermer la fenêtre relâche aussi les notes tenues par HOLD.
- Glisser sur l'écran : pas sur PfmBank / PfmNo en PERFORM (chaque pas chargerait une performance).

## Glisser sur la valeur de l'écran (1.0.3)

- Sur un paramètre (PLAY, EDIT, EFFECT, UTIL, et sa page SysEx), cliquer sur l'écran puis glisser vers le haut ou le bas change la valeur ; Maj = plus fin ; la molette aussi. Les listes courtes (on/off, types d'effet, ±24) avancent assez lentement pour s'arrêter sur chaque valeur.
- Un simple clic ouvre toujours la liste ou le champ de saisie (maintenant au relâchement du bouton). Pas de glisser sur les menus ni sur MODE.

## Corrections après le premier cours (1.0.1, 1.0.2)

- Quand Logic arrête de faire tourner le MU50 (transport arrêté, piste non sélectionnée), les réglages faits au clavier, au mixeur et sur la façade s'appliquent quand même : le fader assigné à l'AC1 ne retombe plus à 0, et le type de reverb monte bien avec VALUE sur la page SysEx. Une alerte orange sous POWER l'indique : « AUDIO EN PAUSE : SELECTIONNER LA PISTE ». Les notes jouées pendant ce temps sont ignorées (pas de rafale au retour du son).
- « LOCAL OFF (CC122) » s'affiche au même endroit quand la liaison locale est coupée.
- Les paramètres d'effet reçus par SysEx sont maintenus dans leur plage (un octet MSB seul sur le Feedback du DelayLCR faisait s'emballer l'écho), et un son emballé est coupé et les effets vidés au lieu de rendre le plugin muet.
- 1.0.2 : la même chose quand Logic n'a encore jamais fait tourner l'audio (projet ouvert à l'arrêt) ; un son emballé coupe aussi les voix.

## Version 1.0 : le manuel (1.0.0)

- Bouton **MANUEL** à droite de MIDI OUT : il ouvre dans le navigateur le manuel complet du MU50 (`docs/MU50-Manuel.html`, intégré au plugin), avec la version et la liste des sons de la banque chargée. Le fichier est écrit dans `~/Library/Application Support/Venus Audio/MU50/`.
- Le manuel explique tout pour qui ne connaît pas le MU50 : façade, menus, modes, volets, puis la charte d'implémentation MIDI, les CC, RPN et NRPN reconnus, la liste complète des SysEx (System, Effect avec chaque type d'effet, Multi Part, Drum Setup, autres messages), les banques de sons et un glossaire.
- Sur RPN 0 (Pitch Bend Range), un CC38 n'ajoute plus de cents cachés : la plage reste celle de PB Pitch.

## Faders motorisés, Quick SysEx en 14 bits et types d'effet (0.28.0)

- **Faders motorisés** : dans le MIXEUR et le volet RPN / NRPN, les faders se placent tout seuls sur la valeur actuelle du MU50 (première partie qui reçoit sur le canal choisi), et la suivent quand elle change : façade, Logic, SysEx, autre contrôle. Ils glissent jusqu'à la valeur, comme des faders motorisés. Valeurs suivies : CC 0, 1, 5, 7, 10, 11, 32, 65, 71 à 74, 91, 93, 94, AC1 / AC2 ; RPN PB Sens ; tous les NRPN de partie et de batterie. Un fader qu'on tient à la souris n'est pas déplacé ; en Local Off, les faders restent où on les met.
- **Quick SysEx 14 bits** : bouton 14 BITS à gauche du slider. Le modèle a alors deux xx : le premier reçoit le MSB, le second le LSB (0 à 16383).
- **Types d'effet** : avec un modèle sur l'adresse d'un type d'effet (`F0 43 10 4C 02 01 00 xx xx F7` pour la reverb, 20 pour le chorus, 40 pour la variation), le slider passe d'un type au suivant (Hall1, Hall2, Room1…) et affiche son nom : les deux octets MSB / LSB d'un type ne sont pas un nombre de 14 bits.

## Ports MIDI renommés « MU50 » (0.27.2)

- Les ports virtuels s'appellent maintenant **« MU50 »** et **« MU50 Out »** (puis « MU50 2 », « MU50 Out 2 »… pour les instances suivantes). Dans les projets qui visaient « MU50 Emu », rechoisir le port une fois sur la piste MIDI externe. Les réglages enregistrés dans les projets ne changent pas.

## Ports plus sûrs à la réouverture (0.27.1)

- Les ports virtuels s'ouvrent un court instant après la création du MU50, ou directement avec le numéro enregistré dans le projet. Chaque MU50 retrouve son port même si Logic les recrée dans un autre ordre.

## Un port MIDI par MU50, animation des resets (0.27.0)

- **Plusieurs MU50 dans un projet** : chaque instance a maintenant ses propres ports virtuels. La première garde « MU50 Emu » / « MU50 Emu Out », les suivantes s'appellent « MU50 Emu 2 » / « MU50 Emu Out 2 », « MU50 Emu 3 »… Le nom est écrit en bas à gauche de la façade (PORT MIDI : …) et mémorisé avec le projet : à la réouverture, chaque MU50 reprend le même port s'il est libre. Une piste MIDI externe peut donc viser l'un ou l'autre.
- **Resets à l'écran** : un XG System On, GM System On, GS Reset, All Parameter Reset ou DOC On affiche son nom sur l'écran avec une barre qui se remplit (1,6 s), pour voir que le message est bien arrivé.

## Listes de noms au clic (0.26.1)

- Un clic sur une valeur qui est un nom (type de reverb, de chorus, de variation...) ouvre de nouveau la liste à choisir. Le champ de saisie au clavier reste pour les longues listes de nombres, de notes (C3, F#-1) et de pan (L63, C, R12).

## Quick SysEx, boutons centrés (0.26.0)

- **Quick SysEx**, en bas à gauche du MIXEUR : un petit écran avec un modèle de SysEx où `xx` est la valeur d'un slider (0 à 127). Clic sur l'écran pour taper le modèle (en hexa, espaces ou virgules), par exemple `F0 43 10 4C 08 00 0B xx F7` (volume de la partie 1, le modèle par défaut). Chaque mouvement du slider envoie le SysEx au MU50 ; le moniteur le montre, et MIDI OUT le recopie si le bouton est allumé.
- Le modèle doit commencer par F0, finir par F7 et contenir au moins un xx ; sinon l'écran affiche « modèle invalide » et le slider se désactive. Il est mémorisé avec le projet.
- Les boutons CLAVIER MAITRE, MIXEUR, RPN / NRPN, MONITEUR MIDI et MIDI OUT sont centrés ensemble.

## MIDI OUT : piloter un autre plugin (0.25.0)

- Nouveau bouton **MIDI OUT**, à droite des boutons des volets (éteint par défaut, mémorisé avec le projet). Allumé, tout ce que jouent le clavier maître, le mixeur (molettes comprises) et le volet RPN / NRPN part aussi vers le port MIDI virtuel **« MU50 Emu Out »**.
- Dans Logic, une autre piste peut écouter ce port pour piloter un autre plugin, ou un synthé externe peut le recevoir. Avec un CC122 à 0 (Local Off), nos contrôles ne jouent plus le MU50 mais continuent de sortir : le plugin devient un clavier maître avec contrôleurs.
- Attention : une piste d'instrument armée dans Logic écoute tous les ports d'entrée. Si la piste du MU50 est armée en même temps, elle reçoit ses propres notes une deuxième fois.

## Molettes dans le bon sens (0.24.2)

- Le repère vert des molettes PITCH et MOD montait quand on tirait vers le bas : il suit maintenant le geste, comme les crans. Vers le haut = valeur plus haute.

## Messages de mode 124 à 127 (0.24.1)

- Omni Off (124), Omni On (125), Mono (126) et Poly (127) coupent maintenant les notes en cours, comme le demande la norme MIDI pour tout message de mode. Mono et Poly changent aussi le mode de la partie (comme EDIT > Mono/Poly). Omni On / Off ne changent pas la réception : en XG, chaque partie garde son Rcv CH.

## Local Control (CC122) et quatre faders NRPN batterie (0.24.0)

- **Local Control** : le clavier maître et les volets MIXEUR et RPN / NRPN jouent le MU50 par une « liaison locale », comme le clavier d'un synthé joue son propre générateur de sons. Un CC122 à 0 (Local Off) coupe cette liaison : ce qu'on joue à l'écran ne s'affiche plus que dans le moniteur, et « LOCAL OFF (CC122) » s'allume à côté du titre du clavier. Un CC122 à 127 la rétablit. Les note off passent toujours, pour ne pas laisser de note bloquée.
- Le CC122 peut venir d'un switch du mixeur, ou de Logic. Le vrai MU50, module sans clavier, ignore ce message ; c'est une extension pédagogique.
- Le menu CC des contrôles du mixeur va maintenant jusqu'à 127 : les messages de mode 120 à 127 sont nommés, et « CC 122 Local On/Off » est dans la liste courte. Avec un switch : ON envoie 127 (local on), OFF envoie 0 (local off).
- **RPN / NRPN** : la partie batterie a maintenant quatre bandes côte à côte, chacune avec son paramètre, sa note (et le nom de l'instrument GM) et son fader. Par défaut : hauteur et reverb de la caisse claire, niveau de la grosse caisse, pan du charleston fermé. Le canal de la batterie est passé dans la colonne de gauche.

## Molettes de pitch bend et de modulation (0.23.1)

- Dans le volet MIXEUR, à droite : deux molettes crantées côte à côte, comme sur un clavier. On les fait tourner en glissant vers le haut ou le bas.
- **PITCH** envoie le pitch bend (En ll mm, de -8192 à +8191) et revient au centre quand on lâche. **MOD** envoie le CC1 et reste où on la laisse. Alt-clic ou double-clic : retour au centre (pitch) ou à 0 (mod).
- Elles utilisent le canal du mixeur et suivent le pitch bend et le CC1 reçus de Logic.

## Volet RPN / NRPN (0.23.0)

Un quatrième bouton, **RPN / NRPN**, ouvre un volet de faders, un par paramètre. Chaque mouvement envoie la séquence complète sur le canal choisi, et le moniteur MIDI la montre ; les derniers messages envoyés sont aussi rappelés à gauche du volet.

- **RPN** (CC101 / CC100, puis CC6) : PB SENS (ambitus du pitch bend, 0 à 24 demi-tons), FINE (accord fin), COARSE (accord grossier, 40 à 88 = -24 à +24 demi-tons).
- **NRPN de partie** (CC99 = 01, CC98, puis CC6) : VIB RATE, VIB DEPTH, VIB DELAY, CUTOFF, RESO, ATTACK, DECAY, RELEASE. 64 = pas de changement.
- **NRPN de batterie** (CC99 = paramètre, CC98 = note) : son propre canal (10 par défaut), le paramètre (cutoff, résonance, attack, decay, hauteur, hauteur fine, niveau, pan, reverb, chorus, variation), la note de l'instrument avec son nom GM, et un fader.
- **RPN NUL** (allumé par défaut) : termine chaque envoi par CC101 = 127, CC100 = 127, pour qu'un CC6 envoyé plus tard ne modifie plus le paramètre.
- Alt-clic ou double-clic sur un fader : valeur par défaut. Les RPN / NRPN reçus de Logic ou d'un port MIDI déplacent les faders.
- Moteur : l'ambitus du pitch bend réglé par RPN 0 met aussi à jour le réglage PB Pitch de la partie, que l'écran affiche.

## Numéro du contrôleur en décimal, version sur la façade (0.22.2)

- Écran SysEx (ENTER deux fois) sur un réglage qui a un CC : le message reste à gauche (`B0 07 64`) et le numéro du contrôleur en décimal s'affiche à droite (`= CC7`). Pour un Program Change : `= PC` suivi du numéro.
- Le numéro de version est écrit en petit sur la façade, à droite de VENUS AUDIO.

## Mixeur à deux faders verticaux et deux horizontaux, écran SysEx qui montre le CC (0.22.1)

- Le volet MIXEUR a maintenant deux faders horizontaux l'un sous l'autre (HORIZONTAL 1 en CC10 Pan avec le cran au centre, HORIZONTAL 2 en CC1 Modulation) et deux faders verticaux côte à côte (VERTICAL 1 en CC7 Volume, VERTICAL 2 en CC11 Expression). Chacun garde son bouton CC pour choisir le contrôleur.
- Les deux interrupteurs sont empilés pour laisser la place. Le volet est un peu plus haut.
- Écran SysEx (ENTER deux fois) : quand le réglage existe aussi en Control Change ou Program Change (Volume CC7, Pan CC10, Expression CC11, Reverb CC91, Chorus CC93, Variation CC94, Bank CC32, Program, Cutoff CC74, Resonance CC71, Attack CC73, Release CC72, Portamento CC65 / CC5), l'écran n'affiche plus que ce message de canal. Le SysEx n'est affiché que pour les réglages qui n'existent qu'en SysEx.
- Clavier maître : la rangée HOLD / POLY ne déborde plus en bas du volet.

## AC2, et le CC équivalent sur l'écran SysEx (0.22.0)

- Deuxième contrôleur assignable AC2, comme sur le MU50 : CC 17 par défaut. Réglage dans EDIT > AC2, ou par SysEx XG 08 nn 60 (numéro de CC) et 08 nn 61 à 66 (hauteur, filtre, volume, vibrato, wah, trémolo).
- 2 x ENTER (écran SysEx) : comme le vrai MU50, l'écran montre le message XG. En plus (ajout pédagogique), quand le réglage a un équivalent en message de canal, il est affiché après « CC: ». Par exemple, Volume 100 sur la part 1 donne `F0 43 10 4C 08 00 0B 64 F7 CC:B0 07 64`. Cela vaut pour Volume, Pan, Reverb, Chorus, Variation, Bank et Program, et en EDIT pour Cutoff, Resonance, Attack, Release, PortaSw et PortaTm.

## Volet MIXEUR (0.21.0)

- Troisième bouton « MIXEUR », entre CLAVIER MAITRE et MONITEUR MIDI. Il ouvre une rangée de contrôles, avec leur canal MIDI et, sur chacun, un bouton de numéro de CC :
  - HORIZONTAL (CC 10 Pan par défaut), avec un cran au centre (64) ;
  - VERTICAL (CC 7 Volume) ;
  - ROTATIF 1 et 2 (CC 91 Reverb et CC 93 Chorus) ;
  - SWITCH 1 et 2 (CC 64 Sustain et CC 65 Portamento), qui envoient 127 ou 0.
- Alt-clic ou double-clic : retour à la valeur par défaut. Le bouton CC propose les contrôleurs courants, et tous les CC de 0 à 119 dans un sous-menu. Les contrôles suivent leur CC quand il arrive de l'extérieur sur leur canal.
- Le clavier maître redevient compact : le curseur CONTROLEUR est retiré (pour tester l'AC1, mets un contrôle du mixeur sur le CC 16).

## AC1 audible tout de suite, curseur de contrôleur (0.19.3)

- Changer une profondeur d'aftertouch, d'AC1 ou de molette (EDIT > AftTouch, EDIT > AC1, MW FMod/AMod) s'entend maintenant tout de suite si le contrôleur est déjà levé. Avant, il fallait rebouger le contrôleur.
- Le clavier maître a un curseur CONTROLEUR : il envoie le CC choisi (CC 16 par défaut, c'est-à-dire l'AC1 du MU50 ; aussi modulation, souffle, CC 11...). Il suit aussi ce CC quand il arrive de l'extérieur.

## Saisie au clavier réparée, barres de l'écran réglables (0.19.2)

- Le champ de saisie s'ouvre maintenant dans une petite fenêtre au-dessus de l'écran, qui prend le clavier. Dans Logic, les touches tapées allaient avant à Logic (les chiffres changeaient de Screenset) au lieu d'aller dans le champ.
- En EDIT, pour un paramètre de part (Cutoff, CAT Ptch...), les 16 barres à gauche de l'écran se règlent à la souris, comme des faders. On clique sur une barre et on la monte ou la descend, ou on glisse sur plusieurs barres. La part cliquée devient la part choisie.

## Le clavier maître suit le MIDI reçu (0.19.1)

- Quand on joue sur un clavier externe (par Logic ou par un port MIDI), les touches du clavier maître s'allument, le curseur d'aftertouch suit la pression reçue, et le petit écran liste les messages avec leur source (LOG, PORT ou CLAV).
- Toutes les notes reçues s'allument, quel que soit leur canal, si elles sont dans les trois octaves affichées.

## Clavier maître (0.19.0)

- Nouveau bouton « CLAVIER MAITRE » à côté de « MONITEUR MIDI » : il ouvre sous la façade un clavier de trois octaves, dans le même boîtier.
- Réglages : canal MIDI, octave (- / +), vélocité, et un curseur d'aftertouch. POLY éteint, le curseur envoie de l'aftertouch de canal (Dn). POLY allumé, il envoie de l'aftertouch polyphonique (An) pour chaque note tenue.
- HOLD : un clic tient la note, un second clic la relâche. On peut ainsi tenir un accord et bouger l'aftertouch.
- Un petit écran à droite montre les messages envoyés par le clavier. Ils apparaissent aussi dans le moniteur MIDI, avec la source « Clavier » (CLAV).

## Contrôleur assignable AC1 (0.18.0)

- Comme sur le vrai MU50, chaque part a un contrôleur assignable AC1 : un numéro de CC (CC 16 par défaut, de 0 à 95), et ce qu'il commande : hauteur, filtre, volume, vibrato (PMod), wah (FMod) et trémolo (AMod).
- Réglage dans EDIT > AC1, ou par SysEx XG : 08 nn 59 pour le numéro de CC, 08 nn 5A à 5F pour les profondeurs.
- Exemple pour un contrôleur à souffle (CC 2) sur la part 1 : `F0 43 10 4C 08 00 59 02 F7`, puis par exemple `F0 43 10 4C 08 00 5B 60 F7` pour qu'il ouvre le filtre.

## Correction : mode « F# » (0.17.3)

- Un champ de saisie resté ouvert pouvait envoyer sa valeur à un autre écran, par exemple MODE, et y mettre un mode inexistant (affiché « F# »). Le champ se ferme maintenant dès qu'on touche un autre bouton ou qu'on clique ailleurs. Une valeur tapée n'est appliquée que si l'écran n'a pas changé, et le mode reste toujours entre XG et PERFORM.

## Saisie des valeurs au clavier (0.17.2)

- Pour une valeur à longue liste (0-127, notes, -64..+63...), un clic sur le texte de l'écran ouvre un champ : tape la valeur puis Entrée. Echap annule.
- On tape la valeur comme elle s'affiche (100, +12, C3, L63...). Un nombre qui n'existe pas prend la valeur la plus proche.
- Un clic droit sur l'écran affiche toujours la liste complète. Les listes courtes (menus, modes) s'ouvrent comme avant.

## Aftertouch complet et réglable à la façade (0.17.1)

- Nouvelle page EDIT > AftTouch : pour chaque part, ce que l'aftertouch de canal (CAT) et polyphonique (PAT) commande : hauteur (Ptch), filtre (Filt), volume (Amp), vibrato (PMod), wah (FMod) et trémolo (AMod). Les mêmes réglages passent aussi par SysEx XG (08 nn 4D à 58).
- Le wah et le trémolo répondent maintenant à l'aftertouch et à la molette (MW FMod, nouveau MW AMod). Le volume par aftertouch polyphonique (PAT Amp) agit note par note.

## Fenêtre redimensionnable (0.17.0)

- Le coin en bas à droite de la fenêtre agrandit ou réduit tout le plugin, de 50 % à 150 %, en gardant les proportions.
- La taille choisie est gardée avec le projet Logic.

## Bouton du moniteur centré (0.16.1)

- Le bouton « MONITEUR MIDI » est centré sous la façade. C'est une touche à LED comme les filtres : la LED verte est allumée quand le moniteur est ouvert.

## Moniteur MIDI complet, avec filtres (0.16.0)

- Le moniteur affiche maintenant tout le MIDI reçu, pas seulement les SysEx : notes, CC (avec leur nom), Program Change, Pitch Bend, aftertouch, SysEx (avec leur explication XG/GM) et messages système.
- Chaque ligne donne le temps (en secondes), la source (LOG = piste Logic, PORT = port MIDI, FAC = boutons de la façade), le type, le canal, les données lisibles et les octets en hexadécimal.
- Filtres comme dans Logic : par type (Notes, CC, Prog, Pitch, AT, SysEx, Autres), par source, et par canal (menu « Canal »). « Tout » remet tous les filtres. Pour ne voir que les SysEx, il suffit d'éteindre les autres types.
- Pause fige l'affichage sans perdre de messages ; la molette fait défiler les 2000 derniers messages.
- Un clic sur une ligne la sélectionne : « Copier » copie ses octets. Sans sélection, « Copier » copie toutes les lignes affichées.
- En bas : le nombre de messages affichés et un compteur par type.

## Moniteur à la teinte exacte du MU50 (0.15.2)

- L'alu brossé du moniteur a le même éclairage que la façade : le reflet en haut et l'ombre en bas gardent la même taille en pixels, au lieu de s'étirer sur la hauteur du moniteur (qui le rendait plus clair).
- Les écrans du moniteur utilisent la même police que l'écran du MU50 (monospace grasse).

## Moniteur MIDI réparé et habillé, messages de mode (0.15.1)

- Le texte du moniteur MIDI s'affiche de nouveau (il était devenu transparent en 0.14.0).
- Le moniteur est habillé comme un second module sous le MU50 : même alu brossé, même chanfrein, vis aux coins, textes gravés et boutons du MU50.
- D'après les données MIDI du MU50 : **GM System On** repasse en mode XG (sauf en mode C/M, où il est ignoré), et **Disk Orchestra On** (`F0 43 73 01 14 F7`) passe en mode DOC.
- La table des sons propre au mode DOC n'est publiée nulle part en ligne : en DOC, les programmes jouent toujours les sons GM.

## DumpOut et morceau de démo (0.15.0)

- **UTIL > DumpOut** (ENTER) : tous les réglages (System, effets, les 16 parties, et les notes de Drum Setup modifiées) partent en **Bulk Dump XG** :
  - sur la sortie MIDI virtuelle **MU50 Emu Out** : dans Logic, une piste MIDI dont l'entrée est « MU50 Emu Out » peut les enregistrer ;
  - et dans un fichier `.syx` du dossier `Documents/MU50 Dumps`.
  Renvoyer ce dump au plugin (ou à un vrai MU50) remet tout en place.
- **UTIL > Demo** (ENTER) : un morceau XG de 45 secondes, composé pour Venus Audio. Les parties entrent une à une (piano, cordes, basse et batterie, flûte avec écho, piano électrique avec chorus, cuivres), avec un balayage de filtre (CC74) et des textes et un dessin envoyés à l'écran par SysEx. N'importe quel bouton l'arrête, et le module revient aux réglages XG de départ.

## Pédales, aftertouch, moniteur aux couleurs du MU50 (0.14.0)

- **Sostenuto** (CC66) : les notes tenues au moment où on appuie restent jusqu'au relâchement. **Soft** (CC67) : notes plus douces.
- **Portamento Control** (CC84) : la note suivante glisse depuis la note indiquée, même si le portamento est coupé.
- **Aftertouch** canal et polyphonique, avec les réglages XG de la partie (`08 pp 4D…52` et `53…58`) : hauteur, filtre, volume (canal seulement) et vibrato. Comme sur le MU50, par défaut l'aftertouch ne change rien tant qu'on n'a pas réglé ces profondeurs.
- Façade : le logo **MU50** en lettres pleines noires, les aides « MAJ + CLIC PART = ALL » et « 2 x ENTER = SYSEX » écrites comme « TECHNOLOGY COLLEGE EDITION ».
- **Moniteur MIDI** : même alu brossé que le boîtier, écrans dans le style de l'écran du MU50.

## Boîtier en relief (0.13.1)

- Le boîtier a un chanfrein éclairé en haut et dans l'ombre en bas, et un léger reflet : il ne fait plus « à plat ».
- Le logo MU50 ne touche plus le cadre noir de l'écran.

## Mode PERFORM (0.13.0)

MODE > PERFORM transforme le MU50 en instrument à 4 parties jouées depuis **un seul canal MIDI**, pour superposer des sons ou partager le clavier (pas de partie batterie dans ce mode).

- **256 performances** : 128 **Pre** (les nôtres : Pno&Str, BassPno, VelSwtch, StrQuart, Orchestr…, les suivantes sont vides) et 128 **Int**, la mémoire interne.
- **PLAY, All Part** : **PfmBank** (Pre / Int) et **PfmNo.** choisissent la performance (son nom s'affiche), **Rcv CH** choisit le canal des 4 parties (1 à 16, ou all), puis M.Volume, retours d'effets et Transpose.
- **PLAY, une partie** (PART − / + entre 1 et 4) : Rcv CH dit si la partie joue (on / off), puis banque, programme, volume, pan, envois, NoteShift.
- **EDIT** : **Common** pour le nom (8 lettres, une par une avec VALUE), les réglages de la partie (Filter, EG, Vibrato, Others : limites de notes et de vélocité pour les splits), puis **Copy** (d'une performance Pre ou Int vers une Int) et **Store** (la performance en cours vers une Int). ENTER lance Copy ou Store.
- **EFFECT** : les effets de la performance.
- La mémoire Int est gardée dans un fichier commun à tous les projets, comme la mémoire du vrai MU50 : `~/Library/Application Support/Venus Audio/MU50/Performances.xml`. La performance en cours est aussi sauvée avec le projet.

## Modes TG300B, C/M et DOC (0.12.0)

Le bouton MODE change maintenant vraiment la façon de jouer, comme sur le MU50 :

- **XG** : comme avant (banques XG, batterie sur la partie 10).
- **TG300B** (compatible GS) : le Bank Select MSB choisit la variation GS ; s'il n'existe pas dans la SoundFont, on entend le son de base (bank 0). Le LSB est ignoré. Sur la partie 10, le programme choisit le kit GS. Les SysEx GS les plus courants sont reçus : volume et transposition générale, types et niveaux de reverb et de chorus, et pour chaque partie programme, canal, mono/poly, « use for rhythm part », transposition, niveau, pan, envois.
- **C/M** (morceaux pour MT-32 / CM-64) : banque fixe, les numéros de programme MT-32 sont joués avec le son GM le plus proche, la partie 1 ne reçoit rien, la partie 10 joue le kit CM-64 (ou le Standard Kit si la SoundFont ne l'a pas).
- **DOC** (Disk Orchestra) : banque fixe, batterie sur la partie 15, la partie 10 est une partie normale.
- Dans ces trois modes, Part Mode propose DrumS1 et DrumS2 mais plus « Drum », comme sur le MU50.
- Un **XG System On** reçu d'un morceau repasse en mode XG, un **GS Reset** passe en mode TG300B.
- **UTIL > Init** propose aussi **C/M Init** et **DOC Init**.

## Réglages détaillés des effets (0.11.0)

- **EFFECT > Reverb, Chorus, Variatn** : après le type, le retour et le pan, on trouve maintenant les paramètres propres au type choisi, comme sur le MU50 :
  - Reverb (Hall, Room, Stage, Plate, White Room, Tunnel, Basement) : RevTime, Diffusn, InitDly, HPF, LPF.
  - Chorus, Celeste, Flanger, Symphonic : LFOFreq, LFODpth, FB Level, DlyOfst.
  - Variation : les délais (Lch, Rch, Cch, LchDly…), les retours (FB Level), Drive et OutLevel des distorsions, les gains de l'EQ, la fréquence et la profondeur des Rotary, Tremolo, AutoPan, Phaser et AutoWah, et Dry/Wet.
- Changer de type recharge les valeurs par défaut de ce type, comme sur l'appareil.
- Les messages XG correspondants (`02 01 02…`, `02 01 22…`, `02 01 42…`, les paramètres 1 à 10 de la Variation sur deux octets) sont reçus, et tout est sauvé avec le projet.

## UTIL complet, Bulk Dump, textes à l'écran (0.10.0)

- **UTIL > System** : en plus de M.Tune et DevNo :
  - **MuteLock** : off, un GM/XG System On reçu efface les mutes ; on, il les garde.
  - **RcvGMExc** : recevoir ou non GM On, XG System On et GS Reset.
  - **RcvSysEx** : recevoir ou non les autres SysEx.
  - **RcvBnkSl** : recevoir ou non les Bank Select.
  - **Contrast** (1 à 8) : le contraste de l'écran.
  Les réglages faits sur la façade passent toujours, même avec la réception coupée. Tout est sauvé avec le projet.
- **UTIL > Init** : choisis avec VALUE ce qu'on initialise, puis ENTER : XG Init, GM Init, DrumInit (Drum Setup seulement) ou FactSet (réglages d'usine, y compris ceux de System).
- **Bulk Dump XG** reçus (`F0 43 0n 4C …`) : un bloc entier de réglages d'un coup, avec vérification de la somme de contrôle.
- **Drum Setup Reset** (`00 00 7D`) et **Master Volume universel** (`F0 7F 7F 04 01 …`).
- **Textes et dessins à l'écran** : les messages XG Display Letter (`06 00 00`, 32 caractères) et Display Bitmap (`07 00 00`, 16 × 16 points) envoyés par un morceau s'affichent quelques secondes sur la page Play, ou jusqu'au prochain bouton.

## Limites, vélocité, portamento, charleston (0.9.0)

- **Note Limit Low / High** et **Velocity Limit Low / High** (EDIT > Others) : la partie ne joue que les notes et vélocités dans ces limites. Pratique pour faire un split clavier avec deux parties sur le même canal.
- **VelDepth / VelOfst** : sensibilité à la vélocité (64 = normal). Avec un offset bas, des notes douces peuvent ne plus sonner, comme sur le vrai.
- **Portamento** : PortaSw et PortaTm (ou CC 65 et CC 5). La note glisse depuis la précédente, jusqu'à environ 2,5 s.
- **Drum Setup AltGroup** : un instrument coupe les autres du même groupe (c'est lui qui décide, plus la banque : AltGroup off laisse sonner). Par défaut, comme dans les kits XG : charlestons fermé, pédale et ouvert (groupe 1), sifflets, guiros, cuicas, triangles.
- **KeyAssgn single** : une nouvelle frappe sur la même note coupe la précédente.
- La hauteur réglée dans le Drum Setup et le portamento restent justes quand on bouge le pitch bend.

## Filtre, enveloppe, vibrato, molette (0.8.0)

Les réglages EDIT qui étaient seulement affichés agissent maintenant sur le son :

- **Filter** : Cutoff (0 = très sombre, 127 = ouvert) et Resonance. Aussi par CC 74 (brillance) et CC 71.
- **EG** : Attack, Decay, Release (temps divisés ou multipliés, jusqu'à ×15). Aussi par CC 73 et CC 72.
- **Vibrato** : Rate, Depth, Delay.
- **Molette de modulation** (CC 1) : vibrato, avec la profondeur réglée par MW PMod (Others).
- **NRPN XG** : vibrato, filtre et enveloppe de la partie (MSB 01), et réglages de batterie note par note (MSB 14 à 1F, LSB = note), envoyés avec Data Entry (CC 6).
- **Drum Setup** : Cutoff, Resonance, Attack et Decay1 de chaque instrument s'entendent aussi.

Les notes déjà jouées suivent le filtre, le vibrato et la molette ; l'enveloppe s'applique aux notes suivantes. Les échelles sont réglées à l'oreille, pas copiées de Yamaha.

## Plus près du vrai MU50 (0.7.2)

Corrections faites d'après le mode d'emploi :

- **VarSend** : quand la Variation est en insertion (VarConn = Ins), VarSend vaut **off / on** et choisit la partie qui passe dans l'effet (SysEx `02 01 5B`). En Sys, c'est toujours 0 à 127. Même chose pour VarSend du Drum Setup.
- **MODE** : VALUE (ou SELECT) change de mode tout de suite, comme sur le vrai ; EXIT ressort. Un changement de mode réinitialise l'appareil.
- **Drum Setup** : PART − / + choisit la note, et l'écran affiche à gauche la note et le **nom de l'instrument** (lu dans la banque). La liste au clic sur Note nomme aussi chaque instrument.
- **Variation NO EFFECT en insertion** : la partie insérée devient muette, comme sur le vrai.
- **Dry Level** n'agit qu'en connexion Sys.

## Façade plus claire (0.7.1)

Le métal brossé de la façade est plus clair (gris alu moyen depuis la 0.7.4), avec « Technology College Edition » sous Venus Audio, pour que le MU50 se détache bien sur le fond noir de Logic.

## Drum Setup : régler chaque instrument de batterie (0.7.0)

Sur une partie en mode batterie (la 10 par défaut), **EDIT** propose une rubrique de plus, **DrumSetup**, comme sur le vrai MU50. On y règle une note du kit à la fois (grosse caisse, caisse claire, charleston…) :

- **Note** : l'instrument réglé. Choisis-le avec PART − / +, ou **joue la note** sur la partie : elle est choisie toute seule. La note et le nom de l'instrument restent affichés à gauche de l'écran.
- **PtchCrs / PtchFine** : accord en demi-tons et en centièmes (réaccorder une grosse caisse ou une caisse claire).
- **Level**, **Pan** (Rnd = aléatoire à chaque coup ; C = placement d'origine du kit), **RevSend**, **ChoSend**, **VarSend** : niveau, place stéréo et envois d'effets propres à cette note.
- **RcvNtOn / RcvNtOff** : la note répond ou non au note on / note off. Par défaut, comme en XG, les batteries ignorent le note off et sonnent jusqu'au bout.
- **Cutoff, Resonanc, Attack, Decay1** : filtre et enveloppe de l'instrument (depuis la 0.8.0).
- **AltGroup, KeyAssgn** : groupes d'exclusion (charleston) et frappe simple ou multiple (depuis la 0.9.0).
- **Decay2** : affiché et envoyé en SysEx, pas encore entendu.

Les messages sont des SysEx `F0 43 10 4C 3n rr ll vv F7` : n = 0 (Drum Setup 1, modes Drum et DrumS1) ou 1 (DrumS2), rr = numéro de la note, ll = paramètre. Le double ENTER les montre comme partout ailleurs. Ces réglages sont sauvés avec le projet.

## Listes au clic, jack branché, marche/arrêt (0.6.1)

- **Clic sur le texte de l'écran** : une liste s'ouvre avec tout ce qu'on peut choisir à cet endroit. Sur BANK ou PGM# : tous les sons de la banque avec leur numéro et leur nom, et les autres banques dans « Choisir une banque » (kits pour une partie batterie). Sur les autres paramètres : toutes les valeurs. Dans les menus EDIT / EFFECT / UTIL / MODE : les rubriques. Chaque choix envoie le même SysEx que les boutons.
- **Prise INPUT** : la fiche apparaît dès qu'une source est choisie dans le menu Side Chain de Logic, même à l'arrêt.
- **POWER/VOL** : un clic (sans tourner) allume ou éteint le MU50. Éteint : écran noir, plus de son, MIDI ignoré, boutons inactifs. Les réglages sont gardés, et l'état allumé/éteint est sauvé avec le projet.

## Entrée INPUT, Alt-clic, badges GM/XG (0.6.0)

- **Entrée INPUT** : comme sur le vrai MU50, un son extérieur peut entrer par la prise INPUT et se mélanger à la sortie. Dans Logic, en haut de la fenêtre du plugin, menu **Side Chain** : choisis une piste audio ou un bus. La molette INPUT règle son volume, POWER/VOL agit sur l'ensemble. Une fiche jack apparaît dans la prise quand du son arrive.
- **Alt + clic** (Option + clic) remet la valeur par défaut : icônes de l'écran, molettes INPUT et POWER/VOL. Le double-clic marche aussi sur les icônes.
- Badges « GM » et « XG » sur la façade (dessinés par nous, pas les logos officiels).

## Banque XG (0.5.3)

- Si le dossier contient une banque dont le nom contient « XG » (par exemple XG_Sound_Set.sf2), le plugin la choisit en priorité. Sinon, il prend la première banque par ordre alphabétique.
- Avec une banque XG : variations XG par la banque LSB, voix SFX en banque MSB 64, kits XG en MSB 127 et kits SFX en MSB 126. Si un kit manque, le plugin essaie les kits GS (banque 128), puis le Standard Kit.
- Les banques de sons ne sont jamais mises dans le dépôt GitHub.

## Nom « MU50 » et clavier (0.5.2)

- Le plugin s'appelle maintenant « MU50 » dans Logic (sous « Venus Audio »). L'entrée MIDI virtuelle garde son nom « MU50 Emu ».
- Le plugin ne prend plus jamais le clavier : Entrée, Espace, etc. restent à Logic.

## Sauvegarde et réglages à la souris (0.5.1)

- **Sauvegarde** : Logic garde tout l'état du MU50 avec le projet (parties, voix, volumes, effets, mode, numéro d'appareil, volume de sortie). À la réouverture, le module est remis exactement comme avant. L'état est rangé sous forme de SysEx XG, comme un « setup » qu'on enverrait au vrai MU50.
- **Icônes de l'écran** : clic sur une icône du bas de l'écran (VOL, EXP, PAN, REV, CHO, VAR, KEY, PART, MIDI, BANK/PGM#) puis glisser vers le haut ou le bas pour changer la valeur, ou utiliser la molette de la souris. Un petit geste suffit pour aller du minimum au maximum ; Maj + glisser = réglage fin ; double-clic = valeur par défaut. L'écran affiche le paramètre pendant le réglage, et le SysEx correspondant passe comme avec les boutons.

## Étape 5 : les effets s'entendent

- **Reverb** : Hall1/2, Room1/2/3, Stage1/2, Plate, White Room, Tunnel, Basement. Envoi par partie (RevSend, CC91), retour (RevRtn) et pan.
- **Chorus** : Chorus1/2/3, Celeste1/2/3, Flanger1/2. Envoi par partie (ChoSend, CC93), retour, pan, envoi vers la reverb.
- **Variation** : en effet système (VarConn = Sys, envoi VarSend/CC94) ou en insertion sur une partie (VarConn = Ins, VarPart). Reverbs, delays, echo, cross delay, karaoké, chorus, celeste, flanger, symphonic, rotary, tremolo, auto pan, phaser, distortion, overdrive, amp simulator, auto wah. Les EQ laissent passer le son tel quel.
- Ce sont des imitations : chaque type sonne comme ce qu'il annonce, sans copier les algorithmes Yamaha.

## Étape 4 : les menus EDIT, EFFECT, UTIL et MODE

- **EDIT** : menu de la partie choisie : Filter (Cutoff, Resonanc), EG (Attack, Decay, Release, EG de hauteur), Vibrato (VibRate, VibDepth, VibDelay), Others (Detune, PartMode, Mono/Pol, ElemRsv, VelDepth, VelOfst, NoteLmtL/H, PortaSw, PortaTm, VelLmtL/H, DryLevel, PB Pitch, MW PMod, MW FMod). À gauche de l'écran, une barre par partie montre la valeur du paramètre pour les 16 parties.
- **EFFECT** : Reverb (type, retour, pan), Chorus (type, retour, pan, envoi vers la reverb), Variation (type, connexion Ins/Sys, partie, retour, pan, envois). PART – / + passe d'un effet à l'autre.
- **UTIL** : System (M.Tune, DevNo.), Init (Init All, confirmé par ENTER), DumpOut et Demo (pas émulés).
- **MODE** : XG, TG300B, C/M, DOC ; ENTER valide et réinitialise le module. PERFORM n'est pas émulé.
- Dans un menu : SELECT ou VALUE choisit, ENTER ouvre, EXIT revient. Dans les paramètres : double-clic sur ENTER montre le SysEx, comme en PLAY.
- Filtre, enveloppe, vibrato et portamento sont mémorisés et affichés, mais ne changent pas encore le son. Detune, M.Tune et PB Pitch agissent.

## Étape 3 : la façade et le mode PLAY

La fenêtre montre la façade du MU50 : écran LCD, boutons, bouton de volume POWER/VOL.

- **PART – / +** : choisir la partie (1 à 16). Maj + clic sur un bouton PART = les deux boutons ensemble (All Part). EXIT bascule aussi en All Part.
- **SELECT ◀ / ▶** : choisir le paramètre : Rcv CH, BANK, PGM#, Volume, Expresn, Pan, RevSend, ChoSend, VarSend, NoteSft. En All Part : DevNo., M.Volum, RevRtn, ChoRtn, VarRtn, Trans.
- **VALUE – / +** : changer la valeur (maintenir appuyé pour défiler, de plus en plus vite).
- **MUTE/SOLO** : chaque appui fait muet → solo → normal pour la partie choisie.
- **Double-clic sur ENTER** : affiche le message MIDI du paramètre (SysEx XG, ou control change pour l'expression). VALUE, les icônes et la liste au clic changent encore la valeur, et le message suit en direct. EXIT revient. Le bouton « Copier » met ce message dans le presse-papiers.
- Chaque réglage fait sur la façade passe par le même message SysEx que celui affiché : la façade et les SysEx externes suivent exactement le même chemin.
- Le moniteur MIDI, sous la façade, est replié au départ : clic sur « ▸ Moniteur MIDI » pour l'ouvrir.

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
