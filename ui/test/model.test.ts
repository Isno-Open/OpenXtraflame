// Les dates de l'historique du poele (stoveAlarmLog) : mois et annee deduits de l'horloge du poele.
import { describe, expect, it } from 'vitest';
import type { StoveAlarmLogEntry } from '../src/api/types';
import { stoveAlarmDate, stoveAlarmLog } from '../src/model';
import { stoveModel } from './fakebox';

const months = (log: StoveAlarmLogEntry[]): (string | null)[] =>
  (stoveAlarmLog({ ...stoveModel(), alarm_log: log }) ?? []).map(e => (e.month === null ? null : `${e.month}/${e.year}`));

describe('historique du poele', () => {
  /* Horloge du faux module : 12/12/2026 16:48. */
  it('remonte les mois, de la plus recente a la plus ancienne', () => {
    expect(months(stoveModel().alarm_log ?? [])).toEqual(['12/2026', '11/2026', '10/2026']);
  });
  it('une alarme a peine plus recente que l horloge relue reste dans le mois', () => {
    expect(months([{ code: 16, day: 12, hour: 17, minute: 10 }])).toEqual(['12/2026']);
  });
  it('au-dela d une heure apres l horloge, c est le mois d avant', () => {
    expect(months([{ code: 16, day: 12, hour: 18, minute: 0 }])).toEqual(['11/2026']);
  });
  it('la marge ne vaut que contre l horloge, pas entre deux lignes', () => {
    expect(months([{ code: 16, day: 10, hour: 9, minute: 0 }, { code: 16, day: 10, hour: 9, minute: 30 }]))
      .toEqual(['12/2026', '11/2026']);
  });
  it('janvier remonte a decembre de l annee d avant', () => {
    const log = stoveAlarmLog({
      ...stoveModel(), clock: { wday: 1, hour: 8, minute: 0, day: 3, month: 1, year: 2027 },
      alarm_log: [{ code: 255, day: 20, hour: 6, minute: 15 }],
    });
    expect(log?.map(e => [e.code, e.month, e.year])).toEqual([[255, 12, 2026]]);
  });
  it('un jour que le mois d avant n a pas remonte au mois qui l a', () => {
    const log = stoveAlarmLog({
      ...stoveModel(), clock: { wday: 1, hour: 8, minute: 0, day: 1, month: 3, year: 2027 },
      alarm_log: [{ code: 16, day: 31, hour: 20, minute: 0 }, { code: 16, day: 30, hour: 6, minute: 0 }],
    });
    // 31 : pas de fevrier, donc janvier ; puis le 30, plus tot dans le mois, reste en janvier.
    expect(log?.map(e => [e.day, e.month, e.year])).toEqual([[31, 1, 2027], [30, 1, 2027]]);
  });
  it('dans la marge de l horloge, un jour que son mois n a pas remonte quand meme', () => {
    const log = stoveAlarmLog({
      ...stoveModel(), clock: { wday: 5, hour: 23, minute: 30, day: 30, month: 4, year: 2027 },
      alarm_log: [{ code: 16, day: 31, hour: 0, minute: 0 }],
    });
    // 31 a 00:00, 30 min apres l'horloge : dans la marge, mais avril n'a pas de 31, donc mars.
    expect(log?.map(e => [e.day, e.month, e.year])).toEqual([[31, 3, 2027]]);
  });
  it('dans la marge de l horloge, le 1er apres un 31 decembre est de janvier', () => {
    const log = stoveAlarmLog({
      ...stoveModel(), clock: { wday: 4, hour: 23, minute: 59, day: 31, month: 12, year: 2026 },
      alarm_log: [{ code: 16, day: 1, hour: 0, minute: 0 }, { code: 16, day: 31, hour: 20, minute: 0 }],
    });
    // L'horloge relue a une minute de retard : le 1er est de janvier 2027, le 31 qui suit de decembre 2026.
    expect(log?.map(e => [e.day, e.month, e.year])).toEqual([[1, 1, 2027], [31, 12, 2026]]);
  });
  it('la date garde l heure du poele, meme dans une heure sautee par le fuseau du navigateur', () => {
    const tz = process.env.TZ;
    process.env.TZ = 'America/New_York';   // passage a l'heure d'ete le 14 mars 2027 : 02:00-03:00 n'y existe pas
    try {
      const [e] = stoveAlarmLog({
        ...stoveModel(), clock: { wday: 6, hour: 10, minute: 0, day: 20, month: 3, year: 2027 },
        alarm_log: [{ code: 16, day: 14, hour: 2, minute: 30 }],
      }) ?? [];
      expect(e && stoveAlarmDate(e, 'it-IT')).toMatch(/14\/03\D+02:30/);
    } finally {
      if (tz === undefined) delete process.env.TZ; else process.env.TZ = tz;
    }
  });
  it('sans mois, le jour et l heure seuls', () => {
    expect(stoveAlarmDate({ code: 16, day: 5, hour: 7, minute: 3, month: null, year: null }, 'it-IT')).toMatch(/\b5\D+07:03/);
  });
  it('sans horloge, pas de mois', () => {
    expect(stoveAlarmLog({ ...stoveModel(), clock: undefined })?.every(e => e.month === null)).toBe(true);
  });
});
