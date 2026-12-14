<script setup lang="ts">
// Systeme › Appareil : la langue de la page, le mode de secours au prochain demarrage, le Guardian Mode (carte
// d'origine), puis la zone dangereuse (redemarrer, reset usine). Les gestes qui redemarrent se confirment dans la
// page, et la confirmation vient AVANT de griser quoi que ce soit : apres un « non », le focus revient au bouton.
import { ref } from 'vue';
import api from '../../api/index';
import { useConfig } from '../../config';
import { RELOAD_AFTER_MS, failureText, restartScreen, toast } from '../../store';
import { LANGS, i18n, setLang, t } from '../../i18n/index';
import { BUTTON, LANG, TONE, type Lang } from '../../domain';
import { ask } from '#isno-ui/ask';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpSwitch from '#isno-ui/components/OpSwitch.vue';
import OpBadge from '#isno-ui/components/OpBadge.vue';
import OpSelect, { type SelectOption } from '#isno-ui/components/OpSelect.vue';

/* Chaque langue se nomme dans sa propre langue : on la reconnait sans lire les autres. */
const LANG_NAME: Record<Lang, string> = { [LANG.fr]: 'Français', [LANG.it]: 'Italiano', [LANG.en]: 'English' };
const langOptions: SelectOption[] = LANGS.map(l => ({ value: l, label: LANG_NAME[l] }));
const lang = ref<string | number>(i18n.lang);
function chooseLang(value: string | number): void {
  const next = LANGS.find(l => l === value);
  if (next) setLang(next);
}

/* Le Guardian Mode (carte d'origine, EXPERIMENTAL) : le firmware annonce la carte (guardian_supported) mais ne lit
   pas encore ses reglages (handle_config_post ne connait aucun champ guardian_*). L'ancienne page les envoyait quand
   meme, puis redemarrait pour rien. La carte reste, sans enregistrement, et le dit ; test/firmware-contract.test.ts
   echouera le jour ou le firmware lira ces champs, pour la rebrancher. */
const { config } = useConfig(() => {});
const GUARDIAN_DOC = 'https://github.com/Isno-Open/OpenXtraflame/blob/main/docs/GUARDIAN_MODE_IDEA.md';

/* Le mode de secours : le flag est pose, le module redemarre de lui-meme. */
async function safeMode(): Promise<void> {
  if (!await ask(t('Activer safe mode et rebooter ?'), t('Au prochain boot, Micronova/MQTT/Cloud seront désactivés. Un 2e reboot ramène en mode normal.'), t('Activer safe mode + reboot'), true)) return;
  try {
    await api.safeMode();
    restartScreen('Reboot en cours...', RELOAD_AFTER_MS.reboot);
  } catch (e) { toast(t('Erreur : {0}', failureText(e))); }
}
async function reboot(): Promise<void> {
  if (!await ask(t('Redémarrer'), t('Le module redémarre (environ 10 s), puis la page se recharge.'), t('Redémarrer'))) return;
  await api.reboot();
  restartScreen('Redémarrage en cours...', RELOAD_AFTER_MS.reboot);
}
async function factory(): Promise<void> {
  if (!await ask(t('Reset usine'), t('Effacer toute la configuration et redémarrer ? Le module reviendra en mode SoftAP de provisioning.'), t('Reset usine'), true)) return;
  await api.factoryReset();
  restartScreen('Reset usine...', RELOAD_AFTER_MS.reboot);
}
</script>

<template>
  <div class="grid">
    <OpCard :title="t('Langue')">
      <OpField :label="t('Langue de l\'interface')" control="lang-select">
        <OpSelect id="lang-select" v-model="lang" :options="langOptions" @update:model-value="chooseLang" />
      </OpField>
    </OpCard>

    <OpCard :title="t('Safe mode (=prochain boot)')">
      <template #actions><OpBadge :tone="TONE.warning">RECOVERY</OpBadge></template>
      <div class="form">
        <p class="hint">{{ t('Force le prochain reboot en mode minimal : WiFi + web UI + OTA seulement. Aucun Micronova, MQTT, ni cloud. À utiliser si un firmware buggué crashe en boucle et empêche l\'OTA de passer. Le flag est consommé au boot (=un 2e reboot ramène en normal).') }}</p>
        <div class="row"><OpButton @click="safeMode">{{ t('Activer safe mode + reboot') }}</OpButton></div>
      </div>
    </OpCard>

    <OpCard v-if="config?.guardian_supported" :title="t('Guardian Mode')">
      <template #actions><OpBadge :tone="TONE.warning">EXPERIMENTAL</OpBadge></template>
      <div class="form">
        <p class="hint">{{ t('Fonctionnalité avancée. Guardian Mode connecte votre module au cloud Extraflame en écoute uniquement pour capturer les mises à jour officielles vers votre serveur archive personnel. Aucune donnée utilisateur transmise.') }}
          <a :href="GUARDIAN_DOC" target="_blank" rel="noopener">{{ t('En savoir plus') }}</a></p>
        <OpSwitch :model-value="!!config.guardian_enabled" disabled>{{ t('Activer Guardian Mode') }}</OpSwitch>
        <OpStatline :tone="TONE.warning">{{ t('Pas encore pris en compte par le firmware : rien ne s\'enregistre ici pour l\'instant.') }}</OpStatline>
      </div>
    </OpCard>

    <OpCard :title="t('Zone dangereuse')">
      <div class="row">
        <OpButton @click="reboot">{{ t('Redémarrer') }}</OpButton>
        <OpButton :variant="BUTTON.danger" @click="factory">{{ t('Reset usine') }}</OpButton>
      </div>
    </OpCard>
  </div>
</template>

<style scoped>
.form{display:grid;gap:14px}
</style>
