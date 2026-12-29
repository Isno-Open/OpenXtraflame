// La temperature ambiante des dernieres minutes, gardee par la page seulement (rien dans le module : pas
// d'ecriture en flash). La courbe commence a l'ouverture de la page et se perd quand on la ferme.
import { ref, watch } from 'vue';
import { state } from './store';

export const TREND_WINDOW_MS = 60 * 60 * 1000;   // une heure
const SAMPLE_EVERY_MS = 15 * 1000;               // un point toutes les 15 s suffit pour une temperature de piece

export interface TrendPoint { at: number; value: number }
export const ambientTrend = ref<TrendPoint[]>([]);

watch(() => state.status?.stove, s => {
  if (!s?.online || typeof s.t_ambient !== 'number') return;
  const now = Date.now(), points = ambientTrend.value, last = points[points.length - 1];
  if (last && now - last.at < SAMPLE_EVERY_MS) return;
  ambientTrend.value = [...points.filter(p => now - p.at <= TREND_WINDOW_MS), { at: now, value: s.t_ambient }];
});
