// Un faux module OpenXtraflame pour les essais : les routes du firmware (web_ui.c), avec des reponses typees par
// src/api/types.ts (satisfies : une reponse qui ne suit plus le contrat ne compile pas). Chaque appel est note ;
// une route inconnue repond 404 ET est notee a part, pour que l'essai qui l'a provoquee echoue.
import { CLICK_CHOICE, CLICK_STATE, COLLECT_ERROR, COLLECT_SPACE, FRAME_DIR, GUARDIAN_ACTION, HTTP_INSUFFICIENT_STORAGE, OTA_STATE, READ_ONLY_MODE, STOVE_TABLE_STATUS, type OtaState } from '../src/domain';
import { OTA_RELEASES_URL } from '../src/ota';
import type {
  AccessPoint, AlarmEvent, BusDump, ClickCatalog, ClickStatus, Chrono, ChronoReply, CollectPackage, CollectStatus, CollectSummary, Config, EepromSnapshot, MqttDiscovery, MqttTestReply, OkReply, OtaStatus,
  Release, Status, StoveModel, TechParams, TechWriteReply,
} from '../src/api/types';

export interface Call { method: string; path: string; body: unknown; query?: string }   // query : « duct=1 », sans le ?
interface Route { method: string; path: string | RegExp; reply: (call: Call) => unknown; status?: (call: Call) => number; text?: boolean;
  wait?: () => Promise<void> | null; lost?: () => boolean }

export const OTA_ASSET = 'openxtraflame-isno-super-ota.bin';

/* Le bloc model d'une Terry Plus (I_CANAL_2, type 3) choisie sur un module externe : registres propres, ventilation en
   mode, horloge du poele, et les codes d'alarme de ce type. */
export const stoveModel = (): StoveModel => ({
  type_id: 3, type_name: 'I_CANAL_2', type_selectable: true, type_chosen: true, verified: true, status: STOVE_TABLE_STATUS.verified, pr_table: false, fan_modes: true,
  amb_min: 6, amb_max: 38, temp_min: 0, temp_max: 0, duct_temp_min: 7, duct_temp_max: 37,
  clock: { wday: 6, hour: 16, minute: 48, day: 12, month: 12, year: 2026 },
  /* La plus recente d'abord : le 12 de ce mois, puis le 28 (donc novembre), puis le 30 (donc octobre). */
  alarm_log: [{ code: 16, day: 12, hour: 9, minute: 5 }, { code: 144, day: 28, hour: 20, minute: 10 }, { code: 16, day: 30, hour: 7, minute: 0 }],
  extra: { t_chamber_k: 410, brazier_pos: 0, fan_can1: 2, fumes_fan: 1650, mystere: 7 },
  alarm_key: null,
  alarms: { 16: 'mancata_accensione', 144: 'porta_aperta', 145: 'cle_inconnue' },
} satisfies StoveModel);

export const status = (): Status => ({
  wifi: { connected: true, ssid: 'maison', ip: '192.168.1.42', hostname: 'openxtraflame-ab12' },
  mqtt: { connected: true },
  time_epoch: 1797000000,
  stove: {
    online: true, state: 4, state_label: 'En marche', power: 3, power_min: 1, power_max: 5, setpoint: 21, setpoint_min: 6, setpoint_max: 38,
    setpoint_settable: true, chrono_supported: true, chrono_temp_min: 6, chrono_temp_max: 38, commands: { on: true, off: true, reset_alarm: true },
    hours_total: 1200, starts_total: 310, hours_p1: 100, hours_p2: 200, hours_p3: 300, hours_p4: 400, hours_p5: 200,
    pellets_total_kg: 2400, pellets_since_refill_kg: 8, pellets_remaining_kg: 12, pellets_cost_lifetime_eur: 912.5, power_real: 3,
    stove_type: 'I023', stove_model: 'Teodora Evo', matricola: 'X123', t_ambient: 20.5, t_smoke: 150,
    hours_since_service: 40, hours_before_service: 960, starts_since_cleaning: 12, starts_before_cleaning: 18, alarm_code: 0, modulation: 0,
    model: stoveModel(),
  },
} satisfies Status);

export const config = (): Config => ({
  provisioned: true, click_available: true, wifi_ssid: 'maison', wifi_password_set: true, mqtt_password_set: true, mqtt_user_set: true,
  mqtt_host: '192.168.1.10', mqtt_port: 1883, mqtt_user: 'ha', mqtt_prefix: 'openxtraflame', mqtt_tls: false,
  stove_type: 3, read_only_mode: READ_ONLY_MODE.off, stove_name: 'Salon', ha_discovery: true, ha_lang: 0, publish_interval_ms: 5000,
  stove_types: [
    { id: 1, name: 'I_CALD', status: STOVE_TABLE_STATUS.moduleTable, models: [] },
    { id: 3, name: 'I_CANAL_2', status: STOVE_TABLE_STATUS.verified, models: ['Terry Plus'] },
    { id: 8, name: 'I_VENT', status: STOVE_TABLE_STATUS.verified, models: ['Teodora Evo', 'Amika'] },
    { id: 13, name: 'MCZ_MICRONOVA', status: STOVE_TABLE_STATUS.reported, models: [] },
  ],
  /* Le firmware dit I_VENT ; un autre nom ici prouve que la page lit celui du module au lieu de le recopier. */
  stove_type_default: 'I_VENT_2',
  cloud_enabled: false, cloud_supported: true, tc2_username: 'moi@exemple.com', tc2_password_set: true, tc2_stove_id: '42', tc2_stove_model: 'Teodora',
  pellet: {
    tank_capacity_kg: 15, consumption_p1: 0.6, consumption_p2: 0.9, consumption_p3: 1.2, consumption_p4: 1.5, consumption_p5: 1.8,
    sack_size_kg: 15, price_per_sack: 5.7, winter_days: 180, stove_nominal_kw: 8, stove_min_kw: 2.5, stove_efficiency: 90, pellet_calorific: 4.9,
  },
  guardian_supported: true, guardian_enabled: false, guardian_url: '', guardian_action: GUARDIAN_ACTION.archive,
  version: 'v0.1.0', idf_version: 'v6.1', target: 'isno-super', ota_asset: OTA_ASSET,
} satisfies Config);

const DAY_NAMES = ['lun', 'mar', 'mer', 'jeu', 'ven', 'sam', 'dim'];
/* noPower : un type sans puissance par programme (I_VENT_5 : chrono_power absent de sa table). */
const chrono = (noPower = false): Chrono => ({
  programs: [1, 2, 3, 4].map(id => ({
    id, enabled: id === 1, start: id === 3 ? 'OFF' : '06:30', stop: '08:00', start_raw: 39, stop_raw: 48, temp_c: 21,
    ...(noPower ? {} : { power: 3 }),
    days: DAY_NAMES.map((name, i) => ({ name, enabled: i < 5 })),
  })),
} satisfies Chrono);
/* Le chrono d'un canal (?duct=1 ou 2), en lecture seule : heures, jours et activation, sans consigne ni puissance.
   Canal 1 : P1 de 18:00 a 22:00 tous les jours ; canal 2 : rien d'actif. Pas encore lu par le module : aucun programme. */
const ductChrono = (duct: number, loaded: boolean, reading: boolean): Chrono => ({
  loaded, read_only: true, reading, ...(loaded ? { age_s: 180 } : {}),
  programs: !loaded ? [] : [1, 2, 3, 4].map(id => ({
    id, enabled: duct === 1 && id === 1, start: '18:00', stop: '22:00', start_raw: 108, stop_raw: 132,
    days: DAY_NAMES.map(name => ({ name, enabled: true })),
  })),
} satisfies Chrono);
const ductOf = (c: Call): number => Number(new URLSearchParams(c.query ?? '').get('duct') ?? 0);

/* Pr01 (0x40) a 15, Pr04-Pr08 tres bas (diagnostic « coclea »), le reste a sa valeur factory. */
const techParams = (prTable: boolean, prWrite: boolean): TechParams => ({
  params: Array.from({ length: 30 }, (_, i) => ({ eep_addr: 0x40 + i, value: [0x43, 0x44, 0x47].includes(0x40 + i) ? 5 : 15 })),
  base_addr: 0x40, count: 30, pr_table: prTable, pr_write: prWrite,
} satisfies TechParams);

/* Une collecte de donnees : les trois espaces, valeurs = adresse, sauf ce que changes impose (RAM) ; 0x11 sans reponse. */
export const collection = (id: number, label: string, changes: Record<number, number> = {}): CollectSummary => ({
  id, label, started_unix: 1798640021 + id * 600, uptime_s: 875, firmware: 'v0.1.0', stove_type: 'I_VENT', read_only: true,
  spaces: Object.values(COLLECT_SPACE).map((space, s) => ({
    space, read_loc: [0, 32, 33][s] ?? 0, complete: true, aborted: false, duration_ms: 91000, ok: 255, no_reply: 1, bad_checksum: 0, not_read: 0,
    values: Array.from({ length: 256 }, (_, a) => (a === 0x11 ? null : s === 0 && a in changes ? changes[a] ?? null : a)),
    doubtful: [],
  })),
} satisfies CollectSummary);

/* Un champ numerique d'un corps JSON, lu sans assertion de type. */
function field(body: unknown, key: string): number {
  const v: unknown = body && typeof body === 'object' ? Reflect.get(body, key) : undefined;
  if (typeof v !== 'number') throw new Error(`corps sans ${key} numerique : ${JSON.stringify(body)}`);
  return v;
}

function textField(body: unknown, key: string): string {
  const v: unknown = body && typeof body === 'object' ? Reflect.get(body, key) : undefined;
  if (typeof v !== 'string') throw new Error(`corps sans ${key} : ${JSON.stringify(body)}`);
  return v;
}
/* Une Ambient 6 reconnue, qui lit 412 lx. */
const click = (): ClickStatus => ({
  choice: CLICK_CHOICE.auto, state: CLICK_STATE.running, id: 'ambient6-click', name: 'Ambient 6 Click',
  values: [{ label: 'Luminosité', label_en: 'Illuminance', value: '412', unit: 'lx' }],
} satisfies ClickStatus);

export interface FakeBox {
  mikrobus: boolean;             // la carte a un mikroBUS (click_available)
  click: ClickStatus;            // la carte du mikroBUS (/api/click)
  calls: Call[];
  unknown: Call[];
  routes: Route[];
  otaStates: OtaState[];         // les etats successifs que /ota/status rendra pendant un Pull
  stoveRefuses: boolean;         // les commandes du poele rendent 409
  configSaveFails: boolean;      // POST /config.json rend 500 (NVS non ecrite)
  config: Partial<Config>;       // les champs que l'essai impose a /config.json
  offline: boolean;              // la carte ne repond plus (elle est sur le launcher)
  launcherInstalls: string;      // la version que le launcher laisse sur la carte (celle d'avant : il n'a pas pu)
  pullRefused: boolean;          // /ota/pull rend 400 (« url required »)
  stovePower: number | null;     // la puissance que /status.json rapporte, si l'essai l'impose
  stove: Partial<Status['stove']>;   // les champs du poele que l'essai impose a /status.json
  prTable: boolean;              // /api/params/tech : la table Pr vaut pour le type
  prWrite: boolean;              // /api/params/tech : le firmware accepte l'ecriture (faux, comme le firmware actuel)
  alarms: AlarmEvent[] | null;   // l'historique que l'essai impose a /api/history/alarms
  techFails: boolean;            // /api/params/tech : le module repond en erreur
  chronoFailed: number;          // POST /api/chrono : ecritures refusees par le module (file pleine)
  chronoNoPower: boolean;        // GET /api/chrono : programmes sans puissance (I_VENT_5)
  ductLoaded: boolean;           // GET /api/chrono?duct=N : le module a deja lu le chrono des canaux
  ductReading: boolean;          // GET /api/chrono?duct=N : le module relit le canal sur le poele
  settingHold: Promise<void> | null;  // POST /api/stove/setpoint|power : la reponse attend cette promesse
  chronoHold: Promise<void> | null;  // POST /api/chrono : la reponse attend cette promesse
  chronoReadHold: Promise<void> | null;  // GET /api/chrono : la reponse attend cette promesse
  chronoLost: boolean;           // POST /api/chrono : la requete part, la reponse se perd (connexion tombee)
  collections: CollectSummary[]; // les collectes gardees par le module
  collectPolls: number;          // une collecte tourne : encore autant de lectures de /api/collect avant sa fin
  collectLabel: string;          // l'etiquette de la collecte en cours
  collectChanges: Record<number, number>;   // les valeurs RAM que la prochaine collecte lira autrement
  collectBusy: boolean;          // POST /api/collect rend 409
  collectHold: Promise<void> | null;  // GET /api/collect : la reponse attend cette promesse
  hit: (method: string, path: string) => Call[];
  fetch: typeof fetch;
}

export function fakeBox(): FakeBox {
  const box: FakeBox = {
    mikrobus: true, click: click(), calls: [], unknown: [], otaStates: [OTA_STATE.receiving, OTA_STATE.verifying, OTA_STATE.rebooting], stoveRefuses: false, configSaveFails: false, pullRefused: false, launcherInstalls: 'v0.2.0', config: {}, offline: false, stovePower: null,
    stove: {}, prTable: true, prWrite: false, alarms: null, techFails: false, chronoFailed: 0, chronoNoPower: false, ductLoaded: true, ductReading: false, chronoHold: null, chronoReadHold: null, chronoLost: false, settingHold: null,
    collections: [collection(0, 'Viviana 0')], collectPolls: 0, collectLabel: '', collectChanges: {}, collectBusy: false, collectHold: null,
    routes: [],
    hit: (method, path) => box.calls.filter(c => c.method === method && c.path === path),
    fetch: async (input, init) => {
      const url = typeof input === 'string' ? input : input instanceof URL ? input.href : input.url;
      const local = !(url.startsWith('http') && !url.startsWith(location.origin));
      const path = local ? new URL(url, location.origin).pathname : url;
      const query = local ? new URL(url, location.origin).search.slice(1) : '';
      const method = (init?.method ?? 'GET').toUpperCase();
      const raw = init?.body;
      const body = typeof raw === 'string' ? JSON.parse(raw) : raw ?? null;
      const call: Call = { method, path, body, ...(query ? { query } : {}) };
      const route = box.routes.find(r => r.method === method && (typeof r.path === 'string' ? r.path === path : r.path.test(path)));
      if (!route) { box.unknown.push(call); return new Response('not found', { status: 404 }); }
      box.calls.push(call);
      await route.wait?.();
      if (box.offline || route.lost?.()) throw new TypeError('Failed to fetch');
      const code = route.status?.(call) ?? 200;
      const reply = route.reply(call);
      return new Response(route.text ? String(reply) : JSON.stringify(reply), { status: code });
    },
  };
  const ok = (): OkReply => ({ ok: true });
  const stove = (): number => (box.stoveRefuses ? 409 : 200);
  box.routes = [
    { method: 'GET', path: '/status.json', reply: () => {
      const s = status();
      if (box.stovePower !== null) s.stove.power = box.stovePower;
      return { ...s, stove: { ...s.stove, ...box.stove } };
    } },
    { method: 'GET', path: '/config.json', reply: () => ({ ...config(), ...box.config, click_available: box.mikrobus }) },
    { method: 'POST', path: '/config.json', reply: ok, status: () => (box.configSaveFails ? 500 : 200) },
    { method: 'POST', path: '/reboot', reply: ok },
    { method: 'POST', path: '/factory', reply: ok },
    { method: 'POST', path: '/api/safe_mode', reply: ok },
    { method: 'GET', path: '/ap.json', reply: () => [{ ssid: 'faible', chan: 6, rssi: -80, auth: 3 }, { ssid: 'maison', chan: 1, rssi: -50, auth: 3 }] satisfies AccessPoint[] },
    { method: 'POST', path: /^\/api\/stove\/(on|off|reset_alarm)$/, reply: ok, status: stove },
    { method: 'POST', path: /^\/api\/stove\/(setpoint|power)\/\d+$/, reply: ok, status: stove, wait: () => box.settingHold },
    /* La table du firmware dit /api/stove/fan/* et /api/stove/duct_setpoint/* : l'etoile seule y est essayee. */
    { method: 'POST', path: /^\/api\/stove\/fan\/(amb|can[12]|1)(\/[0-2])?$/, reply: ok, status: stove },
    { method: 'POST', path: /^\/api\/stove\/duct_setpoint\/[12](\/\d+)?$/, reply: ok, status: stove },
    { method: 'GET', path: '/api/click', reply: () => box.click },
    { method: 'POST', path: '/api/click', reply: c => {
      const order = c.body && typeof c.body === 'object' && 'order' in c.body ? textField(c.body, 'order') : null;
      box.click = order === null ? { ...box.click, choice: textField(c.body, 'choice') }
        : { ...box.click, values: box.click.values.map(v => (v.order === order ? { ...v, value: textField(c.body, 'value') } : v)) };
      return box.click;
    } },
    { method: 'GET', path: '/api/click/catalog', reply: () => ({ clicks: [{ id: 'ambient6-click', name: 'Ambient 6 Click' }] }) satisfies ClickCatalog },
    { method: 'POST', path: '/mqtt/test', reply: () => ({ ok: false, message: 'Broker : refuse (CONNACK=5)' }) satisfies MqttTestReply },
    { method: 'GET', path: '/mqtt/discover', reply: () => ({ host: '192.168.1.20', port: 1884 }) satisfies MqttDiscovery },
    { method: 'GET', path: '/api/chrono', reply: c => (ductOf(c) ? ductChrono(ductOf(c), box.ductLoaded, box.ductReading) : chrono(box.chronoNoPower)),
      wait: () => box.chronoReadHold },
    { method: 'POST', path: '/api/chrono', reply: () => ({ ok: box.chronoFailed === 0, writes: 3, failed: box.chronoFailed }) satisfies ChronoReply,
      wait: () => box.chronoHold, lost: () => box.chronoLost },
    { method: 'GET', path: '/api/params/tech', reply: () => techParams(box.prTable, box.prWrite), status: () => (box.techFails ? 500 : 200) },
    { method: 'POST', path: '/api/params/tech/write', reply: c => ({ ok: true, addr: field(c.body, 'addr'), value: field(c.body, 'value') }) satisfies TechWriteReply },
    { method: 'GET', path: '/api/eeprom/snapshot', reply: () => ({ count: 256, ts: 1, eeprom: new Array<number>(256).fill(0) }) satisfies EepromSnapshot },
    { method: 'GET', path: '/api/collect', reply: (): CollectStatus => {
      if (box.collectPolls > 0 && --box.collectPolls === 0) {
        const id = [0, 1, 2, 3].find(i => !box.collections.some(c => c.id === i)) ?? 0;
        box.collections.push(collection(id, box.collectLabel, box.collectChanges));
      }
      const running = box.collectPolls > 0;
      const summary = box.collections.map(c => ({ ...c, spaces: c.spaces.map(({ values: _v, doubtful: _d, ...s }) => s) }));
      return { running, max: 4, spaces: 3, addresses: 256, error: COLLECT_ERROR.none, collections: summary,
        ...(running ? { label: box.collectLabel, space_index: 1, space: COLLECT_SPACE.eeprom, done: 128 } : {}) };
    }, wait: () => box.collectHold },
    { method: 'POST', path: '/api/collect', reply: c => {
      const label = textField(c.body, 'label');
      field(c.body, 'client_unix');
      if (box.collectBusy || box.collections.length >= 4) return { ok: false };   // refuse : rien ne demarre
      box.collectLabel = label;
      box.collectPolls = 2;
      return { ok: true };
    },
      status: () => (box.collectBusy ? 409 : box.collections.length >= 4 ? HTTP_INSUFFICIENT_STORAGE : 200) },
    { method: 'POST', path: '/api/collect/delete', reply: c => { const id = field(c.body, 'id'); box.collections = box.collections.filter(x => x.id !== id); return { ok: true }; } },
    { method: 'GET', path: '/api/collect/package', reply: () => ({ format: 'openxtraflame-collect', format_version: 1, board: 'isno-super', firmware: 'v0.1.0', collections: box.collections }) satisfies CollectPackage },
    { method: 'GET', path: '/api/history/alarms', reply: () => box.alarms ?? [{ code: 16, ts_start: 1700000000, ts_end: 1700000600 }] satisfies AlarmEvent[] },
    { method: 'POST', path: '/api/maint/reset_service', reply: ok },
    { method: 'POST', path: '/api/maint/reset_cleaning', reply: ok },
    { method: 'GET', path: '/ota/status', reply: () => ({ state: box.otaStates.shift() ?? OTA_STATE.rebooting, total: 1000, written: 500, message: '', version: 'v0.1.0' }) satisfies OtaStatus },
    { method: 'POST', path: '/ota/pull', reply: ok, status: () => (box.pullRefused ? 400 : 200) },
    { method: 'POST', path: '/ota/rollback', reply: ok },
    { method: 'POST', path: '/ota/launcher', reply: () => { box.config.version = box.launcherInstalls; return { ok: true }; } },
    { method: 'GET', path: '/debug/uart', reply: () => ({ seq: 7, frames: [{ t_ms: 1200, dir: FRAME_DIR.rxRead, addr: 0x21, data: 4 }, { t_ms: 1210, dir: FRAME_DIR.txReply, addr: 0x21, data: 4 }] }) satisfies BusDump },
    { method: 'GET', path: '/debug/logs', reply: () => 'I (12) WEB: pret\nW (13) MN: lent\nE (14) MQTT: refuse\n', text: true },
    {
      method: 'GET', path: OTA_RELEASES_URL,
      reply: () => ({ tag_name: 'v0.2.0', assets: [{ name: OTA_ASSET, browser_download_url: `https://example.invalid/${OTA_ASSET}` }, { name: 'openxtraflame-external-ota.bin', browser_download_url: 'https://example.invalid/autre' }] }) satisfies Release,
    },
  ];
  return box;
}

/* L'envoi d'une image passe par XMLHttpRequest (avancement) : un faux qui note l'envoi comme un appel. */
export function fakeXhr(box: FakeBox) {
  class FakeXhr {
    status = 0;
    upload = { listeners: [] as ((e: { lengthComputable: boolean; loaded: number; total: number }) => void)[], addEventListener(_: string, f: (e: { lengthComputable: boolean; loaded: number; total: number }) => void) { this.listeners.push(f); } };
    onload: (() => void) | null = null;
    onerror: (() => void) | null = null;
    private method = ''; private path = '';
    open(method: string, path: string): void { this.method = method; this.path = path; }
    send(body: unknown): void {
      box.calls.push({ method: this.method, path: this.path, body });
      for (const f of this.upload.listeners) f({ lengthComputable: true, loaded: 1, total: 2 });
      this.status = 200;
      queueMicrotask(() => this.onload?.());
    }
  }
  return FakeXhr;
}
