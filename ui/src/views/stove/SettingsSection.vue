<script setup lang="ts">
// Poele › Configuration : le modele de poele (StoveModelCard), puis les donnees du poele et des pellets. La consommation par niveau en decoule (meme formule
// que le firmware) ; elle s'affiche ici en apercu et le module la recalcule a l'enregistrement.
import { computed, reactive, ref } from 'vue';
import { useConfig } from '../../config';
import { saveAndRestart, toast } from '../../store';
import { t, type Message } from '../../i18n/index';
import type { ConfigUpdate, PelletConfig } from '../../api/types';
import { POWER_LEVELS, consumptionPerLevel } from '../../pellet';
import { BUTTON, TONE } from '../../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';
import StoveModelCard from './StoveModelCard.vue';

type Editable = keyof NonNullable<ConfigUpdate['pellet']>;
/* Un champ : sa cle sur le fil, son libelle, son pas et ses bornes de saisie (celles de l'ancienne page). */
interface FieldDef { key: Editable; label: Message; step: number; min: number; max: number; decimals?: number; integer?: boolean }
const SPECS: FieldDef[] = [
  { key: 'stove_nominal_kw', label: 'Puissance nominale (kW)', step: 0.1, min: 1, max: 30 },
  { key: 'stove_min_kw', label: 'Puissance min. (kW)', step: 0.1, min: 0.5, max: 15 },
  { key: 'stove_efficiency', label: 'Rendement (%)', step: 0.01, min: 50, max: 100, decimals: 2 },
  { key: 'pellet_calorific', label: 'Pouvoir calorifique pellet (kWh/kg)', step: 0.01, min: 3, max: 6, decimals: 2 },
];
const TANK: FieldDef[] = [
  { key: 'tank_capacity_kg', label: 'Capacité réservoir (kg)', step: 0.5, min: 1, max: 100 },
  { key: 'sack_size_kg', label: 'Taille sac (kg)', step: 0.5, min: 1, max: 30 },
  { key: 'price_per_sack', label: 'Prix par sac (€)', step: 0.1, min: 0, max: 50 },
  { key: 'winter_days', label: 'Durée hiver (jours)', step: 1, min: 30, max: 365, integer: true },
];
const form = reactive<Record<Editable, number | ''>>({
  stove_nominal_kw: '', stove_min_kw: '', stove_efficiency: '', pellet_calorific: '',
  tank_capacity_kg: '', sack_size_kg: '', price_per_sack: '', winter_days: '',
});
const { config, failed, load } = useConfig(c => {
  const p: PelletConfig = c.pellet;
  /* Deux decimales au plus pour le rendement et le pouvoir calorifique, comme l'ancienne page. */
  for (const f of [...SPECS, ...TANK]) form[f.key] = f.decimals == null ? p[f.key] : Number(p[f.key].toFixed(f.decimals));
});
const num = (v: number | ''): number => (typeof v === 'number' ? v : NaN);
const preview = computed(() => consumptionPerLevel({
  minKw: num(form.stove_min_kw), nominalKw: num(form.stove_nominal_kw), efficiencyPct: num(form.stove_efficiency), calorificKwhKg: num(form.pellet_calorific),
}));
const saving = ref(false);
/* Un champ vide ou hors bornes arrete l'enregistrement, et se nomme : rien ne part a moitie. */
async function save(): Promise<void> {
  const pellet: NonNullable<ConfigUpdate['pellet']> = {};
  const invalid: string[] = [];
  for (const f of [...SPECS, ...TANK]) {
    const v = form[f.key];
    if (typeof v === 'number' && Number.isFinite(v) && v >= f.min && v <= f.max) pellet[f.key] = f.integer ? Math.round(v) : v;
    else invalid.push(t(f.label));
  }
  if (invalid.length) { toast(t('Valeur invalide : {0}', invalid.join(', '))); return; }
  saving.value = true;
  if (!await saveAndRestart({ pellet })) saving.value = false;
}
</script>

<template>
  <div class="grid">
    <StoveModelCard />
    <OpCard :title="t('Consommation pellets')" :sub="t('La consommation par niveau se calcule automatiquement à partir des specs poêle :')">
      <div class="form">
        <p class="hint"><code>{{ t('kg/h = puissance / (rendement × pouvoir_calorifique)') }}</code></p>
        <h3 class="section-title">{{ t('Specs du poêle') }}</h3>
        <div class="grid two">
          <OpField v-for="f in SPECS" :key="f.key" :label="t(f.label)" :control="`pl-${f.key}`">
            <input :id="`pl-${f.key}`" v-model.number="form[f.key]" class="op-input" type="number" :step="f.step" :min="f.min" :max="f.max">
          </OpField>
        </div>
        <h3 class="section-title">{{ t('Réservoir & prix') }}</h3>
        <div class="grid two">
          <OpField v-for="f in TANK" :key="f.key" :label="t(f.label)" :control="`pl-${f.key}`">
            <input :id="`pl-${f.key}`" v-model.number="form[f.key]" class="op-input" type="number" :step="f.step" :min="f.min" :max="f.max">
          </OpField>
        </div>
        <h3 class="section-title">{{ t('Consommation calculée (kg/h)') }}</h3>
        <div class="levels" :style="{ gridTemplateColumns: `repeat(${POWER_LEVELS.length}, 1fr)` }">
          <div v-for="level in POWER_LEVELS" :key="level" class="level"><small>P{{ level }}</small><output class="op-input mono">{{ preview ? preview[level].toFixed(2) : '-' }}</output></div>
        </div>
        <OpStatline v-if="failed" :tone="TONE.danger"><b>{{ t('Configuration non lue') }}</b> : {{ t('rien ne peut être enregistré pour l\'instant.') }}
          <OpButton small @click="load">{{ t('Réessayer') }}</OpButton></OpStatline>
        <div class="row end"><OpButton :variant="BUTTON.primary" :disabled="!config || saving" @click="save">{{ saving ? t('Sauvegarde...') : t('Sauver & redémarrer') }}</OpButton></div>
      </div>
    </OpCard>
  </div>
</template>

<style scoped>
.form{display:grid;gap:14px}
.levels{display:grid;gap:8px}
.level{display:grid;gap:4px}
.level output{color:var(--muted)}
</style>
