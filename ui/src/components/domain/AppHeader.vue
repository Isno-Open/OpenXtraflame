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
const tagline = computed(() => clockLine(now.value, offset.value, state.status?.stove.model?.clock, locale()));
</script>

<template>
  <OpHeader title="OpenXtraflame" :tagline="tagline" :theme="theme" @toggle-theme="emit('toggle-theme')">
    <template #logo><AppLogo /></template>
    <template #indicators>
      <OpPill :on="!!state.status?.wifi.connected">Wi-Fi</OpPill>
      <OpPill :on="!!state.status?.mqtt.connected">MQTT</OpPill>
      <OpPill :on="!!state.status?.stove.online">{{ t('Poêle') }}</OpPill>
    </template>
  </OpHeader>
</template>
