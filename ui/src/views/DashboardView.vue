<script setup lang="ts">
// Tableau de bord : l'etat du poele, ses mesures, la consigne et la puissance demandee (envoyees aussitot au
// module), et les commandes Allumer, Eteindre, Reset alarme. Chaque commande n'est active que si le module dit
// qu'elle servirait (commands de /status.json, decide par stove_plan comme a l'execution), comme le module d'origine.
// La consigne disparait pour un type qui n'en a pas de reglable (I_CALD).
import { computed, ref, watch } from 'vue';
import api from '../api/index';
import { refresh, state, toast, failureText } from '../store';
import { firmwareText, t, type Message } from '../i18n/index';
import { BUTTON, HTTP_CONFLICT, STOVE_COMMAND, STOVE_SETTING, STOVE_STATE, TONE, type StoveCommand, type StoveSetting } from '../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';
import OpSelect, { type SelectOption } from '#isno-ui/components/OpSelect.vue';
import MetricTile from '../components/domain/MetricTile.vue';
import MetricGrid from '../components/domain/MetricGrid.vue';
import { alarmHelp, alarmText } from '../model';

const REFRESH_AFTER_SETTING_MS = 500;   // le module relit le poele avant de repondre au statut suivant
const stove = computed(() => state.status?.stove ?? null);
const online = computed(() => !!stove.value?.online);
const fixed = (n: number | undefined, digits: number): string => (n == null ? '-' : n.toFixed(digits));

/* Les reglages : pre-remplis par le statut. La consigne n'est pas ecrasee pendant la saisie (champ actif) ; tapee
   puis abandonnee, elle reprend la valeur du poele au statut suivant, comme l'ancienne page. La puissance choisie
   garde son choix tant qu'elle n'est pas envoyee. */
const setpoint = ref<number | ''>('');
const setpointInput = ref<HTMLInputElement | null>(null);
const power = ref<string | number>(0);
const editing = { power: false };
watch(stove, s => {
  if (!s) return;
  if (document.activeElement !== setpointInput.value) setpoint.value = s.setpoint;
  if (!editing.power) power.value = s.power;
}, { immediate: true });
const powerOptions = computed<SelectOption[]>(() => {
  const s = stove.value;
  if (!s) return [];
  return Array.from({ length: s.power_max - s.power_min + 1 }, (_, i) => ({ value: s.power_min + i, label: String(s.power_min + i) }));
});
const setpointValid = computed(() => {
  const s = stove.value, v = setpoint.value;
  return !!s && typeof v === 'number' && Number.isInteger(v) && v >= s.setpoint_min && v <= s.setpoint_max;
});

async function send(setting: StoveSetting, value: number): Promise<void> {
  try {
    await api.stoveSetting(setting, value);
    if (setting === STOVE_SETTING.power) editing.power = false;
    setTimeout(refresh, REFRESH_AFTER_SETTING_MS);
  } catch (e) { toast(t('Commande poêle refusée ({0})', failureText(e))); }
}
const sendSetpoint = (): void => { if (setpointValid.value && typeof setpoint.value === 'number') send(STOVE_SETTING.setpoint, setpoint.value); };
/* Une puissance hors des bornes que le module annonce ne part pas (il la refuserait par un 400). */
const powerValid = computed(() => {
  const s = stove.value, v = power.value;
  return !!s && typeof v === 'number' && v >= s.power_min && v <= s.power_max;
});
const sendPower = (): void => { if (powerValid.value && typeof power.value === 'number') send(STOVE_SETTING.power, power.value); };

const COMMAND_LABEL: Record<StoveCommand, Message> = {
  [STOVE_COMMAND.on]: 'Allumer', [STOVE_COMMAND.off]: 'Éteindre', [STOVE_COMMAND.resetAlarm]: 'Reset alarme',
};
/* La commande servirait maintenant : la decision du module, pas une regle recopiee ici. */
const available = (cmd: StoveCommand): boolean => !!stove.value?.commands[cmd];
/* En alarme (etat 8), le poele ignore souvent l'acquittement du bus (Terry Plus) : l'alarme se leve sur son ecran. */
const alarmOnDisplay = computed(() => online.value && stove.value?.state === STOVE_STATE.alarm);
async function command(cmd: StoveCommand): Promise<void> {
  try {
    await api.stoveCommand(cmd);
    toast(t('Commande « {0} » envoyée', t(COMMAND_LABEL[cmd])));
    setTimeout(refresh, REFRESH_AFTER_SETTING_MS);
  } catch (e) {
    /* 409 : refus du module selon l'etat du poele, jamais d'allumage en alarme. */
    toast(e === HTTP_CONFLICT ? t('Commande refusée : poêle en alarme, extinction en cours ou état inconnu.') : t('Commande poêle refusée ({0})', failureText(e)));
  }
}
/* Le nom de l'alarme, seulement quand le poele est vraiment en alarme (8, 9) : a l'allumage le registre d'alarme
   peut valoir un instant 4 (extracteur) sans que le poele soit en alarme (Terry Plus). */
const alarmName = computed(() => {
  const s = stove.value;
  if (!online.value || !s?.alarm_code || (s.state !== STOVE_STATE.alarm && s.state !== STOVE_STATE.memoryAlarm)) return '';
  return alarmText(s.alarm_code, s.model);
});
/* Cause et solution du manuel pour l'alarme en cours, s'il en donne. */
const help = computed(() => (alarmName.value && stove.value ? alarmHelp(stove.value.alarm_code, stove.value.model) : null));
const stateText = computed(() => (stove.value ? firmwareText(stove.value.state_label) || t('état {0}', stove.value.state) : '-'));
</script>

<template>
  <OpCard :title="t('Poêle')">
    <template #actions>
      <div class="row">
        <OpButton :variant="BUTTON.primary" :disabled="!available(STOVE_COMMAND.on)" @click="command(STOVE_COMMAND.on)">{{ t('Allumer') }}</OpButton>
        <OpButton :disabled="!available(STOVE_COMMAND.off)" @click="command(STOVE_COMMAND.off)">{{ t('Éteindre') }}</OpButton>
        <OpButton :variant="BUTTON.ghost" :disabled="!available(STOVE_COMMAND.resetAlarm)" @click="command(STOVE_COMMAND.resetAlarm)">{{ t('Reset alarme') }}</OpButton>
      </div>
    </template>
    <div class="dash">
      <OpStatline :tone="online ? TONE.ok : TONE.danger"><b>{{ online ? t('En ligne') : t('Hors ligne') }}</b> · {{ stateText }}</OpStatline>
      <OpStatline v-if="help" :tone="TONE.warning">
        <span class="help"><b>{{ alarmName }}</b> · {{ t('Cause :') }} {{ t(help.cause) }}<br><b>{{ t('Que faire :') }}</b> {{ t(help.fix) }}</span>
      </OpStatline>
      <OpStatline v-if="alarmOnDisplay" :tone="TONE.warning">{{ t('Alarme : à acquitter sur l\'écran du poêle, après avoir contrôlé le brasier.') }}</OpStatline>
      <p class="hint">{{ t('Chaque bouton n\'est actif que dans les états où le poêle l\'accepte (comme le module d\'origine).') }}</p>
      <MetricGrid>
        <MetricTile :label="t('État')" :value="stateText" :unit="alarmName || undefined" />
        <MetricTile v-if="stove?.setpoint_settable !== false" :label="t('Consigne ambiance')">
          <input v-model.number="setpoint" class="op-input edit" type="number" step="1" :min="stove?.setpoint_min" :max="stove?.setpoint_max"
                 :aria-label="t('Consigne ambiance')" ref="setpointInput" @keydown.enter="sendSetpoint">
          <OpButton small :variant="BUTTON.primary" :disabled="!setpointValid" :aria-label="t('Envoyer la consigne')" @click="sendSetpoint">✓</OpButton>
          <template #unit>{{ t('°C, actuelle : {0}', stove?.setpoint ?? '-') }}</template>
        </MetricTile>
        <MetricTile :label="t('Puissance demandée')">
          <OpSelect v-model="power" class="edit" :options="powerOptions" @update:model-value="editing.power = true" />
          <OpButton small :variant="BUTTON.primary" :disabled="!powerValid" :aria-label="t('Envoyer la puissance')" @click="sendPower">✓</OpButton>
          <template #unit>{{ t('P.set, actuelle : {0}', stove?.power ?? '-') }}</template>
        </MetricTile>
        <MetricTile :label="t('Puissance réelle')" :value="stove ? String(stove.power_real) : '-'" :unit="t('P.real sur {0}', stove?.power_max ?? '-')" />
        <MetricTile :label="t('Température ambiante')" :value="fixed(stove?.t_ambient, 1)" unit="°C" />
        <MetricTile :label="t('Température fumées')" :value="fixed(stove?.t_smoke, 0)" unit="°C" />
        <MetricTile :label="t('Pellets consommés')" :value="fixed(stove?.pellets_total_kg, 0)" :unit="t('kg depuis la mise en service')" />
        <MetricTile :label="t('Heures totales')" :value="stove ? String(stove.hours_total) : '-'" :unit="t('h de fonctionnement')" />
      </MetricGrid>
    </div>
  </OpCard>
</template>

<style scoped>
.dash{display:grid;gap:14px}
.edit{width:5.5rem;font-size:1.15rem;text-align:center}
</style>
