<script setup lang="ts">
// Poele › Maintenance : l'auto-diagnostic de la combustion, les compteurs d'entretien, la table des parametres
// techniciens Pr01-Pr30 (lue en direct, modifiable hors zone danger), l'historique des alarmes et le retour a la
// version precedente du firmware. Les ecritures et remises a zero se confirment dans la page (ask, isno-ui).
import { computed, onMounted, ref } from 'vue';
import api from '../../api/index';
import type { AlarmEvent, OkReply, StoveStatus, TechParam } from '../../api/types';
import { failureText, toast } from '../../store';
import { rollbackFirmware } from '../../ota-actions';
import { locale, t, type Message } from '../../i18n/index';
import { BUTTON, SAFETY, SEVERITY, TONE, type Safety, type Severity, type Tone } from '../../domain';
import {
  PR_TABLE, RAW_MAX, RAW_MIN, alarmLabel, byAddress, deviation, diagnose, editable, scaled, type Diagnosis, type TechParamDef,
} from '../../maintenance';
import { ask } from '#isno-ui/ask';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';
import OpBadge from '#isno-ui/components/OpBadge.vue';
import OpTable, { type Column } from '#isno-ui/components/OpTable.vue';
import MetricTile from '../../components/domain/MetricTile.vue';
import MetricGrid from '../../components/domain/MetricGrid.vue';

const RELOAD_AFTER_WRITE_MS = 3000;   // l'ecriture passe par la file du bus : relue au cycle suivant
const stove = ref<StoveStatus | null>(null);
const params = ref<TechParam[]>([]);
const alarms = ref<AlarmEvent[] | null>(null);   // null : pas encore lu (ou lecture en echec)
const loadError = ref('');
const resetResult = ref('');
const snapshotResult = ref('');

async function load(): Promise<void> {
  try {
    const [status, tech, history] = await Promise.all([api.status(), api.techParams(), api.alarmHistory()]);
    stove.value = status.stove;
    params.value = tech.params;
    alarms.value = history;
    loadError.value = '';
  } catch (e) { loadError.value = failureText(e); }
}
onMounted(load);

const TONE_OF: Record<Severity, Tone> = { [SEVERITY.critical]: TONE.danger, [SEVERITY.warning]: TONE.warning, [SEVERITY.info]: TONE.accent };
const SAFETY_TONE: Record<Safety, Tone> = { [SAFETY.safe]: TONE.ok, [SAFETY.combustion]: TONE.warning, [SAFETY.danger]: TONE.danger };
const SAFETY_LABEL: Record<Safety, string> = { [SAFETY.safe]: 'SAFE', [SAFETY.combustion]: 'COMBUSTION', [SAFETY.danger]: 'DANGER' };
const diagnoses = computed<Diagnosis[]>(() => (stove.value ? diagnose(stove.value, params.value) : []));
const detailText = (d: Diagnosis): string => t(...d.detail);

/* Compteurs : remis a zero apres confirmation. */
async function resetCounter(title: Message, reset: () => Promise<OkReply>): Promise<void> {
  if (!await ask(t(title), t('Le compteur repart de zéro.'), t('Remettre à zéro'))) return;
  try {
    await reset();
    resetResult.value = t('Reset OK');
    load();
  } catch (e) { resetResult.value = `✗ ${failureText(e)}`; }
}

/* L'EEPROM entiere, telechargee en JSON. */
async function snapshot(): Promise<void> {
  try {
    const data = await api.eepromSnapshot();
    const url = URL.createObjectURL(new Blob([JSON.stringify(data, null, 2)], { type: 'application/json' }));
    const a = document.createElement('a');
    a.href = url; a.download = `eeprom-snapshot-${Date.now()}.json`;
    a.click(); URL.revokeObjectURL(url);
    snapshotResult.value = t('Snapshot téléchargé ({0} bytes)', data.count);
  } catch (e) { snapshotResult.value = `✗ ${failureText(e)}`; }
}

/* La table : une ligne par parametre, avec sa valeur lue, sa valeur factory et l'ecart. */
const raw = computed(() => byAddress(params.value));
const rows = computed(() => PR_TABLE.map(def => {
  const value = raw.value.get(def.addr), dev = deviation(value, def);
  return {
    def, pr: def.pr, addr: `0x${def.addr.toString(16).padStart(2, '0')}`, label: t(def.label),
    current: value == null ? '-' : `${scaled(value, def)} ${def.unit}`, factory: `${scaled(def.factory, def)} ${def.unit}`,
    deviation: dev.text, tone: dev.tone, editable: editable(value, def), raw: value,
  };
}));
type Row = (typeof rows.value)[number];
const columns = computed<Column[]>(() => [
  { key: 'pr', label: 'Pr', mono: true }, { key: 'addr', label: 'EEPROM', mono: true }, { key: 'label', label: t('Libellé') },
  { key: 'current', label: t('Actuel'), right: true, mono: true }, { key: 'factory', label: t('Factory'), right: true, mono: true },
  { key: 'deviation', label: t('Écart'), right: true, mono: true }, { key: 'safety', label: t('Zone') },
]);

/* Modifier un parametre : la valeur brute (0-255), puis une confirmation qui dit ce que la zone touche. */
const editing = ref<{ def: TechParamDef; value: number | '' } | null>(null);
const startEdit = (row: Row): void => { editing.value = { def: row.def, value: row.def.factory }; };
async function write(): Promise<void> {
  const e = editing.value;
  if (!e) return;
  const v = e.value;
  if (typeof v !== 'number' || !Number.isInteger(v) || v < RAW_MIN || v > RAW_MAX) { toast(t('Valeur invalide ({0}-{1} requis)', RAW_MIN, RAW_MAX)); return; }
  const warning: Message[] = e.def.safety === SAFETY.combustion
    ? ['COMBUSTION : cette modif change le comportement combustion.', 'Vérifie la vitre + flamme pendant 30 min après application.']
    : ['Zone SAFE : ajustement modéré recommandé.'];
  const current = raw.value.get(e.def.addr);
  const text = [t('Actuel : {0}', current ?? '-'), t('Factory Micronova I023 aria : {0}', e.def.factory), ...warning.map(w => t(w))].join(' ');
  if (!await ask(t('Confirmer écriture Pr addr={0} valeur={1} ?', `0x${e.def.addr.toString(16)}`, v), text, t('Écrire'), e.def.safety === SAFETY.combustion)) return;
  try {
    const r = await api.writeTechParam(e.def.addr, v);
    if (r.ok) {
      editing.value = null;
      toast(t('Écriture queue. Valeur sera confirmée au prochain poll cycle.'));
      setTimeout(load, RELOAD_AFTER_WRITE_MS);
    } else toast(t('Écriture refusée : {0}', JSON.stringify(r)));
  } catch (err) { toast(t('Erreur : {0}', failureText(err))); }
}

/* L'historique, du plus recent au plus ancien. */
const alarmColumns = computed<Column[]>(() => [
  { key: 'start', label: t('Début') }, { key: 'end', label: t('Fin') }, { key: 'duration', label: t('Durée'), right: true },
  { key: 'code', label: t('Code'), mono: true }, { key: 'type', label: t('Type') },
]);
const SECONDS_PER_MINUTE = 60;
const when = (ts: number): string => (ts ? new Date(ts * 1000).toLocaleString(locale(), { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit' }) : '-');
const alarmRows = computed(() => (alarms.value ?? []).slice().reverse().map(e => {
  const label = alarmLabel(e);
  return {
    start: when(e.ts_start), end: when(e.ts_end),
    duration: e.ts_start && e.ts_end && e.ts_end > e.ts_start ? `${Math.round((e.ts_end - e.ts_start) / SECONDS_PER_MINUTE)} min` : '-',
    code: `0x${e.code.toString(16).padStart(2, '0')}`, type: label ? t(label) : t('code {0}', e.code),
  };
}));
</script>

<template>
  <div class="grid">
    <OpCard :title="t('Auto-diagnostic combustion')" :sub="t('Analyse basée sur les métriques live du poêle. Recommandations data-driven.')">
      <div class="list">
        <OpStatline v-if="loadError" :tone="TONE.danger">{{ t('Erreur chargement : {0}', loadError) }}</OpStatline>
        <OpStatline v-else-if="!stove" :tone="TONE.neutral">{{ t('Chargement...') }}</OpStatline>
        <OpStatline v-else-if="!diagnoses.length" :tone="TONE.ok">{{ t('Aucun problème détecté par le diagnostic auto. Consulte la table Pr01-Pr30 pour ajustements fins.') }}</OpStatline>
        <OpStatline v-for="d in diagnoses" :key="d.title" :tone="TONE_OF[d.severity]">
          <b>{{ t(d.title) }}</b><br>{{ detailText(d) }}<br><b>{{ t('Conseil :') }}</b> {{ t(d.advice) }}
        </OpStatline>
      </div>
    </OpCard>

    <OpCard :title="t('Compteurs maintenance')">
      <div class="list">
        <MetricGrid>
          <MetricTile :label="t('Heures depuis service')" :value="String(stove?.hours_since_service ?? '-')" unit="h" />
          <MetricTile :label="t('Heures avant service')" :value="String(stove?.hours_before_service ?? '-')" :unit="t('h restantes')" />
          <MetricTile :label="t('Démarrages depuis nettoyage')" :value="String(stove?.starts_since_cleaning ?? '-')" />
          <MetricTile :label="t('Démarrages avant nettoyage')" :value="String(stove?.starts_before_cleaning ?? '-')" />
        </MetricGrid>
        <div class="row">
          <OpButton @click="resetCounter('Reset compteur service', api.resetServiceCounter)">{{ t('Reset compteur service') }}</OpButton>
          <OpButton @click="resetCounter('Reset compteur nettoyage', api.resetCleaningCounter)">{{ t('Reset compteur nettoyage') }}</OpButton>
          <span class="hint" role="status">{{ resetResult }}</span>
        </div>
      </div>
    </OpCard>

    <OpCard :title="t('Paramètres techniciens (UT04)')"
            :sub="t('Table Pr01-Pr30 lue en direct depuis le poêle (=EEPROM 0x40-0x7C via protocole Micronova). Comparaison à la valeur factory de la carte I023 aria (=carte Teodora Evo I_VENT).')">
      <div class="list">
        <OpStatline :tone="TONE.warning">{{ t('La modification via l\'écran nécessite d\'entrer le menu tech : code {0} (Extraflame) ou {1} (Micronova natif).', 'A0', 'A9') }}</OpStatline>
        <div class="row">
          <OpButton @click="snapshot">{{ t('Snapshot EEPROM complet') }}</OpButton>
          <OpButton :variant="BUTTON.ghost" @click="load">{{ t('Rafraîchir valeurs') }}</OpButton>
          <span class="hint" role="status">{{ snapshotResult }}</span>
        </div>
        <OpTable :columns="columns" :rows="rows" :row-key="r => r.pr" :empty="t('Chargement...')">
          <template #cell-deviation="{ row }"><span :class="row.tone ? `tone-${row.tone}` : 'muted'">{{ row.deviation }}</span></template>
          <template #cell-safety="{ row }">
            <span class="safety">
              <OpBadge :tone="SAFETY_TONE[row.def.safety]">{{ SAFETY_LABEL[row.def.safety] }}</OpBadge>
              <OpButton v-if="row.editable" small :variant="BUTTON.ghost" :aria-label="t('Modifier {0}', row.pr)" @click="startEdit(row)">{{ t('Modifier') }}</OpButton>
            </span>
          </template>
        </OpTable>
        <div v-if="editing" class="editor">
          <label class="lbl" for="pr-value">{{ t('Modifier {0}', `${editing.def.pr} ${t(editing.def.label)}`) }}</label>
          <div class="row">
            <input id="pr-value" v-model.number="editing.value" class="op-input mono value" type="number" :min="RAW_MIN" :max="RAW_MAX" step="1">
            <span class="hint">{{ t('Nouvelle valeur ({0}-{1}), brute', RAW_MIN, RAW_MAX) }}</span>
            <OpButton :variant="BUTTON.primary" @click="write">{{ t('Écrire') }}</OpButton>
            <OpButton @click="editing = null">{{ t('Annuler') }}</OpButton>
          </div>
        </div>
      </div>
    </OpCard>

    <OpCard :title="t('Historique alarmes')" :sub="t('20 dernières alarmes avec durée. Persisté en NVS.')">
      <OpStatline v-if="!alarms" :tone="loadError ? TONE.danger : TONE.neutral">{{ loadError ? t('Erreur chargement : {0}', loadError) : t('Chargement...') }}</OpStatline>
      <OpTable v-else :columns="alarmColumns" :rows="alarmRows" :empty="t('Aucune alarme historisée')" />
    </OpCard>

    <OpCard :title="t('Recovery')" :sub="t('Rollback vers version firmware précédente (=slot OTA inactif). À utiliser si le firmware actuel pose problème.')">
      <div class="row"><OpButton :variant="BUTTON.danger" @click="rollbackFirmware">{{ t('Rollback firmware') }}</OpButton></div>
    </OpCard>
  </div>
</template>

<style scoped>
.list{display:grid;gap:12px}
.safety{display:inline-flex;gap:6px;align-items:center}
.muted{color:var(--muted)}
.tone-ok{color:var(--ok);font-weight:600}
.tone-warning{color:var(--warn);font-weight:600}
.tone-danger{color:var(--danger);font-weight:600}
.editor{display:grid;gap:8px;padding:12px;border:1px solid var(--accent-line);border-radius:var(--radius-sm)}
.lbl{font-weight:600;font-size:.9rem}
.value{width:7rem}
</style>
