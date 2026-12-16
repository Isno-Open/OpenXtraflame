<script setup lang="ts">
// Cadran 24 h du chrono : un tour = une journee, 00 en haut. Un arc par programme qui tourne le jour affiche ; le
// programme choisi a deux poignees (debut, fin) qu'on tire au doigt, a la souris, ou aux fleches du clavier. Le pas
// est celui du poele : 10 minutes (octet en dizaines de minutes, 0..143, 144 = OFF). Une heure OFF n'a pas de
// position sur le cadran : pas d'arc ni de poignee pour elle, la case OFF de la liste reste le seul reglage.
import { computed, ref } from 'vue';
import type { ChronoProgram } from '../../api/types';
import { t } from '../../i18n/index';

const props = defineProps<{ programs: ChronoProgram[]; day: number; selected: number | null }>();
const emit = defineEmits<{ select: [id: number]; change: [id: number, field: 'start' | 'stop', value: string] }>();

const OFF = 'OFF';
const DAY_MIN = 1440, STEP = 10;
const C = 150, R = 112;   // centre et rayon de la couronne (viewBox 300 x 300)

const toMin = (v: string): number | null => (v === OFF || !/^\d{2}:\d{2}$/.test(v) ? null : Number(v.slice(0, 2)) * 60 + Number(v.slice(3, 5)));
const fmt = (m: number): string => `${String(Math.floor(m / 60)).padStart(2, '0')}:${String(m % 60).padStart(2, '0')}`;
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
const duration = (start: number, stop: number): string => {
  const len = (stop - start + DAY_MIN) % DAY_MIN;
  return `${Math.floor(len / 60)} h ${String(len % 60).padStart(2, '0')}`;
};

/* Un programme tourne ce jour s'il est actif et coche pour ce jour. Le programme choisi est dessine meme sinon
   (en pointille), pour pouvoir le regler. */
const runs = (p: ChronoProgram): boolean => p.enabled && !!p.days[props.day]?.enabled;
const arcs = computed(() => props.programs.flatMap(p => {
  const s = toMin(p.start), e = toMin(p.stop);
  if (s === null || e === null) return [];
  const on = runs(p), chosen = p.id === props.selected;
  if (!on && !chosen) return [];
  const mid = pos((s + ((e - s + DAY_MIN) % DAY_MIN) / 2) % DAY_MIN, R - 24);
  return [{ id: p.id, d: arc(s, e, R), on, chosen, label: mid }];
}));
const current = computed(() => props.programs.find(p => p.id === props.selected) ?? null);
const handles = computed(() => {
  const p = current.value;
  if (!p) return [];
  return (['start', 'stop'] as const).flatMap(field => {
    const m = toMin(p[field]);
    return m === null ? [] : [{ field, m, at: pos(m, R) }];
  });
});
const runningToday = computed(() => props.programs.filter(runs).length);

const HOURS = Array.from({ length: 24 }, (_, h) => h);

/* Tirer une poignee : le pointeur est capture, la poignee suit meme hors du cadran. */
const svg = ref<SVGSVGElement | null>(null);
const dragging = ref<'start' | 'stop' | null>(null);
function minutesAt(ev: PointerEvent): number | null {
  const box = svg.value?.getBoundingClientRect();
  if (!box || !box.width) return null;
  const x = ((ev.clientX - box.left) / box.width) * 300 - C, y = ((ev.clientY - box.top) / box.height) * 300 - C;
  let a = Math.atan2(y, x) + Math.PI / 2;
  if (a < 0) a += 2 * Math.PI;
  return (Math.round((a / (2 * Math.PI)) * (DAY_MIN / STEP)) % (DAY_MIN / STEP)) * STEP;
}
function move(field: 'start' | 'stop', m: number): void {
  const p = current.value;
  if (p && toMin(p[field]) !== m) emit('change', p.id, field, fmt(m));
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
  const step = { ArrowUp: STEP, ArrowRight: STEP, ArrowDown: -STEP, ArrowLeft: -STEP, PageUp: 60, PageDown: -60 }[ev.key];
  if (step === undefined) return;
  ev.preventDefault();
  move(field, (m + step + DAY_MIN) % DAY_MIN);
}
</script>

<template>
  <svg ref="svg" class="dial" viewBox="0 0 300 300" role="group" :aria-label="t('Cadran 24 h des programmes')"
       @pointermove="drag" @pointerup="up" @pointercancel="up">
    <circle class="track" :cx="C" :cy="C" :r="R" />
    <g v-for="h in HOURS" :key="h">
      <line class="tick" :class="{ major: h % 6 === 0 }"
            :x1="pos(h * 60, R + 13).x" :y1="pos(h * 60, R + 13).y" :x2="pos(h * 60, R + (h % 6 === 0 ? 22 : 18)).x" :y2="pos(h * 60, R + (h % 6 === 0 ? 22 : 18)).y" />
      <text v-if="h % 3 === 0" class="hour" :class="{ major: h % 6 === 0 }" :x="pos(h * 60, R - 30).x" :y="pos(h * 60, R - 30).y">{{ String(h).padStart(2, '0') }}</text>
    </g>

    <g v-for="a in arcs" :key="a.id" class="prog" :class="{ on: a.on, chosen: a.chosen }" @click="emit('select', a.id)">
      <path class="hit" :d="a.d" />
      <path class="arc" :d="a.d" />
      <text class="tag" :x="a.label.x" :y="a.label.y">P{{ a.id }}</text>
    </g>

    <g class="center">
      <template v-if="current">
        <text class="c-name" :x="C" :y="C - 30">P{{ current.id }}</text>
        <text class="c-time" :x="C" :y="C - 4">{{ current.start }} → {{ current.stop }}</text>
        <text v-if="toMin(current.start) !== null && toMin(current.stop) !== null" class="c-sub" :x="C" :y="C + 18">
          {{ duration(toMin(current.start)!, toMin(current.stop)!) }}
        </text>
        <text class="c-sub" :x="C" :y="C + 38">
          {{ current.temp_c }} °C<tspan v-if="current.power !== undefined"> · {{ t('Puissance') }} {{ current.power }}</tspan>
        </text>
        <text v-if="!runs(current)" class="c-warn" :x="C" :y="C + 58">{{ t('Ne tourne pas ce jour') }}</text>
      </template>
      <text v-else class="c-sub" :x="C" :y="C + 4">{{ runningToday ? t('{0} programmes ce jour', runningToday) : t('Aucun programme ce jour') }}</text>
    </g>

    <g v-for="h in handles" :key="h.field" class="handle" :class="[h.field, { dragging: dragging === h.field }]"
       role="slider" tabindex="0" :aria-label="`${t(h.field === 'start' ? 'Début' : 'Fin')} P${current?.id}`"
       aria-valuemin="0" aria-valuemax="1430" :aria-valuenow="h.m" :aria-valuetext="fmt(h.m)"
       @pointerdown.prevent="down(h.field, $event)" @keydown="key(h.field, h.m, $event)">
      <circle class="grab" :cx="h.at.x" :cy="h.at.y" r="22" />
      <circle class="knob" :cx="h.at.x" :cy="h.at.y" r="10" />
    </g>
  </svg>
</template>

<style scoped>
.dial{width:100%;max-width:340px;aspect-ratio:1;display:block;margin:0 auto;touch-action:none;user-select:none}
.track{fill:none;stroke:var(--surface-2);stroke-width:22}
.tick{stroke:var(--muted);stroke-width:1;opacity:.5}
.tick.major{stroke-width:2;opacity:.9}
.hour{fill:var(--muted);font-size:11px;text-anchor:middle;dominant-baseline:central}
.hour.major{fill:var(--text);font-weight:600;font-size:12px}
.prog{cursor:pointer}
.prog .hit{fill:none;stroke:transparent;stroke-width:30}
.prog .arc{fill:none;stroke:var(--muted);stroke-width:14;stroke-linecap:round;opacity:.55}
.prog.on .arc{stroke:var(--accent);opacity:.55}
.prog.chosen .arc{opacity:1}
.prog.chosen:not(.on) .arc{stroke:var(--muted);stroke-dasharray:3 6}
.prog .tag{fill:var(--muted);font-size:10px;font-weight:700;text-anchor:middle;dominant-baseline:central}
.prog.chosen .tag{fill:var(--accent)}
.center text{text-anchor:middle;dominant-baseline:central}
.c-name{fill:var(--accent);font-weight:700;font-size:13px}
.c-time{fill:var(--text);font-weight:650;font-size:20px}
.c-sub{fill:var(--muted);font-size:12px}
.c-warn{fill:var(--warn);font-size:11px;font-weight:600}
.handle{cursor:grab;outline:none}
.handle.dragging{cursor:grabbing}
.handle .grab{fill:transparent}
.handle .knob{fill:var(--accent);stroke:var(--surface);stroke-width:3;transition:r .1s}
.handle.stop .knob{fill:var(--surface);stroke:var(--accent)}
.handle:focus-visible .knob,.handle.dragging .knob{r:13}
</style>
