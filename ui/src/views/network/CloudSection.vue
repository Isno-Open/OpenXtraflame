<script setup lang="ts">
// Reseau › Cloud : la connexion au cloud Extraflame (TotalControl 2), en parallele du pont Home Assistant local.
// Seulement sur la carte d'origine (cloud_supported) : App.vue ne propose pas la section ailleurs.
import { reactive, ref } from 'vue';
import { useConfig } from '../../config';
import { saveAndRestart, toast } from '../../store';
import { fits, maxChars } from '../../limits';
import { t } from '../../i18n/index';
import { BUTTON, TONE } from '../../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpSwitch from '#isno-ui/components/OpSwitch.vue';
import OpBadge from '#isno-ui/components/OpBadge.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';

const form = reactive({ enabled: false, username: '', password: '' });
const { config, failed, load } = useConfig(c => { Object.assign(form, { enabled: c.cloud_enabled, username: c.tc2_username ?? '', password: '' }); });
const saving = ref(false);
async function save(): Promise<void> {
  const bad = ([[form.username, 'tc2_username', 'Email TotalControl 2'], [form.password, 'tc2_password', 'Mot de passe TotalControl 2']] as const)
    .filter(([v, field]) => !fits(v, field)).map(([, , label]) => t(label));
  if (bad.length) { toast(t('Trop long : {0}', bad.join(', '))); return; }
  saving.value = true;
  if (!await saveAndRestart({ cloud_enabled: form.enabled, tc2_username: form.username, tc2_password: form.password })) saving.value = false;
}
</script>

<template>
  <OpCard :title="t('Cloud Extraflame (=TotalControl 2)')">
    <template #actions><OpBadge :tone="TONE.warning">BETA</OpBadge></template>
    <div class="form">
      <p class="hint">{{ t('Active la connexion sortante vers {0} en parallèle du bridge HA local. Permet à l\'app {1} officielle de continuer à voir le poêle.', 'mqtt.extraflame.it:8883', 'TotalControl 2') }}
        {{ t('Nécessite un compte TotalControl 2 (=même credentials que l\'app mobile) car le firmware récupère l\'ID interne du poêle via REST {0}.', 'appapi.extraflame.it/auth') }}</p>
      <OpSwitch v-model="form.enabled">{{ t('Activer connexion cloud Extraflame') }}</OpSwitch>
      <div class="grid two">
        <OpField :label="t('Email TotalControl 2')" control="tc2-username">
          <input id="tc2-username" v-model="form.username" class="op-input" type="email" :maxlength="maxChars('tc2_username')" :placeholder="t('ex : tonmail@exemple.com')" autocomplete="username">
        </OpField>
        <OpField :label="t('Mot de passe TotalControl 2')" control="tc2-password">
          <input id="tc2-password" v-model="form.password" class="op-input" type="password" :maxlength="maxChars('tc2_password')" autocomplete="current-password"
                 :placeholder="config?.tc2_password_set ? t('(mot de passe déjà enregistré)') : t('(laisse vide pour ne pas changer)')">
        </OpField>
        <OpField :label="t('Poêle détecté')" control="tc2-stove-id">
          <input id="tc2-stove-id" class="op-input mono" readonly :value="config?.tc2_stove_id ?? ''" :placeholder="t('rempli après 1er fetch réussi')">
        </OpField>
        <OpField :label="t('Modèle Omnyvore')" control="tc2-stove-model">
          <input id="tc2-stove-model" class="op-input mono" readonly :value="config?.tc2_stove_model ?? ''" :placeholder="t('rempli après 1er fetch réussi')">
        </OpField>
      </div>
      <OpStatline v-if="failed" :tone="TONE.danger"><b>{{ t('Configuration non lue') }}</b> : {{ t('rien ne peut être enregistré pour l\'instant.') }}
        <OpButton small @click="load">{{ t('Réessayer') }}</OpButton></OpStatline>
      <div class="row end"><OpButton :variant="BUTTON.primary" :disabled="!config || saving" @click="save">{{ saving ? t('Sauvegarde...') : t('Sauver & redémarrer') }}</OpButton></div>
    </div>
  </OpCard>
</template>

<style scoped>
.form{display:grid;gap:14px}
</style>
