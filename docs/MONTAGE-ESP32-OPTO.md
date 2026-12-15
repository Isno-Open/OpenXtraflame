# Monter OpenXtraflame sur un ESP32 branché au poêle (montage DIY)

Cette page décrit le montage validé par [@Zippos92](https://github.com/Zippos92) sur une
Extraflame **Terry Plus** : un ESP32 de développement relié au bus Micronova du poêle par une
interface à optocoupleurs faite maison. Il sert en attendant une carte d'adaptation isolée
officielle, annoncée dans la [discussion #8](https://github.com/Isno-Open/OpenXtraflame/discussions/8).

Tout ce qui suit vient de sources publiques : cette discussion, les PR
[#9](https://github.com/Isno-Open/OpenXtraflame/pull/9) à
[#13](https://github.com/Isno-Open/OpenXtraflame/pull/13), la déclaration de carte
[`boards/external-opto.json`](../boards/external-opto.json) et le code du firmware. Quand une
information n'y figure pas, la page le dit au lieu de la deviner.

## À qui s'adresse cette page

Aux bricoleurs qui savent souder, lire un schéma et ouvrir le boîtier électronique d'un poêle.
**Le montage se fait à vos risques** : il touche à un appareil de chauffage branché sur le
secteur, et une erreur peut détruire l'ESP32, endommager la carte du poêle ou le mettre en
alarme. La carte [`external-opto`](../boards/external-opto.json) est déclarée `experimental`.

> [!WARNING]
> **Le poêle met 5 V sur la ligne de données du bus. Les broches de l'ESP32 travaillent en
> 3,3 V et ne tolèrent pas 5 V.**
>
> L'isolation par optocoupleurs n'est pas facultative. Aucun fil venant du poêle ne doit
> atteindre une broche de l'ESP32 sans passer par l'interface. Un fil mal placé ou un pont de
> soudure sur la plaque à trous suffit à détruire l'ESP32. Relisez la plaque, au multimètre si
> possible, **avant** de brancher quoi que ce soit au poêle.
>
> Coupez le poêle du secteur avant d'ouvrir son boîtier et de câbler.

## Matériel

| Élément | Montage validé |
|---|---|
| ESP32 | ESP32-WROOM-32D, carte de développement « DevKit » (HW-394) |
| Interface | petite plaque à optocoupleurs faite maison |
| Poêle | Extraflame Terry Plus, code 001282800-002 (type `I_CANAL_2`) |
| Câble USB | pour le premier flash et le journal série |

Le même montage marchait auparavant sous ESPHome, avec son composant `micronova` : c'est le
câblage courant de la communauté, et la déclaration de carte le rappelle.

**Non publié** : le schéma de l'interface, le nombre et la référence des optocoupleurs, les
valeurs des résistances, le connecteur du poêle sur lequel elle se branche, et la façon dont
l'ESP32 est alimenté. Une photo du montage figure dans la
[discussion #8](https://github.com/Isno-Open/OpenXtraflame/discussions/8). Pour le reste,
demandez-y : cette page ne donnera pas de valeur qui n'a pas été publiée.

Pour l'alimentation, la règle générale du dépôt s'applique
([HARDWARE_TARGET_EXTERNAL.md](HARDWARE_TARGET_EXTERNAL.md)) : ne pas alimenter l'ESP32 par
la ligne d'alimentation du connecteur du poêle.

## Principe de l'interface

Le bus Micronova est un bus série **sur un seul fil**, en semi-duplex : le module et la carte du
poêle parlent chacun leur tour sur la même ligne
([PROTOCOLE-MICRONOVA.md](PROTOCOLE-MICRONOVA.md)). L'interface remplit trois fonctions :

- **émission** : la sortie TX de l'ESP32 commande la ligne du poêle à travers l'isolation ;
- **réception** : l'état de la ligne revient sur l'entrée RX de l'ESP32, ramené à un niveau que
  l'ESP32 supporte ;
- **blocage de la réception pendant l'émission** : comme la ligne est unique, ce que l'ESP32
  émet reviendrait sur sa propre entrée (l'écho). Une broche de l'ESP32 coupe la voie de
  réception le temps d'émettre une trame.

Avec ce montage, les signaux arrivent **non inversés** côté ESP32. C'est l'inverse du module
d'origine Black Label, pour lequel le firmware inverse les deux lignes de l'UART. D'où un
réglage par carte (PR #9).

## Brochage : la déclaration de carte fait foi

Le brochage n'est pas recopié ici. Il vit dans un seul fichier,
[`boards/external-opto.json`](../boards/external-opto.json), que le firmware lit à la
construction (`tools/gen_board.py` en engendre `board_pins.h`). Pour l'afficher :

```bash
jq '{uart, ui}' boards/external-opto.json
```

Ce que chaque champ veut dire :

| Champ | Rôle |
|---|---|
| `uart.num` | UART de l'ESP32 utilisé pour le bus |
| `uart.tx` | broche d'émission vers l'interface |
| `uart.rx` | broche de réception depuis l'interface |
| `uart.baud`, `data_bits`, `parity`, `stop_bits` | format série du bus Micronova |
| `uart.invert` | `false` : le firmware n'inverse pas les lignes (absent = inversées, comme le Black Label) |
| `uart.rx_enable_pin` | broche qui bloque la réception : **haute pendant l'émission, basse sinon** (absente ou `-1` = aucune) |
| `uart.bus_enable_pin` | broche d'activation du bus (GPIO22 par défaut sur les autres cartes) ; `-1` : aucune broche pilotée |
| `ui.button`, `ui.led` | bouton et témoin de la carte de développement |

Si votre interface utilise d'autres broches, ne modifiez pas cette déclaration : créez la
vôtre (`boards/<votre-carte>.json`) sur le même modèle, et proposez-la en PR si elle sert à
d'autres.

## Installer le firmware

Depuis v0.1.0-rc7, la page d'installation par le navigateur,
[www.isno.fr/installer](https://www.isno.fr/installer#openxtraflame), propose cette carte, marquée
« à l'étude » : choisissez **ESP32 (external-opto, TX 17 / RX 16)**, et surtout pas `external`, dont
l'image vise un autre brochage, avec les lignes inversées. La page lit le nom de la carte dans sa
déclaration, `boards/external-opto.json`.

Depuis v0.1.0-rc7, chaque [version publiée](https://github.com/Isno-Open/OpenXtraflame/releases)
contient les images de cette carte :

- `openxtraflame-external-opto-full.bin` : l'image complète (chargeur d'amorçage, table des
  partitions, application), à écrire à l'adresse `0x0` par le câble USB, pour la première
  installation ;
- `openxtraflame-external-opto-ota.bin` : l'application seule, pour l'onglet OTA.

```bash
pip install esptool
esptool.py --chip esp32 -p /dev/ttyUSB0 write_flash 0x0 openxtraflame-external-opto-full.bin
```

Vous pouvez aussi construire l'image vous-même, dans le conteneur ESP-IDF du projet (voir
[BUILDING.md](BUILDING.md)), depuis la racine du dépôt :

```bash
docker compose build
docker compose run --rm esp-idf idf.py -B build-external-opto -DBOARD=external-opto build
docker compose run --rm esp-idf idf.py -B build-external-opto -p /dev/ttyUSB0 flash monitor
```

Le conteneur travaille dans `firmware/` : l'image construite est
`firmware/build-external-opto/openextraflame.bin`. Adaptez `/dev/ttyUSB0` à votre port série
(il est aussi déclaré dans `docker-compose.yml`). `Ctrl+]` quitte le moniteur.

Au premier démarrage, le module ouvre un point d'accès Wi-Fi `OpenXtraflame_...` : la page du
module est sur `http://192.168.4.1/`, pour régler le Wi-Fi puis MQTT (voir le [README](../README.md)).

> [!CAUTION]
> **Première mise à jour par l'onglet OTA : par le fichier, pas par GitHub.** Un module qui
> tourne sur un firmware publié jusqu'à v0.1.0-rc6, ou construit avant la PR #16, se présente
> encore comme une carte `external`. « Vérifier version disponible » lui propose alors
> l'image `external`, construite pour l'autre brochage. Ne l'installez pas : le module ne
> parlerait plus au poêle. Téléchargez `openxtraflame-external-opto-ota.bin` (ou votre image
> construite) et envoyez-la par « Uploader firmware .bin ».
>
> Une fois sur v0.1.0-rc7 ou plus récent, le module s'annonce `external-opto` et l'onglet OTA
> ne lui propose plus que `openxtraflame-external-opto-ota.bin` : la mise à jour depuis GitHub
> redevient sûre.

## Premiers essais

1. **Vérifier la carte au démarrage.** Dans le journal série, ou dans l'onglet **Debug** de la
   page (cadre « Logs firmware »), cherchez :
   - `Board       : external-opto-esp32` ;
   - la ligne `Init UART... TX=... RX=...`, dont les broches doivent être celles de la
     déclaration ;
   - `GPIO... = RX enable (LOW idle, HIGH while transmitting)` ;
   - `UART... line inversion disabled by board`.

   Si une de ces lignes manque ou ne correspond pas, l'image n'est pas la bonne : n'allez pas
   plus loin.

2. **Lire les registres.** Le cadre « Bus Micronova » de l'onglet **Debug** affiche les trames
   en direct. Si rien ne défile après 30 secondes, revoyez le câblage. Le tableau de bord doit
   ensuite montrer la température ambiante (RAM `0x01`) et l'état du poêle (RAM `0x21`), à
   comparer à l'écran du poêle. La liste complète des registres lus est sur
   `http://<adresse-du-module>/api/registers`.

3. **Vérifier qu'il n'y a pas d'écho.** Avec la broche de blocage, l'ESP32 ne doit pas
   entendre ses propres trames. Dans les journaux :
   - `RX echo detected [...], reading real reply` sur la plupart des lectures veut dire que
     le blocage ne marche pas : vérifiez la broche de blocage et son câblage ;
   - la même ligne suivie de `nothing after 'echo' reg=...: it was the reply` est normale : une
     vraie réponse peut ressembler à un écho (lecture de `0x00` ou `0x80` quand la valeur égale
     l'adresse), et le firmware la reconnaît depuis la PR #9 ;
   - `no reply reg=...` en série : le poêle ne répond pas, vérifiez le câblage et le sens des
     signaux.

4. **Commander seulement ensuite.** Le firmware allume et éteint par le registre `0xE8`, comme
   le module d'origine, et refuse d'allumer un poêle en alarme (PR #12). Ne contournez pas ce
   refus : sur la Terry Plus, écrire 1 dans `0x21` pendant une alarme a mis les ventilateurs au
   maximum, avec les alarmes de dépression et d'extracteur
   ([STOVE-TYPES.md](STOVE-TYPES.md)).

## Modèles validés

| Poêle | Code | Type | Relevés |
|---|---|---|---|
| Extraflame Terry Plus | 001282800-002 | `I_CANAL_2` | [STOVE-TYPES.md](STOVE-TYPES.md#terry-plus-code-001282800-002-type-i_canal_2) |

Lecture des registres de RAM et d'EEPROM sans écho, écritures acquittées par le poêle,
allumage et extinction par `0xE8` : constatés sur ce poêle avec ce montage (PR #9 et
discussion #8).

**Votre poêle n'est pas dans la liste ?** Vos relevés sont bienvenus. Ouvrez une discussion ou
une PR avec le modèle et le code article du poêle, votre montage, et pour chaque registre ce
qu'il vaut comparé à l'écran ou à la télécommande. [STOVE-TYPES.md](STOVE-TYPES.md) explique
comment reconnaître le type de poêle, et la section de la Terry Plus montre la forme attendue.

## Crédit

Montage, déclaration de carte, réglages de l'UART par carte, broche de blocage de la réception,
correction de la détection d'écho et relevés de la Terry Plus :
[@Zippos92](https://github.com/Zippos92), dans la
[discussion #8](https://github.com/Isno-Open/OpenXtraflame/discussions/8) et les PR #9 à #13.
Merci à lui.
