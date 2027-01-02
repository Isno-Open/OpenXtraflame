// Les reponses du firmware (firmware/main/web_ui.c et les modules qu'il appelle), champ pour champ. Les ecrans ne
// lisent que ces types ; les fausses reponses des essais (test/fakebox.ts) sont verifiees contre eux.
import type { ClickKind, ClickState, CollectError, CollectSpace, FrameDir, GuardianAction, HaLang, OtaState, ReadOnlyMode, StoveCommand, StoveTableStatus } from '../domain';

/* GET /status.json */
export interface WifiStatus { connected: boolean; ssid: string; ip: string; hostname: string }
/* L'horloge du poele, lue dans son EEPROM (heure locale, a la minute) : seulement la ou elle est verifiee. */
export interface StoveClock { wday: number; hour: number; minute: number; day: number; month: number; year: number }
/* Une ligne de l'historique d'alarmes que le poele garde lui-meme : le code, et le jour du mois, l'heure et la minute
   (le poele ne garde ni le mois ni l'annee). */
export interface StoveAlarmLogEntry { code: number; day: number; hour: number; minute: number }
/* Le bloc model : le type en service, sa table, et les registres propres a ce type (mn_stove_extra_json, micronova.c).
   Les cles de extra et les valeurs de alarms sont celles du firmware : la page les nomme dans model.ts. */
export interface StoveModel {
  type_id: number;
  type_name: string;
  type_selectable: boolean;          // faux sur Black Label : le type vient de secret1, la page cache le choix
  type_chosen: boolean;              // un type a ete choisi (sinon le type par defaut)
  verified: boolean;                 // adresses verifiees sur un poele reel
  status: StoveTableStatus;          // ce qui fonde les adresses : verifie, table du module, ou projet tiers
  pr_table: boolean;
  fan_modes: boolean;                // ventilations en mode (OFF, COMFORT, AUTO), pas en niveau
  amb_min: number; amb_max: number;
  temp_min: number; temp_max: number;
  duct_temp_min: number; duct_temp_max: number;   // consigne d'une canalisation ; max 0 = pas reglable sur ce type
  clock?: StoveClock;
  alarm_log?: StoveAlarmLogEntry[];  // les 5 dernieres alarmes du poele, la plus recente d'abord ; absent tant que non lu
  extra: Record<string, number>;
  alarm_key: string | null;
  alarms: Record<string, string>;    // code decimal -> cle d'alarme du type
}
export interface StoveStatus {
  online: boolean;
  state: number;
  state_label: string;               // mn_state_label : libelle francais, traduit par i18n (firmwareText)
  power: number;
  power_min: number;                 // MN_POWER_MIN / MN_POWER_MAX : bornes du niveau demande
  power_max: number;
  setpoint: number;
  setpoint_min: number;              // bornes du type en service (stove_map_t amb_min / amb_max)
  setpoint_max: number;
  setpoint_settable: boolean;        // le type a une consigne reglable (mn_setpoint_settable)
  chrono_temp_min: number;           // bornes de la consigne d'un programme horaire, propres au type
  chrono_temp_max: number;
  chrono_supported: boolean;         // le type declare ses programmes horaires (mn_chrono_supported) ; sinon rien ne s'y ecrit
  chrono_ducts?: number;             // chronos de canal de ventilation du type (0 a 2) ; absent = aucun
  commands: Record<StoveCommand, boolean>;   // les commandes qui serviraient maintenant (stove_plan)
  read_only?: boolean;               // lecture seule en vigueur (mn_read_only) : aucune ecriture ne part ; absent sur un firmware d'avant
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
  model?: StoveModel;                // absent si le firmware n'a pas pu le composer
}
export interface Status {
  wifi: WifiStatus;
  mqtt: { connected: boolean };
  time_epoch: number;                // heure du module (UTC, SNTP) ; 0 tant qu'elle n'est pas synchronisee
  stove: StoveStatus;
}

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
/* Un type de poele (stove_map.c) et ses modeles commerciaux. */
export interface StoveTypeChoice { id: number; name: string; status: StoveTableStatus; models: string[] }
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
  stove_type: number;                // 0 : aucun choix
  read_only_mode?: ReadOnlyMode;     // absent sur un firmware d'avant
  stove_types: StoveTypeChoice[];
  stove_type_default: string;        // le nom du type retenu sans choix
  stove_name: string;
  ha_discovery: boolean;
  ha_lang?: HaLang;                  // absent sur un firmware d'avant
  publish_interval_ms: number;
  cloud_enabled: boolean;
  click_available?: boolean;         // la carte a un mikroBUS ; absent sur un firmware d'avant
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
  ota_by_launcher?: boolean;         // firmware installe par ISNO Launcher : les mises a jour viennent de lui
  launcher_update?: boolean;         // ce launcher sait mettre a jour sur demande (POST /ota/launcher)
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
  stove_type?: number;               // pris en compte sans redemarrage
  read_only_mode?: ReadOnlyMode;     // pris en compte tout de suite
  ha_discovery?: boolean;
  ha_lang?: HaLang;
  publish_interval_ms?: number;
  cloud_enabled?: boolean;
  tc2_username?: string;
  tc2_password?: string;
  pellet?: Partial<Omit<PelletConfig, 'consumption_p1' | 'consumption_p2' | 'consumption_p3' | 'consumption_p4' | 'consumption_p5'>>;
}

/* GET /ap.json */
export interface AccessPoint { ssid: string; chan: number; rssi: number; auth: number }

/* POST /mqtt/test, GET /mqtt/discover */
export interface MqttTestRequest { host: string; port: number; user: string; pwd: string; tls: boolean }
export interface MqttTestReply { ok: boolean; message: string }
export interface MqttDiscovery { host: string; port?: number; message?: string }

/* GET /api/chrono, POST /api/chrono ; GET ?duct=1 ou 2 : le chrono d'un canal de ventilation, dont les programmes
   n'ont ni consigne ni puissance (temp_c et power absents), rendu avec read_only (le POST est refuse) et loaded (faux
   tant que le module ne l'a pas lu en entier : programs est alors vide) ; reading : le module relit le canal sur le
   poele (?refresh=1, ou relecture de routine) ; age_s : depuis quand les programmes rendus ont ete lus. */
export interface ChronoDay { name: string; enabled: boolean }
/* start, stop : "HH:MM", ou "OFF" quand la telecommande a mis OFF a la place d'une heure (octet 144).
   power : puissance du programme (1 a 5), absente quand le type n'en a pas (chrono_power de la table) ; temp_c :
   consigne, absente sur un canal. */
export interface ChronoProgram { id: number; enabled: boolean; start: string; stop: string; start_raw: number; stop_raw: number; temp_c?: number; power?: number; days: ChronoDay[] }
export interface Chrono { programs: ChronoProgram[]; loaded?: boolean; read_only?: boolean; reading?: boolean; age_s?: number }
export interface ChronoProgramUpdate { id: number; enabled: boolean; start: string; stop: string; temp_c?: number; power?: number; days: boolean[] }
/* failed : ecritures refusees (file pleine, valeur hors bornes), ok vaut alors faux. Seules les valeurs qui changent
   partent au poele : writes peut valoir 0 quand rien n'a change. */
export interface ChronoReply { ok: boolean; writes: number; failed?: number }

/* GET /api/params/tech, POST /api/params/tech/write */
export interface TechParam { eep_addr: number; value: number }
export interface TechParams {
  params: TechParam[];
  base_addr: number;
  count: number;
  pr_table: boolean;                 // la table Pr01-Pr30 vaut pour le type en service
  pr_write: boolean;                 // le firmware accepte l'ecriture d'un parametre (coupee tant que non verifiee)
}
export interface TechWriteReply { ok: boolean; addr: number; value: number }

/* GET /api/eeprom/snapshot */
export interface EepromSnapshot { count: number; ts: number; eeprom: number[] }

/* GET /api/history/alarms */
export interface AlarmEvent { code: number; ts_start: number; ts_end: number; duration_s?: number }

/* GET /api/collect, POST /api/collect, GET /api/collect/package (collect.c, collect_run.c). Une collecte : les trois
   balayages en lecture seule d'un meme moment. values[adresse] : la valeur lue, null si l'adresse n'a pas repondu, n'a
   pas ete lue, ou a repondu avec une somme fausse (rangee dans doubtful). */
export interface CollectSpaceData {
  space: CollectSpace;
  read_loc: number;
  complete: boolean;
  aborted: boolean;                  // arrete : poele muet
  duration_ms: number;
  ok: number; no_reply: number; bad_checksum: number; not_read: number;
  values?: (number | null)[];        // seulement dans le paquet
  doubtful?: { addr: number; value: number }[];
}
export interface CollectSummary {
  id: number;
  label: string;
  started_unix: number;              // 0 : heure inconnue
  uptime_s: number;
  firmware: string;
  stove_type: string;
  read_only: boolean;
  spaces: CollectSpaceData[];
}
export interface CollectStatus {
  running: boolean;
  max: number;
  spaces: number;
  addresses: number;
  error: CollectError;
  label?: string;                    // pendant une collecte
  space_index?: number;
  space?: CollectSpace;
  done?: number;                     // adresses lues de l'espace en cours
  collections: CollectSummary[];
}
export interface CollectPackage { format: string; format_version: number; board: string; firmware: string; collections: CollectSummary[] }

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

/* /api/click et /api/click/catalog : la carte du mikroBUS. choice : un CLICK_CHOICE, ou l'id d'une Click. */
export interface ClickValue { label: string; label_en: string; value: string; unit: string; order?: string; kind?: ClickKind }
export interface ClickStatus { choice: string; state: ClickState; id?: string; name?: string; values: ClickValue[] }
export interface ClickCatalog { clicks: { id: string; name: string }[] }
