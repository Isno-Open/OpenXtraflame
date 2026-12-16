<script setup lang="ts">
// Programmations : le chrono hebdomadaire du poele (4 programmes : actif, debut, fin, consigne, puissance quand le
// type en a une, jours), lu dans son
// EEPROM et ecrit par POST /api/chrono. Relu toutes les 10 s pour voir un changement fait ailleurs (Home Assistant,
// ecran du poele), sauf tant qu'une modification n'est pas enregistree. La consigne d'un programme a les bornes du
// type en service (chrono_temp_min / chrono_temp_max : l'eau sur chaudiere et hydros, pas la consigne ambiante).
import { onActivated, onDeactivated, onUnmounted, ref } from 'vue';
import api from '../api/index';
import type { ChronoProgram, ChronoProgramUpdate } from '../api/types';
import { failureText, state } from '../store';
import { firmwareText, t } from '../i18n/index';
import { BUTTON } from '../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpSwitch from '#isno-ui/components/OpSwitch.vue';
import OpChip from '#isno-ui/components/OpChip.vue';
import OpField from '#isno-ui/components/OpField.vue';

const REFRESH_MS = 10000;
const RELOAD_AFTER_SAVE_MS = 2000;
const programs = ref<ChronoProgram[] | null>(null);
const result = ref('');
/* Modifs pas encore enregistrees : la relecture automatique ne doit pas les ecraser. Remis a faux par le
   rechargement manuel (on abandonne les modifs) et des qu'un enregistrement reussit, sauf si une modif a ete faite
   pendant l'envoi (edits les compte). */
let dirty = false, edits = 0;
const edited = (): void => { dirty = true; edits++; };

async function load(): Promise<void> {
  if (dirty) return;
  const d = await api.chrono().catch(() => null);
  if (!d || dirty) return;   // une modif pendant la lecture
  programs.value = d.programs;
}
function reload(): void { dirty = false; load(); }

/* « OFF » a la place d'une heure, comme sur la telecommande (apres 23:50) : le firmware le rend et l'accepte
   tel quel (octet 144). Decocher OFF rend l'heure qu'avait le champ avant, ou 00:00. */
const OFF = 'OFF';
type TimeField = 'start' | 'stop';
const lastTime = new Map<string, string>();
function setTime(p: ChronoProgram, field: TimeField, value: string): void { p[field] = value; edited(); }
function toggleOff(p: ChronoProgram, field: TimeField, off: boolean): void {
  const key = `${p.id}-${field}`;
  if (off) { if (p[field] !== OFF) lastTime.set(key, p[field]); setTime(p, field, OFF); }
  else setTime(p, field, lastTime.get(key) ?? '00:00');
}

/* Les puissances proposees : les bornes du statut (power_min / power_max), 1 a 5 tant qu'il n'est pas arrive. */
function powerLevels(): number[] {
  const lo = state.status?.stove.power_min ?? 1, hi = state.status?.stove.power_max ?? 5;
  return Array.from({ length: Math.max(0, hi - lo + 1) }, (_, i) => lo + i);
}

async function save(): Promise<void> {
  if (!programs.value) return;
  const sent = edits;
  const payload: ChronoProgramUpdate[] = programs.value.map(p => ({
    id: p.id, enabled: p.enabled, start: p.start, stop: p.stop, temp_c: p.temp_c, power: p.power,
    days: p.days.map(d => d.enabled),
  }));
  result.value = t('Envoi...');
  try {
    const r = await api.saveChrono(payload);
    /* Une ecriture refusee par le module (file pleine, valeur hors bornes) : les modifs restent dans la page. */
    result.value = r.ok ? t('{0} écritures', r.writes)
      : r.failed ? t('{0} écritures non envoyées au poêle : enregistre à nouveau', r.failed) : t('erreur');
    if (r.ok) {
      if (edits === sent) dirty = false;
      setTimeout(load, RELOAD_AFTER_SAVE_MS);
    }
  } catch (e) { result.value = failureText(e); }
}

/* L'ecran reste monte hors de son onglet (KeepAlive dans App.vue) : la relecture ne tourne que quand il est
   affiche, et reprend a son retour, sans ecraser une modification pas encore enregistree. */
let timer: ReturnType<typeof setInterval> | undefined;
function stop(): void { clearInterval(timer); timer = undefined; }
onActivated(() => { load(); stop(); timer = setInterval(() => { if (!document.hidden) load(); }, REFRESH_MS); });
onDeactivated(stop);
onUnmounted(stop);
</script>

<template>
  <OpCard :title="t('Chrono programmateur hebdo')" :sub="t('Modifs sauvegardées écrivent dans EEPROM du poêle via {0}.', 'POST /api/chrono')">
    <div class="form">
      <p v-if="!programs" class="hint">{{ t('Chargement...') }}</p>
      <div v-for="p in programs ?? []" :key="p.id" class="program">
        <div class="row">
          <strong class="name">P{{ p.id }}</strong>
          <OpSwitch v-model="p.enabled" @update:model-value="edited">{{ t('Actif') }}</OpSwitch>
        </div>
        <div class="grid" :class="p.power === undefined ? 'three' : 'four'">
          <OpField :label="t('Début')" :control="`chrono-${p.id}-start`">
            <div class="time">
              <input :id="`chrono-${p.id}-start`" :value="p.start === OFF ? '' : p.start" :disabled="p.start === OFF" class="op-input" type="time"
                     @input="setTime(p, 'start', ($event.target as HTMLInputElement).value)">
              <label class="off"><input :id="`chrono-${p.id}-start-off`" type="checkbox" :checked="p.start === OFF"
                     @change="toggleOff(p, 'start', ($event.target as HTMLInputElement).checked)">OFF</label>
            </div>
          </OpField>
          <OpField :label="t('Fin')" :control="`chrono-${p.id}-stop`">
            <div class="time">
              <input :id="`chrono-${p.id}-stop`" :value="p.stop === OFF ? '' : p.stop" :disabled="p.stop === OFF" class="op-input" type="time"
                     @input="setTime(p, 'stop', ($event.target as HTMLInputElement).value)">
              <label class="off"><input :id="`chrono-${p.id}-stop-off`" type="checkbox" :checked="p.stop === OFF"
                     @change="toggleOff(p, 'stop', ($event.target as HTMLInputElement).checked)">OFF</label>
            </div>
          </OpField>
          <OpField :label="t('Consigne (°C)')" :control="`chrono-${p.id}-temp`">
            <input :id="`chrono-${p.id}-temp`" v-model.number="p.temp_c" class="op-input" type="number" step="1"
                   :min="state.status?.stove.chrono_temp_min" :max="state.status?.stove.chrono_temp_max" @input="edited">
          </OpField>
          <!-- Puissance du programme, comme sur la telecommande : seulement quand le type en a une. -->
          <OpField v-if="p.power !== undefined" :label="t('Puissance')" :control="`chrono-${p.id}-power`">
            <select :id="`chrono-${p.id}-power`" v-model.number="p.power" class="op-input" @change="edited">
              <option v-for="n in powerLevels()" :key="n" :value="n">{{ n }}</option>
            </select>
          </OpField>
        </div>
        <div class="row days">
          <OpChip v-for="(d, i) in p.days" :key="i" :on="d.enabled" @click="d.enabled = !d.enabled; edited()">{{ firmwareText(d.name) }}</OpChip>
        </div>
      </div>
      <div class="row end">
        <span class="hint" role="status">{{ result }}</span>
        <OpButton :variant="BUTTON.ghost" @click="reload">{{ t('Recharger depuis poêle') }}</OpButton>
        <OpButton :variant="BUTTON.primary" :disabled="!programs" @click="save">{{ t('Enregistrer chrono') }}</OpButton>
      </div>
    </div>
  </OpCard>
</template>

<style scoped>
.form{display:grid;gap:14px}
.program{display:grid;gap:10px;padding:14px;border:1px solid var(--border);border-radius:var(--radius-sm);background:var(--surface-2)}
.name{font-size:1.05rem;margin-right:6px}
@media (min-width:620px){.grid.three{grid-template-columns:repeat(3,1fr)}.grid.four{grid-template-columns:repeat(4,1fr)}}
.days{gap:6px}
.time{display:flex;align-items:center;gap:8px}
.time .op-input{flex:1;min-width:0}
.off{display:flex;align-items:center;gap:4px;font-size:.85rem;white-space:nowrap}
</style>
