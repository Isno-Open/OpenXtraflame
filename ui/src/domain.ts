// Les valeurs du domaine, declarees une seule fois : le code s'y refere par leur nom, il ne compare pas de texte
// ecrit a la main. Les valeurs qui partent sur le fil (routes, champs du firmware) gardent la forme que le
// firmware attend : seul le nom, cote interface, est en anglais.
//
// Celles qui recopient une definition du firmware (etats OTA, sens d'une trame, etats du poele) sont verifiees
// contre leur en-tete C par test/firmware-contract.test.ts : une divergence fait echouer les essais.

type ValueOf<T> = T[keyof T];

/* Onglets et sections : les ancres d'adresse (#stove/maint, #network/wifi...). */
export const TAB = {
  dashboard: 'dashboard', stove: 'stove', schedule: 'chrono', network: 'network', ota: 'ota', system: 'system', about: 'about',
} as const;
export type TabId = ValueOf<typeof TAB>;
export const SECTION = {
  consumption: 'conso', maintenance: 'maint', settings: 'config',
  wifi: 'wifi', mqtt: 'mqtt', cloud: 'cloud',
  device: 'device', click: 'click', bus: 'bus', log: 'log',
  scheduleStove: 'main', duct1: 'can1', duct2: 'can2',
} as const;
export type SectionId = ValueOf<typeof SECTION>;

/* La carte branchee sur le mikroBUS (/api/click) : ce qu'on demande au module, ou l'id d'une Click publiee, et ou il
   en est avec elle (oic_service.c, STATE_NAME). */
export const CLICK_CHOICE = { auto: 'auto', none: 'none' } as const;
export const CLICK_STATE = { off: 'off', missing: 'missing', waiting: 'waiting', noRoom: 'no_room', fetching: 'fetching', running: 'running' } as const;
export type ClickState = ValueOf<typeof CLICK_STATE>;
/* Une entite qui se commande : sa nature (celle de Home Assistant, oic_ha.c) et les ordres d'une marche-arret. */
export const CLICK_KIND = { switch: 'switch', light: 'light', number: 'number' } as const;
export type ClickKind = (typeof CLICK_KIND)[keyof typeof CLICK_KIND];
export const CLICK_ORDER = { on: 'ON', off: 'OFF' } as const;

/* Commandes du poele : la fin de la route /api/stove/<commande> (web_ui.c, handle_stove_cmd). */
export const STOVE_COMMAND = { on: 'on', off: 'off', resetAlarm: 'reset_alarm' } as const;
export type StoveCommand = ValueOf<typeof STOVE_COMMAND>;
/* Reglages envoyes en fin de route : /api/stove/setpoint/<degres>, /api/stove/power/<niveau>. */
export const STOVE_SETTING = { setpoint: 'setpoint', power: 'power' } as const;
export type StoveSetting = ValueOf<typeof STOVE_SETTING>;

/* Lecture seule du module (champ read_only_mode de /config.json) : read_only_mode_t de firmware/main/read_only.h.
   auto : active tant qu'aucun type de poele n'est choisi. */
export const READ_ONLY_MODE = { auto: 0, on: 1, off: 2 } as const;
export type ReadOnlyMode = ValueOf<typeof READ_ONLY_MODE>;
/* Espaces d'une collecte de donnees, dans l'ordre du firmware (bus_scan_space_t, space_names de bus_scan.c). */
export const COLLECT_SPACE = { ram: 'ram', eeprom: 'eeprom', eepromBank1: 'eeprom_bank1' } as const;
export type CollectSpace = ValueOf<typeof COLLECT_SPACE>;
/* Dernier echec d'une collecte (champ error de /api/collect, collect_run.c). */
export const COLLECT_ERROR = { none: '', busy: 'busy', stoveSilent: 'stove_silent', saveFailed: 'save_failed' } as const;
export type CollectError = ValueOf<typeof COLLECT_ERROR>;
/* Refus d'un depart de collecte : 409 (une collecte ou un balayage tourne), 507 (les collectes gardees sont au
   maximum, aucune n'est remplacee). */
export const HTTP_INSUFFICIENT_STORAGE = 507;

/* Etats de /ota/status (champ state) : ota_state_t de firmware/main/ota.h. */
export const OTA_STATE = { idle: 0, receiving: 1, verifying: 2, applying: 3, rebooting: 4, failed: 99 } as const;
export type OtaState = ValueOf<typeof OTA_STATE>;

/* Etats du poele (champ state de /status.json) : mn_stove_state_t (MN_STATE_*) de firmware/main/micronova.h. */
export const STOVE_STATE = {
  off: 0, starting: 1, loadingPellets: 2, ignition: 3, work: 4, brazierCleaning: 5, finalCleaning: 6, standby: 7, alarm: 8, memoryAlarm: 9,
} as const;
export type StoveState = ValueOf<typeof STOVE_STATE>;

/* Ventilation en MODE, sur les types ou fan_modes est vrai (Terry Plus) : SM_FAN_MODE_* de firmware/main/stove_map.h. */
export const FAN_MODE = { off: 0, comfort: 1, auto: 2 } as const;
export type FanMode = ValueOf<typeof FAN_MODE>;
/* Les ventilations dont le module ecrit le mode, par leur nom de route (/api/stove/fan/<nom>/<mode>) : les noms de
   duct_fan_from_name, firmware/main/duct.c. */
export const FAN_TARGET = { amb: 'amb', can1: 'can1', can2: 'can2' } as const;
export type FanTarget = ValueOf<typeof FAN_TARGET>;
/* Les canalisations dont la consigne se regle (/api/stove/duct_setpoint/<1|2>/<°C>), quand leur sonde est lue. */
export type Duct = 1 | 2;

/* Ce qui fonde les adresses d'un type de poele (champ status) : les valeurs de `status` dans
   stoves/stove.schema.json, que le firmware rend telles quelles (stove_map_status_name). */
export const STOVE_TABLE_STATUS = { verified: 'verified', moduleTable: 'module_table', reported: 'reported' } as const;
export type StoveTableStatus = ValueOf<typeof STOVE_TABLE_STATUS>;

/* Sens d'une trame du bus Micronova (champ dir de /debug/uart) : MN_DIR_* de firmware/main/micronova.h. */
export const FRAME_DIR = { rxRead: 0, rxWrite: 1, txReply: 2 } as const;
export type FrameDir = ValueOf<typeof FRAME_DIR>;

/* Zone d'un parametre technicien : ce qu'il touche, et donc s'il se modifie depuis la page. */
export const SAFETY = { safe: 'safe', combustion: 'combustion', danger: 'danger' } as const;
export type Safety = ValueOf<typeof SAFETY>;

/* Gravite d'une conclusion du diagnostic. */
export const SEVERITY = { critical: 'critical', warning: 'warning', info: 'info' } as const;
export type Severity = ValueOf<typeof SEVERITY>;

/* Comportement du Guardian Mode (champ guardian_action de /config.json, guardian_action_mode du firmware). */
export const GUARDIAN_ACTION = { archive: 0, notify: 1, autoApply: 2 } as const;
export type GuardianAction = ValueOf<typeof GUARDIAN_ACTION>;

/* Langues de la page, et la locale de chacune pour les dates. */
export const LANG = { fr: 'fr', it: 'it', en: 'en' } as const;
export type Lang = ValueOf<typeof LANG>;
export const LOCALE: Record<Lang, string> = { fr: 'fr-FR', it: 'it-IT', en: 'en-GB' };
/* Langue d'une page ouverte depuis un navigateur dans une autre langue que les trois. */
export const FALLBACK_LANG: Lang = LANG.en;
/* Chaque langue se nomme dans sa propre langue : on la reconnait sans lire les autres. */
export const LANG_NAME: Record<Lang, string> = { [LANG.fr]: 'Français', [LANG.it]: 'Italiano', [LANG.en]: 'English' };
/* Langue des noms envoyes a Home Assistant (champ ha_lang de /config.json) : ha_lang_t de firmware/main/ha_text.h. */
export const HA_LANG = { [LANG.fr]: 0, [LANG.it]: 1, [LANG.en]: 2 } as const satisfies Record<Lang, number>;
export type HaLang = ValueOf<typeof HA_LANG>;

/* Cles du navigateur (localStorage) : voir storage-keys.ts, lu aussi par vite.config.ts. */
export { DASHBOARD_HIDDEN_STORAGE_KEY, LANG_STORAGE_KEY, STOVE_MODEL_STORAGE_KEY, THEME_STORAGE_KEY } from './storage-keys';

/* Valeurs communes aux interfaces ISNO, declarees dans isno-ui (ui/shared). */
export { BUTTON, THEME, TONE, type ButtonVariant, type Theme, type Tone } from '#isno-ui/kinds';
export { HTTP_CONFLICT } from '#isno-ui/lib/http';
