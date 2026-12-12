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
| 0x5A | RAM | semble suivre la sonde de la chambre de combustion | à confirmer |
| 0x3E | RAM | descend à 0 pendant le nettoyage final, ce qui colle avec `FUMES_TEMP` (0 à l'arrêt) | à comparer à la télécommande poêle allumé |
