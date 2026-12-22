<script setup lang="ts">
// Onglet Systeme : l'appareil (langue, mode de secours, Guardian Mode, redemarrage, reset usine), le bus Micronova en
// direct et le journal du firmware (#system/device, #system/bus, #system/log).
import { SECTION, type SectionId } from '../domain';
import DeviceSection from './system/DeviceSection.vue';
import ClickSection from './system/ClickSection.vue';
import BusSection from './system/BusSection.vue';
import LogSection from './system/LogSection.vue';
defineProps<{ section: SectionId | null }>();
</script>

<template>
  <BusSection v-if="section === SECTION.bus" />
  <ClickSection v-else-if="section === SECTION.click" />
  <LogSection v-else-if="section === SECTION.log" />
  <DeviceSection v-else />
</template>
