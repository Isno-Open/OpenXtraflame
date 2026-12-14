<script setup lang="ts">
// Onglet Poele : consommation, maintenance et configuration (#stove/conso, #stove/maint, #stove/config).
import { SECTION, type SectionId } from '../domain';
import ConsumptionSection from './stove/ConsumptionSection.vue';
import MaintenanceSection from './stove/MaintenanceSection.vue';
import SettingsSection from './stove/SettingsSection.vue';
defineProps<{ section: SectionId | null }>();
</script>

<template>
  <MaintenanceSection v-if="section === SECTION.maintenance" />
  <SettingsSection v-else-if="section === SECTION.settings" />
  <ConsumptionSection v-else />
</template>
