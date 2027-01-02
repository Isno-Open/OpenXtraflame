# Types de poêle Extraflame supportés

Le firmware Extraflame Black Label v1.8 (=décembre 2022) contient des tables d'adresses EEPROM/RAM dynamiques (`Addrs_dyn`) pour **12 types de poêle** distincts, groupés en 4 familles.

## Enum interne (=firmware original)

```c
typedef enum {
    STOVE_TYPE_I_IDRO     = 0,   // hydro (=échangeur eau intégré)
    STOVE_TYPE_I_IDRO_2   = 1,
    STOVE_TYPE_I_VENT     = 2,   // ventilato (=Teodora Evo, code générique)
    STOVE_TYPE_I_VENT_2   = 3,
    STOVE_TYPE_I_VENT_3   = 4,
    STOVE_TYPE_I_VENT_4   = 5,
    STOVE_TYPE_I_VENT_5   = 6,
    STOVE_TYPE_I_CANAL    = 7,   // canalizzato (=air canalisé)
    STOVE_TYPE_I_CANAL_2  = 8,
    STOVE_TYPE_I_CANAL_3  = 9,
    STOVE_TYPE_I_CANAL_4  = 10,
    STOVE_TYPE_I_CALD     = 11,  // caldaia (=chaudière)
} stove_type_t;
```

Numérotation relevée dans le firmware le 2026-11-25 (=index des tables de pointeurs et ordre des noms). Le type d'un poêle vient de son code de modèle : table complète dans [MODELES.md](MODELES.md).

## Familles

| Famille | Sous-types | Caractéristique | Cas d'usage |
|---|---|---|---|
| **I_VENT** | 5 variantes (1-5) | Poêle ventilé simple (=air seul) | Chauffage direct pièce à vivre |
| **I_IDRO** | 2 variantes | Poêle avec échangeur eau intégré | Chauffage central compact |
| **I_CANAL** | 4 variantes | Poêle canalisé (=gaine air chaud) | Multi-pièces via gaine |
| **I_CALD** | 1 (pleine chaudière) | Chaudière biomasse pleine | Chaufferie principale |

## Adresses EEPROM par famille (extrait du reverse)

Le firmware original stocke un bloc `Addrs_dyn` par type (=12 blocs : bornes, adresses EEPROM et RAM, codes d'alarme). La carte complète, décodée, est dans [REGISTRES.md](REGISTRES.md).

### I_VENT (=Teodora Evo, validé 2026-07-08)

| Symbole | Adresse | Valeur observée | Rôle |
|---|---|---|---|
| `EEPROM_SET_POWER_ADDR` | **0x7F** | 4 (=P.set utilisateur) | Puissance demandée (1-5), persistant |
| `EEPROM_SET_AMB_ADDR` | **0x7D** | 27 (=consigne °C) | Consigne ambiance (raw °C), persistant |
| `EEPROM_SET_TEMP_ADDR` | 0x3F | 28 | ? à valider |
| `EEPROM_SET_CHRONO1_POWER_ADDR` | 0x57 | 54 | ? |

### I_IDRO, I_CANAL, I_CALD

Adresses extraites du firmware mais **non-validées empiriquement** faute de poêle physique de ce type. Contributions bienvenues !

## Détection automatique (=Phase 3, implémentée 2026-07-08)

OpenXtraflame lit au boot les champs `stove_model` + `matricola` depuis la partition `secret1` (=préservée à la fabrication Extraflame) et applique une heuristique préfixe → stove_type. Les valeurs brutes sont exposées dans `/api/status.json` :

```json
"stove": {
  "stove_type": "I_VENT",
  "stove_model": "",
  "matricola": "A700xxxxxx"
}
```

**Observation empirique 2026-07-08 (Teodora Evo)** : le champ `stove_model` est **vide** sur au moins certaines versions Black Label. Seule la `matricola` (=serial number 10 chars) est présente. Le mapping matricola → stove_type reste à établir communautairement.

### Comment contribuer à la table matricola → stove_type

Si votre poêle n'est pas Teodora Evo I_VENT et si OpenXtraflame le détecte mal :
1. Notez la valeur de `matricola` et `stove_model` renvoyée par `/api/status.json`
2. Notez le vrai modèle commercial de votre poêle (Anastasia, Diadema, ...)
3. Ouvrez un issue [GitHub](https://github.com/Isno-Open/OpenXtraflame/issues) avec titre `[stove-detection] matricola=XXXXXXXXXX modèle=YYYY`

À terme, la table communautaire permettra de sélectionner automatiquement la bonne `Addrs_dyn`.

### Heuristique de fallback (=si stove_model présent)

| Préfixe `stove_model` | stove_type détecté | Raison |
|---|---|---|
| `V*`, `TE*` | I_VENT | Teodora, Vento, Ilaria... |
| `I*`, `H*` | I_IDRO | Idro, Hydro |
| `CA*` | I_CALD | Caldaia |
| `C*`, `D*` | I_CANAL | Canale, Diadema |
| autre / vide | I_VENT | Fallback safe |

## Comment valider votre poêle

1. Flasher OpenXtraflame (=voir README.md)
2. Ouvrir le web UI : `http://<ip-module>/`
3. Vérifier la carte "Registres live"
4. Sur l'écran physique, changer P.set à 3 puis 5
5. Regarder si le registre `EEP_SET_POWER` bouge en direct
6. Si oui = votre poêle est bien I_VENT (=Teodora Evo compatible)
7. Sinon = testez les autres tables (à documenter dans une PR)

## Relevés sur des poêles réels

### Terry Plus (code 001282800-002, type `I_CANAL_2`)

Relevé par @Zippos92 (Alessio), [discussion #8](https://github.com/Isno-Open/OpenXtraflame/discussions/8), le 2026-12-11. Montage : ESP32-WROOM-32D (DevKit HW-394) sur le bus Micronova par une interface à optocoupleur faite maison, sous ESPHome (`micronova`), 1200 bauds 8N2. Le type `I_CANAL_2` vient de [MODELES.md](MODELES.md), pas du relevé.

| Adresse | Mémoire | Ce qui est observé | État |
|---|---|---|---|
| 0x01 | RAM | température ambiante | conforme |
| 0x21 | RAM | état du poêle | conforme |
| 0x5A | RAM | semble suivre la sonde de la chambre de combustion | c'est bien le thermocouple de la chambre (ci-dessous) |
| 0x3E | RAM | descend à 0 pendant le nettoyage final, ce qui colle avec `FUMES_TEMP` (0 à l'arrêt) | relu poêle allumé le 2026-12-13 (ci-dessous) |

Second relevé le 2026-12-12, même montage sous le firmware OpenXtraflame (carte [`external-opto`](../boards/external-opto.json) : signaux non inversés, broche de blocage RX sur GPIO4), comparé à l'écran du poêle. Lecture seule, sauf les commandes de `0xE8` et de `0x21` indiquées.

| Adresse | Mémoire | Ce qui est observé | État |
|---|---|---|---|
| 0x01 | RAM | 40 = 20 °C (valeur ÷ 2), comme l'écran | conforme |
| 0x21 | RAM | état cohérent avec l'écran (0, 2, 3, 4, 6, 8) | conforme |
| 0x33 | RAM | 16 (`0x10`, flamme perdue) quand l'écran affiche cette alarme | conforme |
| 0x34 | RAM | puissance réelle, la valeur brute que montre la télécommande : 4 quand l'écran affiche 04, 8 quand la télécommande affiche « pot reale 08 » avec la puissance demandée à 3 (`0x7F` = 3) | conforme |
| 0x5A | RAM | thermocouple de la chambre de combustion (« sonde K courbe en chambre » de la vue éclatée), en °C sans conversion : retiré de son logement poêle éteint, il descend à 28 °C, remis il remonte (76). Les ventilateurs des canaux démarrent quand elle dépasse 150 °C. Ce n'est **pas** la température des fumées sur ce poêle, à l'inverse de la Teodora Evo. Le relevé « 59 comme l'écran » du 2026-12-12 est retiré : les premières lignes de l'écran de la télécommande sont abîmées et la température des fumées n'y est pas lisible | conforme |
| 0x3E | RAM | 0 poêle éteint ; en marche (état 4, puissance demandée 3, réelle 8), reste à 120 pendant que la chambre (`0x5A`) monte de 135 à 158 °C et les fumées (`0x15`) de 110 à 121 °C : ce n'est pas une température sur ce poêle | rôle inconnu |
| 0x15 | RAM | sonde des fumées, à la sortie vers le conduit juste après l'extracteur, en °C sans conversion : 25 poêle froid (pièce à 18,5 °C), 110 à 121 en marche | conforme |
| 0x36, 0x37 | RAM | extracteur de fumées, consigne et vitesse mesurée : tr/min = valeur × 10 + 250. 140 à l'allumage = 1650 tr/min, la valeur « Fumi accensione » du menu installateur ; 162 et 163 (1870 et 1880 tr/min) en puissance 3 | conforme |
| 0xE8 | RAM | commande du module d'origine : `0x55` allume depuis l'état 0, `0xAA` éteint. En état 8 (alarme), `0xAA` est acquitté mais ignoré : l'alarme se remet à zéro sur l'écran | conforme |
| 0x7F | EEPROM | 2 quand l'écran affiche la puissance 2 | conforme |
| 0x7D | EEPROM | consigne ambiante : 22 quand l'écran affiche 22 | conforme |
| 0x44 | EEPROM | 1, ventilation ambiante de l'écran | conforme |
| 0xAB, 0xAC | EEPROM | ventilation des canaux 1 et 2 : 2 et 2, puis `0xAC` = 0 quand le canal 2 est éteint à l'écran | conforme |
| 0x80, 0x81 | EEPROM | 37 et 37 : des **consignes** des canaux (6 à 38), pas des mesures. Les entrées Z1 et Z2 (sonde NTC 10k ou contact) sont pontées d'usine, la canalisation est alors toujours demandée | conforme |
| 0xAF à 0xB2 | EEPROM | 0, programmes horaires désactivés comme à l'écran | conforme |
| 0xF8 à 0xFD | EEPROM | horloge du poêle en BCD : jour de semaine (1 = lundi), heure, minute, jour, mois, année | conforme |
| 0x1EA, 0x1EB | EEPROM banque 1 | heures totales : 8238 (lecture `loc 0x21`, pas `0x20`) | conforme |
| 0x1EE, 0x1EF | EEPROM banque 1 | nombre d'allumages : 1935, puis 1936 après un allumage | conforme |

À éviter sur ce poêle : écrire 1 dans `0x21` alors qu'il est en état 8 (alarme) a mis les ventilateurs au maximum, suivi des alarmes de dépression et d'extracteur de fumées. Pour allumer et éteindre, `0xE8` suffit.

Le menu installateur 55 (vis sans fin, extracteur, ventilation par puissance, variations « Var coclea » et « Var aspiratore ») ne se lit pas sur le bus : aucune de ses valeurs ne se retrouve dans les relevés complets de la RAM et de l'EEPROM (banques 0 et 1), et changer « Var » ne fait bouger que l'octet EEPROM `0xEE`, sans que la valeur y soit codée.

## Groupe MCZ sur carte Micronova (type `MCZ_MICRONOVA`, non vérifié)

Déclaré dans [`stoves/mcz-micronova.json`](../stoves/mcz-micronova.json), statut `reported` : les adresses viennent du projet [micronova_controller](https://github.com/philibertc/micronova_controller) de philibertc, écrit pour des poêles du groupe MCZ (MCZ, Freepoint, Cadel, Red, Brisach, Pegaso). Ce projet n'a pas de licence : seules les adresses et les valeurs, qui sont des faits, en sont reprises. **Rien n'a été essayé sur un poêle par OpenXtraflame**, et la page le dit (« relevé par un tiers, non vérifié »).

| Adresse | Mémoire | D'après la source | Ce que le firmware en fait |
|---|---|---|---|
| 0x21 | RAM | état ; 1 l'allume, 6 l'éteint | allume et éteint par ce registre, jamais sur un état inconnu ni en alarme (8, 9), et n'acquitte rien |
| 0x01 | RAM | température ambiante, valeur ÷ 2 | lue comme chez Extraflame |
| 0x7F | EEPROM | puissance demandée | lue et écrite, de 1 à 5 |
| 0x3E | RAM | température des fumées, °C | lue |
| 0x7D | EEPROM | consigne, en demi-degrés (valeur × 2) | **pas déclarée** : le firmware écrit la consigne en degrés, une consigne de 21 °C partirait à 10,5 °C |
| programmes horaires | EEPROM | absents de la source | **pas déclarés** : la page, MQTT et Home Assistant n'en montrent ni n'en écrivent aucun, les adresses des programmes d'Extraflame étant inconnues sur ce poêle |

Pour la valider sur un vrai poêle, dans l'ordre, poêle froid et surveillé :
1. Choisir `MCZ_MICRONOVA` dans la page, puis comparer à l'écran du poêle l'état (`0x21`), la température ambiante (`0x01`), la puissance (`0x7F`) et les fumées (`0x3E`), en lecture seule.
2. Relever le registre d'alarme (`0x33`) et la puissance réelle (`0x34`) pendant une alarme et en marche : le firmware les lit comme chez Extraflame, sans savoir s'ils veulent dire la même chose ici.
3. Seulement ensuite, allumer depuis la page (état 0, aucune alarme), suivre l'état jusqu'à la marche, puis éteindre en marche et suivre jusqu'à 0.
4. Relever la consigne `0x7D` (lecture `loc 0x20`) pour deux valeurs connues de l'écran, avant que le firmware ne l'écrive.

Chaque point contrôlé passe dans `verified_on` ; le statut devient `verified` quand l'allumage et l'extinction le sont.

## Eva Calòr sur carte Micronova N100 (type `EVA_CALOR_N100`, non vérifié)

Déclaré dans [`stoves/eva-calor-n100.json`](../stoves/eva-calor-n100.json), statut `reported`. Les adresses sont celles, par défaut, du [composant micronova d'ESPHome](https://esphome.io/components/micronova/), que [@Otnarac](https://github.com/Isno-Open/OpenXtraflame/discussions/60) utilise sur une Eva Calòr Carol avec une ISNO Link. **Rien n'a été essayé avec OpenXtraflame.**

C'est le type `MCZ_MICRONOVA`, à une adresse près : les fumées sont en RAM `0x5A`, comme chez Extraflame, et non en `0x3E`. La consigne (EEPROM `0x7D`) est en demi-degrés, de 6 à 40 °C, comparée à l'écran du poêle ; `81` y veut dire « manuel » et `11` « thermostat externe ». Elle n'est pas déclarée, pour la même raison que celle du groupe MCZ : le firmware écrit la consigne en degrés. Seule la puissance (`0x7F`) a été écrite et relue sur ce poêle, avec ESPHome.

La validation suit les mêmes étapes que pour le groupe MCZ, ci-dessus : d'abord la lecture seule, comparée à l'écran.
