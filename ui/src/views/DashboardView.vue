<script setup lang="ts">
// Tableau de bord : une barre d'etat avec les commandes Allumer, Eteindre, Reset alarme, puis l'etat du poele, la
// consigne (cadran a tirer), la puissance demandee (segments, la reelle dessous), les temperatures,
// les ventilations (leur mode, et la consigne d'une canalisation dont la sonde est lue) et les compteurs que le poele donne. Chaque commande n'est active que si le module dit qu'elle
// servirait (commands de /status.json, decide par stove_plan comme a l'execution), comme le module d'origine. La
// consigne disparait pour un type qui n'en a pas de reglable (I_CALD).
import { computed, onBeforeUnmount, ref, watch } from 'vue';
import api from '../api/index';
import { refresh, state, toast, failureText } from '../store';
import { firmwareText, t, type Message } from '../i18n/index';
import {
  BUTTON, DASHBOARD_HIDDEN_STORAGE_KEY, FAN_MODE, FAN_TARGET, TONE, HTTP_CONFLICT, SECTION, STOVE_COMMAND, STOVE_SETTING, STOVE_STATE, TAB,
  type Duct, type FanMode, type FanTarget, type StoveCommand, type StoveSetting,
} from '../domain';
import OpBadge from '#isno-ui/components/OpBadge.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpChip from '#isno-ui/components/OpChip.vue';
import ArcGauge from '../components/domain/ArcGauge.vue';
import { alarmText, fanText } from '../model';
import { navigate } from '../router';
import { ambientTrend } from '../trend';

const REFRESH_AFTER_SETTING_MS = 500;   // le module relit le poele avant de repondre au statut suivant
const EDIT_TIMEOUT_MS = 60 * 1000;      // un reglage touche mais pas envoye reprend la valeur du poele
const SMOKE_SCALE_MAX = 300;            // °C, le bout de la barre des fumees
const stove = computed(() => state.status?.stove ?? null);
const online = computed(() => !!stove.value?.online);
const fixed = (n: number | undefined, digits: number): string => (n == null ? '-' : n.toFixed(digits));

/* Les reglages : pre-remplis par le statut. Touches (cadran, −, +, un segment), ils gardent le choix jusqu'a l'envoi ;
   pas envoyes, ils reprennent la valeur du poele apres un moment. La valeur du poele reste ecrite a cote. */
const setpoint = ref(0);
const power = ref(0);
/* La consigne de chaque canalisation, choisie a cote de sa temperature (cle duct1, duct2). */
const ductSet = ref<Record<Duct, number>>({ 1: 0, 2: 0 });
const editing = { setpoint: false, power: false, duct1: false, duct2: false };
/* Un numero par geste : la reponse d'un envoi ne clot la modification que si rien n'a ete touche depuis. */
const edits = { setpoint: 0, power: 0, duct1: 0, duct2: 0 };
type Editable = keyof typeof editing;
const DUCT_EDIT: Record<Duct, Editable> = { 1: 'duct1', 2: 'duct2' };
const ductStove = (d: Duct): number | undefined => stove.value?.model?.extra[`set_can${d}`];
const timers: Partial<Record<keyof typeof editing, ReturnType<typeof setTimeout>>> = {};
function touch(what: Editable): void {
  editing[what] = true;
  edits[what] += 1;
  clearTimeout(timers[what]);
  timers[what] = setTimeout(() => { editing[what] = false; sync(); }, EDIT_TIMEOUT_MS);
}
function sync(): void {
  const s = stove.value;
  if (!s) return;
  if (!editing.setpoint) setpoint.value = s.setpoint;
  if (!editing.power) power.value = s.power;
  for (const d of [1, 2] as const) if (!editing[DUCT_EDIT[d]]) ductSet.value[d] = ductStove(d) ?? 0;
}
watch(stove, sync, { immediate: true });
onBeforeUnmount(() => Object.values(timers).forEach(clearTimeout));

/* Lecture seule : aucun reglage ne part (le module les refuserait par un 403). */
const readOnly = computed(() => stove.value?.read_only === true);
const setpointValid = computed(() => {
  const s = stove.value, v = setpoint.value;
  return !!s && !readOnly.value && Number.isInteger(v) && v >= s.setpoint_min && v <= s.setpoint_max;
});
const setSetpoint = (v: number): void => {
  const s = stove.value;
  if (!s || readOnly.value) return;
  setpoint.value = Math.min(s.setpoint_max, Math.max(s.setpoint_min, v));
  touch('setpoint');
};
const setpointPending = computed(() => !!stove.value && setpoint.value !== stove.value.setpoint);
const powerLevels = computed(() => {
  const s = stove.value;
  return s ? Array.from({ length: s.power_max - s.power_min + 1 }, (_, i) => s.power_min + i) : [];
});
/* Une puissance hors des bornes que le module annonce ne part pas (il la refuserait par un 400). */
const powerValid = computed(() => {
  const s = stove.value, v = power.value;
  return !!s && !readOnly.value && v >= s.power_min && v <= s.power_max;
});
const setPower = (v: number): void => {
  const s = stove.value;
  if (!s || readOnly.value) return;
  power.value = Math.min(s.power_max, Math.max(s.power_min, v));
  touch('power');
};
const powerPending = computed(() => !!stove.value && power.value !== stove.value.power);

async function sendEdit(what: Editable, post: () => Promise<unknown>): Promise<void> {
  const sent = edits[what];
  try {
    await post();
    /* Une valeur choisie pendant l'envoi reste a l'ecran, avec son delai a elle. */
    if (edits[what] === sent) {
      editing[what] = false;
      clearTimeout(timers[what]);
    }
    setTimeout(refresh, REFRESH_AFTER_SETTING_MS);
  } catch (e) { toast(t('Commande poêle refusée ({0})', failureText(e))); }
}
const send = (setting: StoveSetting, value: number): Promise<void> =>
  sendEdit(setting === STOVE_SETTING.power ? 'power' : 'setpoint', () => api.stoveSetting(setting, value));
const sendSetpoint = (): void => { if (setpointValid.value) send(STOVE_SETTING.setpoint, setpoint.value); };
const sendPower = (): void => { if (powerValid.value) send(STOVE_SETTING.power, power.value); };

const COMMAND_LABEL: Record<StoveCommand, Message> = {
  [STOVE_COMMAND.on]: 'Allumer', [STOVE_COMMAND.off]: 'Éteindre', [STOVE_COMMAND.resetAlarm]: 'Reset alarme',
};
/* La commande servirait maintenant : la decision du module, pas une regle recopiee ici. */
const available = (cmd: StoveCommand): boolean => !!stove.value?.commands[cmd];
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

/* En alarme, la page reste sobre : « Alarme » et son nom ; le detail et l'aide du manuel sont dans Maintenance. Le
   nom seulement quand le poele est vraiment en alarme (8, 9) : a l'allumage le registre d'alarme peut valoir un
   instant 4 (extracteur) sans que le poele soit en alarme (Terry Plus). */
const inAlarm = computed(() => online.value && (stove.value?.state === STOVE_STATE.alarm || stove.value?.state === STOVE_STATE.memoryAlarm));
const alarmName = computed(() => {
  const s = stove.value;
  return inAlarm.value && s?.alarm_code ? alarmText(s.alarm_code, s.model) : '';
});
const stateText = computed(() => {
  const s = stove.value;
  if (!s) return '-';
  if (!s.online) return t('Hors ligne');
  return inAlarm.value ? t('Alarme') : firmwareText(s.state_label) || t('état {0}', s.state);
});
const openMaintenance = (): void => navigate(`${TAB.stove}/${SECTION.maintenance}`);

/* Les icones : un dessin simple, trait seul, de la meme famille pour toutes les cases. */
const ICON = {
  power: ['M12 3v8', 'M6.3 6.8a8 8 0 1 0 11.4 0'],
  flame: ['M12 3c.6 3.2 5 5.2 5 10a5 5 0 0 1-10 0c0-2.6 1.4-4.2 2.6-5.2.2 2 1.2 3.2 2.4 3.2-.8-2.8-.4-5.4 0-8z'],
  wind: ['M3 8h10a3 3 0 1 0-3-3', 'M3 12h15a3 3 0 1 1-3 3', 'M3 16h6'],
  moon: ['M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z'],
  warning: ['M12 3.5 2.5 20h19L12 3.5z', 'M12 10v4.5', 'M12 17.6v.01'],
  offline: ['M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18z', 'M5.6 5.6l12.8 12.8'],
  thermo: ['M10 13.5V5a2 2 0 1 1 4 0v8.5a4 4 0 1 1-4 0z', 'M12 9v6', 'M16.5 5.5h2', 'M16.5 8.5h2'],
  smoke: ['M9 21c-2-3 2-5 0-8s2-5 0-8', 'M15 21c-2-3 2-5 0-8s2-5 0-8'],
  bag: ['M5 9h14l-1.5 11h-11L5 9z', 'M8 9 9.5 4h5L16 9', 'M9 13h6'],
  clock: ['M12 4a8.5 8.5 0 1 0 0 17 8.5 8.5 0 0 0 0-17z', 'M12 8.5v4l2.5 2', 'M10 2h4', 'M18.5 5l1.5-1.5'],
  check: ['M5 12.5l4.5 4.5L19 7.5'],
} as const;
type Icon = keyof typeof ICON;
const STATE_ICON: Record<number, Icon> = {
  [STOVE_STATE.off]: 'power', [STOVE_STATE.starting]: 'flame', [STOVE_STATE.loadingPellets]: 'flame', [STOVE_STATE.ignition]: 'flame',
  [STOVE_STATE.work]: 'flame', [STOVE_STATE.brazierCleaning]: 'wind', [STOVE_STATE.finalCleaning]: 'wind', [STOVE_STATE.standby]: 'moon',
};
const stateIcon = computed<Icon>(() => {
  const s = stove.value;
  if (!s?.online) return 'offline';
  if (inAlarm.value) return 'warning';
  return STATE_ICON[s.state] ?? 'power';
});
/* Le ton de l'etat : chaud quand il brule, neutre a l'arret. */
const burning = computed(() => online.value && !inAlarm.value && stateIcon.value === 'flame');

/* La courbe de l'ambiante : les points gardes par la page, ramenes a une boite 100 x 40 ; un seul point fait une
   ligne plate, le temps que la courbe se fasse. */
const CHART_H = 40;
const chart = computed(() => {
  const pts = ambientTrend.value;
  if (!pts.length) return null;
  const t0 = pts[0]!.at, t1 = pts[pts.length - 1]!.at;
  const vs = pts.map(p => p.value), lo = Math.min(...vs) - 0.5, hi = Math.max(...vs) + 0.5;
  const xy = pts.length === 1
    ? [[0, CHART_H / 2], [100, CHART_H / 2]]
    : pts.map(p => [((p.at - t0) / (t1 - t0 || 1)) * 100, 6 + (1 - (p.value - lo) / (hi - lo)) * (CHART_H - 12)]);
  const line = xy.map(([x, y], i) => `${i ? 'L' : 'M'}${x!.toFixed(1)} ${y!.toFixed(1)}`).join(' ');
  return { line, area: `${line} L100 ${CHART_H} L0 ${CHART_H} Z` };
});
const smokePercent = computed(() => Math.min(100, Math.max(0, ((stove.value?.t_smoke ?? 0) / SMOKE_SCALE_MAX) * 100)));

/* Les ventilations du type, seulement celles que son bloc extra donne (canalisations sur la Terry Plus). Sur un type
   en modes, le mode se choisit comme sur la telecommande : COMFORT ou AUTO pour l'ambiante, OFF en plus pour un canal
   (duct_fan_mode_allowed, firmware/main/duct.c). La temperature et la consigne d'un canal seulement quand sa sonde est
   lue (t_can1, t_can2) : sans sonde la telecommande n'offre pas de consigne, la case n'en montre pas non plus. */
const CAN_MODES = [FAN_MODE.off, FAN_MODE.comfort, FAN_MODE.auto] as const;
const FANS: readonly { fan: string; target: FanTarget; label: Message; modes: readonly FanMode[]; duct?: Duct }[] = [
  { fan: 'fan_amb', target: FAN_TARGET.amb, label: 'Ambiance', modes: [FAN_MODE.comfort, FAN_MODE.auto] },
  { fan: 'fan_can1', target: FAN_TARGET.can1, label: 'Canal 1', modes: CAN_MODES, duct: 1 },
  { fan: 'fan_can2', target: FAN_TARGET.can2, label: 'Canal 2', modes: CAN_MODES, duct: 2 },
];
const fans = computed(() => {
  const m = stove.value?.model;
  if (!m) return [];
  return FANS.flatMap(f => {
    const v = m.extra[f.fan];
    if (v === undefined) return [];
    const probe = f.duct === undefined ? undefined : m.extra[`t_can${f.duct}`];
    /* La consigne se regle a partir de celle lue sur le poele : tant qu'elle ne l'est pas (absente du bloc), pas de
       reglage, jamais un depart de 0 (revue Codex de la PR #68). */
    const settable = f.duct !== undefined && probe !== undefined && m.duct_temp_max > 0 && ductStove(f.duct) !== undefined;
    return [{
      key: f.fan, label: t(f.label), target: f.target, value: v, text: fanText(v, m), modes: m.fan_modes ? f.modes : [],
      duct: settable ? f.duct : undefined, probe,
    }];
  });
});
async function setFanMode(target: FanTarget, mode: FanMode, current: number): Promise<void> {
  if (readOnly.value || mode === current) return;
  try {
    await api.fanMode(target, mode);
    setTimeout(refresh, REFRESH_AFTER_SETTING_MS);
  } catch (e) { toast(t('Commande poêle refusée ({0})', failureText(e))); }
}
const ductValid = (d: Duct): boolean => {
  const m = stove.value?.model, v = ductSet.value[d];
  return !!m && !readOnly.value && Number.isInteger(v) && v >= m.duct_temp_min && v <= m.duct_temp_max;
};
const setDuct = (d: Duct, v: number): void => {
  const m = stove.value?.model;
  if (!m || readOnly.value) return;
  ductSet.value[d] = Math.min(m.duct_temp_max, Math.max(m.duct_temp_min, v));
  touch(DUCT_EDIT[d]);
};
const ductPending = (d: Duct): boolean => ductStove(d) !== undefined && ductSet.value[d] !== ductStove(d);
/* Seule une consigne qui change part : la meme valeur reecrirait l'EEPROM pour rien. */
const sendDuct = (d: Duct): void => {
  const v = ductSet.value[d];
  if (ductValid(d) && ductPending(d)) sendEdit(DUCT_EDIT[d], () => api.ductSetpoint(d, v));
};
/* Les pellets sont calcules des heures par niveau : un type qui ne les donne pas (toutes a 0 alors que le poele a
   tourne) n'a pas de consommation connue, la case la tait. */
const pelletKnown = computed(() => {
  const s = stove.value;
  return !!s && [s.hours_p1, s.hours_p2, s.hours_p3, s.hours_p4, s.hours_p5].some(h => h > 0);
});

/* Les cases que l'utilisateur peut masquer, gardees par ce navigateur. Seules celles que le poele donne se proposent. */
const OPTIONAL = {
  ambient: 'Température ambiante', smoke: 'Température fumées', pellets: 'Pellets consommés',
  hours: 'Heures totales', starts: 'Allumages', fans: 'Ventilations',
} as const satisfies Record<string, Message>;
type Optional = keyof typeof OPTIONAL;
const isOptional = (k: string): k is Optional => Object.hasOwn(OPTIONAL, k);
function loadHidden(): Optional[] {
  try { return (JSON.parse(localStorage.getItem(DASHBOARD_HIDDEN_STORAGE_KEY) ?? '[]') as unknown[]).filter((k): k is Optional => typeof k === 'string' && isOptional(k)); } catch { return []; }
}
const hidden = ref<Optional[]>(loadHidden());
const customizing = ref(false);
const offered = computed(() => (Object.keys(OPTIONAL) as Optional[]).filter(k => (k !== 'fans' || fans.value.length > 0) && (k !== 'pellets' || pelletKnown.value)));
const shown = (k: Optional): boolean => !hidden.value.includes(k) && offered.value.includes(k);
function toggle(k: Optional): void {
  hidden.value = hidden.value.includes(k) ? hidden.value.filter(x => x !== k) : [...hidden.value, k];
  try { localStorage.setItem(DASHBOARD_HIDDEN_STORAGE_KEY, JSON.stringify(hidden.value)); } catch { /* navigation privee */ }
}
/* La seconde rangee prend autant de colonnes que de cases montrees. */
const secondRow = computed(() => (['smoke', 'pellets', 'hours', 'starts'] as const).filter(shown).length);
</script>

<template>
  <!-- Tout est fait des composants d'isno-ui (OpCard, OpButton, OpBadge, OpChip) et de ses couleurs : la page
       n'ajoute que la disposition, les tailles des chiffres et les dessins (cadran, segments, courbe). -->
  <div class="dash">
    <OpCard class="bar">
      <div class="bar-row">
        <svg class="ico bar-icon" :class="{ warn: inAlarm }" viewBox="0 0 24 24" aria-hidden="true"><path v-for="d in ICON[inAlarm ? 'warning' : stateIcon]" :key="d" :d="d" /></svg>
        <p class="bar-text">
          <b>{{ t('État') }}:</b>&nbsp;
          <span :class="online ? 'ok' : 'ko'">{{ online ? t('En ligne') : t('Hors ligne') }}</span>
          <template v-if="online"> · <span :class="{ warn: inAlarm }">{{ stateText }}</span></template>
        </p>
        <div class="cmds">
          <OpButton :variant="BUTTON.primary" :disabled="!available(STOVE_COMMAND.on)" @click="command(STOVE_COMMAND.on)">{{ t('Allumer') }}</OpButton>
          <OpButton :disabled="!available(STOVE_COMMAND.off)" @click="command(STOVE_COMMAND.off)">{{ t('Éteindre') }}</OpButton>
          <OpButton :variant="BUTTON.danger" :disabled="!available(STOVE_COMMAND.resetAlarm)" @click="command(STOVE_COMMAND.resetAlarm)">{{ t('Reset alarme') }}</OpButton>
        </div>
      </div>
    </OpCard>

    <div class="tiles first">
      <OpCard class="tile state" :title="t('État')">
        <div class="body">
          <svg class="ico state-icon" :class="{ warn: inAlarm || burning, ko: !online }" viewBox="0 0 24 24" aria-hidden="true"><path v-for="d in ICON[stateIcon]" :key="d" :d="d" /></svg>
          <button v-if="inAlarm" type="button" class="state-text alarm" :title="t('Détails dans Maintenance')" @click="openMaintenance">{{ t('Alarme') }} ›</button>
          <b v-else class="state-text">{{ stateText }}</b>
          <OpBadge v-if="alarmName" :tone="TONE.warning">{{ alarmName }}</OpBadge>
        </div>
      </OpCard>

      <OpCard v-if="stove?.setpoint_settable !== false" class="tile setpoint" :title="t('Consigne ambiance')">
        <div class="body">
          <div class="dial">
            <ArcGauge :value="setpoint" :min="stove?.setpoint_min ?? 0" :max="stove?.setpoint_max ?? 1" adjustable :label="t('Consigne ambiance')"
                      @update:value="setSetpoint">
              <span class="big">{{ setpoint || '-' }}<small>°C</small></span>
            </ArcGauge>
            <!-- Dans l'ouverture du bas du cadran : loin de l'anneau qu'on tire. -->
            <div class="dial-steps">
              <OpButton small :aria-label="t('Baisser la consigne')" :disabled="!stove || readOnly || setpoint <= stove.setpoint_min" @click="setSetpoint(setpoint - 1)">−</OpButton>
              <OpButton small :aria-label="t('Monter la consigne')" :disabled="!stove || readOnly || setpoint >= stove.setpoint_max" @click="setSetpoint(setpoint + 1)">+</OpButton>
            </div>
          </div>
        </div>
        <footer>
          <span class="sub" :class="{ warn: setpointPending }">{{ t('Poêle : {0} °C', stove?.setpoint ?? '-') }}</span>
          <!-- Discret tant que le choix est celui du poele, bouton principal quand il reste a envoyer. -->
          <OpButton :variant="setpointPending ? BUTTON.primary : BUTTON.ghost" :disabled="!setpointValid" :aria-label="t('Envoyer la consigne')" @click="sendSetpoint">✓</OpButton>
        </footer>
      </OpCard>

      <OpCard class="tile power" :title="t('Puissance demandée')">
        <div class="body">
          <div class="big">{{ power || '-' }}<small> / {{ stove?.power_max ?? '-' }}</small></div>
          <div class="seg-row">
            <OpButton small class="step" :aria-label="t('Baisser la puissance')" :disabled="!stove || readOnly || power <= stove.power_min" @click="setPower(power - 1)">−</OpButton>
            <div class="levels">
              <div class="segments" role="group" :aria-label="t('Puissance demandée')">
                <button v-for="level in powerLevels" :key="level" type="button" class="seg" :class="{ on: level <= power }"
                        :aria-label="t('Niveau {0}', level)" :aria-pressed="level === power" @click="setPower(level)" />
              </div>
              <!-- La puissance reelle, la flamme que le poele fait vraiment : sous les segments, niveau pour niveau. -->
              <div class="real" role="meter" :aria-label="t('Puissance réelle')" :title="t('La puissance que le poêle fait maintenant')"
                   :aria-valuemin="stove?.power_min" :aria-valuemax="stove?.power_max" :aria-valuenow="stove?.power_real"
                   :aria-valuetext="stove ? `P${stove.power_real}` : undefined">
                <span v-for="level in powerLevels" :key="level" :class="{ on: !!stove && level <= stove.power_real }" />
              </div>
            </div>
            <OpButton small class="step" :aria-label="t('Monter la puissance')" :disabled="!stove || readOnly || power >= stove.power_max" @click="setPower(power + 1)">+</OpButton>
          </div>
        </div>
        <footer>
          <span class="sub" :class="{ warn: powerPending }">{{ t('Poêle : P{0}', stove?.power ?? '-') }}</span>
          <OpButton :variant="powerPending ? BUTTON.primary : BUTTON.ghost" :disabled="!powerValid" :aria-label="t('Envoyer la puissance')" @click="sendPower">✓</OpButton>
        </footer>
      </OpCard>

      <OpCard v-if="shown('ambient')" class="tile ambient" :title="t('Température ambiante')">
        <template #actions><svg class="ico hic" viewBox="0 0 24 24" aria-hidden="true"><path v-for="d in ICON.thermo" :key="d" :d="d" /></svg></template>
        <div class="big">{{ fixed(stove?.t_ambient, 1) }}<small>°C</small></div>
        <svg v-if="chart" class="chart" :viewBox="`0 0 100 ${CHART_H}`" preserveAspectRatio="none" aria-hidden="true">
          <path class="area" :d="chart.area" />
          <path class="line" :d="chart.line" />
        </svg>
      </OpCard>
    </div>

    <div v-if="secondRow" class="tiles second" :style="{ '--n': secondRow }">
      <OpCard v-if="shown('smoke')" class="tile" :title="t('Température fumées')">
        <template #actions><svg class="ico hic" viewBox="0 0 24 24" aria-hidden="true"><path v-for="d in ICON.smoke" :key="d" :d="d" /></svg></template>
        <div class="big">{{ fixed(stove?.t_smoke, 0) }}<small>°C</small></div>
        <div class="meter"><span :style="{ width: `${smokePercent}%` }" /></div>
      </OpCard>

      <OpCard v-if="shown('pellets')" class="tile" :title="t('Pellets consommés')">
        <template #actions><svg class="ico hic" viewBox="0 0 24 24" aria-hidden="true"><path v-for="d in ICON.bag" :key="d" :d="d" /></svg></template>
        <div class="big">{{ fixed(stove?.pellets_total_kg, 0) }}<small>kg</small></div>
        <div class="sub">{{ t('depuis la mise en service') }}</div>
      </OpCard>

      <OpCard v-if="shown('hours')" class="tile" :title="t('Heures totales')">
        <template #actions><svg class="ico hic" viewBox="0 0 24 24" aria-hidden="true"><path v-for="d in ICON.clock" :key="d" :d="d" /></svg></template>
        <div class="big">{{ stove ? stove.hours_total : '-' }}<small>h</small></div>
        <div class="sub">{{ t('de fonctionnement') }}</div>
      </OpCard>

      <OpCard v-if="shown('starts')" class="tile" :title="t('Allumages')">
        <template #actions><svg class="ico hic" viewBox="0 0 24 24" aria-hidden="true"><path v-for="d in ICON.flame" :key="d" :d="d" /></svg></template>
        <div class="big">{{ stove ? stove.starts_total : '-' }}</div>
        <div class="sub">{{ t('depuis la mise en service') }}</div>
      </OpCard>
    </div>

    <OpCard v-if="shown('fans')" class="tile fans" :title="t('Ventilations')">
      <template #actions><svg class="ico hic" viewBox="0 0 24 24" aria-hidden="true"><path v-for="d in ICON.wind" :key="d" :d="d" /></svg></template>
      <div class="fan-list">
        <div v-for="f in fans" :key="f.key" class="fan">
          <span class="sub fan-name">{{ f.label }}</span>
          <div v-if="f.modes.length" class="modes" role="group" :aria-label="t('Mode de la ventilation {0}', f.label)">
            <OpChip v-for="mode in f.modes" :key="mode" :on="mode === f.value" :disabled="readOnly"
                    @click="setFanMode(f.target, mode, f.value)">{{ fanText(mode, stove!.model!) }}</OpChip>
          </div>
          <OpBadge v-else :tone="TONE.accent">{{ f.text }}</OpBadge>
          <div v-if="f.duct !== undefined" class="duct">
            <span class="duct-temp" :title="t('Température mesurée par la sonde')">{{ fixed(f.probe, 1) }}<small>°C</small></span>
            <OpButton small :aria-label="t('Baisser la consigne de {0}', f.label)" :disabled="readOnly || ductSet[f.duct] <= stove!.model!.duct_temp_min"
                      @click="setDuct(f.duct, ductSet[f.duct] - 1)">−</OpButton>
            <span class="sub" :class="{ warn: ductPending(f.duct) }">{{ t('consigne {0} °C', ductSet[f.duct]) }}</span>
            <OpButton small :aria-label="t('Monter la consigne de {0}', f.label)" :disabled="readOnly || ductSet[f.duct] >= stove!.model!.duct_temp_max"
                      @click="setDuct(f.duct, ductSet[f.duct] + 1)">+</OpButton>
            <OpButton small :variant="ductPending(f.duct) ? BUTTON.primary : BUTTON.ghost" :disabled="!ductValid(f.duct) || !ductPending(f.duct)"
                      :aria-label="t('Envoyer la consigne de {0}', f.label)" @click="sendDuct(f.duct)">✓</OpButton>
          </div>
        </div>
      </div>
    </OpCard>

    <div class="customize">
      <OpButton small :variant="BUTTON.ghost" :aria-expanded="customizing" @click="customizing = !customizing">{{ t('Personnaliser') }}</OpButton>
      <div v-if="customizing" class="choices">
        <OpChip v-for="k in offered" :key="k" :on="!hidden.includes(k)" @click="toggle(k)">{{ t(OPTIONAL[k]) }}</OpChip>
      </div>
    </div>
  </div>
</template>

<style scoped>
.dash{display:grid;gap:var(--gap)}
.tiles{display:grid;gap:var(--gap);align-items:stretch}
.first{grid-template-columns:repeat(4,minmax(0,1fr))}
.second{grid-template-columns:repeat(var(--n),minmax(0,1fr))}
.tile{display:flex;flex-direction:column;gap:10px}
.first .tile{min-height:330px}
.body{flex:1;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:12px;text-align:center}
footer{display:flex;align-items:center;justify-content:space-between;gap:10px}

/* Les couleurs : celles d'isno-ui, rien d'autre. */
.ok{color:var(--ok)}
.ko{color:var(--danger)}
.warn{color:var(--warn)}
.sub{font-size:.85rem;color:var(--muted)}
.sub.warn{color:var(--warn);font-weight:600}
.ico{fill:none;stroke:var(--muted);stroke-linecap:round;stroke-linejoin:round;stroke-width:1.6}
.ico.warn{stroke:var(--warn)}
.ico.ko{stroke:var(--danger)}
.hic{width:1.5rem;height:1.5rem}
.big{font-size:2.5rem;font-weight:700;line-height:1.05;font-variant-numeric:tabular-nums}
.big small{font-size:1.05rem;font-weight:500;color:var(--muted);margin-left:4px}

/* Barre d'etat */
.bar-row{display:flex;align-items:center;flex-wrap:wrap;gap:12px 16px}
.bar-icon{width:1.8rem;height:1.8rem}
.bar-text{flex:1;margin:0;min-width:12rem}
.cmds{display:flex;flex-wrap:wrap;gap:10px}

/* Etat */
.state-icon{width:4rem;height:4rem}
.state-text{font-size:1.8rem;font-weight:700;line-height:1.15}
.alarm{font:inherit;font-size:1.8rem;font-weight:700;color:var(--warn);background:none;border:0;padding:0;cursor:pointer}
.alarm:hover,.alarm:focus-visible{text-decoration:underline}

/* Consigne */
.dial{position:relative;width:100%;max-width:230px}
.dial-steps{position:absolute;left:0;right:0;bottom:0;display:flex;justify-content:center;gap:.8rem}

/* Puissance demandee : les segments choisis en couleur d'accent, la puissance reelle dessous en orange. */
/* La rangee tient dans la case : les segments et la puissance reelle se partagent la place entre - et +, au plus
   1,6 rem chacun, et restent alignes niveau pour niveau. */
.seg-row{display:flex;align-items:center;gap:8px;width:100%}
.step{flex:none}
.levels{flex:1;min-width:0;display:grid;gap:7px}
.segments,.real{display:flex;justify-content:center;gap:5px}
.seg,.real span{flex:1 1 0;min-width:0;max-width:1.6rem}
.seg{height:2.1rem;padding:0;border:1px solid var(--border);border-radius:var(--radius-sm);background:var(--surface-2);cursor:pointer}
.seg.on{background:var(--accent);border-color:var(--accent)}
.real span{height:5px;border-radius:999px;background:var(--border)}
.real span.on{background:var(--warn)}

/* Ambiante et fumees */
.chart{display:block;width:100%;height:64px;margin-top:auto}
.first .chart{flex:1;height:auto;min-height:64px;max-height:180px}
.chart .line{fill:none;stroke:var(--accent);stroke-width:2.5;vector-effect:non-scaling-stroke;stroke-linejoin:round;stroke-linecap:round}
.chart .area{fill:var(--accent-weak)}
.meter{margin-top:auto;height:10px;border-radius:999px;background:var(--border);overflow:hidden}
.meter span{display:block;height:100%;border-radius:inherit;background:var(--warn)}
.second .tile{min-height:170px}
.second .sub{margin-top:auto}

/* Ventilations */
.fan-list{display:grid;gap:12px}
.fan{display:flex;align-items:center;flex-wrap:wrap;gap:8px 12px}
.fan-name{min-width:6.5rem}
.modes{display:flex;flex-wrap:wrap;gap:6px}
.duct{display:flex;align-items:center;gap:8px;margin-left:auto}
.duct-temp{font-size:1.3rem;font-weight:700;font-variant-numeric:tabular-nums}
.duct-temp small{font-size:.85rem;font-weight:500;color:var(--muted);margin-left:2px}

.customize{display:grid;justify-items:end;gap:8px}
.choices{display:flex;flex-wrap:wrap;justify-content:flex-end;gap:8px}

@media (max-width:1000px){
  .first,.second{grid-template-columns:repeat(2,minmax(0,1fr))}
  .second .tile:last-child:nth-child(odd){grid-column:span 2}
}
@media (max-width:560px){
  .dash,.tiles{gap:12px}
  .cmds{width:100%}
  .cmds > *{flex:1;white-space:nowrap}
  .first .tile{min-height:0}
  .second .tile{min-height:130px}
  .state,.setpoint{grid-column:span 2}
  .state .body{flex-direction:row;justify-content:flex-start;flex-wrap:wrap;gap:8px 14px;text-align:left}
  .state-icon{width:2.6rem;height:2.6rem}
  .state-text,.alarm{font-size:1.35rem}
  .big{font-size:1.9rem}
  .seg-row .step{display:none}
  .seg,.real span{max-width:none}
  .seg{height:1.3rem}
}
</style>
