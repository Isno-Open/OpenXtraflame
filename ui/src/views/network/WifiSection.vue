<script setup lang="ts">
// Reseau › Wi-Fi : l'etat de la connexion, les reseaux voisins (scan) et le reseau a rejoindre. Le mot de passe
// enregistre n'est jamais reaffiche : vide, il reste inchange.
import { computed, ref } from 'vue';
import api from '../../api/index';
import type { AccessPoint } from '../../api/types';
import { useConfig } from '../../config';
import { saveAndRestart, state, toast } from '../../store';
import { fits, maxChars } from '../../limits';
import { t } from '../../i18n/index';
import { BUTTON, TONE } from '../../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';
import OpSelect, { type SelectOption } from '#isno-ui/components/OpSelect.vue';
import FactList, { type Fact } from '../../components/domain/FactList.vue';

/* Mode d'authentification « ouvert » d'un point d'acces (wifi_auth_mode_t WIFI_AUTH_OPEN). */
const AUTH_OPEN = 0;
const ssid = ref('');
const pass = ref('');
const chosen = ref<string | number>('');
const scanned = ref<AccessPoint[] | null>(null);
const scanning = ref(false);
const scanFailed = ref(false);
const saving = ref(false);
const { config, failed, load } = useConfig(c => { ssid.value = c.wifi_ssid || ''; });

async function scan(): Promise<void> {
  scanning.value = true; scanFailed.value = false;
  try { scanned.value = (await api.scan()).slice().sort((a, b) => b.rssi - a.rssi); }
  catch { scanned.value = null; scanFailed.value = true; }
  finally { scanning.value = false; }
}
const options = computed<SelectOption[]>(() => {
  if (scanning.value) return [{ value: '', label: t('Scan en cours...') }];
  if (scanFailed.value) return [{ value: '', label: t('Erreur scan') }];
  return [{ value: '', label: t('-- Choisir --') }, ...(scanned.value ?? []).map(ap => ({ value: ap.ssid, label: `${ap.auth > AUTH_OPEN ? '🔒 ' : ''}${ap.ssid} (${ap.rssi} dBm)` }))];
});
/* Choisir un reseau detecte remplit le SSID. */
function pick(value: string | number): void { if (value) ssid.value = String(value); }

async function save(): Promise<void> {
  const tooLong = [[ssid.value, 'wifi_ssid', 'SSID'], [pass.value, 'wifi_password', 'Mot de passe']] as const;
  const bad = tooLong.filter(([v, field]) => !fits(v, field)).map(([, , label]) => t(label));
  if (bad.length) { toast(t('Trop long : {0}', bad.join(', '))); return; }
  saving.value = true;
  if (!await saveAndRestart({ wifi_ssid: ssid.value, wifi_pwd: pass.value })) saving.value = false;
}
const wifi = computed(() => state.status?.wifi);
/* Le nom mDNS annonce par le module (openxtraflame-xxxx), vide tant qu'il n'a pas rejoint le reseau. */
const facts = computed<Fact[]>(() => [
  { label: t('Adresse IP'), value: wifi.value?.ip || '-' },
  { label: t('Adresse locale'), value: wifi.value?.hostname ? `${wifi.value.hostname}.local` : '-' },
]);
</script>

<template>
  <div class="grid">
    <OpCard :title="t('Statut Wi-Fi')">
      <div class="form">
        <OpStatline :tone="wifi?.connected ? TONE.ok : TONE.danger"><b>{{ wifi?.connected ? wifi.ssid : t('Déconnecté') }}</b></OpStatline>
        <FactList :facts="facts" />
      </div>
    </OpCard>
    <OpCard :title="t('Configuration Wi-Fi')" :sub="t('Connexion du module à ton réseau (2,4 GHz : l\'ESP32 ne voit pas le 5 GHz).')">
      <div class="form">
        <OpField :label="t('Réseau détecté')" control="ssid-select">
          <div class="row nowrap">
            <OpSelect id="ssid-select" v-model="chosen" :options="options" @update:model-value="pick" />
            <OpButton :disabled="scanning" @click="scan">{{ t('Scan') }}</OpButton>
          </div>
        </OpField>
        <div class="grid two">
          <OpField :label="t('SSID')" control="wifi-ssid" :hint="t('max {0} octets', maxChars('wifi_ssid'))">
            <input id="wifi-ssid" v-model="ssid" class="op-input" type="text" :maxlength="maxChars('wifi_ssid')" :placeholder="t('Nom du réseau')" autocomplete="off">
          </OpField>
          <OpField :label="t('Mot de passe')" control="wifi-pwd" :hint="t('max {0} octets', maxChars('wifi_password'))">
            <input id="wifi-pwd" v-model="pass" class="op-input" type="password" :maxlength="maxChars('wifi_password')" autocomplete="new-password"
                   :placeholder="config?.wifi_password_set ? t('•••••••• (défini, laisser vide pour ne pas changer)') : t('Mot de passe Wi-Fi')">
          </OpField>
        </div>
        <OpStatline v-if="failed" :tone="TONE.danger"><b>{{ t('Configuration non lue') }}</b> : {{ t('rien ne peut être enregistré pour l\'instant.') }}
          <OpButton small @click="load">{{ t('Réessayer') }}</OpButton></OpStatline>
        <div class="row end"><OpButton :variant="BUTTON.primary" :disabled="!config || saving" @click="save">{{ saving ? t('Sauvegarde...') : t('Sauver & redémarrer') }}</OpButton></div>
      </div>
    </OpCard>
  </div>
</template>

<style scoped>
.form{display:grid;gap:14px}
.nowrap{flex-wrap:nowrap}
</style>
