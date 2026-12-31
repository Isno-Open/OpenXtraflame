// Le type de poele en service et ce qui en depend (bloc model de /status.json, PR #13) : le choix du modele dans la
// page, les registres propres au type, les libelles des alarmes. Le firmware fournit les types, leurs modeles, les
// cles des registres et celles des alarmes (stove_map.c, micronova.c) ; la page ne fait que les nommer. Les cles
// nommees ici sont verifiees contre le firmware par test/firmware-contract.test.ts, dans les deux sens.
import { FAN_MODE, STOVE_TABLE_STATUS, type FanMode, type StoveTableStatus } from './domain';
import type { StoveModel, StoveStatus, StoveTypeChoice } from './api/types';
import { t, type Message } from './i18n/index';

/* L'unite d'un registre ou d'un parametre technicien, et son texte (traduit : « tr/min » devient « rpm »). */
export const UNIT = {
  none: 'none', celsius: 'celsius', rpm: 'rpm', raw: 'raw', level: 'level', minutes: 'minutes', seconds: 'seconds', index: 'index',
} as const;
export type Unit = (typeof UNIT)[keyof typeof UNIT];
const UNIT_TEXT: Record<Unit, Message | null> = {
  [UNIT.none]: null, [UNIT.celsius]: '°C', [UNIT.rpm]: 'tr/min', [UNIT.raw]: 'brut', [UNIT.level]: 'niveau',
  [UNIT.minutes]: 'min', [UNIT.seconds]: 's', [UNIT.index]: 'idx',
};
/* Une valeur suivie de son unite, s'il y en a une. */
export function withUnit(value: string | number, unit: Unit): string {
  const text = UNIT_TEXT[unit];
  return text ? `${value} ${t(text)}` : String(value);
}

/* Ce qu'une valeur est, au-dela de son nombre : une ventilation en mode (OFF, COMFORT, AUTO sur les types ou
   fan_modes est vrai), une position de brasero (0 = ferme, sinon un pourcentage d'ouverture, comme POS PUL de la
   telecommande ; 88 au plus vu en nettoyage). */
export const READING = { plain: 'plain', fan: 'fan', brazier: 'brazier' } as const;
export type Reading = (typeof READING)[keyof typeof READING];

export interface RegisterDef { label: Message; unit: Unit; reading?: Reading }

/* Les registres propres au type, par cle du bloc extra (X_RAW, X_HALF, X_RPM de mn_stove_extra_json). */
export const MODEL_EXTRA = {
  t_water: { label: 'Température eau', unit: UNIT.celsius },
  set_water: { label: 'Consigne eau', unit: UNIT.celsius },
  modulation: { label: 'Modulation', unit: UNIT.none },
  causa_st7: { label: 'Cause état 7', unit: UNIT.raw },
  tank_empty: { label: 'Réservoir vide', unit: UNIT.none },
  t_chamber_raw: { label: 'Température chambre', unit: UNIT.raw },
  t_chamber_x4: { label: 'Température chambre ×4 (hypothèse)', unit: UNIT.celsius },
  t_chamber_k: { label: 'Température chambre (sonde K)', unit: UNIT.celsius },
  t_board: { label: 'Température carte', unit: UNIT.celsius },
  brazier_pos: { label: 'Position brasero', unit: UNIT.none, reading: READING.brazier },
  t_puffer_top_raw: { label: 'Puffer haut', unit: UNIT.raw },
  t_puffer_bot_raw: { label: 'Puffer bas', unit: UNIT.raw },
  t_boiler_raw: { label: 'Ballon', unit: UNIT.raw },
  t_return_raw: { label: 'Retour eau', unit: UNIT.raw },
  fan_amb_enable: { label: 'Ventilation ambiante activée', unit: UNIT.none },
  fan_amb: { label: 'Ventilation ambiante', unit: UNIT.level, reading: READING.fan },
  fan_can1: { label: 'Ventilation canal 1', unit: UNIT.level, reading: READING.fan },
  fan_can2: { label: 'Ventilation canal 2', unit: UNIT.level, reading: READING.fan },
  /* SET_CAN1/2_TEMP : la consigne reglee (7-37 sur la telecommande), PAS une mesure. */
  set_can1: { label: 'Consigne ambiante canalisation 1', unit: UNIT.celsius },
  set_can2: { label: 'Consigne ambiante canalisation 2', unit: UNIT.celsius },
  /* La sonde NTC d'une entree Z1 / Z2 : absente du bloc tant qu'elle n'est pas lue dans l'echelle (entree pontee). */
  t_can1: { label: 'Température canalisation 1', unit: UNIT.celsius },
  t_can2: { label: 'Température canalisation 2', unit: UNIT.celsius },
  chrono_master: { label: 'Programmation générale', unit: UNIT.none },
  checkpellet: { label: 'Check pellet', unit: UNIT.none },
  fumes_fan: { label: 'Extracteur de fumées, vitesse', unit: UNIT.rpm },
} as const satisfies Record<string, RegisterDef>;
export type ExtraKey = keyof typeof MODEL_EXTRA;

/* Les temperatures communes, en tete du tableau : a lire a cote de la chambre et de l'extracteur. */
export const COMMON_READINGS = {
  t_smoke: { label: 'Température fumées', unit: UNIT.celsius },
  t_ambient: { label: 'Température ambiante', unit: UNIT.celsius },
} as const satisfies Partial<Record<keyof StoveStatus, RegisterDef>>;

const FAN_MODE_NAME: Record<FanMode, string> = { [FAN_MODE.off]: 'OFF', [FAN_MODE.comfort]: 'COMFORT', [FAN_MODE.auto]: 'AUTO' };
const fanModeName = (v: number): string | null => {
  const mode = Object.values(FAN_MODE).find(m => m === v);
  return mode === undefined ? null : FAN_MODE_NAME[mode];
};
/* Une ventilation lue : son mode (OFF, COMFORT, AUTO) sur les types en mode, sinon son niveau. */
export const fanText = (v: number, model: StoveModel): string => (model.fan_modes ? fanModeName(v) : null) ?? withUnit(v, UNIT.level);
const BRAZIER_CLOSED = 0;

const isExtraKey = (key: string): key is ExtraKey => Object.hasOwn(MODEL_EXTRA, key);

export interface RegisterRow { key: string; label: string; value: string }

/* Le tableau « Registres du modele » : les temperatures communes, puis le bloc extra du type. Une cle que la page ne
   connait pas encore se montre sous son nom, pour ne rien cacher. */
export function registerRows(stove: StoveStatus, model: StoveModel): RegisterRow[] {
  const show = (def: RegisterDef, v: number): string => {
    if (def.reading === READING.brazier) return v === BRAZIER_CLOSED ? `${t('fermé')} (0 %)` : `${v} %`;
    if (def.reading === READING.fan && model.fan_modes) {
      const name = fanModeName(v);
      if (name) return name;
    }
    return withUnit(v, def.unit);
  };
  const rows: RegisterRow[] = [];
  for (const [key, def] of Object.entries(COMMON_READINGS)) {
    const v = Reflect.get(stove, key);
    if (typeof v === 'number') rows.push({ key, label: t(def.label), value: show(def, v) });
  }
  for (const [key, v] of Object.entries(model.extra)) {
    rows.push(isExtraKey(key) ? { key, label: t(MODEL_EXTRA[key].label), value: show(MODEL_EXTRA[key], v) } : { key, label: key, value: String(v) });
  }
  return rows;
}

/* Les cles d'alarme de stove_map.c (noms Extraflame sans _BIT, en minuscules) : le code RAM 0x33 est une valeur
   unique, sa signification depend du type de poele. */
export const ALARM_KEY_LABEL = {
  sonda_fumi: 'Sonde fumées défectueuse',
  hot_fumi: 'Fumées trop chaudes',
  sonda_fumi_corto: 'Sonde fumées en court-circuit',
  aspiratore_guasto: 'Extracteur de fumées en panne',
  mancata_accensione: 'Échec allumage',
  mancata_fiamma: 'Perte de flamme',
  all_depr: 'Dépression insuffisante',
  accensione_blackout: 'Coupure de courant pendant l\'allumage',
  sonda_h20: 'Sonde eau défectueuse',
  comando_coclea: 'Commande vis sans fin',
  pressione_h20_min: 'Pression eau trop basse',
  pressione_h20_max: 'Pression eau trop haute',
  sovratemperatura_h2o: 'Surchauffe eau',
  sonda_boiler: 'Sonde ballon défectueuse',
  sonda_puffer: 'Sonde puffer défectueuse',
  pwm_interfaccia: 'Défaut interface PWM',
  pwm_caldo: 'PWM : surchauffe',
  pwm_stop: 'PWM : arrêt',
  pwm_stop2: 'PWM : arrêt (2)',
  pwm_blocco: 'PWM : blocage',
  pwm_flusso: 'PWM : débit',
  guasto_botola: 'Trappe / porte ouverte',
  blocco_coclea: 'Blocage vis sans fin',
  sonda_camera: 'Sonde chambre défectueuse',
  corrente_max: 'Courant maximal dépassé',
  porta_aperta: 'Porte ouverte (réservoir, foyer ou tiroir à cendres)',
} as const satisfies Record<string, Message>;
export type AlarmKey = keyof typeof ALARM_KEY_LABEL;
const isAlarmKey = (key: string): key is AlarmKey => Object.hasOwn(ALARM_KEY_LABEL, key);

/* Le libelle d'un code d'alarme pour le type en service : la cle que le firmware associe a ce code, nommee ici ; une
   cle inconnue de la page se montre telle quelle, un code inconnu du type se dit. */
export function alarmText(code: number, model: StoveModel | undefined): string {
  if (!model) return t('code {0}', code);
  const key = Object.hasOwn(model.alarms, String(code)) ? model.alarms[String(code)] : undefined;
  if (key === undefined) return t('code {0} (inconnu pour ce type)', code);
  return isAlarmKey(key) ? t(ALARM_KEY_LABEL[key]) : key;
}

/* L'historique d'alarmes du poele, date. Le poele ne garde que le jour du mois, l'heure et la minute : le mois et
   l'annee sont deduits de son horloge en remontant le temps, de la plus recente a la plus ancienne. Une ligne plus
   « tard dans le mois » que celle qui la suit (ou que l'horloge, pour la premiere) est du mois d'avant. Un mois sans
   aucune alarme ne se voit pas : la date reste une estimation, d'ou month null sans horloge.
   L'horloge est relue avec la liste lente : elle peut avoir quelques minutes de retard sur une alarme toute recente.
   Contre elle seule, une marge d'une heure evite de prendre cette alarme pour une du mois d'avant. */
export interface StoveAlarmLine { code: number; day: number; hour: number; minute: number; month: number | null; year: number | null }
const CLOCK_SLACK_MINUTES = 60;
export function stoveAlarmLog(model: StoveModel | undefined): StoveAlarmLine[] | null {
  if (!model?.alarm_log) return null;
  const at = (d: number, h: number, m: number): number => (d * 24 + h) * 60 + m;
  const clock = model.clock;
  /* La marge s'ajoute a la date de l'horloge, pas a son jour du mois : au 31 decembre 23:59, une alarme du 1er a
     00:00 est de janvier. En UTC pour que l'heure d'ete ne decale rien. */
  const anchor = clock ? new Date(Date.UTC(clock.year, clock.month - 1, clock.day, clock.hour, clock.minute + CLOCK_SLACK_MINUTES)) : null;
  let month = anchor ? anchor.getUTCMonth() + 1 : null;
  let year = anchor ? anchor.getUTCFullYear() : null;
  let next = anchor ? at(anchor.getUTCDate(), anchor.getUTCHours(), anchor.getUTCMinutes()) : null;
  /* Un mois en arriere ; puis encore tant que le mois n'a pas le jour garde (un 31 n'est pas de fevrier ni
     d'avril : c'est un mois de 31 jours plus tot). */
  const daysIn = (y: number, m: number): number => new Date(Date.UTC(y, m, 0)).getUTCDate();
  return model.alarm_log.map(e => {
    const here = at(e.day, e.hour, e.minute);
    if (month !== null && year !== null && next !== null && here > next) {
      do {
        month -= 1;
        if (month === 0) { month = 12; year -= 1; }
      } while (e.day > daysIn(year, month));
    }
    next = here;
    return { ...e, month, year };
  });
}

/* La date d'une ligne de l'historique, telle que le poele l'a notee : jour, mois, heure et minute recopies, sans
   passer par le fuseau du navigateur (02:30 un jour de passage a l'heure d'ete du navigateur n'existe pas pour lui,
   mais existe pour un poele d'un autre fuseau). Sans horloge, pas de mois : le jour et l'heure seuls. */
export function stoveAlarmDate(e: StoveAlarmLine, locale: string): string {
  if (e.month === null || e.year === null) {
    return t('le {0} à {1}', e.day, `${String(e.hour).padStart(2, '0')}:${String(e.minute).padStart(2, '0')}`);
  }
  return new Date(Date.UTC(e.year, e.month - 1, e.day, e.hour, e.minute))
    .toLocaleString(locale, { timeZone: 'UTC', day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit' });
}

/* Causes et solutions d'une alarme, d'apres le tableau ALARMES du manuel utilisateur Extraflame (Terry Plus,
   004280236 rev 001, p. 36) ; apres un allumage rate, le manuel demande aussi de vider le brasier (p. 38). Les
   alarmes absentes du manuel (hydro, PWM) n'en ont pas. */
const CALL_SERVICE: Message = 'Contacter le service après-vente.';
const REFILL: Message = 'Vérifier les pellets dans le réservoir et régler le débit (Easy Setup). Vider le brasier avant de rallumer.';
const BRAZIER_STUCK = { cause: 'Nettoyage automatique du brasier bloqué : brasier sale ou bouché, ou porte mal fermée.',
  fix: 'Bien fermer la porte et nettoyer le brasier. Si le problème persiste, contacter le service après-vente.' } as const;
export const ALARM_HELP: Partial<Record<AlarmKey, { cause: Message; fix: Message }>> = {
  sonda_fumi: { cause: 'Sonde des fumées défectueuse.', fix: CALL_SERVICE },
  sonda_fumi_corto: { cause: 'Sonde des fumées en court-circuit.', fix: CALL_SERVICE },
  hot_fumi: { cause: 'Température des fumées trop élevée.', fix: 'Vérifier le chargement des pellets (Easy Setup). Si le problème persiste, appeler un technicien.' },
  aspiratore_guasto: { cause: 'Moteur des fumées en panne.', fix: CALL_SERVICE },
  mancata_accensione: { cause: 'Réservoir vide ou chargement des pellets mal réglé.', fix: REFILL },
  mancata_fiamma: { cause: 'Réservoir vide, pellets non chargés ou vis sans fin qui ne charge pas.', fix: REFILL },
  accensione_blackout: { cause: 'Coupure de courant pendant l\'allumage.', fix: 'Éteindre le poêle, vider le brasier et recommencer l\'allumage.' },
  all_depr: { cause: 'Porte ou tiroir à cendres mal fermés, chambre de combustion sale ou conduit de fumées bouché.',
    fix: 'Vérifier que la porte et le tiroir à cendres ferment bien ; nettoyer le conduit de fumées et la chambre de combustion.' },
  guasto_botola: BRAZIER_STUCK,
  corrente_max: BRAZIER_STUCK,
  porta_aperta: { cause: 'Réservoir, porte ou tiroir à cendres ouverts, ou entrée d\'air bouchée.',
    fix: 'Bien fermer le réservoir, la porte et le tiroir à cendres ; vérifier l\'entrée d\'air.' },
  blocco_coclea: { cause: 'Fonctionnement anormal du moteur des pellets.', fix: CALL_SERVICE },
  comando_coclea: { cause: 'Chargement des pellets anormal.', fix: CALL_SERVICE },
  sonda_camera: { cause: 'Sonde de la chambre défectueuse.', fix: CALL_SERVICE },
};
export function alarmHelp(code: number, model: StoveModel | undefined): { cause: Message; fix: Message } | null {
  if (!model || !Object.hasOwn(model.alarms, String(code))) return null;
  const key = model.alarms[String(code)];
  return key !== undefined && isAlarmKey(key) ? ALARM_HELP[key] ?? null : null;
}

/* Ce que la page dit des adresses d'un type, selon ce qui les fonde : rien de plus que leur statut. */
export const TABLE_STATUS_LABEL = {
  [STOVE_TABLE_STATUS.verified]: 'adresses vérifiées sur un poêle réel',
  [STOVE_TABLE_STATUS.moduleTable]: 'adresses du module officiel, non vérifiées sur ce type',
  [STOVE_TABLE_STATUS.reported]: 'adresses relevées par un projet tiers, jamais essayées sur un poêle',
} satisfies Record<StoveTableStatus, Message>;

/* Un choix de la liste « Modele de poele » : le type ecrit dans la configuration (0 = aucun choix), et le modele
   commercial, garde dans le navigateur pour l'affichage. */
export interface ModelChoice { type: number; model: string; label: string }
export const NO_TYPE = 0;

/* La liste : « aucun choix », puis pour chaque type ses modeles et « Autre modele <type> ». Un type releve par un
   projet tiers le dit dans la liste meme : le choisir ne doit rien laisser croire de plus. */
export function modelChoices(types: readonly StoveTypeChoice[], defaultName: string): ModelChoice[] {
  const out: ModelChoice[] = [{ type: NO_TYPE, model: '', label: t('Aucun choix ({0} par défaut)', defaultName) }];
  for (const type of types) {
    const reported = type.status === STOVE_TABLE_STATUS.reported;
    for (const model of type.models) {
      out.push({ type: type.id, model, label: reported ? t('{0} ({1}, relevé par un tiers, non vérifié)', model, type.name) : `${model} (${type.name})` });
    }
    out.push({ type: type.id, model: '', label: reported ? t('Autre modèle {0} (relevé par un tiers, non vérifié)', type.name) : t('Autre modèle {0}', type.name) });
  }
  return out;
}

/* Le choix qui correspond au type en service et au modele garde : celui-la s'il existe, sinon « Autre modele ». */
export function currentChoice(choices: readonly ModelChoice[], type: number, savedModel: string): number {
  const exact = choices.findIndex(c => c.type === type && c.model === savedModel);
  return exact >= 0 ? exact : choices.findIndex(c => c.type === type && c.model === '');
}
