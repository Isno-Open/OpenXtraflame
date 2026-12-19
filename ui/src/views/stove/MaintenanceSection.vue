<script setup lang="ts">
// Poele › Maintenance : l'auto-diagnostic de la combustion, les registres propres au type de poele, les compteurs
// d'entretien, la table des parametres techniciens Pr01-Pr30 (seulement pour un type ou elle est verifiee ; lue en
// direct, modifiable si le firmware l'accepte, hors zone danger), l'instantane de l'EEPROM, l'historique des alarmes et
// le retour a la version precedente du firmware. Les ecritures et
// remises a zero se confirment dans la page (ask, isno-ui).
//
// Le diagnostic, les registres et les compteurs suivent le statut du module (relu toutes les 5 s par le store) ; la
// table Pr et l'historique se relisent a l'ouverture et sur demande, sans toucher a une saisie en cours.
import { computed, onMounted, ref } from 'vue';
import api from '../../api/index';
import type { AlarmEvent, OkReply, TechParam } from '../../api/types';
import { failureText, refresh, state, toast } from '../../store';
import { rollbackFirmware } from '../../ota-actions';
import { locale, t, type Message } from '../../i18n/index';
import { BUTTON, SAFETY, SEVERITY, STOVE_STATE, TONE, type Safety, type Severity, type Tone } from '../../domain';
import {
  PR_TABLE, RAW_MAX, RAW_MIN, allClearText, byAddress, deviation, diagnose, editable, scaled,
  type Diagnosis, type TechParamDef,
} from '../../maintenance';
import { alarmText, registerRows, stoveAlarmLog, withUnit } from '../../model';
import { ask } from '#isno-ui/ask';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';
import OpBadge from '#isno-ui/components/OpBadge.vue';
import OpTable, { type Column } from '#isno-ui/components/OpTable.vue';
import MetricTile from '../../components/domain/MetricTile.vue';
import MetricGrid from '../../components/domain/MetricGrid.vue';

const RELOAD_AFTER_WRITE_MS = 3000;   // l'ecriture passe par la file du bus : relue au cycle suivant
const stove = computed(() => state.status?.stove ?? null);
const model = computed(() => stove.value?.model);
const params = ref<TechParam[]>([]);
const prTable = ref(true);                        // la table Pr01-Pr30 vaut pour le type en service
const prWrite = ref(false);                       // le firmware accepte l'ecriture d'un parametre
const techRead = ref(false);                      // /api/params/tech lu au moins une fois
const alarms = ref<AlarmEvent[] | null>(null);   // null : pas encore lu (ou lecture en echec)
const loadError = ref('');
const resetResult = ref('');
const snapshotResult = ref('');

async function load(): Promise<void> {
  try {
    const [tech, history] = await Promise.all([api.techParams(), api.alarmHistory(), refresh()]);
    params.value = tech.params;
    prTable.value = tech.pr_table;
    prWrite.value = tech.pr_write;
    techRead.value = true;
    alarms.value = history;
    loadError.value = '';
  } catch (e) { loadError.value = failureText(e); }
}
onMounted(load);

const TONE_OF: Record<Severity, Tone> = { [SEVERITY.critical]: TONE.danger, [SEVERITY.warning]: TONE.warning, [SEVERITY.info]: TONE.accent };
const SAFETY_TONE: Record<Safety, Tone> = { [SAFETY.safe]: TONE.ok, [SAFETY.combustion]: TONE.warning, [SAFETY.danger]: TONE.danger };
const SAFETY_LABEL: Record<Safety, string> = { [SAFETY.safe]: 'SAFE', [SAFETY.combustion]: 'COMBUSTION', [SAFETY.danger]: 'DANGER' };
/* Le diagnostic attend la table Pr : sans elle, il conseillerait des reglages qui ne valent pas pour le type. */
const diagnoses = computed<Diagnosis[]>(() => (stove.value && techRead.value ? diagnose(stove.value, params.value, prTable.value) : []));
const registers = computed(() => (stove.value && model.value ? registerRows(stove.value, model.value) : []));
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
    current: value == null ? '-' : withUnit(scaled(value, def), def.unit), factory: withUnit(scaled(def.factory, def), def.unit),
    deviation: dev.text, tone: dev.tone, editable: editable(value, def, prWrite.value), raw: value,
  };
}));
const registerColumns = computed<Column[]>(() => [{ key: 'label', label: t('Registre') }, { key: 'value', label: t('Valeur'), right: true, mono: true }]);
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
const alarmRows = computed(() => (alarms.value ?? []).slice().reverse().map(e => ({
  start: when(e.ts_start), end: when(e.ts_end),
  duration: e.ts_start && e.ts_end && e.ts_end > e.ts_start ? `${Math.round((e.ts_end - e.ts_start) / SECONDS_PER_MINUTE)} min` : '-',
  code: `0x${e.code.toString(16).padStart(2, '0')}`, type: alarmText(e.code, model.value),
})));

/* L'historique garde par le poele lui-meme (5 lignes, la plus recente d'abord) : absent tant qu'il n'est pas lu, et
   pour un type qui ne l'a pas. */
const stoveLogColumns = computed<Column[]>(() => [
  { key: 'date', label: t('Date') }, { key: 'code', label: t('Code'), mono: true }, { key: 'type', label: t('Type') },
]);
const hhmm = (h: number, m: number): string => `${String(h).padStart(2, '0')}:${String(m).padStart(2, '0')}`;
const stoveLogRows = computed(() => stoveAlarmLog(model.value)?.map((e, i) => ({
  key: i,
  date: e.month !== null && e.year !== null
    ? new Date(e.year, e.month - 1, e.day, e.hour, e.minute).toLocaleString(locale(), { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit' })
    : t('le {0} à {1}', e.day, hhmm(e.hour, e.minute)),
  code: `0x${e.code.toString(16).padStart(2, '0')}`, type: alarmText(e.code, model.value),
})) ?? null);
</script>

<template>
  <div class="grid">
    <OpCard :title="t('Auto-diagnostic combustion')" :sub="t('Analyse basée sur les métriques live du poêle. Recommandations data-driven.')">
      <div class="list">
        <!-- Le bouton « Rafraîchir valeurs » est dans une carte qui n'existe qu'une fois les parametres lus : sans lui,
             un premier chargement en echec ne se relancerait qu'en quittant l'onglet. -->
        <OpStatline v-if="loadError" :tone="TONE.danger">{{ t('Erreur chargement : {0}', loadError) }}
          <OpButton small @click="load">{{ t('Réessayer') }}</OpButton></OpStatline>
        <OpStatline v-else-if="!stove || !techRead" :tone="TONE.neutral">{{ t('Chargement...') }}</OpStatline>
        <OpStatline v-else-if="!diagnoses.length" :tone="TONE.ok">{{ allClearText(prTable) }}</OpStatline>
        <!-- En alarme (etat 8), le poele ignore souvent l'acquittement du bus (Terry Plus) : il se fait sur son ecran. -->
        <OpStatline v-if="stove?.state === STOVE_STATE.alarm" :tone="TONE.warning">{{ t('Alarme : à acquitter sur l\'écran du poêle, après avoir contrôlé le brasier.') }}</OpStatline>
        <OpStatline v-for="d in diagnoses" :key="d.title" :tone="TONE_OF[d.severity]">
          <b>{{ t(d.title) }}</b><br>{{ detailText(d) }}<br><b>{{ t('Conseil :') }}</b> {{ t(d.advice) }}
        </OpStatline>
      </div>
    </OpCard>

    <OpCard :title="t('Registres du modèle')" :sub="t('Valeurs lues dans les registres propres au type choisi ({0}). « brut » = valeur du registre, échelle non confirmée.', model?.type_name ?? '-')">
      <OpTable :columns="registerColumns" :rows="registers" :row-key="r => r.key" :empty="model ? t('Aucun registre propre pour ce type.') : t('Chargement...')" />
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

    <!-- Seulement pour un type dont la table Pr01-Pr30 est verifiee : ailleurs ces adresses portent d'autres reglages,
         et des octets bruts sous des noms qui ne valent pas pour le poele egareraient. -->
    <OpCard v-if="techRead && prTable" :title="t('Paramètres techniciens (UT04)')"
            :sub="t('Table Pr01-Pr30 lue en direct depuis le poêle (=EEPROM 0x40-0x7C via protocole Micronova). Comparaison à la valeur factory de la carte I023 aria (=carte Teodora Evo I_VENT).')">
      <div class="list">
        <OpStatline :tone="TONE.warning">{{ t('La modification via l\'écran nécessite d\'entrer le menu tech : code {0} (Extraflame) ou {1} (Micronova natif).', 'A0', 'A9') }}</OpStatline>
        <div class="row">
          <OpButton :variant="BUTTON.ghost" @click="load">{{ t('Rafraîchir valeurs') }}</OpButton>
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

    <OpCard :title="t('Snapshot EEPROM')" :sub="t('Toute l\'EEPROM du poêle dans un fichier, en lecture seule : pour un diagnostic, ou pour comparer avant et après un réglage.')">
      <div class="row">
        <OpButton @click="snapshot">{{ t('Snapshot EEPROM complet') }}</OpButton>
        <span class="hint" role="status">{{ snapshotResult }}</span>
      </div>
    </OpCard>

    <OpCard v-if="stoveLogRows" :title="t('Historique du poêle')"
            :sub="t('Les 5 dernières alarmes gardées par le poêle lui-même, relues à chaque alarme. Le poêle ne garde que le jour et l\'heure : le mois est déduit de son horloge.')">
      <OpTable :columns="stoveLogColumns" :rows="stoveLogRows" :row-key="r => r.key" :empty="t('Aucune alarme gardée par le poêle')" />
    </OpCard>

    <!-- Le bouton de la carte : sans table Pr, la carte UT04 (et son « Rafraîchir valeurs ») n'existe pas, et la
         relecture toutes les 5 s ne lit que /status.json. Il relit tout, historique compris. -->
    <OpCard :title="t('Historique alarmes')" :sub="t('20 dernières alarmes avec durée. Persisté en NVS.')">
      <template #actions><OpButton small :variant="BUTTON.ghost" @click="load">{{ t('Rafraîchir') }}</OpButton></template>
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
