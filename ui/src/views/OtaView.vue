<script lang="ts">
// OTA : la version installee, la mise a jour depuis un fichier (le navigateur envoie l'image) ou depuis GitHub (le
// module telecharge lui-meme l'image de SA carte), et le retour a la version precedente. Chaque geste se confirme
// dans la page. L'operation en cours vit hors de l'ecran, qui est demonte a chaque changement d'onglet : elle
// continue, et l'ecran la retrouve au retour.
import { ref } from 'vue';
import type { Tone } from '../domain';

interface Message { tone: Tone; text: string }
const progress = ref<{ value: number | null; text: string } | null>(null);
const latest = ref<Message | null>(null);
const pullUrl = ref('');
/* La version publiee, quand elle n'est pas celle de la carte. */
const offered = ref('');
/* Le champ fichier est recree apres chaque choix : sinon, apres un « Annuler », rechoisir le meme fichier ne
   declenche plus rien (le navigateur n'emet pas de changement pour la meme valeur). */
const fileInputKey = ref(0);
</script>

<script setup lang="ts">
import { computed } from 'vue';
import api, { CONNECTION_LOST } from '../api/index';
import { backFromLauncher, otaAssetUrl } from '../ota';
import { rollbackFirmware } from '../ota-actions';
import { RELOAD_AFTER_MS, failureText, restartScreen, state, toast } from '../store';
import { firmwareText, t, type Message as Text } from '../i18n/index';
import { BUTTON, OTA_STATE, TONE, type OtaState } from '../domain';
import { ask } from '#isno-ui/ask';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import OpField from '#isno-ui/components/OpField.vue';
import OpFileInput from '#isno-ui/components/OpFileInput.vue';
import OpProgress from '#isno-ui/components/OpProgress.vue';
import OpStatline from '#isno-ui/components/OpStatline.vue';

const HTTP_NOT_FOUND = 404;
/* Suivi d'un telechargement par le module : sondage de /ota/status, et les durees de l'ancienne page. */
const POLL_MS = 800;
const PULL_TIMEOUT_MS = 90000;                 // sans fin ni echec au-dela, la page se debloque
const SILENT_POLLS_FOR_REBOOT = 5;             // ~4 s sans reponse : le module redemarre (ou le Wi-Fi a saute)
const SILENT_REBOOT_AFTER_MS = 15000;          // ... seulement si des octets sont passes, ou apres 15 s
const RELOAD_AFTER_LAUNCHER_MS = 1500;        // la carte est deja revenue : juste le temps de lire
const PULL_START_FRACTION = 0.02, UNKNOWN_TOTAL_FRACTION = 0.05, MAX_RUNNING_FRACTION = 0.99;
const STATE_LABEL: Record<OtaState, Text> = {
  [OTA_STATE.idle]: 'Prêt',
  [OTA_STATE.receiving]: 'Téléchargement du firmware...',
  [OTA_STATE.verifying]: 'Vérification signature SHA256...',
  [OTA_STATE.applying]: 'Application + reboot dans quelques secondes',
  [OTA_STATE.rebooting]: 'Reboot en cours, patiente ~10 s...',
  [OTA_STATE.failed]: 'Échec OTA',
};
const busy = computed(() => !!progress.value);
/* Un seul emplacement : la carte ne peut pas se remplacer elle-meme (ota_by_launcher, ota.c). */
const byLauncher = computed(() => !!state.config?.ota_by_launcher);
const launcherUpdates = computed(() => !!state.config?.launcher_update);
const version = computed(() => state.config?.version ?? '');

/* Depuis un fichier : l'image part dans le corps de /ota/upload, avec son avancement. */
async function upload(file: File | null): Promise<void> {
  fileInputKey.value++;
  if (!file || busy.value) return;
  if (!await ask(t('Uploader firmware .bin'), t('Envoyer « {0} » au module, puis redémarrer dessus ?', file.name), t('Envoyer'))) return;
  toast(t('Ne coupe surtout PAS l\'alim du module pendant le flash'));
  progress.value = { value: 0, text: t('Envoi vers module : {0}%', 0) };
  try {
    await api.otaUpload(file, f => { progress.value = { value: f, text: t('Envoi vers module : {0}%', Math.round(f * 100)) }; });
    progress.value = { value: 1, text: t('Vérification + application + reboot... NE PAS COUPER L\'ALIM') };
    restartScreen('Vérification + application + reboot... NE PAS COUPER L\'ALIM', RELOAD_AFTER_MS.reboot);
  } catch (e) {
    progress.value = null;
    toast(e === CONNECTION_LOST ? t('Connexion perdue pendant l\'upload - retente') : t('Upload rejeté : {0}', failureText(e)));
  }
}

/* La derniere version publiee, et l'image de CETTE carte dedans. */
async function check(): Promise<void> {
  latest.value = { tone: TONE.neutral, text: t('Interrogation GitHub...') };
  try {
    const release = await api.latestRelease();
    const tag = release.tag_name || release.name || '?';
    const installed = version.value;
    /* Le nom de l'image de CETTE carte, donne par le firmware (OTA_ASSET_NAME, engendre depuis boards/<carte>.json).
       Absente de la version, ou carte inconnue : l'adresse est videe, on ne propose rien plutot que l'image d'une
       autre carte. */
    const want = state.config?.ota_asset || null;
    const url = otaAssetUrl(release.assets, want);
    pullUrl.value = url || '';
    offered.value = url && installed !== tag ? tag : '';
    latest.value = installed === tag ? { tone: TONE.ok, text: t('{0} = latest', installed) }
      : !want ? { tone: TONE.warning, text: t('Dispo {0}, cible inconnue : utilise le flash manuel', tag) }
      : { tone: TONE.warning, text: url ? t('Installé {0}, dispo {1}', installed, tag) : t('Installé {0}, dispo {1} (pas d\'image {2} dans cette release)', installed, tag, want) };
  } catch (e) {
    latest.value = { tone: TONE.danger, text: e === HTTP_NOT_FOUND ? t('Repo privé ou pas de release publique') : typeof e === 'number' ? `HTTP ${e}` : t('Erreur réseau') };
  }
}

/* Carte installee par ISNO Launcher : le meme bouton, la meme confirmation, le meme avancement. Derriere, la carte
   redemarre sur lui, il prend l'image au hub, l'installe et relance : l'utilisateur n'a pas a le savoir. */
const LAUNCHER_POLL_MS = 3000, LAUNCHER_WAIT_MS = 8 * 60 * 1000;
async function installByLauncher(): Promise<void> {
  const before = version.value, expected = offered.value;
  const finish = (reason: string): void => { progress.value = null; if (reason) toast(t('Échec OTA : {0}', reason)); };
  progress.value = { value: null, text: t(STATE_LABEL[OTA_STATE.receiving]) };
  try { await api.otaByLauncher(); } catch (e) { finish(failureText(e)); return; }
  let sawDown = false;
  for (const end = Date.now() + LAUNCHER_WAIT_MS; Date.now() < end;) {
    await new Promise(resolve => setTimeout(resolve, LAUNCHER_POLL_MS));
    const now = await api.config().catch(() => null);
    if (!now) { sawDown = true; continue; }
    if (!backFromLauncher(sawDown, before, now.version)) continue;
    if (expected && now.version === before) { finish(t('le module est resté sur la version {0}', before)); return; }
    progress.value = { value: 1, text: t(STATE_LABEL[OTA_STATE.rebooting]) };
    restartScreen('Reboot en cours, patiente ~10 s...', RELOAD_AFTER_LAUNCHER_MS);
    return;
  }
  finish(t('le module ne répond pas encore, recharge la page dans un instant'));
}

/* Depuis GitHub : le module telecharge l'image et l'ecrit ; la page suit /ota/status jusqu'au redemarrage. */
async function pull(): Promise<void> {
  const url = pullUrl.value.trim();
  if (!url) { toast(t('Renseigne une URL avant de cliquer Pull')); return; }
  if (busy.value) return;
  if (!await ask(t('Pull'), t('Le module va télécharger « {0} », l\'écrire puis redémarrer dessus.', url), t('Installer'))) return;
  toast(t('Ne coupe surtout PAS l\'alim du module pendant le flash'));
  if (byLauncher.value) { await installByLauncher(); return; }
  progress.value = { value: PULL_START_FRACTION, text: t('Démarrage...') };

  let done = false, written = 0, silent = 0;
  const started = Date.now();
  const stop = (): void => { done = true; clearInterval(poll); clearTimeout(timeout); };
  const fail = (reason: string): void => {
    if (done) return;
    stop();
    progress.value = null;
    toast(t('Échec OTA : {0}', reason ? firmwareText(reason) : t('raison inconnue')));
  };
  const rebooted = (text: Text, reloadMs: number): void => {
    if (done) return;
    stop();
    progress.value = { value: 1, text: t(text) };
    restartScreen(text, reloadMs);
  };
  /* Sans fin ni echec apres 90 s : la page se debloque. SAUF si des octets sont passes : le module s'est engage et
     redemarre, dire « echec » serait faux. */
  const timeout = setTimeout(() => {
    if (written > 0) rebooted('Module en reboot, page rechargée bientôt', RELOAD_AFTER_MS.rollback);
    else fail(t('Timeout : pas de progression après 90 s. Vérifie l\'URL et la connectivité.'));
  }, PULL_TIMEOUT_MS);
  const poll = setInterval(async () => {
    try {
      const s = await api.otaStatus();
      if (done) return;
      silent = 0;
      written = s.written || written;
      const fraction = s.total > 0 ? Math.min(MAX_RUNNING_FRACTION, s.written / s.total) : UNKNOWN_TOTAL_FRACTION;
      const label = Object.hasOwn(STATE_LABEL, s.state) ? t(STATE_LABEL[s.state]) : t('État {0}', s.state);
      progress.value = { value: fraction, text: `${label} (${Math.floor(fraction * 100)}%)` };
      if (s.state === OTA_STATE.rebooting) rebooted('Reboot en cours, patiente ~10 s...', RELOAD_AFTER_MS.otaReboot);
      else if (s.state === OTA_STATE.failed) fail(s.message);
    } catch {
      /* Pas de reponse : le module a redemarre, ou le Wi-Fi a saute pendant un long telechargement. On ne conclut
         au redemarrage qu'apres plusieurs silences de suite. */
      silent++;
      if (silent >= SILENT_POLLS_FOR_REBOOT && (written > 0 || Date.now() - started > SILENT_REBOOT_AFTER_MS)) {
        rebooted('Module en reboot, page rechargée bientôt', RELOAD_AFTER_MS.reboot);
      }
    }
  }, POLL_MS);
  /* Un refus du module (adresse refusee, tache impossible) s'arrete aussitot, sans attendre le delai. */
  api.otaPull(url).catch((e: unknown) => fail(failureText(e)));
}
</script>

<template>
  <OpCard :title="t('Mise à jour firmware')" :sub="version ? t('Version actuelle : {0}', version) : ''">
    <div v-if="byLauncher && !launcherUpdates" class="ota">
      <OpStatline :tone="TONE.neutral">{{ t('OpenXtraflame a été installé par ISNO Launcher : c\'est lui qui installe aussi les mises à jour.') }}</OpStatline>
      <p class="hint">{{ t('Pour revenir au launcher : redémarre la carte. Sa LED est verte pendant 2 secondes. Appuie sur RESET pendant le vert, trois fois de suite. Rien n\'est effacé.') }}</p>
    </div>
    <div v-else class="ota">
      <!-- Un seul emplacement (byLauncher) : ni envoi de fichier, ni version precedente a reprendre. -->
      <template v-if="!byLauncher">
        <h3 class="section-title">{{ t('Depuis un fichier') }}</h3>
        <OpFileInput id="ota-file" :key="fileInputKey" accept=".bin" :label="t('Uploader firmware .bin')" @chosen="upload" />
        <div class="row"><OpButton :variant="BUTTON.danger" :disabled="busy" @click="rollbackFirmware">{{ t('Rollback version précédente') }}</OpButton></div>
      </template>

      <h3 class="section-title">{{ byLauncher ? t('Depuis GitHub') : t('Ou directement depuis GitHub (=one-click)') }}</h3>
      <OpField :label="t('Image de cette carte')" control="ota-url"
               :hint="t('Le module télécharge et flashe l\'image tout seul. Wi-Fi STA nécessaire (=pas depuis SoftAP). Le repo doit être en accès public pour que cette URL fonctionne sans token.')">
        <div class="row nowrap">
          <input id="ota-url" v-model="pullUrl" :readonly="byLauncher" class="op-input mono" type="text" :placeholder="t('renseignée par « Vérifier version disponible », image de cette carte seulement')">
          <OpButton :variant="BUTTON.primary" :disabled="busy" @click="pull">{{ t('Pull') }}</OpButton>
        </div>
      </OpField>
      <div class="row">
        <OpButton @click="check">{{ t('Vérifier version disponible') }}</OpButton>
        <OpStatline v-if="latest" :tone="latest.tone" role="status">{{ latest.text }}</OpStatline>
      </div>

      <div v-if="progress" class="progress"><OpProgress :value="progress.value" :label="t('Mise à jour firmware')" /><span class="hint">{{ progress.text }}</span></div>
    </div>
  </OpCard>
</template>

<style scoped>
.ota{display:grid;gap:12px}
.nowrap{flex-wrap:nowrap}
.progress{display:grid;gap:6px}
</style>
