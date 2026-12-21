// La ligne de l'en-tete : longue sur PC, courte sur telephone pour tenir sur une ligne.
import { beforeAll, describe, expect, it } from 'vitest';
import { clockLine } from '../src/clock';
import { LANG } from '../src/domain';
import { setLang } from '../src/i18n/index';

beforeAll(() => setLang(LANG.fr));
const NOW = new Date(2026, 11, 21, 16, 40, 12).getTime();
const STOVE = { wday: 1, hour: 16, minute: 30, day: 21, month: 12, year: 2026 };   // 10 min de retard

describe('ligne de l en-tete', () => {
  it('longue : heure a la seconde, date, horloge du poele et son ecart en toutes lettres', () => {
    const line = clockLine(NOW, 0, STOVE, 'fr-FR');
    expect(line).toContain('16:40:12');
    expect(line).toContain('21/12/2026');
    expect(line).toContain('Horloge poêle : 16:30 ⚠ décalée de -10 min');
  });
  it('courte : heures a la minute, sans date, l ecart en abrege', () => {
    const line = clockLine(NOW, 0, STOVE, 'fr-FR', true);
    expect(line).toBe('16:40 · Horloge poêle : 16:30 ⚠ -10 min');
  });
  it('courte sans heure du module : le dit, et garde le poele', () => {
    expect(clockLine(NOW, null, { ...STOVE, minute: 40 }, 'fr-FR', true)).toBe('Heure non synchronisée · Horloge poêle : 16:40');
  });
});
