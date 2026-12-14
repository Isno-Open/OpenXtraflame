// La consommation de pellets par niveau de puissance, et ce qu'elle donne sur les heures de chaque niveau.

/* Les niveaux de puissance du poele (P1 a P5) : ceux des champs hours_p1..p5 de /status.json et consumption_p1..p5
   de /config.json, que le firmware publie un par un. */
export const POWER_LEVELS = [1, 2, 3, 4, 5] as const;
export type PowerLevel = (typeof POWER_LEVELS)[number];

export interface StoveSpecs { minKw: number; nominalKw: number; efficiencyPct: number; calorificKwhKg: number }

/* kg/h a chaque niveau : la puissance divisee par (rendement x pouvoir calorifique), du minimum (P1) au nominal (P5)
   en pas egaux. La meme formule que le firmware au chargement de la configuration (config_nvs.c) : l'apercu de la page est ce que le
   module calculera. null si les donnees ne permettent pas de calcul. */
export function consumptionPerLevel(specs: StoveSpecs): Record<PowerLevel, number> | null {
  const { minKw, nominalKw, efficiencyPct, calorificKwhKg } = specs;
  if (![minKw, nominalKw, efficiencyPct, calorificKwhKg].every(x => Number.isFinite(x) && x > 0)) return null;
  const factor = 1 / ((efficiencyPct / 100) * calorificKwhKg);
  const first = minKw * factor, last = nominalKw * factor;
  const step = (last - first) / (POWER_LEVELS.length - 1);
  const at = (i: number): number => first + step * i;
  /* Un champ par niveau : le compilateur refuse un niveau oublie ou en trop par rapport a POWER_LEVELS. */
  return { 1: at(0), 2: at(1), 3: at(2), 4: at(3), 5: at(4) };
}

export interface LevelShare { level: PowerLevel; hours: number; kgPerHour: number; kg: number; percent: number }

/* La repartition de la consommation : heures x kg/h a chaque niveau, et sa part du total. */
export function breakdown(hours: Record<PowerLevel, number>, kgPerHour: Record<PowerLevel, number>): LevelShare[] {
  const rows = POWER_LEVELS.map(level => ({ level, hours: hours[level], kgPerHour: kgPerHour[level], kg: hours[level] * kgPerHour[level] }));
  const total = rows.reduce((sum, r) => sum + r.kg, 0);
  return rows.map(r => ({ ...r, percent: total > 0 ? (r.kg / total) * 100 : 0 }));
}
