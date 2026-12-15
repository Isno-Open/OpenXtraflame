<script setup lang="ts">
// Reseau › MQTT : le pont vers Home Assistant. Broker (avec detection mDNS), identifiants, TLS, prefixe, nom du
// poele, decouverte Home Assistant et intervalle de publication. Le test de connexion essaie le broker saisi, sans
// rien enregistrer. Les secrets enregistres ne sont jamais reaffiches.
import { computed, reactive, ref } from 'vue';
import api from '../../api/index';
import { useConfig } from '../../config';
import { failureText, saveAndRestart, state, toast } from '../../store';
import { firmwareText, t } from '../../i18n/index';
import { BUTTON, TONE, type Tone } from '../../domain';
import { fits, maxChars, type TextField } from '../../limits';
import type { Message } from '../../i18n/index';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpSwitch from '#isno-ui/components/OpSwitch.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';

/* Port MQTT standard : celui que le firmware prend quand le formulaire n'en donne pas (handle_mqtt_test). */
const MQTT_DEFAULT_PORT = 1883;
/* publish_interval_ms est un uint16_t dans app_config_t. */
const INTERVAL_MAX_MS = 65535;
interface MqttForm { host: string; port: number | ''; user: string; pass: string; prefix: string; name: string; discovery: boolean; tls: boolean; interval: number | '' }
const form = reactive<MqttForm>({ host: '', port: '', user: '', pass: '', prefix: '', name: '', discovery: false, tls: false, interval: '' });
const { config, failed, load } = useConfig(c => {
  Object.assign(form, { host: c.mqtt_host, port: c.mqtt_port, user: c.mqtt_user, pass: '', prefix: c.mqtt_prefix, name: c.stove_name,
    discovery: c.ha_discovery, tls: c.mqtt_tls, interval: c.publish_interval_ms });
});
const connected = computed(() => !!state.status?.mqtt.connected);

const discovering = ref(false);
async function discover(): Promise<void> {
  discovering.value = true;
  try {
    const r = await api.mqttDiscover();
    if (r.host) {
      form.host = r.host;
      if (r.port) form.port = r.port;
      toast(t('Broker détecté : {0}', `${r.host}:${r.port ?? form.port}`));
    } else toast(r.message ? firmwareText(r.message) : t('Aucun broker MQTT trouvé sur le LAN'));
  } catch (e) { toast(t('Erreur mDNS : {0}', failureText(e))); }
  finally { discovering.value = false; }
}

const testing = ref(false);
const testResult = ref<{ tone: Tone; text: string } | null>(null);
/* Le mot de passe vide : le firmware essaie celui qui est enregistre (pas besoin de le retaper). */
/* Les champs texte et la place que le firmware leur donne : une saisie trop longue est refusee avant de partir. */
const TEXTS: { get: () => string; field: TextField; label: Message }[] = [
  { get: () => form.host, field: 'mqtt_host', label: 'Host' },
  { get: () => form.user, field: 'mqtt_username', label: 'Utilisateur' },
  { get: () => form.pass, field: 'mqtt_password', label: 'Mot de passe' },
  { get: () => form.prefix, field: 'mqtt_topic_prefix', label: 'Topic prefix' },
  { get: () => form.name, field: 'stove_name', label: 'Nom du poêle' },
];
function tooLong(): boolean {
  const bad = TEXTS.filter(x => !fits(x.get(), x.field)).map(x => t(x.label));
  if (bad.length) toast(t('Trop long : {0}', bad.join(', ')));
  return bad.length > 0;
}
async function test(): Promise<void> {
  if (tooLong()) return;
  testing.value = true; testResult.value = null;
  try {
    const r = await api.mqttTest({ host: form.host.trim(), port: typeof form.port === 'number' && form.port > 0 ? form.port : MQTT_DEFAULT_PORT,
      user: form.user, pwd: form.pass, tls: form.tls });
    testResult.value = { tone: r.ok ? TONE.ok : TONE.danger, text: firmwareText(r.message) };
    toast(firmwareText(r.message));
  } catch (e) {
    testResult.value = { tone: TONE.danger, text: failureText(e) };
    toast(t('Erreur pendant le test : {0}', failureText(e)));
  } finally { testing.value = false; }
}

const saving = ref(false);
async function save(): Promise<void> {
  if (tooLong()) return;
  const port = form.port, interval = form.interval;
  if (typeof port !== 'number' || !Number.isInteger(port) || port <= 0) { toast(t('Valeur invalide : {0}', t('Port'))); return; }
  if (typeof interval !== 'number' || !Number.isInteger(interval) || interval <= 0 || interval > INTERVAL_MAX_MS) {
    toast(t('Valeur invalide : {0}', t('Intervalle publish MQTT (ms)'))); return;
  }
  saving.value = true;
  const ok = await saveAndRestart({
    mqtt_host: form.host, mqtt_port: port, mqtt_user: form.user, mqtt_pwd: form.pass, mqtt_prefix: form.prefix, mqtt_tls: form.tls,
    stove_name: form.name, ha_discovery: form.discovery, publish_interval_ms: interval,
  });
  if (!ok) saving.value = false;
}
</script>

<template>
  <OpCard :title="t('Broker MQTT local')" :sub="t('Le pont vers Home Assistant : le module publie l\'état du poêle et reçoit les commandes.')">
    <div class="form">
      <OpStatline :tone="connected ? TONE.ok : TONE.danger"><b>{{ connected ? t('Connecté') : t('Déconnecté') }}</b><template v-if="config?.mqtt_host"> · {{ config.mqtt_host }}</template></OpStatline>
      <div class="grid two">
        <OpField :label="t('Host')" control="mqtt-host" :hint="t('max {0} octets', maxChars('mqtt_host'))">
          <input id="mqtt-host" v-model="form.host" class="op-input mono" type="text" :maxlength="maxChars('mqtt_host')" placeholder="192.168.1.10" autocomplete="off">
          <div class="row"><OpButton small :variant="BUTTON.ghost" :disabled="discovering" @click="discover">{{ discovering ? 'mDNS…' : t('Détecter HA') }}</OpButton></div>
        </OpField>
        <OpField :label="t('Port')" control="mqtt-port"><input id="mqtt-port" v-model.number="form.port" class="op-input" type="number" min="1" step="1"></OpField>
        <OpField :label="t('Utilisateur')" control="mqtt-user" :hint="t('max {0} octets', maxChars('mqtt_username'))">
          <input id="mqtt-user" v-model="form.user" class="op-input" type="text" :maxlength="maxChars('mqtt_username')" autocomplete="off"
                 :placeholder="config?.mqtt_user_set ? t('Utilisateur défini (laisser vide pour ne pas changer)') : t('Utilisateur (=souvent le user HA)')">
        </OpField>
        <OpField :label="t('Mot de passe')" control="mqtt-pwd" :hint="t('max {0} octets', maxChars('mqtt_password'))">
          <input id="mqtt-pwd" v-model="form.pass" class="op-input" type="password" :maxlength="maxChars('mqtt_password')" autocomplete="new-password"
                 :placeholder="config?.mqtt_password_set ? t('•••••••• (défini, laisser vide pour ne pas changer)') : t('Mot de passe MQTT (optionnel)')">
        </OpField>
        <OpField :label="t('Topic prefix')" control="mqtt-prefix" :hint="t('max {0} octets', maxChars('mqtt_topic_prefix'))">
          <input id="mqtt-prefix" v-model="form.prefix" class="op-input mono" type="text" :maxlength="maxChars('mqtt_topic_prefix')" autocomplete="off">
        </OpField>
        <OpField :label="t('Nom du poêle')" control="stove-name" :hint="t('Le nom du poêle dans Home Assistant.')">
          <input id="stove-name" v-model="form.name" class="op-input" type="text" :maxlength="maxChars('stove_name')" autocomplete="off">
        </OpField>
        <OpField :label="t('Intervalle publish MQTT (ms)')" control="publish-interval">
          <input id="publish-interval" v-model.number="form.interval" class="op-input" type="number" min="1" :max="INTERVAL_MAX_MS" step="1">
        </OpField>
      </div>
      <OpSwitch v-model="form.discovery">{{ t('Home Assistant MQTT Discovery') }}</OpSwitch>
      <OpSwitch v-model="form.tls">{{ t('Utiliser TLS') }}</OpSwitch>
      <div class="row">
        <OpButton :disabled="testing" @click="test">{{ testing ? t('Test...') : t('Tester la connexion') }}</OpButton>
        <OpStatline v-if="testResult" :tone="testResult.tone" role="status">{{ testResult.text }}</OpStatline>
      </div>
      <p class="hint">{{ t('Laisse le mot de passe vide pour tester avec le mdp déjà stocké (=utile pour vérifier que le broker répond sans avoir à retaper).') }}</p>
      <OpStatline v-if="failed" :tone="TONE.danger"><b>{{ t('Configuration non lue') }}</b> : {{ t('rien ne peut être enregistré pour l\'instant.') }}
        <OpButton small @click="load">{{ t('Réessayer') }}</OpButton></OpStatline>
      <div class="row end"><OpButton :variant="BUTTON.primary" :disabled="!config || saving" @click="save">{{ saving ? t('Sauvegarde...') : t('Sauver & redémarrer') }}</OpButton></div>
    </div>
  </OpCard>
</template>

<style scoped>
.form{display:grid;gap:14px}
</style>
