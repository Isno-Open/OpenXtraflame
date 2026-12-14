<script setup lang="ts">
// L'en-tete d'OpenXtraflame : le cadre commun (OpHeader, isno-ui) avec le logo, le nom, la version et les
// indicateurs du module (Wi-Fi, MQTT, poele en ligne).
import { computed } from 'vue';
import { state } from '../../store';
import { t } from '../../i18n/index';
import type { Theme } from '../../domain';
import AppLogo from './AppLogo.vue';
import OpHeader from '#isno-ui/components/OpHeader.vue';
import OpPill from '#isno-ui/components/OpPill.vue';

defineProps<{ theme: Theme }>();
const emit = defineEmits<{ 'toggle-theme': [] }>();
const tagline = computed(() => [t('Contrôle local Extraflame'), state.config?.version].filter(Boolean).join(' · '));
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
