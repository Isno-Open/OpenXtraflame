<script setup lang="ts">
// Un cadran en arc : la piste, la part remplie jusqu'a la valeur, et une poignee. 270 degres pour un bouton, 180 pour
// une demi-jauge. Reglable (adjustable), la poignee se tire au doigt ou a la souris, et les fleches du clavier la
// bougent d'un pas : le cadran emet la nouvelle valeur, la page decide quand l'envoyer. Le contenu du centre vient de
// la fente, en HTML par-dessus le dessin.
import { computed, ref } from 'vue';

const props = withDefaults(defineProps<{
  value: number | null; min: number; max: number; sweep?: number; adjustable?: boolean; label?: string;
}>(), { sweep: 270, adjustable: false, label: '' });
const emit = defineEmits<{ (e: 'update:value', v: number): void }>();

const R = 40, CX = 50, CY = 50, STROKE = 7;
const half = computed(() => props.sweep <= 180);
/* La boite s'arrete sous le point le plus bas de l'arc : pas de vide sous un cadran ouvert. */
const height = computed(() => CY + Math.max(0, -R * Math.cos(((props.sweep / 2) * Math.PI) / 180)) + STROKE);
const viewBox = computed(() => `0 0 100 ${height.value.toFixed(1)}`);
const clamp = (v: number): number => Math.min(props.max, Math.max(props.min, v));
/* L'angle d'une valeur, en degres depuis midi dans le sens des aiguilles. */
const angle = (v: number): number => {
  const span = props.max - props.min || 1;
  return -props.sweep / 2 + ((clamp(v) - props.min) / span) * props.sweep;
};
const point = (deg: number, r = R): [number, number] => {
  const a = (deg * Math.PI) / 180;
  return [CX + r * Math.sin(a), CY - r * Math.cos(a)];
};
const arc = (from: number, to: number): string => {
  const [x0, y0] = point(from), [x1, y1] = point(to);
  return `M ${x0.toFixed(2)} ${y0.toFixed(2)} A ${R} ${R} 0 ${to - from > 180 ? 1 : 0} 1 ${x1.toFixed(2)} ${y1.toFixed(2)}`;
};
const track = computed(() => arc(-props.sweep / 2, props.sweep / 2));
const filled = computed(() => (props.value == null || props.value <= props.min ? '' : arc(-props.sweep / 2, angle(props.value))));
const knob = computed(() => (props.value == null ? null : point(angle(props.value))));

/* Le geste : l'angle du pointeur autour du centre donne la valeur, arrondie au pas entier. Dans l'ouverture du bas,
   la poignee reste au bout du cote ou est le pointeur. */
const svg = ref<SVGSVGElement | null>(null);
const dragging = ref(false);
function valueAt(e: PointerEvent): number | null {
  const box = svg.value?.getBoundingClientRect();
  if (!box || !box.width) return null;
  const x = ((e.clientX - box.left) / box.width) * 100, y = ((e.clientY - box.top) / box.height) * height.value;
  const end = props.sweep / 2;
  let deg = (Math.atan2(x - CX, CY - y) * 180) / Math.PI;
  if (Math.abs(deg) > end) deg = deg > 0 ? end : -end;
  return Math.round(props.min + ((deg + end) / props.sweep) * (props.max - props.min));
}
function move(e: PointerEvent): void {
  const v = valueAt(e);
  if (v !== null && v !== props.value) emit('update:value', clamp(v));
}
function down(e: PointerEvent): void {
  if (!props.adjustable) return;
  dragging.value = true;
  (e.currentTarget as Element).setPointerCapture?.(e.pointerId);
  move(e);
}
function drag(e: PointerEvent): void { if (dragging.value) move(e); }
const up = (): void => { dragging.value = false; };
function key(e: KeyboardEvent): void {
  if (!props.adjustable || props.value == null) return;
  const step = e.key === 'ArrowUp' || e.key === 'ArrowRight' ? 1 : e.key === 'ArrowDown' || e.key === 'ArrowLeft' ? -1 : 0;
  if (!step) return;
  e.preventDefault();
  emit('update:value', clamp(props.value + step));
}
</script>

<template>
  <div class="gauge" :class="{ half, adjustable, dragging }">
    <svg ref="svg" :viewBox="viewBox" :role="adjustable ? 'slider' : undefined" :tabindex="adjustable ? 0 : undefined"
         :aria-label="adjustable ? label : undefined" :aria-valuemin="adjustable ? min : undefined" :aria-valuemax="adjustable ? max : undefined"
         :aria-valuenow="adjustable ? value ?? undefined : undefined" :aria-hidden="adjustable ? undefined : 'true'"
         @pointerdown="down" @pointermove="drag" @pointerup="up" @pointercancel="up" @keydown="key">
      <path class="track" :d="track" />
      <path v-if="filled" class="fill" :d="filled" />
      <circle v-if="knob && adjustable" class="knob" :cx="knob[0]" :cy="knob[1]" r="4.6" />
    </svg>
    <div class="center"><slot /></div>
  </div>
</template>

<style scoped>
.gauge{position:relative;width:100%;max-width:230px;margin:0 auto}
svg{display:block;width:100%;overflow:visible;touch-action:none;outline:none}
.adjustable svg{cursor:grab}
.dragging svg{cursor:grabbing}
.track,.fill{fill:none;stroke-width:6;stroke-linecap:round}
/* Les couleurs d'isno-ui : la piste en bordure, la part remplie et la poignee en couleur d'accent. */
.track{stroke:var(--border)}
.fill{stroke:var(--accent)}
.knob{fill:var(--surface);stroke:var(--accent);stroke-width:2.6}
svg:focus-visible .knob{stroke-width:3.4}
.center{position:absolute;inset:0;display:grid;place-content:center;justify-items:center;text-align:center;pointer-events:none;padding-top:6%}
.half .center{inset:auto 0 0 0;padding:0}
.center :deep(button){pointer-events:auto}
</style>
