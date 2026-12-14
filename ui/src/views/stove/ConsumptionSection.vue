<script setup lang="ts">
// Poele › Consommation : les pellets brules depuis la mise en service, leur cout, et leur repartition par niveau de
// puissance (heures du poele x consommation horaire que le firmware calcule depuis la configuration).
import { computed } from 'vue';
import { state } from '../../store';
import { useConfig } from '../../config';
import { t } from '../../i18n/index';
import { breakdown, type PowerLevel } from '../../pellet';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpTable, { type Column } from '#isno-ui/components/OpTable.vue';
import MetricTile from '../../components/domain/MetricTile.vue';
import MetricGrid from '../../components/domain/MetricGrid.vue';

const { config } = useConfig(() => {});
const stove = computed(() => state.status?.stove ?? null);
const bags = computed(() => {
  const s = stove.value, size = config.value?.pellet.sack_size_kg;
  return s && size ? String(Math.round(s.pellets_total_kg / size)) : '-';
});
const rows = computed(() => {
  const s = stove.value, p = config.value?.pellet;
  if (!s || !p) return [];
  const hours: Record<PowerLevel, number> = { 1: s.hours_p1, 2: s.hours_p2, 3: s.hours_p3, 4: s.hours_p4, 5: s.hours_p5 };
  const rate: Record<PowerLevel, number> = { 1: p.consumption_p1, 2: p.consumption_p2, 3: p.consumption_p3, 4: p.consumption_p4, 5: p.consumption_p5 };
  return breakdown(hours, rate).map(r => ({
    level: `P${r.level}`, hours: String(r.hours), rate: r.kgPerHour.toFixed(2), kg: r.kg.toFixed(0), share: `${r.percent.toFixed(1)}%`,
  }));
});
const columns = computed<Column[]>(() => [
  { key: 'level', label: t('Niveau') }, { key: 'hours', label: t('Heures'), right: true }, { key: 'rate', label: 'kg/h', right: true },
  { key: 'kg', label: t('kg cumulés'), right: true }, { key: 'share', label: '%', right: true },
]);
</script>

<template>
  <OpCard :title="t('Consommation pellets')">
    <div class="form">
      <MetricGrid>
        <MetricTile :label="t('Total consommé')" :value="stove ? stove.pellets_total_kg.toFixed(0) : '-'" :unit="t('kg depuis la mise en service')" />
        <MetricTile :label="t('Sacs équivalents')" :value="bags" :unit="t('sacs')" />
        <MetricTile :label="t('Coût cumulé')" :value="stove ? stove.pellets_cost_lifetime_eur.toFixed(2) : '-'" :unit="t('€ estimé au prix actuel')" />
        <MetricTile :label="t('Heures totales')" :value="stove ? String(stove.hours_total) : '-'" :unit="t('h de fonctionnement')" />
      </MetricGrid>
      <h3 class="section-title">{{ t('Répartition par niveau') }}</h3>
      <OpTable :columns="columns" :rows="rows" :empty="t('Chargement...')" />
    </div>
  </OpCard>
</template>

<style scoped>
.form{display:grid;gap:14px}
</style>
