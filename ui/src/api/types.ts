// Les reponses du firmware (firmware/main/web_ui.c et les modules qu'il appelle), champ pour champ. Les ecrans ne
// lisent que ces types ; les fausses reponses des essais (test/fakebox.ts) sont verifiees contre eux.
import type { FrameDir, GuardianAction, OtaState } from '../domain';

/* GET /status.json */
export interface WifiStatus { connected: boolean; ssid: string; ip: string; hostname: string }
export interface StoveStatus {
  online: boolean;
  state: number;
  state_label: string;               // mn_state_label : libelle francais, traduit par i18n (firmwareText)
  power: number;
  power_min: number;                 // MN_POWER_MIN / MN_POWER_MAX : bornes du niveau demande
  power_max: number;
  setpoint: number;
  setpoint_min: number;              // MN_SETPOINT_MIN_C / MN_SETPOINT_MAX_C
  setpoint_max: number;
  hours_total: number;
  starts_total: number;
  hours_p1: number; hours_p2: number; hours_p3: number; hours_p4: number; hours_p5: number;
  pellets_total_kg: number;
  pellets_since_refill_kg: number;
  pellets_remaining_kg: number;
  pellets_cost_lifetime_eur: number;
  power_real: number;
  stove_type: string;
  stove_model: string;
  matricola: string;
  t_ambient: number;
  t_smoke: number;
  hours_since_service: number;
  hours_before_service: number;
  starts_since_cleaning: number;
  starts_before_cleaning: number;
  alarm_code: number;
  modulation: number;
}
export interface Status { wifi: WifiStatus; mqtt: { connected: boolean }; stove: StoveStatus }

/* GET /config.json */
export interface PelletConfig {
  tank_capacity_kg: number;
  consumption_p1: number; consumption_p2: number; consumption_p3: number; consumption_p4: number; consumption_p5: number;
  sack_size_kg: number;
  price_per_sack: number;
  winter_days: number;
  stove_nominal_kw: number;
  stove_min_kw: number;
  stove_efficiency: number;
  pellet_calorific: number;
}
export interface Config {
  provisioned: boolean;
  wifi_ssid: string;
  wifi_password_set: boolean;
  mqtt_password_set: boolean;
  mqtt_user_set: boolean;
  mqtt_host: string;
  mqtt_port: number;
  mqtt_user: string;
  mqtt_prefix: string;
  mqtt_tls: boolean;
  stove_type: number;
  stove_name: string;
  ha_discovery: boolean;
  publish_interval_ms: number;
  cloud_enabled: boolean;
  cloud_supported: boolean;          // le profil de la carte a le pont cloud (carte d'origine)
  tc2_username?: string;             // seulement si cloud_supported
  tc2_password_set?: boolean;
  tc2_stove_id?: string;
  tc2_stove_model?: string;
  pellet: PelletConfig;
  guardian_supported: boolean;
  guardian_enabled?: boolean;        // seulement si guardian_supported
  guardian_url?: string;
  guardian_action?: GuardianAction;
  version: string;
  idf_version: string;
  target: string;                    // l'id de boards/<carte>.json
  ota_asset: string;                 // le nom de l'image OTA publiee pour CETTE carte
}

/* POST /config.json : seuls les champs presents sont ecrits ; un mot de passe ou un identifiant vide ne change rien. */
export interface ConfigUpdate {
  wifi_ssid?: string;
  wifi_pwd?: string;
  mqtt_host?: string;
  mqtt_port?: number;
  mqtt_user?: string;
  mqtt_pwd?: string;
  mqtt_prefix?: string;
  mqtt_tls?: boolean;
  stove_name?: string;
  ha_discovery?: boolean;
  publish_interval_ms?: number;
  cloud_enabled?: boolean;
  tc2_username?: string;
  tc2_password?: string;
  pellet?: Partial<Omit<PelletConfig, 'consumption_p1' | 'consumption_p2' | 'consumption_p3' | 'consumption_p4' | 'consumption_p5'>>;
  guardian_enabled?: boolean;
  guardian_url?: string;
  guardian_token?: string;
  guardian_action?: GuardianAction;
}

/* GET /ap.json */
export interface AccessPoint { ssid: string; chan: number; rssi: number; auth: number }

/* POST /mqtt/test, GET /mqtt/discover */
export interface MqttTestRequest { host: string; port: number; user: string; pwd: string; tls: boolean }
export interface MqttTestReply { ok: boolean; message: string }
export interface MqttDiscovery { host: string; port?: number; message?: string }

/* GET /api/chrono, POST /api/chrono */
export interface ChronoDay { name: string; enabled: boolean }
export interface ChronoProgram { id: number; enabled: boolean; start: string; stop: string; start_raw: number; stop_raw: number; temp_c: number; days: ChronoDay[] }
export interface Chrono { programs: ChronoProgram[] }
export interface ChronoProgramUpdate { id: number; enabled: boolean; start: string; stop: string; temp_c: number; days: boolean[] }
export interface ChronoReply { ok: boolean; writes: number }

/* GET /api/params/tech, POST /api/params/tech/write */
export interface TechParam { eep_addr: number; value: number }
export interface TechParams { params: TechParam[]; base_addr: number; count: number }
export interface TechWriteReply { ok: boolean; addr: number; value: number }

/* GET /api/eeprom/snapshot */
export interface EepromSnapshot { count: number; ts: number; eeprom: number[] }

/* GET /api/history/alarms */
export interface AlarmEvent { code: number; ts_start: number; ts_end: number; duration_s?: number }

/* GET /ota/status */
export interface OtaStatus { state: OtaState; total: number; written: number; message: string; version: string }

/* GET /debug/uart */
export interface BusFrame { t_ms: number; dir: FrameDir; addr: number; data: number }
export interface BusDump { seq: number; frames: BusFrame[] }

/* La derniere version publiee (API GitHub, lue par le navigateur). */
export interface ReleaseAsset { name: string; browser_download_url: string }
export interface Release { tag_name?: string; name?: string; assets?: ReleaseAsset[] }

/* Les reponses courtes { ok } des commandes. */
export interface OkReply { ok: boolean }
