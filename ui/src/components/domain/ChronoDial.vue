<script setup lang="ts">
// Cadran 24 h du chrono : un tour = une journee, 00 en haut. Un arc par programme qui tourne le jour affiche ; le
// programme choisi a deux poignees (debut, fin) qu'on tire au doigt, a la souris, ou aux fleches du clavier. Le pas
// est celui du poele : 10 minutes (octet en dizaines de minutes, 0..143, 144 = OFF). Une heure OFF n'a pas de
// position sur le cadran : pas d'arc ni de poignee pour elle, la case OFF de la liste reste le seul reglage.
// Un programme sans consigne (chrono d'un canal de ventilation) montre ses heures au centre, a la place.
import { computed, ref } from 'vue';
import type { ChronoProgram } from '../../api/types';
import { t } from '../../i18n/index';
import { DAY_MIN, STEP_MIN, fmtMin, fmtSpan, spanMin, toMin } from '../../chrono';

const props = defineProps<{ programs: ChronoProgram[]; day: number; dayName: string; selected: number | null }>();
const emit = defineEmits<{ select: [id: number]; change: [id: number, field: 'start' | 'stop', value: string] }>();

const V = 320, C = V / 2, R = 108;   // viewBox, centre, rayon de la couronne

function pos(min: number, r: number): { x: number; y: number } {
  const a = (min / DAY_MIN) * 2 * Math.PI - Math.PI / 2;
  return { x: C + r * Math.cos(a), y: C + r * Math.sin(a) };
}
/* Arc dans le sens des aiguilles de debut a fin ; fin avant debut = passage de minuit (22:00 -> 06:00). */
function arc(start: number, stop: number, r: number): string {
  const len = (stop - start + DAY_MIN) % DAY_MIN;
  if (len === 0) return '';
  const a = pos(start, r), b = pos(stop, r);
  return `M ${a.x.toFixed(2)} ${a.y.toFixed(2)} A ${r} ${r} 0 ${len > DAY_MIN / 2 ? 1 : 0} 1 ${b.x.toFixed(2)} ${b.y.toFixed(2)}`;
}

/* Un programme tourne ce jour s'il est actif et coche pour ce jour. Le programme choisi est dessine meme sinon
   (en pointille), pour pouvoir le regler. Un programme qui passe minuit finit le lendemain (comme l'avertissement
   de chevauchement de la page) : coche la veille, sa fin 00:00 -> fin se dessine aussi ce jour. */
const runs = (p: ChronoProgram): boolean => p.enabled && !!p.days[props.day]?.enabled;
function tailEnd(p: ChronoProgram): number | null {
  const s = toMin(p.start), e = toMin(p.stop);
  if (s === null || e === null || e === 0 || e >= s) return null;
  return p.enabled && p.days[(props.day + 6) % 7]?.enabled ? e : null;
}
const carries = (p: ChronoProgram): boolean => tailEnd(p) !== null;
const arcs = computed(() => props.programs.flatMap(p => {
  const s = toMin(p.start), e = toMin(p.stop);
  if (s === null || e === null) return [];
  const on = runs(p), chosen = p.id === props.selected;
  const out: { key: string; id: number; d: string; on: boolean; chosen: boolean; label: { x: number; y: number } }[] = [];
  const tail = tailEnd(p);
  /* Avec la fin de la veille deja dessinee (00:00 -> fin), l'arc du jour s'arrete a minuit : sinon le matin serait
     couvert deux fois. Sans elle, l'arc montre toute la plage, lendemain compris. */
  const end = tail !== null ? DAY_MIN : e;
  if (on || chosen) out.push({ key: `${p.id}`, id: p.id, d: arc(s, end, R), on, chosen, label: pos((s + ((end - s + DAY_MIN) % DAY_MIN) / 2) % DAY_MIN, R) });
  if (tail !== null) out.push({ key: `${p.id}-veille`, id: p.id, d: arc(0, tail, R), on: true, chosen, label: pos(tail / 2, R) });
  return out;
}));
const current = computed(() => props.programs.find(p => p.id === props.selected) ?? null);
const span = computed(() => (current.value ? spanMin(current.value.start, current.value.stop) : null));
const handles = computed(() => {
  const p = current.value;
  if (!p) return [];
  return (['start', 'stop'] as const).flatMap(field => {
    const m = toMin(p[field]);
    return m === null ? [] : [{ field, m, at: pos(m, R) }];
  });
});
const runningToday = computed(() => props.programs.filter(p => runs(p) || carries(p)).length);

const TICKS = Array.from({ length: 48 }, (_, i) => i * 30);   // une graduation par demi-heure
const LABELS = Array.from({ length: 12 }, (_, i) => i * 2);  // une heure sur deux

/* Tirer une poignee : le pointeur est capture, la poignee suit meme hors du cadran. */
const svg = ref<SVGSVGElement | null>(null);
const dragging = ref<'start' | 'stop' | null>(null);
function minutesAt(ev: PointerEvent): number | null {
  const box = svg.value?.getBoundingClientRect();
  if (!box || !box.width) return null;
  const x = ((ev.clientX - box.left) / box.width) * V - C, y = ((ev.clientY - box.top) / box.height) * V - C;
  let a = Math.atan2(y, x) + Math.PI / 2;
  if (a < 0) a += 2 * Math.PI;
  const steps = DAY_MIN / STEP_MIN;
  return (Math.round((a / (2 * Math.PI)) * steps) % steps) * STEP_MIN;
}
function move(field: 'start' | 'stop', m: number): void {
  const p = current.value;
  if (p && toMin(p[field]) !== m) emit('change', p.id, field, fmtMin(m));
}
function down(field: 'start' | 'stop', ev: PointerEvent): void {
  dragging.value = field;
  (ev.currentTarget as Element).setPointerCapture?.(ev.pointerId);
}
function drag(ev: PointerEvent): void {
  if (!dragging.value) return;
  const m = minutesAt(ev);
  if (m !== null) move(dragging.value, m);
}
function up(): void { dragging.value = null; }
function key(field: 'start' | 'stop', m: number, ev: KeyboardEvent): void {
  const step = { ArrowUp: STEP_MIN, ArrowRight: STEP_MIN, ArrowDown: -STEP_MIN, ArrowLeft: -STEP_MIN, PageUp: 60, PageDown: -60 }[ev.key];
  if (step === undefined) return;
  ev.preventDefault();
  move(field, (m + step + DAY_MIN) % DAY_MIN);
}
</script>

<template>
  <div class="chrono-dial" :style="current ? { '--p': `var(--prog-${current.id})` } : undefined">
  <svg ref="svg" class="dial" :viewBox="`0 0 ${V} ${V}`" role="group" :aria-label="t('Cadran 24 h des programmes')"
       @pointermove="drag" @pointerup="up" @pointercancel="up">
    <defs>
      <filter id="chrono-glow" x="-50%" y="-50%" width="200%" height="200%">
        <feGaussianBlur stdDeviation="5" result="blur" />
        <feMerge><feMergeNode in="blur" /><feMergeNode in="SourceGraphic" /></feMerge>
      </filter>
    </defs>

    <!-- Couronne, graduations, heures a l'exterieur -->
    <circle class="track" :cx="C" :cy="C" :r="R" />
    <line v-for="m in TICKS" :key="m" class="tick" :class="{ hour: m % 60 === 0, major: m % 360 === 0 }"
          :x1="pos(m, R + 15).x" :y1="pos(m, R + 15).y"
          :x2="pos(m, R + (m % 360 === 0 ? 25 : m % 60 === 0 ? 21 : 18)).x" :y2="pos(m, R + (m % 360 === 0 ? 25 : m % 60 === 0 ? 21 : 18)).y" />
    <text v-for="h in LABELS" :key="h" class="hour-label" :class="{ major: h % 6 === 0 }"
          :x="pos(h * 60, R + 38).x" :y="pos(h * 60, R + 38).y">{{ String(h).padStart(2, '0') }}</text>

    <!-- Programmes du jour -->
    <g v-for="a in arcs" :key="a.key" class="prog" :class="{ on: a.on, chosen: a.chosen }" :style="{ '--p': `var(--prog-${a.id})` }" @click="emit('select', a.id)">
      <path class="hit" :d="a.d" />
      <path class="arc" :d="a.d" :filter="a.chosen && a.on ? 'url(#chrono-glow)' : undefined" />
      <text class="tag" :x="a.label.x" :y="a.label.y">P{{ a.id }}</text>
    </g>

    <!-- Disque central -->
    <circle class="disc" :cx="C" :cy="C" r="80" filter="url(#chrono-glow)" />
    <g class="center">
      <template v-if="current">
        <text class="c-head" :x="C" :y="C - 46">P{{ current.id }} · {{ dayName }}</text>
        <g v-if="current.temp_c !== undefined" class="c-temp">
          <path class="flame" :transform="`translate(${C - 54} ${C - 28}) scale(1.1)`"
                d="M10 1c1 4 6 6 6 12a6 6 0 0 1-12 0c0-3 2-5 3-6 0 2 1 3 2 3 0-3-1-5 1-9z" />
          <text class="c-big" :x="C + 8" :y="C - 14">{{ current.temp_c }}<tspan class="c-unit" dx="3">°C</tspan></text>
        </g>
        <g v-if="current.power !== undefined">
          <rect class="pill" :x="C - 38" :y="C + 8" width="76" height="20" rx="10" />
          <text class="pill-text" :x="C" :y="C + 18">{{ t('Puissance') }} {{ current.power }}</text>
        </g>
        <!-- Sans consigne (canal de ventilation), les heures prennent sa place. Elles suivent la consigne, pas la
             puissance : I_VENT_5 a une consigne sans puissance par programme (revue PR #62). -->
        <text v-if="current.temp_c === undefined" class="c-range" :x="C" :y="C - 6">{{ current.start }} → {{ current.stop }}</text>
        <text v-if="current.temp_c !== undefined" class="c-sub" :x="C" :y="C + 44">{{ current.start }} → {{ current.stop }}</text>
        <text v-if="span !== null" class="c-sub small" :x="C" :y="current.temp_c !== undefined ? C + 59 : C + 20">{{ fmtSpan(span) }}</text>
      </template>
      <template v-else>
        <text class="c-head" :x="C" :y="C - 10">{{ dayName }}</text>
        <text class="c-sub" :x="C" :y="C + 12">{{ runningToday ? t('{0} programmes ce jour', runningToday) : t('Aucun programme ce jour') }}</text>
      </template>
    </g>

    <!-- Poignees du programme choisi -->
    <g v-for="h in handles" :key="h.field" class="handle" :class="[h.field, { dragging: dragging === h.field, idle: !runs(current!) }]"
       role="slider" tabindex="0" :aria-label="`${t(h.field === 'start' ? 'Début' : 'Fin')} P${current?.id}`"
       aria-valuemin="0" aria-valuemax="1430" :aria-valuenow="h.m" :aria-valuetext="fmtMin(h.m)"
       @pointerdown.prevent="down(h.field, $event)" @keydown="key(h.field, h.m, $event)">
      <circle class="grab" :cx="h.at.x" :cy="h.at.y" r="24" />
      <circle class="knob" :cx="h.at.x" :cy="h.at.y" r="11" filter="url(#chrono-glow)" />
    </g>
  </svg>
  <p v-if="current && !runs(current) && !carries(current)" class="c-warn">{{ t('Ne tourne pas ce jour') }}</p>
  </div>
</template>

<style scoped>
.dial{width:100%;max-width:400px;aspect-ratio:1;display:block;margin:0 auto;touch-action:none;user-select:none;-webkit-user-select:none}
.track{fill:none;stroke:var(--accent-weak);stroke-width:22}
.chrono-dial{display:grid;gap:4px;justify-items:center;width:100%}
.tick{stroke:var(--muted);stroke-width:1;opacity:.35}
.tick.hour{opacity:.6}
.tick.major{stroke:var(--text);stroke-width:2;opacity:.85}
.hour-label{fill:var(--muted);font-size:11px;text-anchor:middle;dominant-baseline:central;font-variant-numeric:tabular-nums}
.hour-label.major{fill:var(--text);font-weight:650;font-size:12.5px}
.prog{cursor:pointer}
.prog .hit{fill:none;stroke:transparent;stroke-width:32}
.prog .arc{fill:none;stroke:var(--p,var(--accent));stroke-width:14;stroke-linecap:round;opacity:.45;transition:opacity .15s}
.prog.chosen .arc{opacity:1}
.prog.chosen:not(.on) .arc{stroke:var(--muted);stroke-dasharray:2 7;opacity:.55}
.prog .tag{fill:var(--bg);font-size:8.5px;font-weight:800;text-anchor:middle;dominant-baseline:central;pointer-events:none}
.prog.chosen:not(.on) .tag{fill:var(--text)}
.disc{fill:var(--surface);stroke:var(--p,var(--accent));stroke-width:2.5;stroke-opacity:.85}
.center text{text-anchor:middle;dominant-baseline:central}
.c-head{fill:var(--text);font-weight:650;font-size:13px}
.flame{fill:none;stroke:var(--p,var(--accent));stroke-width:1.8;stroke-linejoin:round}
.c-big{fill:var(--text);font-weight:700;font-size:36px;letter-spacing:-.02em;font-variant-numeric:tabular-nums}
.c-unit{fill:var(--p,var(--accent));font-size:14px;font-weight:600}
.pill{fill:color-mix(in srgb,var(--p,var(--accent)) 16%,transparent);stroke:color-mix(in srgb,var(--p,var(--accent)) 42%,transparent)}
.pill-text{fill:var(--p,var(--accent));font-size:11px;font-weight:650}
.c-sub{fill:var(--muted);font-size:12px;font-variant-numeric:tabular-nums}
.c-range{fill:var(--text);font-weight:700;font-size:20px;font-variant-numeric:tabular-nums}
.c-sub.small{font-size:11px}
.c-warn{margin:0;color:var(--warn);font-size:.85rem;font-weight:600}
.handle{cursor:grab;outline:none}
.handle.dragging{cursor:grabbing}
.handle .grab{fill:transparent}
.handle .knob{fill:var(--p,var(--accent));stroke:var(--text);stroke-width:2.5;transition:r .1s}
.handle.stop .knob{fill:var(--surface);stroke:var(--p,var(--accent));stroke-width:4}
.handle.idle .knob{fill:var(--surface-2);stroke:var(--muted);stroke-width:2.5}
.handle:focus-visible .knob,.handle.dragging .knob{r:14}
</style>
