// La maintenance du poele : la table des parametres techniciens Pr01-Pr30, les libelles des alarmes, et
// l'auto-diagnostic de la combustion. Repris tels quels de l'ancienne page (script.js), en valeurs nommees.
import { SAFETY, SEVERITY, STOVE_STATE, TONE, type Safety, type Severity, type Tone } from './domain';
import type { StoveStatus, TechParam } from './api/types';
import { UNIT, alarmHelp, alarmText, type Unit } from './model';
import { t, type Message } from './i18n/index';

/* Table Pr01-Pr30 factory Micronova I023 aria (carte Teodora Evo I_VENT). Sources : PDF Sercatec MANUAL-AIRE-LED +
   doc communaute. Encodage confirme : coclea x10 (byte 3 -> 0,3 s), echangeur en index 1-35, aspiration 16 bits
   (LSB seul lisible octet par octet, MSB au +1). */
export interface TechParamDef { pr: string; addr: number; label: Message; unit: Unit; factory: number; scale: number; safety: Safety }
export const PR_TABLE: readonly TechParamDef[] = [
  { pr: 'Pr01', addr: 0x40, label: 'Tempo max ciclo accensione', unit: UNIT.minutes, factory: 15, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr02', addr: 0x41, label: 'Stabilisation flamme FIRE_ON', unit: UNIT.minutes, factory: 6, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr03', addr: 0x42, label: 'Intervalle nettoyage brasero', unit: UNIT.minutes, factory: 60, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr04', addr: 0x43, label: 'Coclea LOAD_WOOD', unit: UNIT.seconds, factory: 19, scale: 0.1, safety: SAFETY.combustion },
  { pr: 'Pr05', addr: 0x44, label: 'Coclea FIRE_ON', unit: UNIT.seconds, factory: 20, scale: 0.1, safety: SAFETY.combustion },
  { pr: 'Pr06', addr: 0x45, label: 'Coclea puissance 1', unit: UNIT.seconds, factory: 19, scale: 0.1, safety: SAFETY.combustion },
  { pr: 'Pr07', addr: 0x46, label: 'Coclea puissance 2', unit: UNIT.seconds, factory: 22, scale: 0.1, safety: SAFETY.combustion },
  { pr: 'Pr08', addr: 0x47, label: 'Coclea puissance 3', unit: UNIT.seconds, factory: 29, scale: 0.1, safety: SAFETY.combustion },
  { pr: 'Pr09', addr: 0x48, label: 'Coclea puissance 4', unit: UNIT.seconds, factory: 35, scale: 0.1, safety: SAFETY.combustion },
  { pr: 'Pr10', addr: 0x49, label: 'Coclea puissance 5', unit: UNIT.seconds, factory: 45, scale: 0.1, safety: SAFETY.combustion },
  { pr: 'Pr11', addr: 0x4A, label: 'Retard alarmes', unit: UNIT.seconds, factory: 240, scale: 1, safety: SAFETY.danger },
  { pr: 'Pr12', addr: 0x4B, label: 'Durée nettoyage brasero', unit: UNIT.seconds, factory: 30, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr13', addr: 0x4C, label: 'T° min fumées poêle allumé', unit: UNIT.celsius, factory: 50, scale: 1, safety: SAFETY.danger },
  { pr: 'Pr14', addr: 0x4D, label: 'Seuil ECO-MODULA fumées', unit: UNIT.celsius, factory: 260, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr15', addr: 0x4E, label: 'Seuil active échangeur', unit: UNIT.celsius, factory: 100, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr16', addr: 0x4F, label: 'Vitesse aspiration allumage (LSB)', unit: UNIT.rpm, factory: 1850, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr17', addr: 0x50, label: 'Vitesse aspiration démarrage (LSB)', unit: UNIT.rpm, factory: 1800, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr18', addr: 0x51, label: 'Vitesse aspiration P1 (LSB)', unit: UNIT.rpm, factory: 1850, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr19', addr: 0x52, label: 'Vitesse aspiration P2 (LSB)', unit: UNIT.rpm, factory: 1950, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr20', addr: 0x53, label: 'Vitesse aspiration P3 (LSB)', unit: UNIT.rpm, factory: 2100, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr21', addr: 0x54, label: 'Vitesse aspiration P4 (LSB)', unit: UNIT.rpm, factory: 2250, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr22', addr: 0x55, label: 'Vitesse aspiration P5 (LSB)', unit: UNIT.rpm, factory: 2350, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr23', addr: 0x56, label: 'Vitesse échangeur 1 P1', unit: UNIT.index, factory: 12, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr24', addr: 0x57, label: 'Vitesse échangeur 1 P2', unit: UNIT.index, factory: 15, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr25', addr: 0x58, label: 'Vitesse échangeur 1 P3', unit: UNIT.index, factory: 17, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr26', addr: 0x59, label: 'Vitesse échangeur 1 P4', unit: UNIT.index, factory: 19, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr27', addr: 0x5A, label: 'Vitesse échangeur 1 P5', unit: UNIT.index, factory: 21, scale: 1, safety: SAFETY.safe },
  { pr: 'Pr28', addr: 0x5B, label: 'Seuil temp arrêt', unit: UNIT.celsius, factory: 50, scale: 1, safety: SAFETY.danger },
  { pr: 'Pr29', addr: 0x5C, label: 'Aspiration nettoyage brasero', unit: UNIT.rpm, factory: 2200, scale: 1, safety: SAFETY.combustion },
  { pr: 'Pr30', addr: 0x5D, label: 'Coclea nettoyage', unit: UNIT.seconds, factory: 15, scale: 0.1, safety: SAFETY.combustion },
];

/* Valeur brute d'un octet d'EEPROM, la seule que la page ecrit (le firmware refuse au-dela). */
export const RAW_MIN = 0, RAW_MAX = 255;
/* Ecart a la valeur factory : vert sous 10 %, orange sous 30 %, rouge au-dela. */
const DEVIATION_OK_PCT = 10, DEVIATION_WARN_PCT = 30;

export const scaled = (raw: number, def: TechParamDef): string => (raw * def.scale).toFixed(def.scale < 1 ? 1 : 0);
export const byAddress = (params: readonly TechParam[]): Map<number, number> => new Map(params.map(p => [p.eep_addr, p.value]));
export interface Deviation { text: string; tone: Tone | null }
export function deviation(raw: number | undefined, def: TechParamDef): Deviation {
  if (raw == null || def.factory <= 0) return { text: '-', tone: null };
  const pct = ((raw - def.factory) / def.factory) * 100, abs = Math.abs(pct);
  return {
    text: `${pct > 0 ? '+' : ''}${pct.toFixed(0)}%`,
    tone: abs < DEVIATION_OK_PCT ? TONE.ok : abs < DEVIATION_WARN_PCT ? TONE.warning : TONE.danger,
  };
}
/* Un parametre ne se modifie depuis la page que si le firmware accepte l'ecriture (pr_write de /api/params/tech :
   coupee pour tous les types tant que les adresses Pr ne sont pas verifiees, PR #13), hors zone danger, et s'il est
   dans la reponse. Le firmware rend 0 pour un octet que le bus n'a pas encore lu : ce 0 ne se distingue pas d'une
   vraie valeur. */
export const editable = (raw: number | undefined, def: TechParamDef, writable: boolean): boolean =>
  writable && raw != null && def.safety !== SAFETY.danger;

/* Sans table Pr pour le type en service, les octets bruts de la zone Pr (0x40 a 0x5F) se montrent sans libelle, sans
   valeur factory et sans ecriture : ces adresses y portent d'autres reglages. */
export const PR_RAW_FIRST = 0x40, PR_RAW_LAST = 0x5F;

/* Une conclusion du diagnostic : son titre, son detail (texte et valeurs), et ce qu'il recommande. */
export interface Diagnosis { severity: Severity; title: Message; detail: [Message, ...(string | number)[]]; advice: Message }

/* Les adresses et seuils du diagnostic : ceux de l'ancienne page. */
const AUGER_ADDRS = [0x43, 0x44, 0x47] as const;           // Pr04, Pr05, Pr08
const EXCHANGER_ADDRS = [0x56, 0x57, 0x58] as const;       // Pr23, Pr24, Pr25
const CLEANING_INTERVAL_ADDR = 0x42;                       // Pr03
const LEAN_RATIO = 0.5, FAN_RATIO = 1.8, CLEANING_MIN = 40;
const SMOKE_HIGH_C = 280, SMOKE_LOW_C = 130;
const factoryOf = (addr: number): number => PR_TABLE.find(d => d.addr === addr)?.factory ?? 0;
const average = (xs: readonly number[]): number => xs.reduce((a, b) => a + b, 0) / xs.length;

/* Auto-diagnostic : regles fondees sur les observations de combustion, sur les mesures et la table Pr. Les regles de
   la table Pr (coclea, brasero, echangeur) ne valent que si elle vaut pour le type (prTable) ; celles des fumees
   seulement poele en marche, ou des fumees froides ne sont pas normales. */
export function diagnose(stove: StoveStatus, params: readonly TechParam[], prTable: boolean): Diagnosis[] {
  const raw = byAddress(params);
  const out: Diagnosis[] = [];
  if (prTable) out.push(...diagnosePr(raw));
  const running = stove.state === STOVE_STATE.work;
  if (running && stove.t_smoke > SMOKE_HIGH_C) {
    out.push({ severity: SEVERITY.warning, title: 'Températures fumées élevées',
      detail: ['T fumées {0}°C > {1}°C. Trop d\'air excédent = gaspillage énergie.', stove.t_smoke, SMOKE_HIGH_C],
      advice: prTable ? 'Baisser Pr16-Pr22 (=vitesse aspiration) ou augmenter Pr04-Pr08 (=coclea).' : 'Faire vérifier les réglages de combustion par un technicien.' });
  } else if (running && stove.t_smoke > 0 && stove.t_smoke < SMOKE_LOW_C) {
    out.push({ severity: SEVERITY.warning, title: 'Températures fumées basses',
      detail: ['T fumées {0}°C < {1}°C en marche. Risque condensation + encrassement conduit.', stove.t_smoke, SMOKE_LOW_C],
      advice: prTable ? 'Vérifier étanchéité + augmenter Pr16-Pr22 (=aspiration).' : 'Vérifier étanchéité du conduit, faire contrôler l\'aspiration.' });
  }
  /* Seulement poele en alarme (8, 9) : a l'allumage le registre d'alarme peut valoir un instant 4 sans alarme. La cause
     et la solution viennent du manuel quand il en donne. */
  if (stove.alarm_code && (stove.state === STOVE_STATE.alarm || stove.state === STOVE_STATE.memoryAlarm)) {
    const help = alarmHelp(stove.alarm_code, stove.model);
    out.push({ severity: SEVERITY.critical, title: 'Alarme active',
      detail: ['Code alarme actuel: {0} ({1}). {2}', `0x${stove.alarm_code.toString(16)}`, alarmText(stove.alarm_code, stove.model), help ? t(help.cause) : ''],
      advice: help?.fix ?? 'Voir historique + résoudre cause avant modifications.' });
  }
  return out;
}

/* Le message quand rien n'est detecte : la table Pr n'est conseillee que si elle vaut pour le type. */
export const allClearText = (prTable: boolean): string =>
  [t('Aucun problème détecté par le diagnostic auto.'), ...(prTable ? [t('Consulte la table Pr01-Pr30 pour ajustements fins.')] : [])].join(' ');

function diagnosePr(raw: Map<number, number>): Diagnosis[] {
  const out: Diagnosis[] = [];
  const auger = average(AUGER_ADDRS.map(a => raw.get(a) ?? 0)), augerFactory = average(AUGER_ADDRS.map(factoryOf));
  if (auger > 0 && auger < augerFactory * LEAN_RATIO) {
    out.push({ severity: SEVERITY.critical, title: 'Coclea (vis pellet) fortement sous factory',
      detail: ['Moyenne coclea = {0}s vs factory {1}s. Combustion probablement maigre (=trop d\'air, pas assez pellets). Symptômes typiques : vitre noire rapidement, brasero se salit vite, rendement dégradé.', (auger / 10).toFixed(1), (augerFactory / 10).toFixed(1)],
      advice: 'Remonter progressivement Pr04-Pr08 vers valeurs factory (+30% par étape, tester 24h).' });
  }
  const cleaning = raw.get(CLEANING_INTERVAL_ADDR);
  if (cleaning && cleaning < CLEANING_MIN) {
    out.push({ severity: SEVERITY.warning, title: 'Nettoyage brasero très fréquent',
      detail: ['Pr03 = {0} min (défaut {1} min). Signal combustion salissante.', cleaning, factoryOf(CLEANING_INTERVAL_ADDR)],
      advice: 'Corriger Pr04-Pr08 (=coclea) d\'abord, puis remonter Pr03 vers la valeur factory.' });
  }
  const fan = average(EXCHANGER_ADDRS.map(a => raw.get(a) ?? 0)), fanFactory = average(EXCHANGER_ADDRS.map(factoryOf));
  if (fan > fanFactory * FAN_RATIO) {
    out.push({ severity: SEVERITY.info, title: 'Vitesse échangeur (ventilo) élevée',
      detail: ['Moyenne Pr23-Pr25 = {0} vs factory {1}. Ventilo poussé pour diffuser plus, souvent en compensation combustion pauvre.', fan.toFixed(1), fanFactory.toFixed(1)],
      advice: 'Si combustion corrigée, tu pourras baisser vers factory pour moins de bruit.' });
  }
  return out;
}
