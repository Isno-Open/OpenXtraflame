# OpenXtraflame

[![Release](https://img.shields.io/github/v/release/Isno-Open/OpenXtraflame?include_prereleases)](https://github.com/Isno-Open/OpenXtraflame/releases)
[![License](https://img.shields.io/github/license/Isno-Open/OpenXtraflame)](LICENSE)
[![Stars](https://img.shields.io/github/stars/Isno-Open/OpenXtraflame?style=social)](https://github.com/Isno-Open/OpenXtraflame)
[![Issues](https://img.shields.io/github/issues/Isno-Open/OpenXtraflame)](https://github.com/Isno-Open/OpenXtraflame/issues)
[![ESP-IDF](https://img.shields.io/badge/ESP--IDF-docker-red?logo=espressif)](https://github.com/espressif/esp-idf)
[![HA](https://img.shields.io/badge/Home%20Assistant-integrated-blue?logo=home-assistant)](https://home-assistant.io)

<p align="center"><a href="README.md">Français</a> · <b>English</b></p>

**Control your Extraflame pellet stove from Home Assistant, locally, without the manufacturer's cloud.**

OpenXtraflame is free firmware for the ESP32. It talks to the stove over its Micronova serial bus and to your home over
MQTT: switch on and off, set temperature and power, schedule the week, track pellets and alarms. It also works as a
thermostat: the stove holds the temperature you choose, using its own probe.

🔌 **Install it without compiling anything**, from Chrome or Edge: [www.isno.fr/en/install](https://www.isno.fr/en/install#openxtraflame)

📖 **Presentation, installation and the full reverse engineering story**: [www.isno.fr/en/projects/openxtraflame](https://www.isno.fr/en/projects/openxtraflame)

**Status**: release candidate, used every day on a real stove. What changes from one version to the next, and what was tried,
is in the [release notes](https://github.com/Isno-Open/OpenXtraflame/releases). The documents in `docs/` are in French.

<p align="center">
  <img src="docs/screenshots/tableau-de-bord-en.webp" alt="The OpenXtraflame dashboard: state, set temperature, power, temperatures and counters (example values)" width="720">
</p>

## Three ways to install it

| Solution | Original module | Checked on |
|---|---|---|
| **[ISNO Link board](https://www.isno.fr/en/projects/isno-link-micronova)** and an M5Stack ATOM | untouched, you move its cable | an Extraflame stove with a Black Label module |
| **Black Label module, reprogrammed** | its firmware is replaced (back it up first) | a Teodora Evo |
| **[Optocoupler build](docs/MONTAGE-ESP32-OPTO.md)** on an ESP32 | untouched | a Terry Plus, by [@Zippos92](https://github.com/Zippos92) |

### ISNO Link board (isolated adapter, plug-in ATOM)

The stove's original Wi-Fi cable unplugs from the module and latches onto the board, which connects it to an M5Stack ATOM
through two optocouplers. The ESP32's ground is never tied to the stove's, and the board finds the stove's ground and supply by
itself. It is made for the low-voltage serial port of Micronova boards.

- Validated on 18 December 2026 on an Extraflame stove with a Black Label module, reading and commands.
- DIP setting for the Black Label cable: **2 and 6** (data on pin 2), MASQUE switch ON.
- A kit prepared by ISNO joins the network over Bluetooth, with the code on its label.
- Settings, wiring and LEDs: [www.isno.fr/en/projects/isno-link-micronova](https://www.isno.fr/en/projects/isno-link-micronova)

### Black Label module, reprogrammed

OpenXtraflame replaces the original firmware on Extraflame's Wi-Fi module, with its original 4-pin serial connector. **Back up
the original firmware first**: that is what lets you go back ([procedure](docs/DUMPING_ORIGINAL.md)). It is the only target that
can also keep the TotalControl 2 app ([details](docs/HARDWARE_TARGET_BLACKLABEL.md)).

### External ESP32

An ESP32 connected to the stove's serial bus, with the original module left untouched, in the spirit of
[philibertc/micronova_controller](https://github.com/philibertc/micronova_controller). The stove's bus runs at 5 V, so you need an
interface, for example with optocouplers. See [the build](docs/MONTAGE-ESP32-OPTO.md) and
[the external targets](docs/HARDWARE_TARGET_EXTERNAL.md). The cloud is not available there: it needs the matricola and secure_code
of the original module.

### Which image to use

Each board has its own, do not mix them. `-full.bin` for a first installation over USB, `-ota.bin` for an update.

| Board | Image |
|---|---|
| ISNO Link and ATOM Lite (TX G21 / RX G25) | `openxtraflame-isno-link-atom-lite` |
| ISNO Link and AtomS3 Lite (TX G39 / RX G38) | `openxtraflame-isno-link-atoms3-lite` |
| Black Label module | `openxtraflame-blacklabel` |
| ESP32 and optocoupler interface | `openxtraflame-external-opto` |
| External ESP32 | `openxtraflame-external` |
| M5Stack ATOM Lite alone (**not** for the ISNO Link: its pins are not connected there) | `openxtraflame-m5-atom-lite` |
| ISNO Super board | `openxtraflame-isno-super` |

## Stoves

The firmware knows the registers of the **12 stove types** of the Black Label module. **Known does not mean tried**: only the
Teodora Evo and the Terry Plus have been checked on a real stove.

- [docs/POELES.md](docs/POELES.md): registers per model (Teodora, Amika, Giusy, Klaudia...)
- [docs/MODELES.md](docs/MODELES.md): the 239 Extraflame model codes and their type
- [docs/STOVE-TYPES.md](docs/STOVE-TYPES.md): the 12 types and how they are detected

The type is detected automatically on the Black Label module. Elsewhere, you choose it under **Stove > Configuration**.

Another brand with a Micronova board? The protocol is the same, but the addresses change. Under **System > Micronova bus**,
put the module in **read only** (it then writes nothing to the stove), then run a **data collection** with the stove off
and one with it running: the three memories are read in full, kept in the module, and the package can be downloaded
([how to use it](docs/MAINTENANCE.md)). Send it, with a photo of the display, in an
[issue](https://github.com/Isno-Open/OpenXtraflame/issues).

## Features

### Every day

- Switch on and off, set temperature and power, acknowledge an alarm. A stove in alarm is not lit.
- **4 weekly programmes** written into the stove, each with its days, hours, temperature and power: they run even if Home Assistant
  is stopped.
- **Pellets**: kilos used, cost, autonomy, consumption per power level, estimated date of the next refill (7-day moving average).
- Interface in **English, French and Italian**, served by the module.

<table>
  <tr>
    <td><img src="docs/screenshots/programmations-en.webp" alt="The weekly schedule, on a 24-hour dial (example values)" width="400"></td>
    <td><img src="docs/screenshots/consommation-en.webp" alt="Pellet consumption per power level (example values)" width="400"></td>
  </tr>
</table>

### Home Assistant

The entities appear by themselves, through MQTT Discovery:

- temperatures, power, set temperature, state, alarms, counters, programmes, uptime and last boot;
- `sensor.<stove>_pellets_kg_per_day`, `pellets_days_left`, `pellets_empty_ts`;
- `sensor.<stove>_hours_since_service`, `hours_before_service`, `starts_since_cleaning`, `starts_before_cleaning`;
- `sensor.<stove>_history_alarms` (count, and the events with their duration);
- `sensor.<stove>_combustion_diag` (severity and list of diagnostics);
- `sensor.<stove>_params_tech` (number of Pr values that differ from the factory ones, and the full table);
- `binary_sensor.<stove>_tremie_vide` (out of pellets);
- `button.<stove>_reset_service`, `reset_cleaning`, `rollback_firmware`.

The module finds the broker on the network over mDNS. Topics and commands: [docs/MQTT_PROTOCOL.md](docs/MQTT_PROTOCOL.md).

### Maintenance

- Combustion diagnosis from the flue gas temperatures, the power levels and the alarms.
- Hours before the service and starts before the brazier cleaning, with a reset.
- The module's last 20 alarms, and the last 5 kept by the stove.
- Technician parameters **Pr01 to Pr30, read-only**, compared with the factory values, on stoves whose table is verified. Writing
  stays closed until the addresses are verified: a mistake affects combustion. The `SAFE` / `COMBUSTION` / `DANGER` zones and the
  double confirmation are ready for that day.

Details: [docs/MAINTENANCE.md](docs/MAINTENANCE.md).

### Network and updates

- First network setup through the `OpenXtraflame_...` access point, then the module's page at
  `http://openxtraflame-xxxx.local/` (xxxx: the last 2 bytes of the access point's MAC address).
- Updates from the **OTA** tab, which offers the image of its own board, with a one-click return to the previous version. Procedure:
  [docs/OTA.md](docs/OTA.md).
- **Safe mode**: after three crashes at start-up, the module only starts Wi-Fi, the web page and updates. Triggering it by hand was not
  reliable in rc1 ([docs/STATUS.md](docs/STATUS.md)).
- Continuous monitoring of the technical parameters has been disabled since July 2026: during development, its overly frequent memory
  writes and the saturation of the bus had locked up a module. It will only come back with a bounded number of writes.

<p align="center">
  <img src="docs/screenshots/ota-en.webp" alt="The OTA tab: file upload, return to the previous version, update from GitHub" width="620">
</p>

### Original cloud, optional (Black Label module, beta)

The module can keep talking to Extraflame's Omnyvore cloud, so that the TotalControl 2 app still works next to local control. A
switch turns it on or off, on the page and in Home Assistant.

- Authentication rebuilt (matricola and secure_code, MQTT 3.1.1), Omnyvore CA certificate extracted from the original firmware.
- Topics: `omv/ex/{MAC}/{model} 1.8/{matricola}/{DIR}/{family}`.
- REST login at `appapi.extraflame.it/auth`, which returns the stove's identifier and model.
- Publishes temperatures, state, settings and programmes; receives settings, written to the stove's EEPROM, with an acknowledgement by
  `correlationid`.

### On an ISNO Super board: Click boards

A MikroElektronika Click board plugged into the mikroBUS is recognised by itself: the module downloads its driver, checks its
signature, and its measurements reach Home Assistant in a separate device attached to the stove. Settings and status: **System**, in
the Click board tab. Adding a Click does not change this firmware, it takes a single file in
[OpenIsnoClick](https://github.com/Isno-Open/OpenIsnoClick).

An **OLED C Click** screen (MIKROE-1585, 96 x 96 pixels) can show the room temperature, the set temperature, the flue gas, the power,
the state and the alarm. The module's address is displayed for 15 seconds at start-up. It dims after one minute without change and
turns off ten minutes after the stove; an alarm keeps it on.

![Running, in alarm, at start-up: three screens with example values](docs/screenshots/click-screen.webp)

**The screen and the relays have not been tried with OpenXtraflame on a real board yet.** The stove views come with the driver, from
[OpenIsnoClick](https://github.com/Isno-Open/OpenIsnoClick/tree/main/screens/openxtraflame); here, `firmware/main/entities.c` only
gives the value of each item of [entities.yaml](entities.yaml).

The LED of the Super and the one on the ISNO Link kit's ATOM Lite follow the same code as the ISNO launcher and OpenProfalux: steady magenta, no Wi-Fi configured; blinking blue,
connecting; steady blue, connected. Red alone is the board without software.

## Architecture

```
┌─────────────────┐          ┌─────────────────┐         ┌─────────────────┐
│                 │   UART   │                 │  Wi-Fi  │                 │
│  Extraflame     │ 1200 8N2 │  ESP32 with     │  MQTT   │ Home Assistant  │
│  stove          ├──────────┤  OpenXtraflame  ├─────────┤ + Mosquitto     │
│                 │ Micronova│                 │  local  │                 │
└─────────────────┘          └────────┬────────┘         └─────────────────┘
                                      │
                                      │ MQTTS (optional, Black Label only)
                                      ▼
                             ┌─────────────────┐
                             │  Omnyvore cloud │  ← TotalControl 2 app
                             └─────────────────┘
```

**Delays**: about 1 s from the stove to the module for the closely watched registers, 15 s for the full table (more than 100
registers), 2 s between two publications to Home Assistant, 30 s to the cloud.

## Reverse engineering

The original firmware of the Black Label module was read and analysed to rebuild:

- the Micronova serial protocol (1200 baud 8N2, line inverted on the module side, RAM and EEPROM reads and writes);
- the frame format `[loc][addr][val][cks]`, with an additive checksum;
- the `Addrs_dyn` table: 102 registers (82 in EEPROM, 20 in RAM) for each of the 12 stove types, with the limits of the settings and the
  alarm codes. Examples: `SERBATORIO_VUOTO` (empty hopper), `MODULATION`, `CAUSA_STATO7` (reason for the stop);
- the cloud topics and authentication, and its certificate.

| Document (in French) | Content |
|---|---|
| [PROTOCOLE-MICRONOVA.md](docs/PROTOCOLE-MICRONOVA.md) | serial bus and registers |
| [REGISTRES.md](docs/REGISTRES.md) | register map of the 12 types: addresses, limits, alarms |
| [CLOUD_REVERSE_NOTES.md](docs/CLOUD_REVERSE_NOTES.md) | MQTT cloud and REST API |
| [DUMPING_ORIGINAL.md](docs/DUMPING_ORIGINAL.md) | reading and backing up the original firmware |
| [firmware-cartography.md](analysis/firmware-cartography.md) | analysis of the original firmware |
| [RELATED_PROJECTS.md](docs/RELATED_PROJECTS.md) | related projects |

## Building

```bash
# Every board in boards/, web interface included, in the project's ESP-IDF container
# (version : Dockerfile.esp-idf)
bash scripts/release.sh

# Or a single board, by hand: the web interface (ui/) first, the firmware embeds it
git submodule update --init ui/shared click
tools/build_ui.sh
docker compose build
docker compose run --rm esp-idf idf.py -B build-blacklabel -DBOARD=blacklabel build
docker compose run --rm esp-idf idf.py -B build-external -DBOARD=external build
```

See [docs/BUILDING.md](docs/BUILDING.md).

## Project structure

```
OpenXtraflame/
├── boards/                      # one declaration per board: pins, bus, LED
├── firmware/
│   ├── partitions.csv           # layout compatible with the original firmware
│   └── main/
│       ├── main.c               # start-up, tasks, crash detection
│       ├── config_nvs.c/h       # stored configuration
│       ├── wifi_bridge.c/h      # Wi-Fi, access point, mDNS
│       ├── ble_prov.c/h         # network setup over Bluetooth
│       ├── mqtt_bridge.c/h      # state, Discovery and Home Assistant commands
│       ├── cloud_bridge.c/h     # Extraflame cloud (Black Label only)
│       ├── cloud_rest.c/h       # Extraflame REST API
│       ├── micronova.c/h        # stove serial protocol
│       ├── stove_map.c/h        # registers of the 12 stove types
│       ├── stove_command.c/h    # switch on, switch off, acknowledge
│       ├── bus_scan.c/h         # read-only scan
│       ├── alarm_*.c/h          # alarm histories
│       ├── pellet_forecast.c/h  # refill forecast
│       ├── click.c/h            # mikroBUS Click boards
│       ├── web_ui.c/h           # web server and API
│       ├── ota.c/h              # updates and rollback
│       └── certs/               # Omnyvore CA certificate
├── ui/                          # web interface (Vue 3, TypeScript, Vite), embedded compressed
│   └── shared/                  # isno-ui (submodule): shared ISNO components
├── click/                       # OpenIsnoClick (submodule)
├── docs/                        # documentation (in French)
├── analysis/                    # raw reverse engineering notes
├── ha-config/                   # Home Assistant examples
└── tools/                       # build, checks, reverse engineering helpers
```

## What comes next

- [ ] Verify more stove models in the field
- [ ] Final version 0.1.0
- [ ] Continuous monitoring of the technical parameters, with a bounded number of writes
- [ ] Guardian mode: archive Extraflame's official updates locally ([idea](docs/GUARDIAN_MODE_IDEA.md))
- [ ] `openxtraflame-brain` service (Docker): long history and suggestions ([docs/BRAIN.md](docs/BRAIN.md))
- [ ] Recovery firmware in a dedicated partition

What is already done is in the [release notes](https://github.com/Isno-Open/OpenXtraflame/releases), ideas are in
[docs/IDEAS.md](docs/IDEAS.md).

## Contributing

The most useful thing is a test on a stove model that has not been verified yet. Bugs go to the
[issues](https://github.com/Isno-Open/OpenXtraflame/issues), ideas and questions to the
[discussions](https://github.com/Isno-Open/OpenXtraflame/discussions).

Thanks to [@Zippos92](https://github.com/Zippos92) for a large part of the interface, the optocoupler build and the Terry Plus
readings. A maintainer of the project alongside me: you can [support Zippos92 on Ko-fi](https://ko-fi.com/zippos92).

## Licence

MIT (see [LICENSE](LICENSE)).

## Disclaimer

This project is reverse engineering work done on personal hardware, for educational purposes and personal use. No binary code derived
from Extraflame is distributed. The embedded CA certificate comes from reading the firmware of the author's own module.

You use this firmware on your hardware at your own risk. Extraflame provides no support for this use. Do not automate a start-up that
you cannot keep an eye on.

**The TotalControl 2 compatible cloud mode** needs an official Extraflame account with the stove registered, and uses the credentials
(matricola and secure_code) printed on the stove's label. No licence is bypassed.
