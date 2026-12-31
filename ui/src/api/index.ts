// La couche API : les ecrans ne parlent qu'a elle. Une fonction par route du firmware (firmware/main/web_ui.c),
// les memes routes et les memes corps que l'ancienne page (firmware/main/web/script.js jusqu'a v0.1.0-rc7).
// Les appels passent par la couche HTTP d'isno-ui : un refus (code HTTP) rejette avec ce code.
import { json, post } from '#isno-ui/lib/http';
import { OTA_RELEASES_URL } from '../ota';
import type { Duct, FanMode, FanTarget, StoveCommand, StoveSetting } from '../domain';
import type {
  AccessPoint, AlarmEvent, BusDump, ClickCatalog, ClickStatus, Chrono, ChronoProgramUpdate, ChronoReply, CollectPackage, CollectStatus, Config, ConfigUpdate, EepromSnapshot,
  MqttDiscovery, MqttTestReply, MqttTestRequest, OkReply, OtaStatus, Release, Status, TechParams, TechWriteReply,
} from './types';

/* Le rejet d'un appel quand la connexion tombe sans reponse (le module redemarre, le Wi-Fi saute) : pas un code
   HTTP. */
export const CONNECTION_LOST = 0;

/* Le paquet des collectes, a telecharger tel quel (lien de la page) : le module le sert en piece jointe. */
export const COLLECT_PACKAGE_URL = '/api/collect/package';

/* Avancement d'un envoi : la part envoyee, entre 0 et 1. */
export type UploadProgress = (fraction: number) => void;

/* Les routes qui redemarrent le module coupent souvent la connexion avant la reponse : ce n'est pas un echec. */
const tolerant = (p: Promise<unknown>): Promise<void> => p.then(() => undefined, () => undefined);
/* Une connexion coupee n'est pas un echec, un refus du module (code HTTP) en est un. */
const tolerantOfDisconnect = (p: Promise<unknown>): Promise<void> => p.then(() => undefined, (e: unknown) => {
  if (typeof e === 'number') throw e;
});

const api = {
  status: (): Promise<Status> => json<Status>('/status.json'),
  config: (): Promise<Config> => json<Config>('/config.json'),
  saveConfig: (update: ConfigUpdate): Promise<OkReply> => post<OkReply>('/config.json', update),
  reboot: (): Promise<void> => tolerant(post('/reboot')),
  factoryReset: (): Promise<void> => tolerant(post('/factory')),
  safeMode: (): Promise<OkReply> => post<OkReply>('/api/safe_mode'),
  scan: (): Promise<AccessPoint[]> => json<AccessPoint[]>('/ap.json'),

  stoveCommand: (command: StoveCommand): Promise<OkReply> => post<OkReply>(`/api/stove/${command}`),
  stoveSetting: (setting: StoveSetting, value: number): Promise<OkReply> => post<OkReply>(`/api/stove/${setting}/${value}`),
  /* Le mode d'une ventilation (Terry Plus) ; la consigne d'une canalisation, refusee (409) sans sa sonde lue. */
  fanMode: (fan: FanTarget, mode: FanMode): Promise<OkReply> => post<OkReply>(`/api/stove/fan/${fan}/${mode}`),
  ductSetpoint: (duct: Duct, celsius: number): Promise<OkReply> => post<OkReply>(`/api/stove/duct_setpoint/${duct}/${celsius}`),

  mqttTest: (request: MqttTestRequest): Promise<MqttTestReply> => post<MqttTestReply>('/mqtt/test', request),
  mqttDiscover: (): Promise<MqttDiscovery> => json<MqttDiscovery>('/mqtt/discover'),

  /* duct : 0 le chrono du poele, 1 ou 2 celui d'un canal de ventilation (lecture seule) ; refresh : le module relit
     ce canal sur le poele tout de suite. */
  chrono: (duct = 0, refresh = false): Promise<Chrono> =>
    json<Chrono>(duct ? `/api/chrono?duct=${duct}${refresh ? '&refresh=1' : ''}` : '/api/chrono'),
  saveChrono: (programs: ChronoProgramUpdate[]): Promise<ChronoReply> => post<ChronoReply>('/api/chrono', { programs }),

  techParams: (): Promise<TechParams> => json<TechParams>('/api/params/tech'),
  writeTechParam: (addr: number, value: number): Promise<TechWriteReply> => post<TechWriteReply>('/api/params/tech/write', { addr, value }),
  eepromSnapshot: (): Promise<EepromSnapshot> => json<EepromSnapshot>('/api/eeprom/snapshot'),
  alarmHistory: (): Promise<AlarmEvent[]> => json<AlarmEvent[]>('/api/history/alarms'),
  resetServiceCounter: (): Promise<OkReply> => post<OkReply>('/api/maint/reset_service'),
  resetCleaningCounter: (): Promise<OkReply> => post<OkReply>('/api/maint/reset_cleaning'),

  otaStatus: (): Promise<OtaStatus> => json<OtaStatus>('/ota/status'),
  /* Le module telecharge et ecrit l'image lui-meme ; l'avancement se lit sur /ota/status. Un refus (400 « url
     required », 500 « task fail ») rejette avec son code ; une connexion coupee non. */
  otaPull: (url: string): Promise<void> => tolerantOfDisconnect(post('/ota/pull', { url })),
  /* La carte repart sur ISNO Launcher, qui installe la derniere version et relance. Un refus rejette. */
  otaByLauncher: (): Promise<void> => tolerantOfDisconnect(post('/ota/launcher')),
  otaRollback: (): Promise<void> => tolerant(post('/ota/rollback')),
  /* L'image envoyee telle quelle dans le corps, avec son avancement : fetch ne donne pas celui d'un envoi. Rejette
     avec le code HTTP d'un refus, ou CONNECTION_LOST si la connexion tombe. */
  otaUpload: (file: File, onProgress: UploadProgress): Promise<void> => new Promise((resolve, reject) => {
    const xhr = new XMLHttpRequest();
    xhr.open('POST', '/ota/upload');
    xhr.upload.addEventListener('progress', e => { if (e.lengthComputable) onProgress(e.loaded / e.total); });
    xhr.onload = () => (xhr.status >= 200 && xhr.status < 300 ? resolve() : reject(xhr.status));
    xhr.onerror = () => reject(CONNECTION_LOST);
    xhr.send(file);
  }),
  /* La derniere version publiee, demandee par le navigateur a GitHub (le module n'a pas besoin d'Internet pour ca). */
  latestRelease: (): Promise<Release> => json<Release>(OTA_RELEASES_URL),

  click: (): Promise<ClickStatus> => json<ClickStatus>('/api/click'),
  chooseClick: (choice: string): Promise<ClickStatus> => post<ClickStatus>('/api/click', { choice }),
  orderClick: (order: string, value: string): Promise<ClickStatus> => post<ClickStatus>('/api/click', { order, value }),
  /* Le module lit la liste chez GitHub : quelques secondes. */
  clickCatalog: (): Promise<ClickCatalog> => json<ClickCatalog>('/api/click/catalog'),

  /* Collecte de donnees d'un poele non documente : refus 409 (occupe), 507 (plein), 400 (etiquette). */
  collect: (): Promise<CollectStatus> => json<CollectStatus>('/api/collect'),
  startCollect: (label: string, clientUnix: number): Promise<OkReply> => post<OkReply>('/api/collect', { label, client_unix: clientUnix }),
  deleteCollect: (id: number): Promise<OkReply> => post<OkReply>('/api/collect/delete', { id }),
  collectPackage: (): Promise<CollectPackage> => json<CollectPackage>(COLLECT_PACKAGE_URL),

  busFrames: (): Promise<BusDump> => json<BusDump>('/debug/uart'),
  firmwareLog: (): Promise<string> => fetch('/debug/logs').then(r => (r.ok ? r.text() : Promise.reject(r.status))),
};

export type Api = typeof api;
export default api;
