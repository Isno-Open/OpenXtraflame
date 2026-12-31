# Carte des registres Micronova du module Extraflame Black Label

Les adresses que le module Wi-Fi officiel d'Extraflame (Black Label T009_3, firmware v1.8 de décembre 2022) lit et écrit sur le bus Micronova, pour **chacun des 12 types de poêle** qu'il connaît. Elles sont lues telles quelles dans sa table `Addrs_dyn` ; seules les lignes marquées « vérifié » ont été contrôlées sur un poêle réel (Teodora Evo, famille ventilée ; Terry Plus, famille canalisée).

Ce document ne contient que des faits d'interopérabilité : adresses et noms de registres. Ni binaire, ni code décompilé, ni donnée propre à un poêle ou à un compte.

Les tableaux par type (bornes, constantes, registres EEPROM et RAM) sont engendrés depuis les fichiers `stoves/<id>.json`, un par type, d'où le firmware tire aussi sa table : pour corriger une valeur, corriger le fichier du type, puis lancer `python3 tools/gen_stoves.py --doc`. La CI refuse un tableau qui ne correspond plus aux fichiers.

## Comment la table est rangée dans le firmware

- Un tableau de **102 pointeurs vers les noms** des registres : 82 registres EEPROM (`EEPROM_*`), puis 20 registres RAM (`RAM_*`). Les compteurs `EEPROM_ADDRS_COUNT` et `RAM_ADDRS_COUNT` du firmware donnent ces deux nombres. Il est suivi de **37 noms de constantes** : codes d'alarme et valeurs d'état.
- **12 blocs de 406 octets, un par type de poêle**, chacun fait de quatre tableaux dans le même ordre que les noms :
  1. 82 octets : la **valeur maximale** admise pour chaque registre EEPROM ;
  2. 82 octets : la **valeur minimale** ;
  3. 102 adresses sur 16 bits (`0xFFFF` = ce type n'a pas ce registre, case vide ci-dessous) ;
  4. 37 octets : la valeur de chaque constante pour ce type.
- Le bloc d'un type se trouve par **cinq tables de 12 pointeurs** (maximums, minimums, adresses EEPROM, adresses RAM, constantes), indexées par le numéro du type, de 0 à 11 : `I_IDRO`, `I_IDRO_2`, `I_VENT` à `I_VENT_5`, `I_CANAL` à `I_CANAL_4`, `I_CALD`. C'est aussi l'ordre des noms `STOVE_TYPE_*` dans le firmware. Le type d'un poêle vient de son code de modèle : voir [MODELES.md](MODELES.md).

Trois recoupements indépendants confirment le décodage. Sur le bloc ventilé, `0x21` (état), `0x01` (ambiance), `0x7F` (puissance) et `0x7D` (consigne) sont exactement les adresses vérifiées sur la Teodora Evo. La température de l'eau (`RAM_TH20_ADDR`) et ses alarmes n'existent que pour la chaudière et les deux hydros. Et dans les 12 blocs, une borne n'est renseignée que là où une adresse existe : puissance de 1 à 5, programmes horaires de 0 à 144 (dizaines de minutes sur 24 h), jours à 0 ou 1.

Lecture : `loc 0x00` pour la RAM, `0x20` pour l'EEPROM ; écriture : `0x80` pour la RAM, `0xA0` pour l'EEPROM. Voir [PROTOCOLE-MICRONOVA.md](PROTOCOLE-MICRONOVA.md).

## Ce qui est vérifié (Teodora Evo, famille ventilée)

| Registre | Adresse | Mesure |
|---|---|---|
| `RAM_STOVE_STATUS_ADDR` | `0x21` | état cohérent avec le poêle |
| `RAM_TAMB_ADDR` | `0x01` | 61 = 30,5 °C |
| `EEPROM_SET_POWER_ADDR` | `0x7F` | 4 quand l'écran affiche 4 |
| `EEPROM_SET_AMB_ADDR` | `0x7D` | 27 quand l'écran affiche 27 |
| `RAM_T_FUMI_ADDR` | `0x02` | octet + 30 = la valeur de `0x5A`, sur toute la montée de 76 à 126 °C (2026-11-26) |
| `RAM_POT_REALE_ADDR` | `0x34` | 12, 11, 9 puis 2 pendant que le poêle redescend de la puissance 4 à sa consigne de 1 : (octet ÷ 4) + 1 |
| `RAM_STATO_GESTITO` | `0xE8` | 16 (`0x10`) au repos comme en marche ; `0xAA` écrit en marche éteint le poêle (état 4 vers 6 en moins de cinq secondes), puis le registre revient à 16 |
| `RAM_ALLARM_ADDR` | `0x33` | 0 sans alarme (`0x40`, l'adresse supposée avant, vaut 205 dans le même état) |
| `RAM_MOD_ADDR` | `0xA5` | 1 en marche |
| `EEPROM_SET_CHRONO1_START_ADDR` | `0x4D` | 17 quand l'écran affiche START PRG1 02:50 (dizaines de minutes) |
| `EEPROM_SET_CHRONO1_STOP_ADDR` | `0x4E` | 23 quand l'écran affiche STOP PRG1 03:50 |
| `EEPROM_SET_CHRONO_ENABLE1_ADDR` | `0xAF` | 0 quand l'écran affiche PRG 1 OFF |

L'allumage par écriture de 1 dans `0x21` fonctionne sur ce poêle : états 1, 2, 3 puis 4 en onze minutes, `0xE8` inchangé. L'extinction par la commande du module d'origine fonctionne aussi : trame `80 E8 AA 12`, poêle en état 4. L'allumage par `0x55` n'a pas été essayé sur ce poêle ; il est vérifié sur la Terry Plus (ci-dessous).

## Ce qui est vérifié (Terry Plus, famille canalisée `I_CANAL_2`)

Poêle de code modèle `001282800-002`, relié par une interface à optocoupleurs (carte `external-opto`). Relevés du 2026-12-12, lecture seule sauf les commandes indiquées.

| Registre | Adresse | Mesure |
|---|---|---|
| `RAM_STOVE_STATUS_ADDR` | `0x21` | état cohérent avec l'écran (0, 2, 3, 4, 6, 8) |
| `RAM_TAMB_ADDR` | `0x01` | 40 = 20 °C, comme l'écran |
| `RAM_ALLARM_ADDR` | `0x33` | 16 (`0x10`, mancata fiamma) quand l'écran affiche l'alarme de perte de flamme ; 144 (`0x90`) tant qu'une porte est ouverte : réservoir de pellets, porte du foyer ou tiroir à cendres, le même code pour les trois ; 0 une fois refermée, la télécommande affichant « CHIUDERE SERBATOIO-PORTA » (2026-12-13) |
| thermocouple de la chambre | `0x5A` | °C sans conversion. « Sonde K courbe en chambre » de la vue éclatée : retiré de son logement poêle éteint, il descend à 28 °C, remis il remonte (76) (2026-12-13). Les ventilateurs des canaux démarrent quand elle dépasse 150 °C (relevé du 2026-12-13, sonde de la chambre corrigée) ; les 115-116 notés avant étaient la sonde des fumées (0x15) au même moment, pas le seuil. Ce n'est pas la température des fumées sur ce poêle, à l'inverse de la Teodora Evo ; le relevé « 59 comme l'écran » est retiré, les premières lignes de l'écran de la télécommande sont abîmées |
| extracteur de fumées, consigne | `0x36` | tr/min = valeur × 10 + 250 : 140 = 1650 en allumage (état 2), exactement « fumées allumage » du menu 55 ; 210 = 2350 en état 3 |
| extracteur de fumées, vitesse mesurée | `0x37` | même formule, suit la consigne à 10 ou 20 tr/min près (de 1660 à 1670, puis de 2360 à 2370) |
| température des fumées | `0x15` | °C sans conversion. Sonde à la sortie vers le conduit, juste après l'extracteur ; poêle froid 25 pour 18,5 °C ambiants ; 89-121 en marche (2026-12-13). Le menu technicien `F1` (décalage de la sonde des fumées) affichait 26 °C quand `0x15` valait 26, poêle froid : comme pour `F2`, la valeur lue inclut déjà le décalage (2026-12-16). Le firmware la lit pour ce type (`t_fumes`), et la chambre dans `t_chamber_k` |
| `RAM_T_FUMI_ADDR` | `0x02` | la même sonde des fumées que `0x15`, stockée en valeur moins 30 : trois balayages complets de la RAM, poêle en marche, donnent `0x02` = 113, 119, 109 pour `0x15` = 143, 146, 139 (2026-12-14). C'est l'adresse que lit le module d'origine ; l'écart observé de 27 à 30 vient des quelques secondes entre les deux lectures |
| `RAM_POT_REALE_ADDR` | `0x34` | 4 en marche à la puissance 2 : (octet ÷ 4) + 1 = 2 |
| `EEPROM_SET_POWER_ADDR` | `0x7F` | 2 quand l'écran affiche 2 |
| `EEPROM_SET_AMB_ADDR` | `0x7D` | 22 quand l'écran affiche 22 |
| `EEPROM_SET_TANG_VEL_ADDR` | `0x44` | un **mode**, pas une vitesse : 1 = COMFORT, 2 = AUTO (la ventilation frontale n'a que ces deux choix sur la télécommande) |
| `EEPROM_SET_CAN1_VEL_ADDR`, `_CAN2_` | `0xAB`, `0xAC` | des **modes** : 0 = OFF, 1 = COMFORT, 2 = AUTO, comme les trois choix de la télécommande pour chaque canal |
| `EEPROM_SET_CAN1_TEMP_ADDR`, `_CAN2_` | `0x80`, `0x81` | 37 et 37 : des **consignes**, pas des mesures ; les entrées Z1 et Z2 (sonde NTC 10k ou contact) sont pontées d'usine, la canalisation est alors toujours demandée. La télécommande n'offre la consigne d'un canal que si une sonde est branchée sur son entrée, de 7 à 37 (butées aux deux bouts). Écriture vérifiée : `A0 80 1C 3C`, réponse `3C 1C`, la télécommande affiche 28 ; remise à 25 par `A0 80 19 39`. La télécommande écrit aussi des copies en `0x97` et `0x9A`, et le poêle recopie de lui-même `0x80` en `0x97` (2026-12-31) |
| sonde de la canalisation 1 (entrée Z1) | `0x18` (RAM) | °C = octet ÷ 2 : 38 avec la sonde à l'air de la pièce, 62 dans une bouillotte, puis 44 en refroidissant. Entrée pontée : 251, hors échelle (2026-12-31) |
| sonde de la canalisation 2 (entrée Z2) | `0x1A` (RAM) | même échelle ; copie en `0xA8`, mêmes valeurs à une seconde près, non lue par le firmware. Entrée pontée : 223 (2026-12-31). Le firmware tient une lecture au-delà de 199 (99,5 °C) pour « pas de sonde » : ce seuil est un choix, pas une valeur relevée. Aucun drapeau de sonde présente n'a été trouvé en EEPROM |
| `EEPROM_SET_CHRONO_ENABLE1_ADDR` à `4` | `0xAF` à `0xB2` | 0, programmes désactivés comme à l'écran |
| heures des programmes horaires | `0x4D`, `0x4E`... | N × 10 min depuis minuit, de 0 à 143 (23:50), et **144 = OFF** : sur la télécommande, l'heure passe de 23:50 à OFF puis à 00:00. P1 début mis à OFF depuis la télécommande : `0x4D` = 144 (2026-12-16). Même codage dans les programmes des canaux (banque 1, ci-dessous) |
| `COUNTERS_H_TOT` | `0x1EA`, `0x1EB` | 8238 h (banque EEPROM 1, lecture `loc 0x21`) |
| `COUNTERS_STARTS` | `0x1EE`, `0x1EF` | 1935, puis 1936 après une tentative d'allumage |
| horloge du poêle | `0xF8` à `0xFD` | BCD : jour de semaine (1 = lundi), heure, minute, jour, mois, année ; `06 16 48 12 12 26` = samedi 12/12/26 16:48 |
| position du brasero | `0x7D` | comme « POS PUL » du menu état de la télécommande : pendant le nettoyage final, va et vient en continu entre 19 et 88 (environ 1,5 par seconde, un aller-retour toutes les 110 s environ), exactement la plage de POS PUL ; 0 une fois fermé et poêle en marche (2026-12-13, trois nettoyages, le dernier lu toutes les 2-3 s). `0x41` bouge aussi quand le brasero se déplace, mais reste vers 245 fermé comme ouvert : pas la position |
| température de la carte | `0xAD` | °C × 2 : 59 et 58 quand le menu état affiche T.SCHEDA 29,5 puis 29 °C |
| temps de marche de la vis | `0x93` | TON COCLEA du menu état, par pas de 0,025 s : 15, 17, 20, 23, 26 pour 0,375, 0,425, 0,500, 0,575, 0,650 s, exact sur six relevés. C'est aussi l'unité brute du paramètre « vis P1 = 15 » du menu 55 (15 × 0,025 = 0,375 s à la puissance 1). `0x65` et `0x6D` ne le suivent qu'à peu près (2026-12-15) |
| temps depuis l'allumage | `0x9A` | TIM PUL du menu état, par pas de 5 min : 22 = 110 min, 23 = 115 min, 34 = 170 min. Il a dépassé 150 min sans nettoyage du brasero : c'est sans doute le temps écoulé depuis l'allumage (2026-12-15) |
| minuterie du soufflage | `0x99` | TIM SOFFIO, en minutes, de 0 à 14 : le soufflage automatique a lieu toutes les 15 minutes, quand `0x99` revient à 0. Pendant le soufflage, `0x93` descend de 26 à 17 pendant un cycle (2026-12-15) |
| (dérivé) | `0xBC` | `0x99` modulo 5. Ce n'est pas TIM MINU, que la télécommande affiche toujours à 00' (2026-12-15) |
| sorties des ventilateurs des canaux | `0x51`, `0x52` | canal 1 et canal 2 : 18 au niveau 2, 0 à l'arrêt. `0x53` et `0x54` les suivent : 54 en marche, 0 à l'arrêt. Prouvé en activant puis en désactivant CRONO CAN 1, puis CRONO CAN 2 depuis la télécommande : chaque ventilateur s'arrête et repart avec ses registres (2026-12-15) |
| texte du menu de la télécommande | `0xCD` à `0xDA` | la ligne de menu que la télécommande affiche, par exemple « TIM PUL 140' » ou « ASS COCLEA 000 », chiffres stockés en valeur brute de 0 à 9. La carte compose le menu, la télécommande ne fait que l'afficher (2026-12-15). Les valeurs en texte des lignes d'état (« ON », « OFF ») suivent en `0xDB` à `0xDD`. Le tampon peut passer d'une ligne voisine à l'autre : lire le libellé et la valeur ensemble, pas la valeur seule (2026-12-16) |
| minuterie de phase | `0x32` | TIM MINU du menu état, minutes restantes de la phase : 0 en marche (la télécommande affiche 00'), compte à rebours pendant l'allumage (de 15 : la bougie travaille de 15' à 10', ou moins si la flamme prend plus tôt : état 3 dès TIM MINU 9' le 2026-12-18) et pendant le nettoyage final (9, 8... 6 quand la télécommande affiche 06', puis 0 à l'arrêt) (2026-12-16) |
| brasero en position zéro | `0x79` | PUL ZERO du menu état : 1 brasero fermé (ON), 0 dès qu'il s'ouvre (OFF). Pendant le nettoyage final, repasse à 1 à la lecture même où `0x7D` revient à 0 (2026-12-16, lu chaque seconde). `0x0E` revient à 1 au même moment mais prend 2 et 6 pendant le mouvement : pas un simple contact |
| `EEPROM_SET_CHRONO1_POWER_ADDR` à `4` | `0x9E` à `0xA1` | puissance de chaque programme horaire, 1 à 5 sans conversion : P1 réglé à 1 à la télécommande, `0x9E` passe de 3 à 1, les trois autres restent à 3 ; réglé à 2 depuis la page, la télécommande affiche 2 (2026-12-14) |

Codes du menu technicien de la télécommande sur ce poêle (2026-12-14) : `A9` est refusé ; `F1` (décalage de la sonde des fumées), `F2` (décalage de la sonde de la chambre), `F5` (décalage de la sonde de la télécommande) et `55` (paramètres) sont acceptés. Les deux sondes distinctes confirment `0x15` et `0x5A`. Ces menus règlent la combustion : on n'y fait que lire, et les trois décalages se cherchent par le balayage en lecture seule de l'EEPROM. `F2` affichait 182 quand `0x5A` valait 182 : la valeur lue sur le bus inclut déjà le décalage (2026-12-15).

Les adresses à trois chiffres de la table (`0x1EA`...) sont dans la **banque EEPROM 1** : lecture `loc 0x21`, pas `0x20`.

**Historique des alarmes du poêle (2026-12-17) : les 5 dernières, la plus récente d'abord.** Trouvé par deux balayages de l'EEPROM en lecture seule, poêle éteint, puis confirmé sur une Teodora Evo (`I_VENT`). Les codes sont en banque 0 pour les deux types ; la minute, l'heure et le jour du mois sont des octets simples (pas du BCD), dans la même banque que le compteur d'heures du type. Le poêle ne garde ni le mois ni l'année.

| Donnée | Terry Plus (`I_CANAL_2`) | Teodora Evo (`I_VENT`) |
|---|---|---|
| codes | `0xE0` à `0xE4` | `0xE0` à `0xE4` |
| minutes | `0x1C0` à `0x1C4` | `0xC0` à `0xC4` |
| heures | `0x1C5` à `0x1C9` | `0xC5` à `0xC9` |
| jours du mois | `0x1CA` à `0x1CE` | `0xCA` à `0xCE` |

Sur la Terry, les cinq lignes correspondaient à la minute près à l'historique du module (`/api/history/alarms`), à la minute d'écart de l'horloge du poêle près, et l'alarme 16 du 17/12 à 05:05 y est entrée en tête. Sur la Teodora, la ligne la plus récente (32 le 6 à 20:56) correspond à l'alarme vue par Home Assistant à 20:47, son horloge avançant de 10 minutes ; la banque 1 y est vide (`0xFF`). Le firmware prend la banque du compteur d'heures pour chaque type (`al_hist` dans `stove_map.c`) : vérifié sur ces deux types, les autres suivent la même règle sans relevé.

**Paramètres du menu 55 (« Parametri default ») : pas lisibles sur le bus.** Le menu technique de l'écran montre 15 paramètres (vis P1 15, fumées allumage 1650 et P1 1300, ventilation P1 120 V, P5 150 V, extinction 150 V, préchargement 80 s, Var vis 0, Var extracteur 0, canaux Z1 et Z2 : P1 150 V, P5 165 V, extinction 160 V). Aucune de ces valeurs ne se trouve dans les banques EEPROM 0 et 1 ni dans la RAM, lues en entier le 2026-12-12 ; `loc 0x22` ne répond pas. Passer Var vis et Var extracteur de 0 à 2 et 5 depuis l'écran ne change que l'EEPROM `0xEE`, qui ne contient pas les valeurs : 3 au départ, 44, 38, puis 36 une fois les deux remises à 0. Ces paramètres restent sans doute dans le panneau de l'écran ou dans le programme de la carte.

**Programmes horaires des canaux (2026-12-16) : banque EEPROM 1.** Trouvés avec le balayage de la banque 1 (`/api/eeprom1/scan`). Chaque valeur a été changée depuis la télécommande puis relue, sauf celles marquées « par le schéma ». Même structure que le chrono principal : 10 octets par programme (début, fin, 7 jours, puis un octet), heures en N × 10 min avec 144 = OFF, jours 1 = actif, 0 ou 255 = inactif (255 : jour jamais réglé, affiché OFF). Le bloc de CRONO CAN 2 est celui de CAN 1 décalé de `0x30`.

| Programme | Début | Fin | Jours (lun à dim) | Actif |
|---|---|---|---|---|
| CAN 1 P1 | `0x11D` | `0x11E` | `0x11F` à `0x125` | `0x17F` |
| CAN 1 P2 | `0x127` | `0x128` | `0x129` à `0x12F` (par le schéma) | `0x180` |
| CAN 1 P3 | `0x131` | `0x132` | `0x133` à `0x139` (par le schéma) | `0x181` (par le schéma) |
| CAN 1 P4 | `0x13B` | `0x13C` | `0x13D` à `0x143` (par le schéma) | `0x182` (par le schéma) |
| CAN 2 P1 | `0x14D` | `0x14E` | `0x14F` à `0x155` | `0x1AF` |
| CAN 2 P2 | `0x157` | `0x158` | `0x159` à `0x15F` (par le schéma) | `0x1B0` (par le schéma) |
| CAN 2 P3 | `0x161` (par le schéma) | `0x162` (par le schéma) | `0x163` à `0x169` (par le schéma) | `0x1B1` (par le schéma) |
| CAN 2 P4 | `0x16B` (par le schéma) | `0x16C` (par le schéma) | `0x16D` à `0x173` (par le schéma) | `0x1B2` (par le schéma) |

Relevés : CAN 1 P1 de 01:10 à 02:20 le lundi, `0x11D` = 7, `0x11E` = 14, `0x11F` = 1, puis début mis à 01:30 : `0x11D` = 9 ; CAN 1 P2 de 03:10 à 04:20 : 19 et 26 en `0x127`, `0x128` ; CAN 1 P3 de 05:10 à 06:20 : 31 et 38 en `0x131`, `0x132`, puis début mis à OFF : `0x131` = 144 ; CAN 1 P4 de 07:10 à 08:20 : 43 et 50 en `0x13B`, `0x13C` ; CAN 2 P1 de 00:00 à 00:20 le lundi : 0, 2, 1 en `0x14D` à `0x14F` ; CAN 2 P2 de 09:10 à 09:20 : 55 et 56 en `0x157`, `0x158`. Activer puis désactiver CAN 1 P1 fait passer `0x17F` de 0 à 1 puis à 0 ; de même `0x1AF` pour CAN 2 P1 ; activer CAN 1 P2 met `0x180` à 1. Les jours d'un programme ne sont enregistrés qu'une fois réglés : un programme neuf a ses 7 jours à 255.

**La télécommande ne passe pas par ce bus** : une écoute passive de 15 s pendant qu'on entre dans le menu 55 et qu'on le parcourt n'a montré que la réponse au ping d'état (2026-12-15).

**Bougie d'allumage : pas trouvée dans la RAM lue sur le bus (2026-12-16 au 2026-12-18, quatre allumages à froid).** STATO CANDELA du menu état passe de ON à OFF et inversement pendant l'allumage (état 1-2), de TIM MINU 15' à 10' : environ 28 s ON et 11 s OFF, un cycle de 40 s environ. La carte connaît donc l'état de la bougie, puisqu'elle compose ce texte pour la télécommande, mais aucun registre de la RAM `0x00`-`0xBF` essayé ne le suit. Méthode : la télécommande reste sur la ligne STATO CANDELA et on appuie sur OK à chaque changement (la valeur ne se rafraîchit qu'à l'appui), le libellé et la valeur sont lus en `0xCD`-`0xDD`, et les registres candidats sont lus toutes les 1 à 3 s à côté.
- Écartés, valeur figée ou sans lien avec les ON/OFF de la télécommande : `0x08`, `0x17`, `0x31` (secondes de TIM MINU, de 59 à 0), `0x44`, `0x49`, `0x5D` (un seul compte à rebours, de 13 à 0), `0x5E` (compteur, +1 par minute environ), `0x62`, `0x83`, `0x85`.
- `0x84` : écarté le 2026-12-18, OFF à la télécommande avec `0x84` = 1, puis ON avec `0x84` = 0. Il change souvent au passage d'une minute de TIM MINU, et `0x65` (temps de vis) vaut 253-255 quand il est à 1, environ 30 quand il est à 0 : sans doute une phase du chargement des pellets.
- `0x20` (bit `0x80`) et `0x5C` : ils changent au début de l'allumage (208 devient 80, 15 devient 80), mais reviennent vers TIM MINU 12' alors que la bougie continue (2026-12-17). Ils marquent les trois premières minutes de l'allumage, pas la phase bougie comme écrit le 16/12.

Le seul relevé encore possible serait une suite de balayages complets de la RAM pendant toute la phase, appuis OK compris, comparée bit par bit aux ON/OFF : la bougie peut être un seul bit d'un registre qui change aussi pour autre chose. Ce relevé n'est pas fait ; l'état de la bougie n'apporte pas grand-chose à l'utilisateur.

**Commandes, par `RAM_STATO_GESTITO` (`0xE8`), comme le module d'origine :**

| Commande | État du poêle | Résultat |
|---|---|---|
| `80 E8 55 BD` (allumer) | 0, arrêt | le poêle démarre : **premier allumage par `0x55` vérifié** |
| `80 E8 AA 12` (éteindre) | démarrage, 14 s après l'allumage | état 6 (nettoyage final) |
| `80 E8 AA 12` | 8, alarme perte de flamme | trame acquittée (réponse `12 AA`), le poêle **reste en alarme** : l'alarme se lève à l'écran |

**À ne pas faire :** écrire 1 dans `0x21` (méthode communautaire) alors que le poêle est en état 8. Essayé une fois : ventilateurs au maximum, puis alarmes `0x20` (dépression) et `0x04` (extracteur). Sur ce poêle, passer par `0xE8` et contrôler l'état avant d'envoyer une commande.

Sur ce poêle ventilé, `0xDF`, `0xE0` et `0xE2` rendent tous `0x20`, comme leurs voisines `0xE7` et `0xE9` : ce sont des cases sans contenu.

Tout le reste est **lu dans la table, non vérifié**. Une mesure par ligne est bienvenue (issue GitHub avec le modèle, le type détecté et la valeur lue face à l'écran).

## Ce que le module fait des valeurs (lu dans le code)

Relevé en désassemblant le firmware, sans exécution. À confirmer par mesure.

**Conversions avant envoi au cloud :**

| Clé envoyée | Registre | Conversion |
|---|---|---|
| `roomTemp` | `RAM_TAMB` | valeur × 0,5 (°C) |
| `waterTemp` | `RAM_TH20` | valeur × 0,5 |
| `pufferSupTemp`, `pufferInfTemp`, `boilerTemp`, `h2oRitTemp` | `RAM_T_PUFFER_SUP`, `_INF`, `RAM_T_BOILER`, `RAM_T_H20_RIT` | valeur × 0,5 |
| `smokeTemp` | `RAM_T_FUMI` | valeur **+ 30** (°C, entier) |
| `chambTemp` | `RAM_T_CAMERA` | valeur × 4 |
| `machineState` | `RAM_STOVE_STATUS` | valeur brute |
| `power` | `RAM_POT_REALE` | (valeur ÷ 4, partie entière) + 1, seulement quand l'état vaut 4 (marche), sinon 0 |
| `st7Cause` | `RAM_CAUSA_STATO7` | valeur brute, seulement quand l'état vaut 7, sinon 0 |
| `modCause` | `RAM_MOD` | valeur brute |
| `bulbThermostat` | `RAM_BULBO` | 0 si le registre existe et vaut moins que `BULBO_ON_VALUE`, sinon 1 |
| `workingH1` à `workingH5`, `workingHTot`, `ignitions` | compteurs EEPROM | octet `_MSB` × 256 + octet `_LSB` |
| `alarmCode` | `RAM_ALLARM` | valeur brute (voir les codes plus bas) |

**Allumer et éteindre.** Le module n'écrit pas 1 ou 6 dans le registre d'état `0x21`. La commande `machineState` du cloud agit comme une **bascule**, décidée par l'état courant du poêle, et écrit dans `RAM_STATO_GESTITO` (`0xE8`) la valeur rangée sous `RAM_ACCENDI` (`0x55`) ou sous `RAM_SPEGNI` (`0xAA`) : ces deux lignes de la table sont donc des **valeurs de commande**, pas des adresses.

| État courant | Ce que le module écrit |
|---|---|
| 0 (arrêt) ou 6 (nettoyage final) | `0xE8` = `0x55` : allumer |
| 1 à 5, 7, 8 | `0xE8` = `0xAA` : éteindre |
| 9 (alarme d'allumage) | `0xE8` = `0xAA`, puis `0x21` = 0 : c'est le seul acquittement d'alarme du module |
| au-delà de 9 | rien |

La méthode de la communauté (écrire 1 ou 6 dans `0x21`) fonctionne sur la Teodora Evo, mais ce n'est pas celle du module officiel.

**Le firmware suit cette table depuis le 2026-12-13** (`firmware/main/stove_command.c`, éprouvé par `firmware/test/`), avec une différence voulue : la commande est explicite (allumer, éteindre, acquitter) et non une bascule, et **l'allumage est refusé en alarme** (états 8 et 9). Raison : sur une Terry Plus en alarme, écrire 1 dans `0x21` a mis les ventilateurs au maximum ([STOVE-TYPES.md](STOVE-TYPES.md)). L'allumage par `0x55` est confirmé sur cette Terry Plus ; sur la Teodora Evo, il reste à constater.

**Inventaire des écritures.** Dans tout le code, le module n'écrit en RAM que ces deux registres (`0xE8`, et `0x21` remis à 0 depuis l'état 9), et saute l'écriture si la valeur lue est déjà la bonne. Il n'écrit jamais `RAM_SBLOCCO` ni `RAM_RESET_UTENTE`. En EEPROM, il écrit les réglages du tableau ci-dessous, les programmes horaires (heures, consigne, puissance, et un octet 0 ou 1 par jour tiré d'un masque de 7 bits), et l'interrupteur général de programmation quand il existe pour le type.

**Réglages acceptés du cloud**, chacun borné par les minimums et maximums de la table avant écriture en EEPROM :

| Réglage | Registre EEPROM |
|---|---|
| `targetPower` | `SET_POWER` |
| `targetRoomTemp` | `SET_AMB` |
| `targetWaterTemp` | `SET_TEMP` |
| `mainFanSpeed`, `mainFanMode` | `SET_TANG_VEL`, `SET_TANG_ENABLE` |
| `targetCan1Temp`, `targetCan2Temp` | `SET_CAN1_TEMP`, `SET_CAN2_TEMP` |
| `can1FanMode`, `can2FanMode` | `SET_CAN1_VEL`, `SET_CAN2_VEL` |
| `workingMode` | `SET_AUTOMATIC_MODE` |
| `airZoneControl`, `airZoneControlAvail` | `SET_AIR_ZONE_CONTROL`, `_AVAIL` |
| `machineState` | pas un registre EEPROM : voir « Allumer et éteindre » |

## Points ouverts

- **`EEPROM_SET_CHRONO_ENABLE_ADDR`** (interrupteur général de programmation) n'existe que pour `I_IDRO_2` (`0xB8`) et `I_VENT_5` (`0xAE`). Vérifié sur la Teodora Evo (type `I_VENT`) le 2026-11-26 : le menu de programmation de l'afficheur commence à « PRG 1 », sans écran général. La case `0xAE` accepte l'écriture mais le poêle n'en fait rien. OpenXtraflame n'y écrit plus.
- **Tables dynamiques.** Le nom `Addrs_dyn` veut dire « adresses dynamiques » : les 12 blocs du firmware sont des valeurs par défaut, que le module peut corriger en mémoire. Il sait recevoir un texte, en plusieurs morceaux qu'il enregistre et recharge au démarrage, fait d'éléments séparés par des virgules. Chaque élément désigne une case par une lettre et un rang, ou par son nom complet, puis donne sa nouvelle valeur (hexadécimale ou décimale) :

  | Lettre | Ce qui est modifié, pour le type courant |
  |---|---|
  | `E` | l'adresse d'un registre EEPROM |
  | `R` | l'adresse d'un registre RAM |
  | `B` | la valeur d'une constante (code d'alarme, état) |
  | `N`, `X` | la borne minimale, maximale d'un réglage (ou les préfixes `MIN_`, `MAX_` devant le nom) |
  | `I`, `T`, `C` | produit à eau, nombre de tangentiels, nombre de canalisations du modèle |

  Une ligne `model:STOVE_TYPE_…` fixe le type. Ce texte arrive très probablement par le cloud (la fonction `addrsDyn_setPars` est appelée depuis le code MQTT), ce qui permet au fabricant de corriger les adresses d'un poêle sans changer le firmware. Conséquence : sur un module officiel qui a reçu une telle correction, les adresses utilisées peuvent différer de celles de ce document.

  Sur le module de la Teodora Evo dont vient ce firmware, la mémoire non volatile ne contient **aucune** correction enregistrée, et son code de modèle est vide : il travaillait donc avec le bloc `I_VENT` par défaut, tel que publié ici.
- La table des 239 codes de modèle est décodée ([MODELES.md](MODELES.md)), et la vue par modèle est dans [POELES.md](POELES.md).

## Bornes des réglages (EEPROM)

Les valeurs que le module officiel accepte d'écrire, par type. Les programmes horaires 2 à 4 ont les mêmes bornes que le programme 1. Les consignes sont en °C, les heures de début et de fin en dizaines de minutes. Un firmware qui écrit dans ces registres devrait s'y tenir.

<!-- gen_stoves bounds : tableau engendré par tools/gen_stoves.py depuis stoves/*.json, ne pas le modifier à la main -->
| Registre | CALD | CANAL | CANAL_2 | CANAL_3 | CANAL_4 | IDRO | IDRO_2 | VENT | VENT_2 | VENT_3 | VENT_4 | VENT_5 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `SET_POWER` | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 |
| `SET_AMB` | 0 à 0 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 40 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 41 |
| `SET_TEMP` |  |  |  |  |  | 65 à 80 | 65 à 80 |  |  |  |  |  |
| `SET_TANG_ENABLE` |  |  |  |  |  | 0 à 1 | 0 à 1 |  |  |  |  | 0 à 1 |
| `SET_TANG_VEL` | 0 à 0 | 0 à 2 | 0 à 2 | 0 à 2 | 0 à 2 | 7 à 11 | 7 à 11 | 0 à 2 | 0 à 2 | 0 à 2 | 0 à 2 | 7 à 11 |
| `SET_CAN1_VEL` | 0 à 0 | 0 à 3 | 0 à 3 | 0 à 3 | 0 à 3 |  |  |  |  | 0 à 0 |  |  |
| `SET_CAN2_VEL` |  |  | 0 à 3 | 0 à 3 |  |  |  |  |  |  |  |  |
| `SET_CAN1_TEMP` | 0 à 0 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 38 |  |  |  |  | 0 à 0 |  |  |
| `SET_CAN2_TEMP` |  |  | 6 à 38 | 6 à 38 |  |  |  |  |  |  |  |  |
| `SET_CHRONO_ENABLE` |  |  |  |  |  |  | 0 à 1 |  |  |  |  | 0 à 1 |
| `SET_CHRONO_ENABLE1` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO_ENABLE2` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO_ENABLE3` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO_ENABLE4` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO1_START` | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 |
| `SET_CHRONO1_STOP` | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 | 0 à 144 |
| `SET_CHRONO1_DAY1` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO1_DAY2` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO1_DAY3` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO1_DAY4` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO1_DAY5` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO1_DAY6` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO1_DAY7` | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 | 0 à 1 |
| `SET_CHRONO1_TEMP` | 65 à 80 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 38 | 65 à 80 | 65 à 80 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 38 | 6 à 41 |
| `SET_CHRONO1_POWER` | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 | 1 à 5 |  |
| `SET_TIME_DAY` | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 | 1 à 7 |
| `SET_TIME_HOURS` | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 |
| `SET_TIME_MINUTES` | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 |
| `SET_TIME_DATE` | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 |
| `SET_TIME_MONTH` | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 |
| `SET_TIME_YEAR` | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 | 0 à 255 |
| `SET_CHECKPELLET_ENABLED` |  |  |  | 0 à 1 | 0 à 1 |  |  |  | 0 à 1 |  |  |  |
<!-- /gen_stoves bounds -->

Pour la famille ventilée de base, la consigne d'ambiance va donc de 6 à 38 °C et la puissance de 1 à 5. Les registres de l'horloge (heures, minutes, date, mois, année) n'ont pas de borne dans la table (0 à 255).

## Codes d'alarme et valeurs d'état

Les 37 constantes du firmware, avec leur valeur par type (hexadécimal, `00` = sans objet pour ce type). Les noms sont ceux d'Extraflame, en italien. Les codes d'alarme sont ceux qu'on lit dans `RAM_ALLARM_ADDR` (`0x33`), que le module publie tel quel (`{"alarmCode": n}`).

<!-- gen_stoves constants : tableau engendré par tools/gen_stoves.py depuis stoves/*.json, ne pas le modifier à la main -->
| Constante | Sens | CALD | CANAL | CANAL_2 | CANAL_3 | CANAL_4 | IDRO | IDRO_2 | VENT | VENT_2 | VENT_3 | VENT_4 | VENT_5 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| `NESSUN_ALLARME` | aucune alarme | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `SONDA_FUMI_BIT` | sonde de fumées | 01 | 01 | 01 | 01 | 01 | 01 | 01 | 01 | 01 | 01 | 01 | 01 |
| `HOT_FUMI_BIT` | fumées trop chaudes | 02 | 02 | 02 | 02 | 02 | 02 | 02 | 02 | 02 | 02 | 02 | 02 |
| `SONDA_FUMI_CORTO_BIT` | sonde de fumées en court-circuit | 03 | 03 | 03 | 03 | 03 | 03 | 03 | 03 | 03 | 03 | 03 | 03 |
| `ASPIRATORE_GUASTO_BIT` | extracteur de fumées en panne | 04 | 04 | 04 | 04 | 04 | 04 | 04 | 04 | 04 | 04 | 04 | 04 |
| `MANCATA_ACCENSIONE_BIT` | allumage manqué | 08 | 08 | 08 | 08 | 08 | 08 | 08 | 08 | 08 | 08 | 08 | 08 |
| `MANCATA_FIAMMA_BIT` | flamme perdue | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 | 10 |
| `ALL_DEPR_BIT` | dépression | 20 | 20 | 20 | 20 | 20 | 20 | 20 | 20 | 20 | 20 | 20 | 20 |
| `SONDA_H20_BIT` | sonde d'eau | 82 | 00 | 00 | 00 | 00 | 81 | 81 | 00 | 00 | 00 | 00 | 00 |
| `ALLARME_COMANDO_COCLEA_BIT` | commande de la vis sans fin | C9 | 82 | C0 | 82 | 82 | C9 | C9 | 82 | 82 | C0 | 82 | 82 |
| `ALLARME_PRESSIONE_H20_MIN_BIT` | pression d'eau trop basse | 88 | 00 | 00 | 00 | 00 | 88 | 88 | 00 | 00 | 00 | 00 | 00 |
| `SONDA_BOILER_BIT` | sonde du ballon sanitaire | 90 | 00 | 00 | 00 | 00 | 90 | 90 | 00 | 00 | 00 | 00 | 00 |
| `SONDA_PUFFER_BIT` | sonde du ballon tampon | A0 | 00 | 00 | 00 | 00 | A0 | A0 | 00 | 00 | 00 | 00 | 00 |
| `PWM_INTERFACCIA_BIT` | circulateur : interface | C2 | 00 | 00 | 00 | 00 | C2 | C2 | 00 | 00 | 00 | 00 | 00 |
| `PWM_CALDO_BIT` | circulateur : surchauffe | C3 | 00 | 00 | 00 | 00 | C3 | C3 | 00 | 00 | 00 | 00 | 00 |
| `PWM_STOP_BIT` | circulateur : arrêt | C4 | 00 | 00 | 00 | 00 | C4 | C4 | 00 | 00 | 00 | 00 | 00 |
| `PWM_STOP2_BIT` | circulateur : arrêt 2 | C5 | 00 | 00 | 00 | 00 | C5 | C5 | 00 | 00 | 00 | 00 | 00 |
| `PWM_BLOCCO_BIT` | circulateur : blocage | C6 | 00 | 00 | 00 | 00 | C6 | C6 | 00 | 00 | 00 | 00 | 00 |
| `PWM_FLUSSO_BIT` | circulateur : débit | C7 | 00 | 00 | 00 | 00 | C7 | C7 | 00 | 00 | 00 | 00 | 00 |
| `ALLARME_PRESSIONE_H20_MAX_BIT` | pression d'eau trop haute | 98 | 00 | 00 | 00 | 00 | 98 | 98 | 00 | 00 | 00 | 00 | 00 |
| `ALLARME_ACCENSIONE_BLACKOUT_BIT` | allumage après coupure de courant | FF | FF | FF | FF | FF | FF | FF | FF | FF | FF | FF | FF |
| `ALLARME_SOVRATEMPERATURA_H2O_BIT` | surchauffe de l'eau | 00 | 00 | 00 | 00 | 00 | 82 | 82 | 00 | 00 | 00 | 00 | 00 |
| `CAN1_STATUS_REQUEST_BY_SHORT_BIT` | canalisation 1 : demande par contact | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `CAN1_STATUS_REQUEST_BY_SENSOR_BIT` | canalisation 1 : demande par sonde | 00 | 01 | 01 | 01 | 01 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `CAN2_STATUS_REQUEST_BY_SHORT_BIT` | canalisation 2 : demande par contact | 00 | 00 | 02 | 02 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `CAN2_STATUS_REQUEST_BY_SENSOR_BIT` | canalisation 2 : demande par sonde | 00 | 00 | 03 | 03 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `GESTIONE_PUL_ORD_APRI_BIT` | nettoyage : ouvrir | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `GESTIONE_PUL_ORD_CHIUDI_BIT` | nettoyage : fermer | 01 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `STATO_PUL_ORD_OFF_VALUE` | nettoyage : arrêté | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `STATO_PUL_ORD_APERTURA_VALUE` | nettoyage : ouverture | 01 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `STATO_PUL_ORD_APERTO_VALUE` | nettoyage : ouvert | 02 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `STATO_PUL_ORD_CHIUSURA_VALUE` | nettoyage : fermeture | 03 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
| `GUASTO_BOTOLA_BIT` | trappe en panne | 84 | 00 | 84 | 00 | 00 | 00 | 84 | 00 | 00 | 84 | 00 | 84 |
| `BLOCCO_COCLEA_BIT` | vis sans fin bloquée | CA | 00 | A0 | 00 | 00 | 00 | 00 | 81 | 00 | A0 | 81 | 00 |
| `SONDA_CAMERA_BIT` | sonde de chambre | CD | 00 | CD | 00 | 00 | 00 | 00 | 00 | 00 | CD | 00 | 00 |
| `CORRENTE_MAX_BIT` | courant maximal | C1 | 00 | 88 | 00 | 00 | 00 | C1 | 00 | 00 | 88 | 00 | 88 |
| `BULBO_ON_VALUE` | thermostat à bulbe actif | F0 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 | 00 |
<!-- /gen_stoves constants -->

La traduction des noms est la mienne, le sens exact de plusieurs constantes (notamment les `PWM_*` et `PUL_ORD_*`) reste à confirmer. Pour un poêle ventilé de base, les alarmes utiles sont donc : `01` sonde de fumées, `02` fumées trop chaudes, `03` sonde en court-circuit, `04` extracteur, `08` allumage manqué, `10` flamme perdue, `20` dépression, `81` vis sans fin bloquée, `82` commande de la vis.

## Registres EEPROM (82)

<!-- gen_stoves eeprom : tableau engendré par tools/gen_stoves.py depuis stoves/*.json, ne pas le modifier à la main -->
| # | Nom Extraflame | CALD | CANAL | CANAL_2 | CANAL_3 | CANAL_4 | IDRO | IDRO_2 | VENT | VENT_2 | VENT_3 | VENT_4 | VENT_5 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | `EEPROM_SET_POWER_ADDR` | 0x7F | 0x7F | 0x7F | 0x7F | 0x7F | 0x45 | 0x45 | 0x7F | 0x7F | 0x7F | 0x7F | 0x7F |
| 1 | `EEPROM_SET_AMB_ADDR` | 0x7D | 0x7D | 0x7D | 0x7D | 0x7D | 0x30 | 0x30 | 0x7D | 0x7D | 0x7D | 0x7D | 0x7D |
| 2 | `EEPROM_SET_TEMP_ADDR` |  |  |  |  |  | 0x31 | 0x31 |  |  |  |  |  |
| 3 | `EEPROM_SET_TANG_ENABLE_ADDR` |  |  |  |  |  | 0x3F | 0x3F |  |  |  |  | 0x3F |
| 4 | `EEPROM_SET_TANG_VEL_ADDR` | 0x44 | 0x44 | 0x44 | 0x44 | 0x44 | 0x40 | 0x40 | 0x44 | 0x44 | 0x44 | 0x44 | 0x40 |
| 5 | `EEPROM_SET_CAN1_VEL_ADDR` | 0xAB | 0xAB | 0xAB | 0xAB | 0xAB |  |  |  |  | 0xAB |  |  |
| 6 | `EEPROM_SET_CAN2_VEL_ADDR` |  |  | 0xAC | 0xAC |  |  |  |  |  |  |  |  |
| 7 | `EEPROM_SET_CAN1_TEMP_ADDR` | 0x80 | 0x80 | 0x80 | 0x80 | 0x80 |  |  |  |  | 0x7E |  |  |
| 8 | `EEPROM_SET_CAN2_TEMP_ADDR` |  |  | 0x81 | 0x81 |  |  |  |  |  |  |  |  |
| 9 | `EEPROM_SET_CHRONO_ENABLE_ADDR` |  |  |  |  |  |  | 0xB8 |  |  |  |  | 0xAE |
| 10 | `EEPROM_SET_CHRONO_ENABLE1_ADDR` | 0xAF | 0xAF | 0xAF | 0xAF | 0xAF | 0xB9 | 0xB9 | 0xAF | 0xAF | 0xAF | 0xAF | 0xAF |
| 11 | `EEPROM_SET_CHRONO_ENABLE2_ADDR` | 0xB0 | 0xB0 | 0xB0 | 0xB0 | 0xB0 | 0xBA | 0xBA | 0xB0 | 0xB0 | 0xB0 | 0xB0 | 0xB0 |
| 12 | `EEPROM_SET_CHRONO_ENABLE3_ADDR` | 0xB1 | 0xB1 | 0xB1 | 0xB1 | 0xB1 | 0xBB | 0xBB | 0xB1 | 0xB1 | 0xB1 | 0xB1 | 0xB1 |
| 13 | `EEPROM_SET_CHRONO_ENABLE4_ADDR` | 0xB2 | 0xB2 | 0xB2 | 0xB2 | 0xB2 | 0xBC | 0xBC | 0xB2 | 0xB2 | 0xB2 | 0xB2 | 0xB2 |
| 14 | `EEPROM_SET_CHRONO1_START_ADDR` | 0x4D | 0x4D | 0x4D | 0x4D | 0x4D | 0x4D | 0x4D | 0x4D | 0x4D | 0x4D | 0x4D | 0x4D |
| 15 | `EEPROM_SET_CHRONO1_STOP_ADDR` | 0x4E | 0x4E | 0x4E | 0x4E | 0x4E | 0x4E | 0x4E | 0x4E | 0x4E | 0x4E | 0x4E | 0x4E |
| 16 | `EEPROM_SET_CHRONO1_DAY1_ADDR` | 0x4F | 0x4F | 0x4F | 0x4F | 0x4F | 0x4F | 0x4F | 0x4F | 0x4F | 0x4F | 0x4F | 0x4F |
| 17 | `EEPROM_SET_CHRONO1_DAY2_ADDR` | 0x50 | 0x50 | 0x50 | 0x50 | 0x50 | 0x50 | 0x50 | 0x50 | 0x50 | 0x50 | 0x50 | 0x50 |
| 18 | `EEPROM_SET_CHRONO1_DAY3_ADDR` | 0x51 | 0x51 | 0x51 | 0x51 | 0x51 | 0x51 | 0x51 | 0x51 | 0x51 | 0x51 | 0x51 | 0x51 |
| 19 | `EEPROM_SET_CHRONO1_DAY4_ADDR` | 0x52 | 0x52 | 0x52 | 0x52 | 0x52 | 0x52 | 0x52 | 0x52 | 0x52 | 0x52 | 0x52 | 0x52 |
| 20 | `EEPROM_SET_CHRONO1_DAY5_ADDR` | 0x53 | 0x53 | 0x53 | 0x53 | 0x53 | 0x53 | 0x53 | 0x53 | 0x53 | 0x53 | 0x53 | 0x53 |
| 21 | `EEPROM_SET_CHRONO1_DAY6_ADDR` | 0x54 | 0x54 | 0x54 | 0x54 | 0x54 | 0x54 | 0x54 | 0x54 | 0x54 | 0x54 | 0x54 | 0x54 |
| 22 | `EEPROM_SET_CHRONO1_DAY7_ADDR` | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 |
| 23 | `EEPROM_SET_CHRONO1_TEMP_ADDR` | 0x56 | 0x56 | 0x56 | 0x56 | 0x56 | 0x56 | 0x56 | 0x56 | 0x56 | 0x56 | 0x56 | 0x56 |
| 24 | `EEPROM_SET_CHRONO1_POWER_ADDR` | 0x8E | 0x8E | 0x9E | 0x9E | 0x9E | 0x48 | 0xD4 | 0x8E | 0x9E | 0x9E | 0x8E |  |
| 25 | `EEPROM_SET_CHRONO2_START_ADDR` | 0x57 | 0x57 | 0x57 | 0x57 | 0x57 | 0x57 | 0x57 | 0x57 | 0x57 | 0x57 | 0x57 | 0x57 |
| 26 | `EEPROM_SET_CHRONO2_STOP_ADDR` | 0x58 | 0x58 | 0x58 | 0x58 | 0x58 | 0x58 | 0x58 | 0x58 | 0x58 | 0x58 | 0x58 | 0x58 |
| 27 | `EEPROM_SET_CHRONO2_DAY1_ADDR` | 0x59 | 0x59 | 0x59 | 0x59 | 0x59 | 0x59 | 0x59 | 0x59 | 0x59 | 0x59 | 0x59 | 0x59 |
| 28 | `EEPROM_SET_CHRONO2_DAY2_ADDR` | 0x5A | 0x5A | 0x5A | 0x5A | 0x5A | 0x5A | 0x5A | 0x5A | 0x5A | 0x5A | 0x5A | 0x5A |
| 29 | `EEPROM_SET_CHRONO2_DAY3_ADDR` | 0x5B | 0x5B | 0x5B | 0x5B | 0x5B | 0x5B | 0x5B | 0x5B | 0x5B | 0x5B | 0x5B | 0x5B |
| 30 | `EEPROM_SET_CHRONO2_DAY4_ADDR` | 0x5C | 0x5C | 0x5C | 0x5C | 0x5C | 0x5C | 0x5C | 0x5C | 0x5C | 0x5C | 0x5C | 0x5C |
| 31 | `EEPROM_SET_CHRONO2_DAY5_ADDR` | 0x5D | 0x5D | 0x5D | 0x5D | 0x5D | 0x5D | 0x5D | 0x5D | 0x5D | 0x5D | 0x5D | 0x5D |
| 32 | `EEPROM_SET_CHRONO2_DAY6_ADDR` | 0x5E | 0x5E | 0x5E | 0x5E | 0x5E | 0x5E | 0x5E | 0x5E | 0x5E | 0x5E | 0x5E | 0x5E |
| 33 | `EEPROM_SET_CHRONO2_DAY7_ADDR` | 0x5F | 0x5F | 0x5F | 0x5F | 0x5F | 0x5F | 0x5F | 0x5F | 0x5F | 0x5F | 0x5F | 0x5F |
| 34 | `EEPROM_SET_CHRONO2_TEMP_ADDR` | 0x60 | 0x60 | 0x60 | 0x60 | 0x60 | 0x60 | 0x60 | 0x60 | 0x60 | 0x60 | 0x60 | 0x60 |
| 35 | `EEPROM_SET_CHRONO2_POWER_ADDR` | 0x8F | 0x8F | 0x9F | 0x9F | 0x9F | 0x49 | 0xD5 | 0x8F | 0x9F | 0x9F | 0x8F |  |
| 36 | `EEPROM_SET_CHRONO3_START_ADDR` | 0x61 | 0x61 | 0x61 | 0x61 | 0x61 | 0x61 | 0x61 | 0x61 | 0x61 | 0x61 | 0x61 | 0x61 |
| 37 | `EEPROM_SET_CHRONO3_STOP_ADDR` | 0x62 | 0x62 | 0x62 | 0x62 | 0x62 | 0x62 | 0x62 | 0x62 | 0x62 | 0x62 | 0x62 | 0x62 |
| 38 | `EEPROM_SET_CHRONO3_DAY1_ADDR` | 0x63 | 0x63 | 0x63 | 0x63 | 0x63 | 0x63 | 0x63 | 0x63 | 0x63 | 0x63 | 0x63 | 0x63 |
| 39 | `EEPROM_SET_CHRONO3_DAY2_ADDR` | 0x64 | 0x64 | 0x64 | 0x64 | 0x64 | 0x64 | 0x64 | 0x64 | 0x64 | 0x64 | 0x64 | 0x64 |
| 40 | `EEPROM_SET_CHRONO3_DAY3_ADDR` | 0x65 | 0x65 | 0x65 | 0x65 | 0x65 | 0x65 | 0x65 | 0x65 | 0x65 | 0x65 | 0x65 | 0x65 |
| 41 | `EEPROM_SET_CHRONO3_DAY4_ADDR` | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 |
| 42 | `EEPROM_SET_CHRONO3_DAY5_ADDR` | 0x67 | 0x67 | 0x67 | 0x67 | 0x67 | 0x67 | 0x67 | 0x67 | 0x67 | 0x67 | 0x67 | 0x67 |
| 43 | `EEPROM_SET_CHRONO3_DAY6_ADDR` | 0x68 | 0x68 | 0x68 | 0x68 | 0x68 | 0x68 | 0x68 | 0x68 | 0x68 | 0x68 | 0x68 | 0x68 |
| 44 | `EEPROM_SET_CHRONO3_DAY7_ADDR` | 0x69 | 0x69 | 0x69 | 0x69 | 0x69 | 0x69 | 0x69 | 0x69 | 0x69 | 0x69 | 0x69 | 0x69 |
| 45 | `EEPROM_SET_CHRONO3_TEMP_ADDR` | 0x6A | 0x6A | 0x6A | 0x6A | 0x6A | 0x6A | 0x6A | 0x6A | 0x6A | 0x6A | 0x6A | 0x6A |
| 46 | `EEPROM_SET_CHRONO3_POWER_ADDR` | 0x90 | 0x90 | 0xA0 | 0xA0 | 0xA0 | 0x75 | 0xD6 | 0x90 | 0xA0 | 0xA0 | 0x90 |  |
| 47 | `EEPROM_SET_CHRONO4_START_ADDR` | 0x6B | 0x6B | 0x6B | 0x6B | 0x6B | 0x6B | 0x6B | 0x6B | 0x6B | 0x6B | 0x6B | 0x6B |
| 48 | `EEPROM_SET_CHRONO4_STOP_ADDR` | 0x6C | 0x6C | 0x6C | 0x6C | 0x6C | 0x6C | 0x6C | 0x6C | 0x6C | 0x6C | 0x6C | 0x6C |
| 49 | `EEPROM_SET_CHRONO4_DAY1_ADDR` | 0x6D | 0x6D | 0x6D | 0x6D | 0x6D | 0x6D | 0x6D | 0x6D | 0x6D | 0x6D | 0x6D | 0x6D |
| 50 | `EEPROM_SET_CHRONO4_DAY2_ADDR` | 0x6E | 0x6E | 0x6E | 0x6E | 0x6E | 0x6E | 0x6E | 0x6E | 0x6E | 0x6E | 0x6E | 0x6E |
| 51 | `EEPROM_SET_CHRONO4_DAY3_ADDR` | 0x6F | 0x6F | 0x6F | 0x6F | 0x6F | 0x6F | 0x6F | 0x6F | 0x6F | 0x6F | 0x6F | 0x6F |
| 52 | `EEPROM_SET_CHRONO4_DAY4_ADDR` | 0x70 | 0x70 | 0x70 | 0x70 | 0x70 | 0x70 | 0x70 | 0x70 | 0x70 | 0x70 | 0x70 | 0x70 |
| 53 | `EEPROM_SET_CHRONO4_DAY5_ADDR` | 0x71 | 0x71 | 0x71 | 0x71 | 0x71 | 0x71 | 0x71 | 0x71 | 0x71 | 0x71 | 0x71 | 0x71 |
| 54 | `EEPROM_SET_CHRONO4_DAY6_ADDR` | 0x72 | 0x72 | 0x72 | 0x72 | 0x72 | 0x72 | 0x72 | 0x72 | 0x72 | 0x72 | 0x72 | 0x72 |
| 55 | `EEPROM_SET_CHRONO4_DAY7_ADDR` | 0x73 | 0x73 | 0x73 | 0x73 | 0x73 | 0x73 | 0x73 | 0x73 | 0x73 | 0x73 | 0x73 | 0x73 |
| 56 | `EEPROM_SET_CHRONO4_TEMP_ADDR` | 0x74 | 0x74 | 0x74 | 0x74 | 0x74 | 0x74 | 0x74 | 0x74 | 0x74 | 0x74 | 0x74 | 0x74 |
| 57 | `EEPROM_SET_CHRONO4_POWER_ADDR` | 0x91 | 0x91 | 0xA1 | 0xA1 | 0xA1 | 0xB7 | 0xD7 | 0x91 | 0xA1 | 0xA1 | 0x91 |  |
| 58 | `EEPROM_SET_TIME_DAY_ADDR` | 0xF8 | 0xF8 | 0xF8 | 0xF8 | 0xF8 | 0xF8 | 0xF8 | 0xF8 | 0xF8 | 0xF8 | 0xF8 | 0xF8 |
| 59 | `EEPROM_SET_TIME_HOURS_ADDR` | 0xF9 | 0xF9 | 0xF9 | 0xF9 | 0xF9 | 0xF9 | 0xF9 | 0xF9 | 0xF9 | 0xF9 | 0xF9 | 0xF9 |
| 60 | `EEPROM_SET_TIME_MINUTES_ADDR` | 0xFA | 0xFA | 0xFA | 0xFA | 0xFA | 0xFA | 0xFA | 0xFA | 0xFA | 0xFA | 0xFA | 0xFA |
| 61 | `EEPROM_SET_TIME_DATE_ADDR` | 0xFB | 0xFB | 0xFB | 0xFB | 0xFB | 0xFB | 0xFB | 0xFB | 0xFB | 0xFB | 0xFB | 0xFB |
| 62 | `EEPROM_SET_TIME_MONTH_ADDR` | 0xFC | 0xFC | 0xFC | 0xFC | 0xFC | 0xFC | 0xFC | 0xFC | 0xFC | 0xFC | 0xFC | 0xFC |
| 63 | `EEPROM_SET_TIME_YEAR_ADDR` | 0xFD | 0xFD | 0xFD | 0xFD | 0xFD | 0xFD | 0xFD | 0xFD | 0xFD | 0xFD | 0xFD | 0xFD |
| 64 | `EEPROM_SET_CHECKPELLET_ENABLED` |  |  |  | 0xC6 | 0xC6 |  |  |  | 0xC6 |  |  |  |
| 65 | `EEPROM_COUNTERS_H_1_MSB` | 0xD1 | 0xD1 | 0xD1 | 0xD1 | 0xD1 | 0x1D1 | 0xD1 | 0xD1 | 0xD1 | 0xD1 | 0xD1 | 0xD1 |
| 66 | `EEPROM_COUNTERS_H_1_LSB` | 0xD0 | 0xD0 | 0xD0 | 0xD0 | 0xD0 | 0x1D0 | 0xD0 | 0xD0 | 0xD0 | 0xD0 | 0xD0 | 0xD0 |
| 67 | `EEPROM_COUNTERS_H_2_MSB` | 0xD3 | 0xD3 | 0xD3 | 0xD3 | 0xD3 | 0x1D3 | 0xD3 | 0xD3 | 0xD3 | 0xD3 | 0xD3 | 0xD3 |
| 68 | `EEPROM_COUNTERS_H_2_LSB` | 0xD2 | 0xD2 | 0xD2 | 0xD2 | 0xD2 | 0x1D2 | 0xD2 | 0xD2 | 0xD2 | 0xD2 | 0xD2 | 0xD2 |
| 69 | `EEPROM_COUNTERS_H_3_MSB` | 0xD5 | 0xD5 | 0xD5 | 0xD5 | 0xD5 | 0x1D5 | 0xD5 | 0xD5 | 0xD5 | 0xD5 | 0xD5 | 0xD5 |
| 70 | `EEPROM_COUNTERS_H_3_LSB` | 0xD4 | 0xD4 | 0xD4 | 0xD4 | 0xD4 | 0x1D4 | 0xD4 | 0xD4 | 0xD4 | 0xD4 | 0xD4 | 0xD4 |
| 71 | `EEPROM_COUNTERS_H_4_MSB` | 0xD7 | 0xD7 | 0xD7 | 0xD7 | 0xD7 | 0x1D7 | 0xD7 | 0xD7 | 0xD7 | 0xD7 | 0xD7 | 0xD7 |
| 72 | `EEPROM_COUNTERS_H_4_LSB` | 0xD6 | 0xD6 | 0xD6 | 0xD6 | 0xD6 | 0x1D6 | 0xD6 | 0xD6 | 0xD6 | 0xD6 | 0xD6 | 0xD6 |
| 73 | `EEPROM_COUNTERS_H_5_MSB` | 0xD9 | 0xD9 | 0xD9 | 0xD9 | 0xD9 | 0x1D9 | 0xD9 | 0xD9 | 0xD9 | 0xD9 | 0xD9 | 0xD9 |
| 74 | `EEPROM_COUNTERS_H_5_LSB` | 0xD8 | 0xD8 | 0xD8 | 0xD8 | 0xD8 | 0x1D8 | 0xD8 | 0xD8 | 0xD8 | 0xD8 | 0xD8 | 0xD8 |
| 75 | `EEPROM_COUNTERS_H_TOT_MSB` | 0xEB | 0xEB | 0x1EB | 0x1EB | 0x1EB | 0x1EB | 0x1EB | 0xEB | 0x1EB | 0x1EB | 0xEB | 0x1EB |
| 76 | `EEPROM_COUNTERS_H_TOT_LSB` | 0xEA | 0xEA | 0x1EA | 0x1EA | 0x1EA | 0x1EA | 0x1EA | 0xEA | 0x1EA | 0x1EA | 0xEA | 0x1EA |
| 77 | `EEPROM_COUNTERS_STARTS_MSB` | 0xEF | 0xEF | 0x1EF | 0x1EF | 0x1EF | 0x1EF | 0x1EF | 0xEF | 0x1EF | 0x1EF | 0xEF | 0x1EF |
| 78 | `EEPROM_COUNTERS_STARTS_LSB` | 0xEE | 0xEE | 0x1EE | 0x1EE | 0x1EE | 0x1EE | 0x1EE | 0xEE | 0x1EE | 0x1EE | 0xEE | 0x1EE |
| 79 | `EEPROM_SET_AUTOMATIC_MODE` |  |  |  |  |  |  |  |  |  |  |  |  |
| 80 | `EEPROM_SET_AIR_ZONE_CONTROL` |  |  |  |  |  |  |  |  |  |  |  |  |
| 81 | `EEPROM_SET_AIR_ZONE_CONTROL_AVAIL` |  |  |  |  |  |  |  |  |  |  |  |  |
<!-- /gen_stoves eeprom -->

## Registres RAM (20)

<!-- gen_stoves ram : tableau engendré par tools/gen_stoves.py depuis stoves/*.json, ne pas le modifier à la main -->
| # | Nom Extraflame | CALD | CANAL | CANAL_2 | CANAL_3 | CANAL_4 | IDRO | IDRO_2 | VENT | VENT_2 | VENT_3 | VENT_4 | VENT_5 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 82 | `RAM_STOVE_STATUS_ADDR` | 0x21 | 0x21 | 0x21 | 0x21 | 0x21 | 0x21 | 0x21 | 0x21 | 0x21 | 0x21 | 0x21 | 0x21 |
| 83 | `RAM_TH20_ADDR` | 0x01 |  |  |  |  | 0x01 | 0x01 |  |  |  |  |  |
| 84 | `RAM_TAMB_ADDR` |  | 0x01 | 0x01 | 0x01 | 0x01 | 0xA6 | 0xA6 | 0x01 | 0x01 | 0x01 | 0x01 | 0x01 |
| 85 | `RAM_ALLARM_ADDR` | 0x33 | 0x33 | 0x33 | 0x33 | 0x33 | 0x33 | 0x33 | 0x33 | 0x33 | 0x33 | 0x33 | 0x33 |
| 86 | `RAM_STATO_GESTITO` | 0xE8 | 0xE8 | 0xE8 | 0xE8 | 0xE8 | 0xE8 | 0xE8 | 0xE8 | 0xE8 | 0xE8 | 0xE8 | 0xE8 |
| 87 | `RAM_RESET_UTENTE` | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 | 0x66 |
| 88 | `RAM_ACCENDI` | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 | 0x55 |
| 89 | `RAM_SPEGNI` | 0xAA | 0xAA | 0xAA | 0xAA | 0xAA | 0xAA | 0xAA | 0xAA | 0xAA | 0xAA | 0xAA | 0xAA |
| 90 | `RAM_T_FUMI_ADDR` | 0x02 | 0x02 | 0x02 | 0x02 | 0x02 | 0x02 | 0x02 | 0x02 | 0x02 | 0x02 | 0x02 | 0x02 |
| 91 | `RAM_POT_REALE_ADDR` | 0x34 | 0x34 | 0x34 | 0x34 | 0x34 | 0x34 | 0x34 | 0x34 | 0x34 | 0x34 | 0x34 | 0x34 |
| 92 | `RAM_BULBO_ADDR` | 0x19 |  |  |  |  |  |  |  |  |  |  |  |
| 93 | `RAM_SBLOCCO_ADDR` | 0x06 | 0x06 | 0x06 | 0x06 | 0x06 | 0x06 | 0x06 | 0x06 | 0x06 | 0x06 | 0x06 | 0x06 |
| 94 | `RAM_T_CAMERA_ADDR` | 0x340 |  |  |  |  |  |  |  |  | 0xC0 |  |  |
| 95 | `RAM_T_PUFFER_SUP_ADDR` | 0xE0 |  |  |  |  | 0xE0 | 0xE0 |  |  |  |  |  |
| 96 | `RAM_T_PUFFER_INF_ADDR` | 0xE2 |  |  |  |  | 0xE2 | 0xE2 |  |  |  |  |  |
| 97 | `RAM_T_BOILER_ADDR` | 0xDF |  |  |  |  | 0xDF | 0xDF |  |  |  |  |  |
| 98 | `RAM_T_H20_RIT_ADDR` | 0x6C |  |  |  |  | 0x6C | 0x6C |  |  |  |  |  |
| 99 | `RAM_CAUSA_STATO7_ADDR` | 0xC1 |  |  | 0x75 | 0x75 | 0x75 |  |  | 0x75 |  |  |  |
| 100 | `RAM_MOD_ADDR` | 0xFC | 0xA5 |  | 0x73 | 0x73 | 0xFC |  | 0xA5 | 0x73 | 0x73 | 0xA5 |  |
| 101 | `RAM_SERBATORIO_VUOTO_ADDR` |  |  |  | 0xB2 | 0xB2 |  |  |  | 0xB2 |  |  |  |
<!-- /gen_stoves ram -->
