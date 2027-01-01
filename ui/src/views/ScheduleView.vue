<script setup lang="ts">
// Programmations : le chrono hebdomadaire du poele (4 programmes : actif, debut, fin, consigne, puissance quand le
// type en a une, jours), lu dans son
// EEPROM et ecrit par POST /api/chrono. Relu toutes les 10 s pour voir un changement fait ailleurs (Home Assistant,
// ecran du poele), sauf tant qu'une modification n'est pas enregistree. La consigne d'un programme a les bornes du
// type en service (chrono_temp_min / chrono_temp_max : l'eau sur chaudiere et hydros, pas la consigne ambiante).
//
// Mise en page : le cadran 24 h (jour affiche, programme choisi) a cote de la liste sur grand ecran, au-dessus sur
// telephone. Le programme choisi est deplie (heures, consigne, puissance, jours) ; les autres tiennent sur une ligne.
// La barre d'enregistrement reste en bas de l'ecran et compte les modifications pas encore envoyees.
//
// duct : 0 pour le chrono du poele, 1 ou 2 pour celui d'un canal de ventilation (meme ecran, sans consigne ni
// puissance : un programme de canal n'a que ses heures, ses jours et son activation ; GET /api/chrono?duct=N). Le
// firmware le rend en lecture seule (read_only) tant que l'ecriture de la banque EEPROM 1 n'a pas ete essayee sur un
// poele : l'ecran montre alors les programmes sans rien proposer de modifier. loaded faux : le module ne les a pas
// encore lus, l'ecran reste sur « Chargement... » et redemande a la relecture suivante. « Recharger depuis poêle »
// y demande au module de relire le canal sur le poele (une vingtaine de secondes) : tant que reading est vrai, la
// barre le dit et l'ecran redemande toutes les READING_MS.
import { computed, onActivated, onDeactivated, onUnmounted, ref } from 'vue';
import api from '../api/index';
import type { ChronoProgram, ChronoProgramUpdate } from '../api/types';
import { failureText, state } from '../store';
import { firmwareText, t } from '../i18n/index';
import type { Message } from '../i18n/dict';
import { BUTTON } from '../domain';
import { DAY_MIN, OFF, fmtSpan, spanMin, toMin } from '../chrono';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpSwitch from '#isno-ui/components/OpSwitch.vue';
import OpChip from '#isno-ui/components/OpChip.vue';
import OpField from '#isno-ui/components/OpField.vue';
import ChronoDial from '../components/domain/ChronoDial.vue';

const props = withDefaults(defineProps<{ duct?: number }>(), { duct: 0 });
/* Le prefixe des id des champs : celui du poele garde « chrono », un canal a le sien (canN). */
const idp = props.duct ? `can${props.duct}` : 'chrono';
const REFRESH_MS = 10000;
const RELOAD_AFTER_SAVE_MS = 2000;
const READING_MS = 2000;
const programs = ref<ChronoProgram[] | null>(null);
const readOnly = ref(false);
const reading = ref(false);
/* De quand datent les programmes d'un canal (age_s du module) : la barre le dit, la valeur affichee n'est pas
   forcement celle du poele a l'instant. */
const age = ref<number | null>(null);
const ageText = computed(() => (age.value === null ? '' : age.value < 60 ? t('lu à l\'instant') : t('lu il y a {0} min', Math.floor(age.value / 60))));
let follow: ReturnType<typeof setTimeout> | undefined;
let active = false;   // l'ecran est affiche (KeepAlive : entre onActivated et onDeactivated)
const result = ref('');
/* Modifs pas encore enregistrees : la relecture automatique ne doit pas les ecraser. Remis a faux par le
   rechargement manuel (on abandonne les modifs) et des qu'un enregistrement reussit, sauf si une modif a ete faite
   pendant l'envoi (edits les compte). */
let dirty = false, edits = 0;
/* Une modif efface le resultat du dernier enregistrement : la barre recompte les modifs en attente au lieu de
   laisser « 3 écritures » (ou une erreur) qui ne vaut plus pour ce qui est a l'ecran. */
const edited = (): void => { dirty = true; edits++; result.value = ''; };

/* Ce que le poele avait a la derniere lecture : la barre compte les valeurs qui en different. */
const fields = (p: ChronoProgram): unknown[] => [p.enabled, p.start, p.stop, p.temp_c, p.power, ...p.days.map(d => d.enabled)];
const snapshot = ref(new Map<number, unknown[]>());
/* Une valeur peut-etre ecrite (envoi en partie refuse) : differente de toute valeur affichee. */
const UNCONFIRMED = Symbol('non confirme');
const changes = computed(() => (programs.value ?? []).reduce((n, p) => {
  const was = snapshot.value.get(p.id);
  return n + (was ? fields(p).filter((v, i) => v !== was[i]).length : 0);
}, 0));

/* Cadran : le jour affiche (aujourd'hui au depart, lundi = 0 comme days[]) et le programme qu'on regle (le premier
   actif au chargement). Ses poignees changent les memes heures que les listes. */
const day = ref((new Date().getDay() + 6) % 7);
const selected = ref<number | null>(null);

async function load(refresh = false): Promise<void> {
  if (dirty) return;
  const d = await api.chrono(props.duct, refresh).catch(() => null);
  if (!d || dirty) return;   // une modif pendant la lecture
  reading.value = d.reading === true;
  clearTimeout(follow);
  /* Une reponse arrivee apres la sortie de l'ecran ne relance pas le suivi : la vue cachee ne doit rien demander. */
  if (reading.value && active) follow = setTimeout(() => { void load(); }, READING_MS);
  if (d.loaded === false) return;   // pas encore lu par le module
  age.value = d.age_s ?? null;
  readOnly.value = d.read_only === true;
  programs.value = d.programs;
  snapshot.value = new Map(d.programs.map(p => [p.id, fields(p)]));
  if (selected.value === null) selected.value = (d.programs.find(p => p.enabled) ?? d.programs[0])?.id ?? null;
}
function dialChange(id: number, field: TimeField, value: string): void {
  if (readOnly.value) return;
  const p = programs.value?.find(x => x.id === id);
  if (p) setTime(p, field, value);
}
function reload(): void { dirty = false; result.value = ''; load(props.duct > 0); }

/* « OFF » a la place d'une heure, comme sur la telecommande (apres 23:50) : le firmware le rend et l'accepte
   tel quel (octet 144). Decocher OFF rend l'heure qu'avait le champ avant, ou 00:00. */
type TimeField = 'start' | 'stop';
const TIME_FIELDS: { field: TimeField; label: Message }[] = [{ field: 'start', label: 'Début' }, { field: 'stop', label: 'Fin' }];
const lastTime = new Map<string, string>();
function setTime(p: ChronoProgram, field: TimeField, value: string): void { p[field] = value; edited(); }

/* Le poele garde une heure de programme sur un octet, en dizaines de minutes depuis minuit (0..143, 144 = OFF) :
   aucun type n'accepte la minute (bornes 0 a 144 dans la table du module d'origine). Heure et minutes se choisissent
   donc dans deux listes, minutes de 10 en 10 : la page ne peut pas proposer une heure que le poele arrondirait. */
const HOURS = Array.from({ length: 24 }, (_, i) => String(i).padStart(2, '0'));
const MINUTES = ['00', '10', '20', '30', '40', '50'];
const hourOf = (v: string): string => (v === OFF ? '' : v.slice(0, 2));
const minuteOf = (v: string): string => (v === OFF ? '' : String(Math.floor(Number(v.slice(3, 5)) / 10) * 10).padStart(2, '0'));
function setPart(p: ChronoProgram, field: TimeField, part: 'h' | 'm', value: string): void {
  const cur = p[field] === OFF ? '00:00' : p[field];
  setTime(p, field, `${part === 'h' ? value : hourOf(cur)}:${part === 'm' ? value : minuteOf(cur)}`);
}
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
/* Boutons - / + : un degre, un niveau, dans les bornes du type. */
function bumpTemp(p: ChronoProgram, d: number): void {
  if (p.temp_c === undefined) return;
  const lo = state.status?.stove.chrono_temp_min ?? -Infinity, hi = state.status?.stove.chrono_temp_max ?? Infinity;
  const v = Math.min(hi, Math.max(lo, (Number(p.temp_c) || 0) + d));
  if (v !== p.temp_c) { p.temp_c = v; edited(); }
}
function bumpPower(p: ChronoProgram, d: number): void {
  const levels = powerLevels();
  const v = Math.min(levels.at(-1) ?? 5, Math.max(levels[0] ?? 1, (p.power ?? 0) + d));
  if (v !== p.power) { p.power = v; edited(); }
}

/* Jours d'un coup : tous, du lundi au vendredi, le week-end. */
const PRESETS: { label: Message; days: boolean[] }[] = [
  { label: 'Tous les jours', days: [true, true, true, true, true, true, true] },
  { label: 'Lun-Ven', days: [true, true, true, true, true, false, false] },
  { label: 'Week-end', days: [false, false, false, false, false, true, true] },
];
const isPreset = (p: ChronoProgram, days: boolean[]): boolean => p.days.every((d, i) => d.enabled === days[i]);
function setDays(p: ChronoProgram, days: boolean[]): void {
  if (isPreset(p, days)) return;
  p.days.forEach((d, i) => { d.enabled = days[i] ?? false; });
  edited();
}

/* Avertissements d'un programme actif : aucun jour coche (il ne tournerait jamais), ou un autre programme actif
   qui tourne en meme temps. Les plages se comparent sur la semaine : un programme qui passe minuit commence le jour
   coche et finit le lendemain (lundi 22:00 -> mardi 06:00, comme sur le cadran ; dimanche finit lundi). Rien n'est
   bloque : le poele accepte ces reglages, la page les signale. */
const WEEK_MIN = 7 * DAY_MIN;
function ranges(p: ChronoProgram): [number, number][] {
  const s = toMin(p.start), e = toMin(p.stop);
  if (s === null || e === null || s === e) return [];
  const len = (e - s + DAY_MIN) % DAY_MIN;
  return p.days.flatMap((d, i): [number, number][] => {
    if (!d.enabled) return [];
    const a = i * DAY_MIN + s, b = a + len;
    return b <= WEEK_MIN ? [[a, b]] : [[a, WEEK_MIN], [0, b - WEEK_MIN]];
  });
}
function warning(p: ChronoProgram): string {
  if (!p.enabled) return '';
  if (!p.days.some(d => d.enabled)) return t('Actif mais aucun jour coché : il ne démarrera pas.');
  for (const o of programs.value ?? []) {
    if (o.id === p.id || !o.enabled) continue;
    if (ranges(p).some(([a, b]) => ranges(o).some(([c, d]) => a < d && c < b)))
      return t('Chevauche P{0} ({1} → {2}).', o.id, o.start, o.stop);
  }
  return '';
}

/* Copier un programme sur un autre : heures, consigne, puissance, jours. L'activation de la cible ne change pas. */
function copyTo(from: ChronoProgram, id: number): void {
  const to = programs.value?.find(x => x.id === id);
  if (!to) return;
  to.start = from.start; to.stop = from.stop;
  if (from.temp_c !== undefined && to.temp_c !== undefined) to.temp_c = from.temp_c;
  if (from.power !== undefined && to.power !== undefined) to.power = from.power;
  to.days.forEach((d, i) => { d.enabled = from.days[i]?.enabled ?? false; });
  edited();
  selected.value = id;
}

function summary(p: ChronoProgram): string {
  const len = spanMin(p.start, p.stop);
  return [`${p.start} → ${p.stop}${len !== null ? ` (${fmtSpan(len)})` : ''}`,
    ...(p.temp_c !== undefined ? [`${p.temp_c} °C`] : []),
    ...(p.power !== undefined ? [`${t('Puissance')} ${p.power}`] : [])].join(' · ');
}
/* Les champs du programme deplie : debut et fin, puis consigne et puissance quand il en a. */
function fieldCount(p: ChronoProgram): string {
  return ['two', 'three', 'four'][Number(p.temp_c !== undefined) + Number(p.power !== undefined)] ?? 'four';
}

async function save(): Promise<void> {
  if (!programs.value || readOnly.value) return;
  const sent = edits;
  /* Ce qui part : si l'envoi reussit, c'est la nouvelle reference de la barre, sans attendre la relecture (une
     modif faite entre-temps la retarde). Sinon, revenir a 3 apres avoir envoye 4 ne compterait pour rien. */
  const sentFields = new Map(programs.value.map(p => [p.id, fields(p)]));
  const payload: ChronoProgramUpdate[] = programs.value.map(p => ({
    id: p.id, enabled: p.enabled, start: p.start, stop: p.stop, temp_c: p.temp_c, power: p.power,
    days: p.days.map(d => d.enabled),
  }));
  /* Envoi peut-etre en partie ecrit (reponse partielle, ou perdue en route) : on ne sait pas quels champs sont
     passes. Chaque champ envoye qui differait de la reference devient « non confirme » : il compte comme modifie,
     quelle que soit la valeur affichee, jusqu'a un envoi reussi ou une relecture. Revenir a 3 apres un 4
     peut-etre ecrit compte donc toujours. */
  const unconfirm = (): void => {
    const next = new Map(snapshot.value);
    for (const [id, now] of sentFields) {
      const was = snapshot.value.get(id);
      if (was) next.set(id, was.map((v, i) => (v === now[i] ? v : UNCONFIRMED)));
    }
    snapshot.value = next;
  };
  /* Le resultat d'un envoi ne s'affiche que si rien n'a ete modifie pendant : sinon la barre doit compter les
     modifications faites depuis, pas dire « 3 écritures ». */
  const say = (text: string): void => { if (edits === sent) result.value = text; };
  result.value = t('Envoi...');
  try {
    const r = await api.saveChrono(payload);
    /* Une ecriture refusee par le module (file pleine, valeur hors bornes) : les modifs restent dans la page. */
    say(r.ok ? t('{0} écritures', r.writes)
      : r.failed ? t('{0} écritures non envoyées au poêle : enregistre à nouveau', r.failed) : t('erreur'));
    if (r.ok) {
      snapshot.value = sentFields;
      if (edits === sent) dirty = false;
      setTimeout(load, RELOAD_AFTER_SAVE_MS);
    } else if (r.writes > 0) unconfirm();
  } catch (e) {
    /* Reponse perdue : le module a pu ecrire avant que la connexion tombe. */
    unconfirm();
    say(failureText(e));
  }
}

/* L'ecran reste monte hors de son onglet (KeepAlive dans App.vue) : la relecture ne tourne que quand il est
   affiche, et reprend a son retour, sans ecraser une modification pas encore enregistree. */
let timer: ReturnType<typeof setInterval> | undefined;
function stop(): void { clearInterval(timer); timer = undefined; clearTimeout(follow); }
function leave(): void { active = false; stop(); }
onActivated(() => { stop(); active = true; load(); timer = setInterval(() => { if (!document.hidden) load(); }, REFRESH_MS); });
onDeactivated(leave);
onUnmounted(leave);
</script>

<template>
  <OpCard :title="duct ? t('Chrono du canal {0}', duct) : t('Chrono programmateur hebdo')"
          :sub="duct ? t('Quand la ventilation du canal {0} fonctionne. Programmes lus dans le poêle : pour l\'instant ils se règlent à la télécommande.', duct) : t('Les programmes enregistrés sont écrits dans le poêle.')">
    <p v-if="state.status?.stove.read_only" class="hint">{{ t('Lecture seule : les programmes sont affichés, rien ne s\'écrit dans le poêle.') }}</p>
    <!-- chrono_supported vaut pour le chrono du poele ; celui d'un canal est declare a part (chrono_ducts). -->
    <p v-if="!duct && state.status?.stove.chrono_supported === false" class="hint">{{ t('Les programmes horaires ne sont pas déclarés pour ce type de poêle : rien ne s\'y écrit.') }}</p>
    <p v-else-if="!programs" class="hint">{{ t('Chargement...') }}</p>
    <div v-else class="layout">
      <section class="dial-box">
        <div class="days-bar" role="group" :aria-label="t('Jour affiché')">
          <OpChip v-for="(d, i) in programs[0]?.days ?? []" :key="i" :on="day === i" @click="day = i">{{ firmwareText(d.name) }}</OpChip>
        </div>
        <ChronoDial :programs="programs" :day="day" :day-name="firmwareText(programs[0]?.days[day]?.name ?? '')"
                    :selected="selected" @select="selected = $event" @change="dialChange" />
      </section>

      <section class="list">
        <article v-for="p in programs" :key="p.id" class="program" :class="{ chosen: selected === p.id, off: !p.enabled }" :style="{ '--p': `var(--prog-${p.id})` }">
          <header class="head">
            <button type="button" class="name" :aria-pressed="selected === p.id" :aria-expanded="selected === p.id"
                    :title="t('Régler sur le cadran')" @click="selected = p.id">P{{ p.id }}</button>
            <OpSwitch v-model="p.enabled" :disabled="readOnly" @update:model-value="edited">{{ p.enabled ? t('Actif') : t('Non actif') }}</OpSwitch>
            <button v-if="selected !== p.id" type="button" class="peek" @click="selected = p.id">
              <span class="summary">{{ summary(p) }}</span><span class="chev" aria-hidden="true" />
            </button>
          </header>
          <p v-if="warning(p)" class="warn" role="note">{{ warning(p) }}</p>

          <div v-show="selected === p.id" class="body">
            <p class="range">{{ summary(p) }}</p>
            <div v-if="!readOnly" class="grid" :class="fieldCount(p)">
              <OpField v-for="f in TIME_FIELDS" :key="f.field" :label="t(f.label)" :control="`${idp}-${p.id}-${f.field}`">
                <div class="time">
                  <select :id="`${idp}-${p.id}-${f.field}`" :value="hourOf(p[f.field])" :disabled="p[f.field] === OFF" class="op-input"
                          @change="setPart(p, f.field, 'h', ($event.target as HTMLSelectElement).value)">
                    <option v-if="p[f.field] === OFF" value="">--</option>
                    <option v-for="h in HOURS" :key="h" :value="h">{{ h }}</option>
                  </select>
                  <span class="colon">:</span>
                  <select :id="`${idp}-${p.id}-${f.field}-min`" :aria-label="t(f.label)" :value="minuteOf(p[f.field])" :disabled="p[f.field] === OFF" class="op-input"
                          @change="setPart(p, f.field, 'm', ($event.target as HTMLSelectElement).value)">
                    <option v-if="p[f.field] === OFF" value="">--</option>
                    <option v-for="m in MINUTES" :key="m" :value="m">{{ m }}</option>
                  </select>
                  <label class="off-box"><input :id="`${idp}-${p.id}-${f.field}-off`" type="checkbox" :checked="p[f.field] === OFF"
                         @change="toggleOff(p, f.field, ($event.target as HTMLInputElement).checked)">OFF</label>
                </div>
              </OpField>
              <OpField v-if="p.temp_c !== undefined" :label="t('Consigne (°C)')" :control="`${idp}-${p.id}-temp`">
                <div class="stepper">
                  <button type="button" class="step" :aria-label="`${t('Consigne (°C)')} -1`" @click="bumpTemp(p, -1)">−</button>
                  <input :id="`${idp}-${p.id}-temp`" v-model.number="p.temp_c" class="op-input" type="number" step="1"
                         :min="state.status?.stove.chrono_temp_min" :max="state.status?.stove.chrono_temp_max" @input="edited">
                  <button type="button" class="step" :aria-label="`${t('Consigne (°C)')} +1`" @click="bumpTemp(p, 1)">+</button>
                </div>
              </OpField>
              <!-- Puissance du programme, comme sur la telecommande : seulement quand le type en a une. -->
              <OpField v-if="p.power !== undefined" :label="t('Puissance')" :control="`${idp}-${p.id}-power`">
                <div class="stepper">
                  <button type="button" class="step" :aria-label="`${t('Puissance')} -1`" @click="bumpPower(p, -1)">−</button>
                  <select :id="`${idp}-${p.id}-power`" v-model.number="p.power" class="op-input" @change="edited">
                    <option v-for="n in powerLevels()" :key="n" :value="n">{{ n }}</option>
                  </select>
                  <button type="button" class="step" :aria-label="`${t('Puissance')} +1`" @click="bumpPower(p, 1)">+</button>
                </div>
              </OpField>
            </div>
            <div class="days">
              <OpChip v-for="(d, i) in p.days" :key="i" :on="d.enabled" :disabled="readOnly" @click="d.enabled = !d.enabled; edited()">{{ firmwareText(d.name) }}</OpChip>
            </div>
            <div v-if="!readOnly" class="presets">
              <button v-for="pr in PRESETS" :key="pr.label" type="button" class="preset" :class="{ on: isPreset(p, pr.days) }"
                      @click="setDays(p, pr.days)">{{ t(pr.label) }}</button>
            </div>
            <div v-if="!readOnly" class="copy">
              <span>{{ t('Copier sur') }}</span>
              <button v-for="o in programs.filter(x => x.id !== p.id)" :key="o.id" type="button" class="preset"
                      @click="copyTo(p, o.id)">P{{ o.id }}</button>
            </div>
          </div>
        </article>
      </section>
    </div>

    <!-- Un canal n'a que des lectures dans sa barre (relire, age) : elle reste en lecture seule du module. -->
    <footer v-if="duct || (state.status?.stove.chrono_supported !== false && !state.status?.stove.read_only)" class="savebar">
      <span class="state" :class="{ pending: changes > 0 }" role="status">
        {{ readOnly ? (reading ? t('Lecture du poêle...') : [t('Lecture seule'), ageText].filter(Boolean).join(' · ')) : result || (changes > 0 ? t('{0} modifications non enregistrées', changes) : t('Aucune modification')) }}
      </span>
      <OpButton :variant="BUTTON.ghost" @click="reload">{{ t('Recharger depuis poêle') }}</OpButton>
      <OpButton v-if="!readOnly" :variant="BUTTON.primary" :disabled="!programs" @click="save">{{ t('Enregistrer chrono') }}</OpButton>
    </footer>
  </OpCard>
</template>

<style scoped>
.layout{display:grid;gap:var(--gap);--prog-1:#3d8bff;--prog-2:#2ec4b6;--prog-3:#f472b6;--prog-4:#fb923c}
/* Une couleur par programme, la meme sur le cadran et sur la fiche. */
:root[data-theme="light"] .layout{--prog-1:#1d6fe0;--prog-2:#0e9488;--prog-3:#db2777;--prog-4:#ea580c}
.layout>*,.program,.head{min-width:0}   /* un resume sur une ligne n'elargit pas la page */
.days-bar .op-chip,.days .op-chip{flex:1 1 0;min-width:0;padding:6px 0;justify-content:center;font-size:.82rem}
.days-bar,.days{flex-wrap:nowrap !important;gap:4px !important;max-width:420px;width:100%;margin:0 auto}
.days{margin:0}
.body,.grid{grid-template-columns:minmax(0,1fr)}
.body :deep(.op-field){min-width:0}
@media (min-width:900px){.layout{grid-template-columns:minmax(320px,1fr) minmax(0,1.15fr);align-items:start}.dial-box{position:sticky;top:12px}}
.dial-box{display:grid;gap:12px;padding:16px;border:1px solid var(--border);border-radius:var(--radius);background:var(--surface-2)}
.days-bar{display:flex;flex-wrap:wrap;justify-content:center;gap:6px}
.list{display:grid;gap:10px;align-content:start}
.program{border:1px solid var(--border);border-radius:var(--radius-sm);background:var(--surface-2);transition:border-color .15s,box-shadow .15s}
.program.chosen{border-color:var(--p);box-shadow:0 0 0 1px color-mix(in srgb,var(--p) 42%,transparent),0 0 24px color-mix(in srgb,var(--p) 16%,transparent)}
.head{display:flex;align-items:center;gap:10px;padding:12px 14px;flex-wrap:wrap}
.name{font-size:.95rem;font-weight:700;padding:4px 10px;border-radius:8px;border:1px solid color-mix(in srgb,var(--p) 50%,transparent);background:var(--surface);color:var(--p);cursor:pointer}
.program.chosen .name{background:color-mix(in srgb,var(--p) 16%,transparent);border-color:var(--p);color:var(--p)}
.peek{flex:1 1 220px;display:flex;align-items:center;justify-content:flex-end;gap:10px;min-width:0;background:none;border:0;color:var(--muted);font:inherit;font-size:.88rem;cursor:pointer;text-align:right;padding:0}
.summary{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-variant-numeric:tabular-nums}
.program.off .summary{opacity:.75}
.chev{width:8px;height:8px;border-right:2px solid currentColor;border-bottom:2px solid currentColor;transform:rotate(45deg) translateY(-2px);flex:none}
.body{display:grid;gap:12px;padding:0 14px 14px}
.range{margin:0;font-size:1.05rem;font-weight:650;font-variant-numeric:tabular-nums}
.grid{display:grid;gap:10px}
@media (min-width:620px){.grid.two,.grid.three,.grid.four{grid-template-columns:repeat(2,minmax(0,1fr))}}
.time{display:flex;align-items:center;gap:4px}
.time .op-input{flex:1;min-width:0}
.colon{font-weight:600}
.off-box{display:flex;align-items:center;gap:4px;margin-left:4px;font-size:.85rem;white-space:nowrap}
.stepper{display:flex;align-items:center;gap:6px}
.stepper .op-input{flex:1;min-width:0;text-align:center}
.step{flex:none;width:34px;height:34px;border-radius:50%;border:1px solid var(--border);background:var(--surface);color:var(--text);font-size:1.1rem;line-height:1;cursor:pointer}
.step:hover{border-color:var(--accent-line);color:var(--accent)}
.days{display:flex;flex-wrap:wrap;gap:6px}
.presets{display:flex;flex-wrap:wrap;gap:6px}
.preset{padding:4px 12px;border-radius:999px;border:1px dashed var(--border);background:none;color:var(--muted);font:inherit;font-size:.8rem;cursor:pointer}
.preset.on{border-style:solid;border-color:var(--accent-line);color:var(--accent)}
.copy{display:flex;flex-wrap:wrap;align-items:center;gap:6px;font-size:.8rem;color:var(--muted)}
.warn{margin:0 14px 12px;padding:8px 12px;border-radius:var(--radius-sm);border:1px solid color-mix(in srgb,var(--warn) 40%,transparent);background:color-mix(in srgb,var(--warn) 12%,transparent);color:var(--warn);font-size:.82rem;font-weight:550}
.savebar{position:sticky;bottom:0;z-index:2;display:flex;flex-wrap:wrap;align-items:center;justify-content:flex-end;gap:10px;margin:var(--gap) calc(-1 * var(--pad)) calc(-1 * var(--pad));padding:12px var(--pad);border-top:1px solid var(--border);background:var(--surface);border-radius:0 0 var(--radius) var(--radius)}
.state{margin-right:auto;font-size:.88rem;color:var(--muted)}
/* Telephone : la barre d'onglets est fixee en bas (OpTabs), la barre d'enregistrement se pose juste au-dessus. */
@media (max-width:640px){
  .savebar{bottom:82px;border-radius:var(--radius-sm);margin:var(--gap) 0 0;border:1px solid var(--border);box-shadow:var(--shadow);padding:10px 12px}
  .state{flex:1 1 100%;text-align:center}
  .savebar :deep(.op-btn){flex:1 1 0}
}
.state.pending{color:var(--warn);font-weight:600}
</style>
