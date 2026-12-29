<script setup lang="ts">
// L'en-tete d'OpenXtraflame : le cadre commun (OpHeader, isno-ui) avec le logo, le nom, l'heure du module et
// l'horloge du poele (clock.ts ; la version est dans A propos), et les indicateurs du module (Wi-Fi, MQTT, poele en
// ligne).
import { computed, onMounted, onUnmounted, ref } from 'vue';
import { state } from '../../store';
import { locale, t } from '../../i18n/index';
import { SECONDS_PER_TICK, clockLine, moduleOffsetMs } from '../../clock';
import type { Theme } from '../../domain';
import AppLogo from './AppLogo.vue';
import OpHeader from '#isno-ui/components/OpHeader.vue';
import OpPill from '#isno-ui/components/OpPill.vue';

defineProps<{ theme: Theme }>();
const emit = defineEmits<{ 'toggle-theme': [] }>();
const now = ref(Date.now());
let timer: ReturnType<typeof setInterval> | undefined;
onMounted(() => { timer = setInterval(() => { now.value = Date.now(); }, SECONDS_PER_TICK * 1000); });
onUnmounted(() => clearInterval(timer));
const offset = computed(() => moduleOffsetMs(state.status?.time_epoch, state.statusOkAt));
/* Sur telephone (la largeur ou OpHeader rend les indicateurs compacts), la ligne courte : une ligne, pas quatre. */
const NARROW = '(max-width: 520px)';
const narrowQuery = typeof matchMedia === 'function' ? matchMedia(NARROW) : null;
const narrow = ref(!!narrowQuery?.matches);
const onWidth = (e: MediaQueryListEvent): void => { narrow.value = e.matches; };
onMounted(() => narrowQuery?.addEventListener('change', onWidth));
onUnmounted(() => narrowQuery?.removeEventListener('change', onWidth));
const tagline = computed(() => clockLine(now.value, offset.value, state.status?.stove.model?.clock, locale(), narrow.value));
</script>

<template>
  <!-- Sur telephone, les indicateurs restent en icone + point (compact-indicators). -->
  <OpHeader title="OpenXtraflame" :tagline="tagline" :theme="theme" compact-indicators @toggle-theme="emit('toggle-theme')">
    <template #logo><AppLogo /></template>
    <template #indicators>
      <OpPill :on="!!state.status?.wifi.connected" title="Wi-Fi">
        <template #icon><svg viewBox="0 0 24 24" class="pi" aria-hidden="true"><path d="M3 9.5a13 13 0 0 1 18 0M6.2 13a8.5 8.5 0 0 1 11.6 0M9.4 16.4a4 4 0 0 1 5.2 0" /><circle cx="12" cy="19.4" r="1" class="fill" /></svg></template>
        Wi-Fi
      </OpPill>
      <OpPill :on="!!state.status?.mqtt.connected" title="MQTT">
        <!-- Le logo MQTT : un carre plein, des quarts de cercle evides depuis le coin bas gauche. -->
        <template #icon><svg viewBox="0 0 24 24" class="pi-fill" aria-hidden="true">
          <mask id="mqtt-cut"><rect x="3" y="3" width="18" height="18" rx="2.6" fill="#fff" />
            <g fill="none" stroke="#000"><circle cx="3" cy="21" r="9.25" stroke-width="2.7" /><circle cx="3" cy="21" r="15.05" stroke-width="2.7" /><circle cx="3" cy="21" r="20.6" stroke-width="2.2" /></g></mask>
          <rect x="3" y="3" width="18" height="18" rx="2.6" mask="url(#mqtt-cut)" />
        </svg></template>
        MQTT
      </OpPill>
      <OpPill :on="!!state.status?.stove.online" :title="t('Poêle')">
        <template #icon><svg viewBox="0 0 24 24" class="pi" aria-hidden="true"><rect x="5" y="3" width="14" height="17" rx="2.2" /><path d="M5 7.2h14M7.5 20v1.5M16.5 20v1.5" /><path d="M12 10.5c-1.3 1.5-2 2.6-2 3.6a2 2 0 0 0 4 0c0-1-.7-2.1-2-3.6z" /></svg></template>
        {{ t('Poêle') }}
      </OpPill>
    </template>
  </OpHeader>
</template>

<style scoped>
.pi{fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
.pi .fill{fill:currentColor;stroke:none}
.pi-fill{fill:currentColor}
</style>
