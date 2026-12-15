<script setup lang="ts">
// Une mesure du poele : son nom, sa valeur, son unite. Une fente remplace la valeur par un reglage (consigne,
// puissance). Le cadre est le meme pour toutes : seul le contenu change.
withDefaults(defineProps<{ label: string; value?: string; unit?: string }>(), { value: '-', unit: '' });
</script>

<template>
  <div class="metric">
    <div class="label">{{ label }}</div>
    <div class="value"><slot>{{ value }}</slot></div>
    <div class="unit"><slot name="unit">{{ unit }}</slot></div>
  </div>
</template>

<style scoped>
.metric{display:grid;gap:4px;align-content:start;padding:14px 16px;border:1px solid var(--border);border-radius:var(--radius-sm);background:var(--surface-2)}
.label{font-size:.82rem;color:var(--muted);font-weight:600}
.value{font-size:1.55rem;font-weight:650;letter-spacing:-.01em;display:flex;gap:6px;align-items:center;min-height:2.2rem}
.unit{font-size:.8rem;color:var(--muted)}
</style>
