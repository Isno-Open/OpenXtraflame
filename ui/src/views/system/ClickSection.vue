<script setup lang="ts">
// Systeme › Carte Click : la carte branchee sur le mikroBUS. Une seule place, donc un seul choix : la reconnaissance
// automatique, une Click publiee, ou rien. Le pilote se telecharge tout seul (click.c, OpenIsnoClick). Le nom d'une
// mesure vient de la declaration de la Click, en francais et en anglais : l'italien lit l'anglais.
import { computed, onMounted, onUnmounted, ref } from 'vue';
import api from '../../api/index';
import type { ClickStatus, ClickValue } from '../../api/types';
import { failureText, toast } from '../../store';
import { i18n, t, type Message } from '../../i18n/index';
import { BUTTON, CLICK_CHOICE, CLICK_KIND, CLICK_ORDER, CLICK_STATE, LANG, TONE, type ClickState } from '../../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpSelect, { type SelectOption } from '#isno-ui/components/OpSelect.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpSwitch from '#isno-ui/components/OpSwitch.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';

const REFRESH_MS = 5000;
const ORDER_SETTLE_MS = 400;
/* Une lumiere donne sa luminosite sans unite ; un reglage d'ecran, la sienne (min, %). */
const unitOf = (v: ClickValue): string => v.unit || '%';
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
/* Ce qui se lit, et ce qui se commande (relais, lumiere, niveau). */
const readings = computed(() => (status.value?.values ?? []).filter(v => !v.order));
const controls = computed(() => (status.value?.values ?? []).filter(v => v.order));
const ordering = ref(false);
const levelOf = (e: Event): string => (e.target instanceof HTMLInputElement ? e.target.value : '0');
async function order(v: ClickValue, value: string): Promise<void> {
  if (!v.order) return;
  ordering.value = true;
  try { status.value = await api.orderClick(v.order, value); } catch { toast(t('Ordre refusé')); }
  /* L'ordre s'execute dans la tache de la carte : l'etat relu est celui qu'elle annonce, pas celui qu'on espere. */
  await new Promise(resolve => setTimeout(resolve, ORDER_SETTLE_MS));
  ordering.value = false;
  await read();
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
      <OpField :label="t('Carte')" control="click-select" :hint="t('Automatique : le module reconnaît un capteur et télécharge son pilote. Un écran, un relais ou une lumière se choisit ici.')">
        <OpSelect id="click-select" v-model="choice" :options="options" />
      </OpField>
      <OpStatline v-if="listFailed" :tone="TONE.warning">{{ t('La liste des cartes n\'a pas pu être lue.') }}
        <OpButton small @click="readList">{{ t('Réessayer') }}</OpButton></OpStatline>
      <template v-if="status">
        <OpStatline v-if="status.state === CLICK_STATE.running" :tone="TONE.ok"><b>{{ status.name }}</b>
          <span v-for="v in readings" :key="v.label" class="value">{{ i18n.lang === LANG.fr ? v.label : v.label_en }} : {{ v.value }} {{ v.unit }}</span></OpStatline>
        <template v-if="status.state === CLICK_STATE.running">
          <div v-for="v in controls" :key="v.order" class="control">
            <OpSwitch v-if="v.kind === CLICK_KIND.switch" :model-value="v.value === CLICK_ORDER.on" :disabled="ordering" @update:model-value="on => order(v, on ? CLICK_ORDER.on : CLICK_ORDER.off)">{{ i18n.lang === LANG.fr ? v.label : v.label_en }}</OpSwitch>
            <label v-else class="level"><span>{{ i18n.lang === LANG.fr ? v.label : v.label_en }} : {{ v.value }} {{ unitOf(v) }}</span>
              <input type="range" min="0" max="100" step="1" :value="Number(v.value) || 0" :disabled="ordering" @change="e => order(v, levelOf(e))"></label>
          </div>
        </template>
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
.level{display:grid;gap:4px;font-size:.9rem}
.level input{width:100%;accent-color:var(--accent)}
</style>
