<script setup lang="ts">
// Systeme › Journal : les memes lignes ESP_LOGI/W/E que sur le port serie, sans brancher d'adaptateur USB. Relu
// toutes les 2 s ; avertissements et erreurs en couleur.
import { computed, ref } from 'vue';
import api from '../../api/index';
import { t } from '../../i18n/index';
import OpCard from '#isno-ui/components/OpCard.vue';
import LiveLog, { type LogLine } from '../../components/domain/LiveLog.vue';

const REFRESH_MS = 2000;
const text = ref<string | null>(null);
async function read(): Promise<void> {
  const r = await api.firmwareLog().catch(() => null);
  if (r != null) text.value = r;   // sinon : Wi-Fi qui saute pendant un redemarrage
}
/* Niveau d'une ligne d'ESP_LOG, pour sa couleur : E (erreur), W (avertissement), le reste. */
const kindOf = (line: string): string => (/^E \(/.test(line) ? 'e' : /^W \(/.test(line) ? 'w' : '');
const lines = computed<LogLine[]>(() => (text.value ?? '').split('\n').filter(Boolean).map(l => ({ text: l, kind: kindOf(l) })));
</script>

<template>
  <OpCard :title="t('Logs firmware (=UART miniterm)')"
          :sub="t('Les mêmes lignes {0} que tu verrais dans {1}, mais sans avoir à brancher le CH340G. Rafraîchi toutes les 2 s.', 'ESP_LOGI/W/E', 'python -m serial.tools.miniterm COM3 115200')">
    <template #actions><span class="hint">{{ t('{0} octets', text?.length ?? 0) }}</span></template>
    <LiveLog :lines="lines" :placeholder="text == null ? t('(chargement...)') : t('(aucune ligne pour l\'instant)')" :label="t('Logs firmware (=UART miniterm)')"
             :period-ms="REFRESH_MS" :read="read" />
  </OpCard>
</template>
