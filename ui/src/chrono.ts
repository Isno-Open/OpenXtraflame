// Les heures du chrono : « HH:MM » au pas de 10 minutes, ou « OFF » (octet 144 du poele). Communes au cadran et a la
// liste des programmes.
export const OFF = 'OFF';
export const DAY_MIN = 1440;
export const STEP_MIN = 10;

/* Minutes depuis minuit, ou null pour OFF (ou une heure illisible). */
export const toMin = (v: string): number | null =>
  (v === OFF || !/^\d{2}:\d{2}$/.test(v) ? null : Number(v.slice(0, 2)) * 60 + Number(v.slice(3, 5)));
export const fmtMin = (m: number): string => `${String(Math.floor(m / 60)).padStart(2, '0')}:${String(m % 60).padStart(2, '0')}`;

/* Duree de debut a fin ; fin avant debut = passage de minuit (22:00 -> 06:00 = 8 h). null si une heure est OFF. */
export function spanMin(start: string, stop: string): number | null {
  const s = toMin(start), e = toMin(stop);
  return s === null || e === null ? null : (e - s + DAY_MIN) % DAY_MIN;
}
export const fmtSpan = (len: number): string => `${Math.floor(len / 60)} h ${String(len % 60).padStart(2, '0')}`;
