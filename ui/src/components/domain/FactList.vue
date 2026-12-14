<script setup lang="ts">
// Une liste de faits « nom : valeur » (adresse IP, identite du poele...) : le meme cadre partout, seules les lignes
// changent.
export interface Fact { label: string; value: string }
defineProps<{ facts: Fact[] }>();
</script>

<template>
  <dl class="facts">
    <template v-for="f in facts" :key="f.label"><dt>{{ f.label }}</dt><dd><code>{{ f.value }}</code></dd></template>
  </dl>
</template>

<style scoped>
.facts{display:grid;grid-template-columns:minmax(120px,auto) 1fr;margin:0;border:1px solid var(--border);border-radius:var(--radius-sm);overflow:hidden}
dt,dd{margin:0;padding:9px 12px;border-bottom:1px solid var(--border)}
dt{font-size:.82rem;color:var(--muted);font-weight:600;background:var(--surface-2)}
dd{font-size:.88rem;overflow-wrap:anywhere}
dt:nth-last-of-type(1),dd:last-child{border-bottom:0}
</style>
