<script setup lang="ts">
// Onglet Reseau : Wi-Fi, MQTT et Cloud Extraflame (#network/wifi, #network/mqtt, #network/cloud).
import { SECTION, type SectionId } from '../domain';
import WifiSection from './network/WifiSection.vue';
import MqttSection from './network/MqttSection.vue';
import CloudSection from './network/CloudSection.vue';
defineProps<{ section: SectionId | null }>();
</script>

<template>
  <MqttSection v-if="section === SECTION.mqtt" />
  <CloudSection v-else-if="section === SECTION.cloud" />
  <WifiSection v-else />
</template>
