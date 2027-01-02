# Onglet Maintenance

Documentation de l'onglet Maintenance ajouté en v0.1.0-rc2.

## Accès

Web UI locale du module → onglet **Poêle** → sous-onglet **🔧 Maintenance**.

## Sections

### 1. Auto-diagnostic combustion

Analyse en direct des métriques du poêle (=t_fumées, ratio puissances, alarmes actives) avec règles simples.

**Sévérités** :
- `critical` : action requise (=alarme active, coclea 3× sous factory)
- `warning` : à surveiller (=t_fumées hors plage, nettoyage brasero trop fréquent)
- `info` : constat sans urgence

**Limites** :
Ce diagnostic est **basé sur les valeurs live**, pas sur un historique. Il donne un aperçu instantané mais ne détecte pas le drift dans le temps ni les patterns saisonniers. Pour un diagnostic pertinent basé sur des moyennes 24h/7j/30j, utiliser le [companion service Brain](BRAIN.md) prévu en v0.2.

### 2. Compteurs maintenance

Deux compteurs suivis en NVS :

- **Service** : heures depuis dernière intervention. Seuil défaut 1500h.
- **Nettoyage brasero** : démarrages depuis dernier nettoyage. Seuil défaut 100.

Boutons **Reset** = snapshot des compteurs actuels comme "zéro" (=NVS persisté).

Exposés en MQTT :
- `sensor.<stove>_hours_since_service`
- `sensor.<stove>_hours_before_service`
- `sensor.<stove>_starts_since_cleaning`
- `sensor.<stove>_starts_before_cleaning`
- `button.<stove>_reset_service`
- `button.<stove>_reset_cleaning`

### 3. Paramètres techniciens (Pr01-Pr30)

Table live des 32 premiers registres EEPROM `0x40-0x5F` du menu UT04 Micronova.

**Seulement pour un type dont la table est vérifiée** (`pr_table` dans `/api/params/tech` et `stove.model`, aujourd'hui I_VENT seul). Sur les autres types, ces adresses portent d'autres réglages : la carte n'est pas affichée, plutôt que des octets bruts sous des noms qui ne valent pas pour le poêle. Le diagnostic ne donne alors aucun conseil Pr.

Le bouton **Snapshot EEPROM complet** (télécharge toute l'EEPROM en JSON, lecture seule) est dans sa propre carte « Snapshot EEPROM », pour tous les types : utile au diagnostic et pour comparer avant et après un réglage.

**Colonnes** :
- **Pr** : numéro Micronova I023 aria (=Pr01→Pr30 approx)
- **EEPROM** : adresse hex physique (=0x40+N)
- **Label** : description italienne/française (=labels validés Micronova I023 aria)
- **Actuel** : valeur lue en direct via protocole
- **Factory** : valeur usine Micronova I023 aria (=référence)
- **Écart** : % vs factory (=vert <10%, orange <30%, rouge ≥30%)
- **Reco** : badge safety zone

**Safety zones** :

| Zone | Couleur | Description | Action UI |
|---|---|---|---|
| `SAFE` | 🟢 vert | Réglages user (=chrono, delta thermostat) | Modifiable directement |
| `COMBUSTION` | 🟠 orange | Affecte combustion (=coclea, aspiration) | Double confirmation + warning |
| `DANGER` | 🔴 rouge | Sécurité (=seuils surchauffe, timing) | NON modifiable via UI |

**Écriture** :
> **Écriture désactivée** (PR #13) : les adresses Pr01-Pr30 ne sont pas vérifiées. Sur I_VENT, EEPROM 0x40-0x5F porte aussi les programmes horaires ; `/api/params/tech/write` répond 403 pour tous les types et la page n'affiche plus de bouton. Ce qui suit décrit l'ancien fonctionnement.

- Bouton ✏️ sur chaque ligne non-danger
- Prompt affiche valeur actuelle + factory + zone
- Warning conditionnel selon zone
- Confirmation double
- POST `/api/params/tech/write` avec `{"addr":<0x40-0x5F>, "value":<0-255>}`
- Le firmware queue le write via `mn_write_register()` (=opcode Micronova EEPROM 0xA0)
- Valeur confirmée au prochain cycle de poll (~15s)

**Sources labels** :
- [Micronova I023 aria LED Manual](https://www.sercatec.com/wp-content/uploads/2021/10/MANUAL-AIRE-LED.pdf)
- [Extraflame Technical Manual 00227596](https://www.manualslib.com/manual/3000756/Extraflame-00227596.html)

### 4. Historique alarmes

Ring buffer 20 dernières alarmes, persisté NVS.

**Alarmes brèves écartées** : un code n'entre dans l'historique qu'après 30 s sans interruption (`ALARM_BRIEF_S`,
`alarm_log.c`), mesurées sur l'horloge monotone du module (depuis son démarrage) : une correction de l'heure SNTP
pendant une alarme ne la rend ni plus longue ni plus brève. Avant la synchro de l'heure (démarrage à froid), le code
est suivi quand même dès sa première lecture : rien n'est écrit avant l'heure valide, puis début et fin sont déduits
du temps écoulé (une alarme finie avant la synchro est gardée, la plus récente seulement). La ligne s'ouvre alors avec le vrai début de l'alarme, et se ferme quand le code change. Un code plus
bref n'y entre pas du tout : des codes 4 de 4 à 10 s pendant l'allumage, vus sur Teodora et Terry Plus et absents de
l'historique du poêle lui-même, remplissaient les 20 lignes. Le code d'alarme en direct (`alarm_code` dans
`/status.json`, MQTT, Home Assistant) reste immédiat : seul l'historique attend. La NVS n'est écrite qu'à l'ouverture
et à la fermeture d'une ligne, jamais pour une alarme brève.

**Colonnes** :
- Début (=timestamp unix formaté)
- Fin (=timestamp ou "-" si active)
- Durée (=minutes)
- Code (=hex du code d'alarme)
- Type (=label depuis `stove_map_alarm_key()`)

**Codes d'alarme** : le registre RAM 0x33 porte un code unique, pas des bits. Ces codes sont communs à tous les
types ; les autres (vis sans fin, trappe, porte, eau, PWM...) dépendent du type de poêle (`stove_map.c`).

| Code | Clé | Label |
|---|---|---|
| 0x01 | `sonda_fumi` | Sonde fumées défectueuse |
| 0x02 | `hot_fumi` | Fumées trop chaudes |
| 0x03 | `sonda_fumi_corto` | Sonde fumées en court-circuit |
| 0x04 | `aspiratore_guasto` | Extracteur de fumées en panne |
| 0x08 | `mancata_accensione` | Échec allumage |
| 0x10 | `mancata_fiamma` | Perte de flamme |
| 0x20 | `all_depr` | Dépression insuffisante |
| 0xFF | `accensione_blackout` | Coupure de courant pendant l'allumage |

Exposé MQTT :
- `sensor.<stove>_history_alarms` (=state = count, attrs = events)

**Historique du poêle** (carte au-dessus de l'historique du module) : les 5 dernières alarmes que le poêle garde lui-même dans son EEPROM, la plus récente d'abord (adresses : docs/REGISTRES.md). Elles comptent aussi les alarmes survenues module éteint.
- Lecture seule : les 20 octets (5 codes, minute, heure, jour) sont lus au démarrage, à chaque changement du code d'alarme et quand le poêle répond de nouveau après une coupure de la communication (une alarme a pu y entrer et en sortir entre-temps), à la place de tours de la liste froide. Le rythme du bus ne change pas, rien n'est écrit en NVS ni dans le poêle.
  Une alarme qui change pendant une lecture en redemande une à la fin ; une alarme déjà en cours à la première lecture du code (au démarrage) aussi. Si une des 20 lectures de ce tour échoue (poêle qui ne répond pas encore, somme fausse), un nouveau tour part 30 s plus tard.
- Exposé dans `/status.json`, `stove.model.alarm_log` : `[{code, day, hour, minute}]`, seulement quand deux tours complets de suite (20 lectures réussies chacun) rendent les mêmes octets et qu'aucune alarme n'est arrivée pendant le dernier : jamais un mélange d'octets d'avant et d'après une alarme qui décale l'historique, quel que soit le moment où le poêle écrit son EEPROM. Un tour qui diffère du précédent en relance un aussitôt (au plus 4 fois de suite, puis 30 s plus tard) ; chaque alarme coûte donc deux tours, toujours à la place de tours de la liste froide. Pendant la relecture, l'historique précédent reste affiché. Une ligne vide (code 0) ou à l'heure impossible est sautée. Le code `0xFF` (blackout pendant l'allumage) est gardé ; une case jamais écrite (`0xFF` partout) tombe sur l'heure impossible.
- Le poêle ne garde ni le mois ni l'année : la page les déduit de l'horloge du poêle, en remontant le temps (une ligne plus tard dans le mois que la suivante est du mois d'avant). L'horloge relue peut retarder de quelques minutes : face à elle, une marge d'une heure évite de mettre une alarme toute récente au mois d'avant. Un jour que le mois d'avant n'a pas (un 31 après un mois de 30 jours ou février) remonte au premier mois qui l'a. Un mois entier sans alarme ne se voit pas.
- La banque EEPROM est celle du compteur d'heures du type (`al_hist`, `stove_map.c`).

### 5. Recovery

Bouton **Rollback firmware** = bascule vers le slot OTA précédent + reboot.

Utile si :
- Nouveau firmware pose problème (=UI cassée, boot loop non détecté)
- Regression fonctionnelle après OTA

Le firmware précédent reste stocké dans le slot OTA inactif jusqu'à la prochaine OTA.

Exposé MQTT :
- `button.<stove>_rollback_firmware`

## API HTTP

| Endpoint | Méthode | Description |
|---|---|---|
| `/api/params/tech` | GET | Dump 32 registres EEPROM 0x40-0x5F |
| `/api/params/tech/write` | POST | Désactivé : 403 pour tous les types (adresses Pr non vérifiées) |
| `/api/params/tech/snapshot` | POST | Baseline t0 pour reverse UT04 live |
| `/api/params/tech/diff` | GET | Registres qui ont bougé depuis baseline |
| `/api/eeprom/snapshot` | GET | Dump complet EEPROM 0x00-0xFF |
| `/api/eeprom/scan` | GET | Relit sur le bus l'EEPROM 0x00-0xFF, en lecture seule (voir plus bas) |
| `/api/eeprom1/scan` | GET | Relit sur le bus la banque EEPROM 1 (0x100-0x1FF), en lecture seule (voir plus bas) |
| `/api/ram/scan` | GET | Relit sur le bus la RAM 0x00-0xFF, en lecture seule (voir plus bas) |
| `/api/collect` | GET | Collectes gardées (résumés) et avancement de celle en cours |
| `/api/collect` | POST | `{"label","client_unix"}` : lance une collecte ; `409` si un balayage tourne, `507` si 4 sont gardées, `500` si une collecte gardée est illisible |
| `/api/collect/package` | GET | Le paquet à télécharger : toutes les collectes, avec leurs valeurs |
| `/api/collect/delete` | POST | `{"id"}` : efface une collecte |
| `/api/stove/fan/<amb\|can1\|can2>/<mode>` | POST | Mode d'une ventilation sur les types en modes (Terry Plus) : 0 OFF (canaux seulement), 1 COMFORT, 2 AUTO ; `400` si mal formé ou mode refusé, `409` si le type n'a pas de modes, `403` en lecture seule |
| `/api/stove/duct_setpoint/<1\|2>/<°C>` | POST | Consigne d'une canalisation, dans les bornes du type (7 à 37 sur la Terry Plus) ; `409` sans sonde lue sur son entrée, `403` en lecture seule |
| `/api/history/alarms` | GET | Ring buffer alarmes JSON |
| `/api/maint/reset_service` | POST | Zéro le compteur service |
| `/api/maint/reset_cleaning` | POST | Zéro le compteur nettoyage brasero |
| `/ota/rollback` | POST | Rollback vers slot OTA précédent |

### Balayage en lecture seule : `/api/eeprom/scan`, `/api/eeprom1/scan`, `/api/ram/scan`

`/api/eeprom/snapshot` rend la mémoire du module, donc seulement les adresses
qu'il interroge. Le balayage, lui, interroge le poêle sur chacune des 256
adresses (0x00 à 0xFF), pour cartographier un espace inconnu. Il n'émet que
des trames de lecture (`0x00` pour la RAM, `0x20` pour l'EEPROM, `0x21` pour sa
banque 1) : aucune
écriture, et rien n'entre dans la mémoire du module ni dans la NVS.

- Une adresse est lue entre deux interrogations normales : le module continue
  de suivre le poêle, deux fois moins vite, pendant environ 90 s.
- Un seul balayage à la fois, sur les trois espaces : le second rend `409`.
- Après 16 adresses consécutives sans réponse, le poêle est tenu pour muet et
  le balayage s'arrête (`aborted: true`, cases suivantes en `not_read`).
- La banque EEPROM 1 (0x100 à 0x1FF : compteurs d'heures et d'allumages, et
  peut-être les programmes des canaux et le menu 55 d'une Terry Plus) a sa propre
  route, `/api/eeprom1/scan`, avec `"space":"eeprom_bank1"`. Son `addr` est
  l'octet bas : `addr` 234 (0xEA) est l'adresse 0x1EA.

```
curl -m 400 http://<module>/api/eeprom/scan > eeprom.json
```

Réponse : `space`, `read_loc`, `started_unix` (0 si l'heure n'est pas réglée),
`started_uptime_ms`, `duration_ms`, `complete`, `aborted`, les décomptes `ok`,
`no_reply`, `bad_checksum`, `not_read`, puis `cells` : pour chaque adresse
`{"addr", "status"}`, avec `value` si une réponse est arrivée et `checksum`
si sa somme est fausse.

### Lecture seule et collecte de données (poêle non documenté)

**Lecture seule** (`read_only_mode` dans `/config.json`, réglable dans Système >
Bus Micronova) : `0` automatique, `1` active, `2` coupée. En automatique, elle
vaut tant qu'aucun type de poêle n'est choisi (jamais sur le Black Label, qui
détecte le type). Un module neuf part en automatique ; un module déjà configuré
qui se met à jour part en coupée, rien ne change pour lui. Un réglage
enregistré illisible ou hors de ces valeurs donne active : il ne lève jamais la
protection. Elle vaut avec tout type de poêle. En vigueur (`"read_only": true` dans `stove` de `/status.json`),
seules les trames de lecture (`0x00`, `0x20`, `0x21`) partent sur le bus : les
commandes, consignes et programmes rendent `403`, et le firmware refuse encore
toute écriture juste avant le bus.

**Collecte de données** : les trois balayages ci-dessus à la suite (RAM, EEPROM,
banque 1), sous une étiquette (« Poêle éteint », « Poêle en marche »), environ
7 minutes. Le module en garde 4 dans sa NVS, écrites une seule fois à la fin de
chaque collecte ; plein, il refuse la suivante (`507`) et n'en remplace aucune.
Une collecte qui ne peut pas être relue (NVS, mémoire) n'est jamais prise pour
un emplacement libre : la suivante est refusée (`500`).
Si le poêle n'a répondu à aucune adresse de la RAM, rien n'est gardé
(`"error":"stove_silent"`).

Le paquet (`/api/collect/package`, `openxtraflame-collect.json`) ne porte que
des valeurs de registres : `format`, `format_version`, `board`, `firmware`, puis
pour chaque collecte `label`, `started_unix` (0 si l'heure est inconnue),
`stove_type`, `read_only`, et pour chaque espace les décomptes, `values` (256
valeurs, `null` sans réponse) et `doubtful` (réponses à somme fausse). Ni
journal, ni Wi-Fi, ni adresse du module. Toutes les collectes sont relues avant
l'envoi : si l'une ne peut pas l'être, le téléchargement échoue (`500`) au lieu
de sortir sans elle.

La page compare deux collectes : la liste des registres qui changent, lus des
deux côtés, poêle éteint contre en marche.

## MQTT topics

Prefix `<mqtt_prefix>/<stove_name>/`.

**Read (=publish firmware → HA)** :
- `state` → JSON complet (=t_ambient, t_fumées, alarm_code, compteurs, etc.)
- `history_alarms` → `{"events":[...], "count":N}` (=retained qos1)
- `params_tech` → `{"params":[{pr,addr,val,factory,div}], "divergent_count":N}` (=retained qos1)
- `combustion_diag` → `{"diagnostics":[...], "severity":"ok|info|warning|critical"}` (=retained qos1)

**Write (=subscribe HA → firmware)** :
- `cmd/reset_service` → reset compteur service
- `cmd/reset_cleaning` → reset compteur nettoyage
- `cmd/rollback_firmware` → rollback slot OTA précédent

## Codes accès menu tech écran poêle

Pour modifier les Pr directement depuis l'écran du poêle (=sans passer par l'UI) :

**Séquence Extraflame** :
```
P6 (=régler horloge)
P2 x N → écran "TECHNIC SET"
P6
Maintenir P4 → saisir A0 (Extraflame overlay) ou A9 (Micronova natif)
P6 pour confirmer
"GENERAL DATA"
P2 → naviguer sections
P6 → entrer dans section
P4/P5 → modifier valeur
P2 → suivant / mémoriser
P3 → retour
P1 → sortir
```

**Codes secrets** :
- `A0` / `A9` : accès menu technicien
- `77` : reset alarmes / heures partielles / conduit / déblocage
- `01` : recharge defaults usine

Sources :
- Manuel Extraflame 00227596 (=structure menu)
- Manuel Micronova I023 aria LED (=labels + defaults)

## Limitations connues

- **Diagnostic live only** : pas de moyenne 24h/7j (=à venir via [Brain](BRAIN.md))
- **Labels Pr** : mapping I023 aria supposé linéaire à partir de 0x40. Décalage possible sur certains registres (=à valider live diff quand accès physique)
- **Zone DANGER** non modifiable : sécurités surchauffe, timing bougie, seuils allumage
- **Surveillance continue désactivée** : la capture des changements spontanés en zone technique est désactivée depuis le 2026-07-09 (en développement, ses écritures trop fréquentes en NVS avaient bloqué un module). À refaire avec throttle + bounded NVS
