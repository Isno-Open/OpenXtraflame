<script setup lang="ts">
// Poele › Configuration › Modele de poele : le choix du modele commercial, qui decide de la table d'adresses lue
// (consigne, compteurs, programmes, alarmes). Les types et leurs modeles viennent du firmware (stove_types de
// /config.json, declares dans stove_map.c). Seul le type part au module (pris en compte sans redemarrage) ; le nom du
// modele reste dans le navigateur, pour l'affichage. Sur Black Label le type vient de secret1 : la carte se cache.
import { computed, ref, watch } from 'vue';
import api from '../../api/index';
import { useConfig } from '../../config';
import { failureText, refresh, state } from '../../store';
import { t } from '../../i18n/index';
import { BUTTON, SECTION, STOVE_MODEL_STORAGE_KEY, TAB } from '../../domain';
import { NO_TYPE, currentChoice, modelChoices } from '../../model';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpSelect, { type SelectOption } from '#isno-ui/components/OpSelect.vue';

const REFRESH_AFTER_SAVE_MS = 1500;   // la tache bus reconstruit ses listes de lecture au tour suivant

function savedModel(): string { try { return localStorage.getItem(STOVE_MODEL_STORAGE_KEY) ?? ''; } catch { return ''; } }
function rememberModel(name: string): void { try { localStorage.setItem(STOVE_MODEL_STORAGE_KEY, name); } catch { /* navigation privee */ } }

const { config } = useConfig(() => {});
const model = computed(() => state.status?.stove.model);
const visible = computed(() => !!model.value?.type_selectable);
const choices = computed(() => (config.value ? modelChoices(config.value.stove_types, config.value.stove_type_default) : []));
const options = computed<SelectOption[]>(() => choices.value.map((c, i) => ({ value: i, label: c.label })));

/* Le choix affiche suit le type en service, sauf tant qu'un autre choix n'est pas enregistre. */
const selected = ref<string | number>(0);
const dirty = ref(false);
const remembered = ref(savedModel());
watch([model, choices], ([m]) => {
  if (dirty.value || !m) return;
  const i = currentChoice(choices.value, m.type_chosen ? m.type_id : NO_TYPE, remembered.value);
  if (i >= 0) selected.value = i;
}, { immediate: true });

const result = ref('');
const saving = ref(false);
async function save(): Promise<void> {
  const choice = typeof selected.value === 'number' ? choices.value[selected.value] : undefined;
  if (!choice) return;
  saving.value = true;
  try {
    await api.saveConfig({ stove_type: choice.type });
    rememberModel(choice.model);
    remembered.value = choice.model;
    dirty.value = false;
    result.value = t('✓ Enregistré, pris en compte sans redémarrage');
    setTimeout(refresh, REFRESH_AFTER_SAVE_MS);
  } catch (e) { result.value = `✗ ${failureText(e)}`; }
  finally { saving.value = false; }
}

/* La table en service : son type (ou le type par defaut), le modele garde, et si ses adresses sont verifiees. */
const current = computed(() => {
  const m = model.value;
  if (!m) return '';
  const type = m.type_chosen ? m.type_name : `${m.type_name} ${t('(par défaut)')}`;
  const name = m.type_chosen && remembered.value ? `, ${remembered.value}` : '';
  return `${t('Table active : {0}', type)}${name} ${m.verified ? t('✓ vérifiée') : t('⚠ non vérifiée sur ce type')}`;
});
</script>

<template>
  <OpCard v-if="visible" :title="t('Modèle de poêle')" :sub="t('Choisis ton modèle : le module lit alors la table d\'adresses de son type (consigne, compteurs, programmes, alarmes). Le choix n\'écrit rien dans le poêle.')">
    <div class="form">
      <OpField :label="t('Modèle')" control="stove-model">
        <OpSelect id="stove-model" v-model="selected" :options="options" @update:model-value="dirty = true" />
      </OpField>
      <div class="row">
        <OpButton :variant="BUTTON.primary" :disabled="!config || saving" @click="save">{{ t('Enregistrer le modèle') }}</OpButton>
        <span class="hint" role="status">{{ result }}</span>
      </div>
      <p class="hint">{{ current }}</p>
      <p class="hint">{{ t('Ton poêle n\'est pas dans la liste ?') }} <a :href="`#${TAB.system}/${SECTION.bus}`">{{ t('Collecte de données, en lecture seule') }}</a></p>
    </div>
  </OpCard>
</template>

<style scoped>
.form{display:grid;gap:14px}
</style>
