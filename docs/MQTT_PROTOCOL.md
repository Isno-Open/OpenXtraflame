# Protocole MQTT OpenXtraflame

Le firmware OpenXtraflame publie l'état du poêle sur MQTT et s'abonne aux commandes de contrôle. Compatible avec Home Assistant via MQTT Discovery (=optionnel).

## Configuration topic prefix

Le préfixe est configurable via l'UI web. Par défaut : `extraflame`.

Chaque poêle a aussi un nom (=stove_name), par défaut : `stove` sur un module neuf. Un module déjà en service qui n'avait pas enregistré de nom garde `poele` : ses topics ne changent pas.

Le préfixe complet est donc : `<mqtt_topic_prefix>/<stove_name>/`.

Exemple : `extraflame/poele/state`

## Topics publiés (=OUT)

### `<prefix>/state` (=publish périodique)

Toutes les `publish_interval_ms` (=défaut 5000ms).

```json
{
    "online": true,
    "state": 4,
    "power": 3,
    "alarm": 0,
    "t_ambient": 20.5,
    "t_water": 0,
    "t_smoke": 145.2,
    "setpoint": 21
}
```

Fields :
- `online` : true si UART Micronova répond
- `state` : état poêle (=0=off, 1=starting, ..., 8=alarm)
- `power` : niveau puissance actuel (=0-5 typique)
- `alarm` : code alarme (=0 si aucune)
- `t_ambient` : température ambiante (°C)
- `t_water` : température eau (=modèles idro seulement)
- `t_smoke` : température fumées (°C)
- `setpoint` : consigne actuelle (°C)

### `<prefix>/availability` (=LWT)

`online` ou `offline` (=Last Will Testament).

## Topics souscrits (=IN, commandes)

### `<prefix>/cmd/on`

Payload `0` : éteint (c'est ce que publie l'interrupteur marche/arrêt de Home Assistant pour OFF). Tout autre payload, vide compris : allume.

### `<prefix>/cmd/off`

Payload : ignoré. Envoie OFF : write `0x21` = `0x06`.

### `<prefix>/cmd/reset_alarm`

Payload : ignoré. Reset alarme : write `0x21` = `0x00`.

### `<prefix>/cmd/setpoint`

Payload : integer °C, ex `21`. Write consigne TEMP_SET `0x7D`.

### `<prefix>/cmd/power`

Payload : integer 1-5, ex `3`. Write consigne POWER_SET `0x7F`.

## HA MQTT Discovery

Si `ha_discovery_enabled=true` (=défaut), le firmware publie une configuration par entité (message retenu) :

- adresse : `homeassistant/<composant>/<module>/<module>_<clé>/config`, avec `<module>` = `openxtraflame_XXXXXX` (fin de l'adresse MAC) ;
- `unique_id` : `<module>_<clé>`, par exemple `openxtraflame_A1B2C3_t_ambient`. Deux poêles dans le même Home Assistant ne se gênent plus ;
- `default_entity_id` : `<composant>.<nom du poêle>_<clé>`, par exemple `sensor.stove_t_ambient`. Home Assistant 2026.4 ne lit plus `object_id` : sans ce champ, l'entity_id serait tiré des noms, dans leur langue. Il ne sert qu'à la création d'une entité ;
- les noms des entités, des états et des alarmes sont dans la langue choisie dans Réseau › MQTT (`ha_lang` : 0 français, 1 italien, 2 anglais). Un module déjà en service reste en français, un module neuf part en anglais. L'entity_id reste en anglais ;
- l'entité marche/arrêt n'a pas de nom : elle porte celui du poêle.

HA détecte automatiquement le poêle et l'ajoute comme device (le même `identifiers` qu'avant : l'appareil, sa pièce et son nom sont gardés).

### Passage à la nouvelle découverte

Les versions précédentes publiaient à `homeassistant/<composant>/<module>/<clé>/config`, avec un `unique_id` sans l'id du module. Home Assistant n'applique pas un `unique_id` changé sur la même adresse. À chaque découverte, le firmware vide donc l'ancienne adresse (message retenu vide : Home Assistant retire l'entité de son registre), puis publie à la nouvelle. Les entités sont recréées une fois, avec leur nouvel entity_id : **les automatisations et tableaux de bord qui visaient les anciens entity_id sont à mettre à jour**. Une entité ancienne qui resterait « indisponible » (Home Assistant éteint pendant le passage) se supprime à la main.

## Configuration Mosquitto local

Installation sur Debian/Ubuntu :

```bash
apt install mosquitto mosquitto-clients
systemctl enable --now mosquitto
```

Configuration user/password (=recommandé) :

```bash
mosquitto_passwd -c /etc/mosquitto/passwd olivier
```

Édite `/etc/mosquitto/conf.d/local.conf` :

```conf
listener 1883
allow_anonymous false
password_file /etc/mosquitto/passwd
```

Restart :

```bash
systemctl restart mosquitto
```

## Configuration OpenXtraflame

Dans l'UI web :

- MQTT Host : IP de ton Mosquitto (=192.168.1.10 par ex)
- MQTT Port : 1883
- User : olivier
- Password : (=celui défini par mosquitto_passwd)
- Topic prefix : extraflame
- Utiliser TLS : décoché (=LAN local)
- HA discovery : coché

## Test manuel avec mosquitto_sub/pub

Vérifier que le poêle publie :

```bash
mosquitto_sub -h 192.168.1.10 -u olivier -P xxx -t 'extraflame/#' -v
```

Envoyer une commande :

```bash
mosquitto_pub -h 192.168.1.10 -u olivier -P xxx -t 'extraflame/poele/cmd/on' -m ''
```

## Compat avec Extraflame cloud (=optionnel)

Le protocole cloud original utilise :

- Broker : `mqtts://mqtt.extraflame.it:8883`
- Cert CA : Omnyvore self-signed (=embedded)
- Auth : HMAC signed
- Topics : `%s/%s/%s/%s IN/... OUT/... REPLY/...` (=hiérarchie 4 niveaux)

OpenXtraflame **ne reproduit PAS** ce protocole cloud. Il est destiné à un usage 100% local avec ton propre broker MQTT.

Si tu veux garder l'accès Total Control 2.0, utilise Target External (=le module Black Label reste actif avec son firmware d'origine, l'ESP32 spare fait le bridge local en parallèle).

## ✅ Architecture validée : le module est MAÎTRE (protocole RWMS)

> Une note antérieure (lecture QEMU/GDB partielle) concluait "module = esclave, poêle = maître".
> C'était **faux** : le reverse Ghidra complet puis la validation sur le vrai poêle ont montré
> l'inverse. Le module **interroge** le poêle par polling (protocole RWMS).

- Liaison : UART1, **1200 bauds, 8N2, ligne inversée (masque `0x24`)**. PAS 38400 8N1 (ça, c'est le canal SOTA2/OTA, différent).
- Lecture : le module envoie `[loc][addr]`, le poêle répond `[checksum][value]` (checksum additif `(loc+addr+value)&0xFF`).
- Écriture : `[loc][addr][value][checksum]`.
- Commandes : write sur STOVE_STATE (`0x21`) : allumer = `0x01`, éteindre = `0x06`, reset alarme = `0x00`.
- Adresses = Micronova standard (`0x00`-`0x9F`). Détail complet : [`PROTOCOLE-MICRONOVA.md`](PROTOCOLE-MICRONOVA.md).

```c
// Design CORRECT : master polling (le module interroge le poêle)
for (;;) {
    mn_read(0x00, addr, &value);   // [loc=0x00][addr] -> [cksum][value]
    vTaskDelay(pdMS_TO_TICKS(1000));
}
```
