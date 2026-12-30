<script setup lang="ts">
// Systeme › Bus Micronova › Collecte de donnees, pour un poele non documente (discussion #64) : la lecture seule du
// module, puis les trois balayages en lecture seule (RAM, EEPROM banque 0, banque 1) d'un meme moment sous une
// etiquette (« eteint », « en marche »). Le module garde COLLECT_MAX collectes ; le paquet a telecharger ne porte que
// des valeurs de registres. La comparaison de deux collectes liste les registres qui changent entre elles.
import { computed, onBeforeUnmount, onMounted, ref, watch } from 'vue';
import api, { COLLECT_PACKAGE_URL } from '../../api/index';
import type { CollectPackage, CollectStatus, CollectSummary } from '../../api/types';
import { useConfig } from '../../config';
import { failureText, refresh, state } from '../../store';
import { locale, t, type Message } from '../../i18n/index';
import { ask } from '#isno-ui/ask';
import {
  BUTTON, COLLECT_ERROR, COLLECT_SPACE, HTTP_CONFLICT, HTTP_INSUFFICIENT_STORAGE, READ_ONLY_MODE,
  type CollectError, type CollectSpace, type ReadOnlyMode,
} from '../../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpChip from '#isno-ui/components/OpChip.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpProgress from '#isno-ui/components/OpProgress.vue';
import OpSelect, { type SelectOption } from '#isno-ui/components/OpSelect.vue';
import OpTable, { type Column } from '#isno-ui/components/OpTable.vue';

const FOLLOW_MS = 2000;            // relecture de l'avancement pendant une collecte
const LABEL_MAX_BYTES = 31;        // COLLECT_LABEL_MAX - 1 (collect.h)
const DIFF_TABLE_HEIGHT = '360px';

/* --- Lecture seule --- */
const { config } = useConfig(() => {});
const MODE_LABEL: Record<ReadOnlyMode, Message> = {
  [READ_ONLY_MODE.auto]: 'Automatique : active tant qu\'aucun type de poêle n\'est choisi',
  [READ_ONLY_MODE.on]: 'Activée',
  [READ_ONLY_MODE.off]: 'Coupée',
};
const modeOptions = computed<SelectOption[]>(() => Object.values(READ_ONLY_MODE).map(v => ({ value: v, label: t(MODE_LABEL[v]) })));
const mode = ref<string | number>(READ_ONLY_MODE.auto);
const modeDirty = ref(false);
watch(() => config.value?.read_only_mode, v => { if (v !== undefined && !modeDirty.value) mode.value = v; }, { immediate: true });
const supported = computed(() => config.value?.read_only_mode !== undefined);
const readOnly = computed(() => state.status?.stove.read_only === true);
const modeResult = ref('');
const savingMode = ref(false);
function isMode(v: unknown): v is ReadOnlyMode { return Object.values<unknown>(READ_ONLY_MODE).includes(v); }
async function saveMode(): Promise<void> {
  const v = mode.value;
  if (!isMode(v)) return;
  savingMode.value = true;
  try {
    await api.saveConfig({ read_only_mode: v });
    modeDirty.value = false;
    modeResult.value = t('✓ Enregistré');
    refresh();
  } catch (e) { modeResult.value = `✗ ${failureText(e)}`; }
  finally { savingMode.value = false; }
}

/* --- Collectes --- */
const collect = ref<CollectStatus | null>(null);
const loadError = ref('');
let timer: ReturnType<typeof setTimeout> | undefined;
/* Faux une fois la section quittee : une reponse encore en route ne relance pas le suivi. */
let alive = true;
async function read(): Promise<void> {
  clearTimeout(timer);
  try {
    collect.value = await api.collect();
    loadError.value = '';
  } catch (e) { loadError.value = t('La liste des collectes n\'a pas pu être lue ({0}).', failureText(e)); }
  if (alive && collect.value?.running) timer = setTimeout(read, FOLLOW_MS);
}
onMounted(read);
onBeforeUnmount(() => { alive = false; clearTimeout(timer); });

const running = computed(() => !!collect.value?.running);
const kept = computed(() => collect.value?.collections ?? []);
const full = computed(() => !!collect.value && kept.value.length >= collect.value.max);

const SPACE_LABEL: Record<CollectSpace, Message> = {
  [COLLECT_SPACE.ram]: 'RAM', [COLLECT_SPACE.eeprom]: 'EEPROM', [COLLECT_SPACE.eepromBank1]: 'EEPROM banque 1',
};
const spaceText = (s: CollectSpace | undefined): string => (s && Object.hasOwn(SPACE_LABEL, s) ? t(SPACE_LABEL[s]) : '?');
/* L'avancement des trois balayages, d'un bout a l'autre. */
const progress = computed(() => {
  const c = collect.value;
  if (!c?.running || c.space_index === undefined) return null;
  return Math.min(1, (c.space_index * c.addresses + (c.done ?? 0)) / (c.spaces * c.addresses));
});
const progressText = computed(() => {
  const c = collect.value;
  if (!c?.running) return '';
  return t('{0} : {1} / {2} adresses ({3} sur {4})', spaceText(c.space), c.done ?? 0, c.addresses, (c.space_index ?? 0) + 1, c.spaces);
});
const ERROR_TEXT: Record<Exclude<CollectError, ''>, Message> = {
  [COLLECT_ERROR.busy]: 'Un autre balayage occupait le bus : collecte arrêtée.',
  [COLLECT_ERROR.stoveSilent]: 'Le poêle n\'a répondu à aucune adresse : vérifie le branchement et les DIP. Rien n\'a été gardé.',
  [COLLECT_ERROR.saveFailed]: 'La collecte n\'a pas pu être enregistrée dans le module.',
};
const lastError = computed(() => {
  const e = collect.value?.error;
  return e && Object.hasOwn(ERROR_TEXT, e) ? t(ERROR_TEXT[e as Exclude<CollectError, ''>]) : '';
});

/* L'etiquette : choisie dans les suggestions ou ecrite. Le module refuse au-dela de 31 octets. */
const SUGGESTIONS: Message[] = ['Poêle éteint', 'Poêle en marche', 'Allumage', 'Nettoyage final'];
const label = ref('');
const labelBytes = computed(() => new TextEncoder().encode(label.value).length);
const labelValid = computed(() => label.value.trim().length > 0 && labelBytes.value <= LABEL_MAX_BYTES);
const startResult = ref('');
const starting = ref(false);
async function start(): Promise<void> {
  if (!labelValid.value || running.value || full.value) return;
  starting.value = true;
  startResult.value = '';
  try {
    await api.startCollect(label.value.trim(), Math.floor(Date.now() / 1000));
    label.value = '';
  } catch (e) {
    startResult.value = e === HTTP_CONFLICT ? `✗ ${t('Une collecte ou un balayage est déjà en cours.')}`
      : e === HTTP_INSUFFICIENT_STORAGE ? `✗ ${t('Le module garde déjà {0} collectes : télécharge-les, puis efface-en une.', collect.value?.max ?? '')}`
      : `✗ ${failureText(e)}`;
  } finally { starting.value = false; }
  await read();
}

async function remove(c: CollectSummary): Promise<void> {
  if (!await ask(t('Effacer la collecte'), t('Effacer « {0} » du module ? Pense à télécharger le paquet avant.', c.label), t('Effacer'), true)) return;
  try { await api.deleteCollect(c.id); } catch (e) { startResult.value = `✗ ${failureText(e)}`; }
  await read();
}

const when = (c: CollectSummary): string => (c.started_unix > 0 ? new Date(c.started_unix * 1000).toLocaleString(locale()) : t('heure inconnue'));
const answered = (c: CollectSummary): string => c.spaces.map(s => `${spaceText(s.space)} ${s.ok}/${s.ok + s.no_reply + s.bad_checksum + s.not_read}`).join(' · ');

/* --- Comparaison de deux collectes : les registres qui ont change, lus des deux cotes. --- */
const pkg = ref<CollectPackage | null>(null);
const compareA = ref<string | number>('');
const compareB = ref<string | number>('');
/* Les deux collectes choisies, dans le paquet relu ; null si l'une n'y est pas (arrivee apres la lecture) :
   la page ne compare alors rien, plutot que de dire « aucune difference » sur des valeurs jamais lues. */
const pair = computed(() => {
  const p = pkg.value;
  const a = p?.collections.find(c => c.id === Number(compareA.value));
  const b = p?.collections.find(c => c.id === Number(compareB.value));
  return a && b ? { a, b } : null;
});
const compared = computed(() => pair.value !== null);
/* Une collecte ajoutee ou effacee : le paquet relu ne vaut plus. */
watch(() => kept.value.map(c => c.id).join(','), () => { pkg.value = null; });
const compareOptions = computed<SelectOption[]>(() => kept.value.map(c => ({ value: c.id, label: c.label })));
watch(kept, list => {
  const ids = list.map(c => c.id);
  if (!ids.includes(Number(compareA.value))) compareA.value = ids[0] ?? '';
  /* B differente de A des que deux collectes existent (avec une seule, B la reprenait et y restait). */
  const b = Number(compareB.value);
  if (!ids.includes(b) || (b === Number(compareA.value) && ids.length > 1))
    compareB.value = ids.find(i => i !== Number(compareA.value)) ?? ids[0] ?? '';
}, { immediate: true });
const compareError = ref('');
async function loadPackage(): Promise<void> {
  try { pkg.value = await api.collectPackage(); compareError.value = ''; } catch (e) { compareError.value = `✗ ${failureText(e)}`; }
}
interface DiffRow { key: string; space: string; addr: string; a: string; b: string }
const hex = (n: number, w: number): string => `0x${n.toString(16).toUpperCase().padStart(w, '0')}`;
const diff = computed<DiffRow[]>(() => {
  if (!pair.value) return [];
  const { a, b } = pair.value;
  if (a.id === b.id) return [];
  const rows: DiffRow[] = [];
  for (const sa of a.spaces) {
    const sb = b.spaces.find(s => s.space === sa.space);
    if (!sb?.values || !sa.values) continue;
    sa.values.forEach((va, addr) => {
      const vb = sb.values?.[addr];
      if (va == null || vb == null || va === vb) return;
      rows.push({ key: `${sa.space}-${addr}`, space: spaceText(sa.space), addr: hex(addr, 2), a: `${va} (${hex(va, 2)})`, b: `${vb} (${hex(vb, 2)})` });
    });
  }
  return rows;
});
const diffColumns = computed<Column[]>(() => {
  const name = (id: string | number): string => kept.value.find(c => c.id === Number(id))?.label ?? '';
  return [
    { key: 'space', label: t('Espace') }, { key: 'addr', label: t('Adresse'), mono: true },
    { key: 'a', label: name(compareA.value), mono: true, right: true }, { key: 'b', label: name(compareB.value), mono: true, right: true },
  ];
});
</script>

<template>
  <OpCard v-if="supported" :title="t('Lecture seule')"
          :sub="t('Pour un poêle non documenté : le module ne fait que lire, aucune commande, consigne ou programme ne part vers le poêle. Elle vaut avec tout type de poêle.')">
    <div class="form">
      <OpField :label="t('Lecture seule')" control="read-only-mode">
        <OpSelect id="read-only-mode" v-model="mode" :options="modeOptions" @update:model-value="modeDirty = true" />
      </OpField>
      <div class="row">
        <OpButton :variant="BUTTON.primary" :disabled="!config || savingMode" @click="saveMode">{{ t('Enregistrer') }}</OpButton>
        <span class="hint" role="status">{{ modeResult }}</span>
      </div>
      <p class="hint" :class="{ on: readOnly }">{{ readOnly ? t('En vigueur : le module n\'écrit rien dans le poêle.') : t('Pas en vigueur : les commandes écrivent dans le poêle.') }}</p>
    </div>
  </OpCard>

  <OpCard :title="t('Collecte de données')"
          :sub="t('Les trois mémoires du poêle lues en entier (RAM, EEPROM, EEPROM banque 1), en lecture seule, environ 7 minutes. Fais-en une poêle éteint et une en marche, avec une photo de l\'afficheur à chaque fois, puis envoie le paquet. Il ne contient que les valeurs des registres : ni journal, ni Wi-Fi, ni adresse du module.')">
    <div class="form">
      <OpField :label="t('Étiquette')" control="collect-label" :hint="t('{0} / {1} octets', labelBytes, LABEL_MAX_BYTES)">
        <input id="collect-label" v-model="label" class="op-input" type="text" :disabled="running" @keydown.enter="start">
      </OpField>
      <div class="chips">
        <OpChip v-for="s in SUGGESTIONS" :key="s" :disabled="running" @click="label = t(s)">{{ t(s) }}</OpChip>
      </div>
      <div class="row">
        <OpButton :variant="BUTTON.primary" :disabled="!labelValid || running || full || starting" @click="start">{{ t('Lancer la collecte') }}</OpButton>
        <span class="hint" role="status">{{ startResult }}</span>
      </div>
      <p v-if="full && !running" class="hint warn">{{ t('Le module garde déjà {0} collectes : télécharge-les, puis efface-en une.', collect?.max ?? '') }}</p>
      <div v-if="running" class="progress">
        <p class="hint">{{ t('Collecte « {0} » en cours : ne débranche pas le module.', collect?.label ?? '') }}</p>
        <OpProgress :value="progress" :label="t('Collecte de données')" />
        <p class="hint">{{ progressText }}</p>
      </div>
      <p v-if="lastError && !running" class="hint warn" role="alert">{{ lastError }}</p>
      <p v-if="loadError" class="hint warn" role="alert">{{ loadError }}</p>

      <ul v-if="kept.length" class="list">
        <li v-for="c in kept" :key="c.id">
          <div><b>{{ c.label }}</b> <span class="hint">{{ when(c) }}</span></div>
          <div class="hint">{{ answered(c) }}</div>
          <OpButton small :variant="BUTTON.ghost" :disabled="running" @click="remove(c)">{{ t('Effacer') }}</OpButton>
        </li>
      </ul>
      <p v-else-if="collect" class="hint">{{ t('Aucune collecte gardée.') }}</p>
      <div class="row">
        <OpButton :href="COLLECT_PACKAGE_URL" download :disabled="!kept.length || running">{{ t('Télécharger le paquet') }}</OpButton>
        <span class="hint">{{ t('{0} sur {1}', kept.length, collect?.max ?? '-') }}</span>
      </div>
    </div>
  </OpCard>

  <OpCard v-if="kept.length >= 2" :title="t('Comparer deux collectes')"
          :sub="t('Les registres dont la valeur change entre deux collectes, lus des deux côtés : poêle éteint contre en marche, c\'est ce qui aide le plus à trouver les adresses.')">
    <div class="form">
      <div class="pair">
        <OpField :label="t('Collecte A')" control="compare-a"><OpSelect id="compare-a" v-model="compareA" :options="compareOptions" /></OpField>
        <OpField :label="t('Collecte B')" control="compare-b"><OpSelect id="compare-b" v-model="compareB" :options="compareOptions" /></OpField>
      </div>
      <div class="row">
        <OpButton :disabled="running" @click="loadPackage">{{ compared ? t('Relire') : t('Comparer') }}</OpButton>
        <span class="hint" role="status">{{ compareError || (compared ? t('{0} registres différents', diff.length) : '') }}</span>
      </div>
      <OpTable v-if="compared" :columns="diffColumns" :rows="diff" :row-key="r => r.key" :height="DIFF_TABLE_HEIGHT"
               :empty="Number(compareA) === Number(compareB) ? t('Choisis deux collectes différentes.') : t('Aucun registre ne change entre ces deux collectes.')" />
    </div>
  </OpCard>
</template>

<style scoped>
.form{display:grid;gap:14px}
.row{display:flex;flex-wrap:wrap;align-items:center;gap:10px}
.chips{display:flex;flex-wrap:wrap;gap:8px}
.pair{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:12px}
.progress{display:grid;gap:8px}
.list{list-style:none;margin:0;padding:0;display:grid;gap:10px}
.list li{display:grid;grid-template-columns:1fr auto;gap:4px 12px;align-items:center;padding:10px 12px;border:1px solid var(--border);border-radius:var(--radius-sm);background:var(--surface-2)}
.list li > div:nth-child(2){grid-column:1}
.list li > :last-child{grid-row:1 / span 2;grid-column:2}
.warn{color:var(--warning)}
.on{color:var(--warning);font-weight:600}
</style>
