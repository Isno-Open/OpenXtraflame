// L'heure de l'en-tete (PR #13) : celle du module (SNTP, UTC), avancee chaque seconde par le navigateur sans
// interroger le module plus souvent, et l'horloge du poele (lue dans son EEPROM, heure locale a la minute), comparee
// a celle du module.
import type { StoveClock } from './api/types';
import { t } from './i18n/index';

export const SECONDS_PER_TICK = 1;
const MS_PER_SECOND = 1000, MS_PER_MINUTE = 60000;
/* L'horloge du poele est lue toutes les ~30 s et a la minute pres : un ecart ne se signale qu'au-dela de 5 min. */
const STOVE_DRIFT_WARN_MIN = 5;

/* L'ecart module - navigateur, en ms, pris a la reception du statut ; null tant que le module n'est pas a l'heure
   (time_epoch vaut 0). */
export const moduleOffsetMs = (timeEpoch: number | undefined, receivedAt: number | null): number | null =>
  timeEpoch && receivedAt ? timeEpoch * MS_PER_SECOND - receivedAt : null;

/* La ligne de l'en-tete : heure et date du module, puis l'horloge du poele et son ecart s'il depasse le seuil.
   Courte (telephone) : les heures a la minute, sans date, l'ecart en abrege, pour tenir sur une ligne. */
export function clockLine(nowMs: number, offsetMs: number | null, stove: StoveClock | undefined, locale: string, short = false): string {
  const parts: string[] = [];
  const module = offsetMs == null ? null : new Date(nowMs + offsetMs);
  if (module) {
    parts.push(module.toLocaleTimeString(locale, short ? { hour: '2-digit', minute: '2-digit' } : { hour: '2-digit', minute: '2-digit', second: '2-digit' }));
    if (!short) parts.push(module.toLocaleDateString(locale, { weekday: 'short', day: '2-digit', month: '2-digit', year: 'numeric' }));
  } else parts.push(t('Heure non synchronisée'));
  if (stove) {
    const d = new Date(stove.year, stove.month - 1, stove.day, stove.hour, stove.minute);
    let text = t('Horloge poêle : {0}', d.toLocaleTimeString(locale, { hour: '2-digit', minute: '2-digit' }));
    if (module) {
      const drift = Math.round((d.getTime() - module.getTime()) / MS_PER_MINUTE);
      const signed = drift > 0 ? `+${drift}` : drift;
      if (Math.abs(drift) > STOVE_DRIFT_WARN_MIN) text += ` ${short ? t('⚠ {0} min', signed) : t('⚠ décalée de {0} min', signed)}`;
    }
    parts.push(text);
  }
  return parts.join(' · ');
}
