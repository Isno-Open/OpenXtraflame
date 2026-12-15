<script setup lang="ts">
// A propos : la version, la carte et l'ESP-IDF du firmware, les liens du projet, l'identite du poele (le type choisi
// sur un module externe, detecte dans la partition secret1 sur Black Label, et sa table), la licence.
import { computed } from 'vue';
import { state } from '../store';
import { t } from '../i18n/index';
import { OTA_REPO } from '../ota';
import { TONE } from '../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpBadge from '#isno-ui/components/OpBadge.vue';
import FactList, { type Fact } from '../components/domain/FactList.vue';
import type { Message } from '../i18n/index';

const REPO_URL = `https://github.com/${OTA_REPO}`;
const LINKS: { href: string; label: Message }[] = [
  { href: 'https://www.isno.fr/projets/openxtraflame', label: 'Article complet + guide reverse engineering' },
  { href: REPO_URL, label: 'Code source GitHub' },
  { href: `${REPO_URL}/issues`, label: 'Signaler un bug / contribuer' },
  { href: `${REPO_URL}/blob/main/docs/PROTOCOLE-MICRONOVA.md`, label: 'Doc protocole Micronova' },
  { href: `${REPO_URL}/blob/main/docs/STOVE-TYPES.md`, label: 'Modèles de poêle compatibles' },
];
const config = computed(() => state.config);
const stove = computed(() => state.status?.stove);
const model = computed(() => stove.value?.model);
/* Le modele et la matricola ne viennent que de secret1 : la carte d'origine (celle qui a le pont cloud). */
const identity = computed<Fact[]>(() => [
  { label: 'stove_type', value: stove.value?.stove_type || '-' },
  { label: 'table', value: model.value ? (model.value.verified ? t('adresses vérifiées sur un poêle réel') : t('adresses du module officiel, non vérifiées sur ce type')) : '-' },
  ...(config.value?.cloud_supported ? [
    { label: 'stove_model', value: stove.value?.stove_model || t('(vide)') },
    { label: 'matricola', value: stove.value?.matricola || '-' },
  ] : []),
]);
</script>

<template>
  <div class="grid">
    <OpCard title="OpenXtraflame">
      <template #actions>
        <span class="badges">
          <OpBadge>{{ config?.version || 'v?' }}</OpBadge>
          <OpBadge :tone="config?.cloud_supported ? TONE.ok : TONE.accent">{{ config?.target || '?' }}</OpBadge>
          <OpBadge>ESP-IDF {{ config?.idf_version || '?' }}</OpBadge>
        </span>
      </template>
      <div class="form">
        <p>{{ t('Firmware ESP32 open-source qui remplace la dépendance cloud du module Wi-Fi Extraflame Black Label par un contrôle 100% local via MQTT / Home Assistant.') }}</p>
        <ul class="links">
          <li v-for="l in LINKS" :key="l.href"><a :href="l.href" target="_blank" rel="noopener">{{ t(l.label) }}</a></li>
        </ul>
      </div>
    </OpCard>

    <OpCard :title="t('Identité du poêle')">
      <div class="form">
        <FactList :facts="identity" />
        <p class="hint">{{ t('Module externe : le type est choisi dans Poêle › Configuration › Modèle de poêle (sans choix : {0}). Black Label : détecté depuis la partition {1}.', config?.stove_type_default ?? '-', 'secret1') }}
          <a :href="`${REPO_URL}/issues`" target="_blank" rel="noopener">{{ t('Signaler un bug / contribuer') }}</a></p>
      </div>
    </OpCard>

    <OpCard :title="t('Licence & crédits')">
      <div class="form">
        <p>{{ t('MIT License. Reverse engineering communautaire, non affilié à Extraflame ou La Nordica.') }}</p>
        <p class="hint">© 2026 <a href="https://www.isno.fr" target="_blank" rel="noopener">isno.fr</a>, Olivier (Shad107)</p>
      </div>
    </OpCard>
  </div>
</template>

<style scoped>
.form{display:grid;gap:12px}
.form p{margin:0}
.badges{display:inline-flex;gap:6px;flex-wrap:wrap}
.links{margin:0;padding-left:1.2em;line-height:1.8}
</style>
