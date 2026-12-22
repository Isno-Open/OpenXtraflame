<script setup lang="ts">
// Systeme › Carte Click : la carte branchee sur le mikroBUS. Une seule place, donc un seul choix : la reconnaissance
// automatique, une Click publiee, ou rien. Le pilote se telecharge tout seul (click.c, OpenIsnoClick). Le nom d'une
// mesure vient de la declaration de la Click, en francais et en anglais : l'italien lit l'anglais.
import { computed, onMounted, onUnmounted, ref } from 'vue';
import api from '../../api/index';
import type { ClickStatus } from '../../api/types';
import { failureText, toast } from '../../store';
import { i18n, t, type Message } from '../../i18n/index';
import { BUTTON, CLICK_CHOICE, CLICK_STATE, LANG, TONE, type ClickState } from '../../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpSelect, { type SelectOption } from '#isno-ui/components/OpSelect.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';

const REFRESH_MS = 5000;
const choice = ref<string | number>(CLICK_CHOICE.auto);   // le type d'OpSelect
const status = ref<ClickStatus | null>(null);
const published = ref<SelectOption[]>([]);
const listFailed = ref(false);
const saving = ref(false);
const saved = computed(() => status.value?.choice ?? CLICK_CHOICE.auto);

const STATE_TEXT = {
  [CLICK_STATE.off]: 'Aucune carte utilisée.',
  [CLICK_STATE.missing]: 'Aucune carte reconnue. Si elle est branchée, vérifie son sens et qu\'elle est bien enfoncée.',
  [CLICK_STATE.waiting]: 'En attente du réseau pour chercher le pilote de la carte.',
  [CLICK_STATE.noRoom]: 'Pas assez de place dans la mémoire du module pour un pilote.',
  [CLICK_STATE.fetching]: 'Téléchargement du pilote...',
  [CLICK_STATE.running]: 'Carte en marche.',
} as const satisfies Record<ClickState, Message>;

const options = computed<SelectOption[]>(() => {
  const list: SelectOption[] = [
    { value: CLICK_CHOICE.auto, label: t('Automatique') }, ...published.value, { value: CLICK_CHOICE.none, label: t('Aucune') },
  ];
  /* Le choix enregistre reste visible meme si la liste n'a pas pu etre lue. */
  return list.some(o => o.value === saved.value) ? list : [{ value: saved.value, label: saved.value }, ...list];
});

/* Un choix pas encore enregistre n'est pas ecrase par la relecture. */
function apply(s: ClickStatus): void {
  if (choice.value === saved.value) choice.value = s.choice;
  status.value = s;
}
async function read(): Promise<void> {
  const s = await api.click().catch(() => null);
  if (s && !saving.value) apply(s);
}
async function readList(): Promise<void> {
  listFailed.value = false;
  try { published.value = (await api.clickCatalog()).clicks.map(c => ({ value: c.id, label: c.name })); }
  catch { listFailed.value = true; }
}
async function save(): Promise<void> {
  saving.value = true;
  try { status.value = await api.chooseClick(String(choice.value)); toast(t('Enregistré')); }
  catch (e) { toast(t('Échec sauvegarde : {0}', failureText(e))); }
  finally { saving.value = false; }
}
let timer: ReturnType<typeof setInterval> | undefined;
onMounted(() => { read(); readList(); timer = setInterval(() => { if (!document.hidden) read(); }, REFRESH_MS); });
onUnmounted(() => clearInterval(timer));
</script>

<template>
  <OpCard :title="t('Carte sur le mikroBUS')" :sub="t('Une carte Click de MikroElektronika. Ses mesures arrivent aussi dans Home Assistant.')">
    <div class="form">
      <OpField :label="t('Carte')" control="click-select" :hint="t('Automatique : le module reconnaît la carte et télécharge son pilote.')">
        <OpSelect id="click-select" v-model="choice" :options="options" />
      </OpField>
      <OpStatline v-if="listFailed" :tone="TONE.warning">{{ t('La liste des cartes n\'a pas pu être lue.') }}
        <OpButton small @click="readList">{{ t('Réessayer') }}</OpButton></OpStatline>
      <template v-if="status">
        <OpStatline v-if="status.state === CLICK_STATE.running" :tone="TONE.ok"><b>{{ status.name }}</b>
          <span v-for="v in status.values" :key="v.label" class="value">{{ i18n.lang === LANG.fr ? v.label : v.label_en }} : {{ v.value }} {{ v.unit }}</span></OpStatline>
        <OpStatline v-else>{{ t(STATE_TEXT[status.state]) }}</OpStatline>
      </template>
      <div class="row end">
        <OpButton :variant="BUTTON.primary" :disabled="saving || choice === saved" @click="save">{{ t('Enregistrer') }}</OpButton>
      </div>
    </div>
  </OpCard>
</template>

<style scoped>
.form{display:grid;gap:14px}
.value{margin-left:12px;white-space:nowrap}
</style>
