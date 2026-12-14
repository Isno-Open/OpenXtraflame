<script setup lang="ts">
// Systeme › Bus Micronova : les trames recues du poele (RX) et nos reponses (TX), relues chaque seconde. Si rien ne
// defile 30 s apres le branchement, le cablage UART est a verifier.
import { computed, ref } from 'vue';
import api from '../../api/index';
import type { BusFrame } from '../../api/types';
import { t } from '../../i18n/index';
import { BUTTON, FRAME_DIR, type FrameDir } from '../../domain';
import OpCard from '#isno-ui/components/OpCard.vue';
import OpButton from '#isno-ui/components/OpButton.vue';
import LiveLog, { type LogLine } from '../../components/domain/LiveLog.vue';

const REFRESH_MS = 1000;
/* Libelle (de largeur fixe, pour aligner les colonnes) et couleur de chaque sens. */
const DIR: Record<FrameDir, { label: string; kind: string }> = {
  [FRAME_DIR.rxRead]: { label: 'RX-READ ', kind: 'rx-read' },
  [FRAME_DIR.rxWrite]: { label: 'RX-WRITE', kind: 'rx-write' },
  [FRAME_DIR.txReply]: { label: 'TX-REPLY', kind: 'tx-reply' },
};
const TIME_WIDTH = 9;
const hex = (n: number): string => n.toString(16).padStart(2, '0');
const frames = ref<BusFrame[]>([]);
const total = ref(0);
const cleared = ref(false);
async function read(): Promise<void> {
  const d = await api.busFrames().catch(() => null);
  if (!d) return;   // Wi-Fi qui saute pendant un redemarrage
  total.value = d.seq || 0;
  frames.value = d.frames ?? [];
  cleared.value = false;
}
const lines = computed<LogLine[]>(() => (cleared.value ? [] : frames.value.map(f => {
  const dir = Object.hasOwn(DIR, f.dir) ? DIR[f.dir] : { label: '???     ', kind: '' };
  return { text: `[${String(f.t_ms).padStart(TIME_WIDTH, ' ')} ms] ${dir.label}  addr=0x${hex(f.addr)}  data=0x${hex(f.data)}`, kind: dir.kind };
})));
</script>

<template>
  <OpCard :title="t('Bus Micronova')"
          :sub="t('Trames RX (=reçues du poêle) et TX (=notre réponse) en direct. Mise à jour toutes les secondes. Si rien ne défile après 30 s de branchement, vérifie le câblage UART.')">
    <template #actions><span class="hint">{{ t('{0} frames au total', total) }}</span></template>
    <LiveLog :lines="lines" :placeholder="cleared ? t('(vidé, prochain sondage dans <1 s)') : t('(en attente de trames...)')" :label="t('Bus Micronova')"
             :period-ms="REFRESH_MS" :read="read">
      <OpButton :variant="BUTTON.ghost" @click="cleared = true">{{ t('Vider l\'affichage') }}</OpButton>
    </LiveLog>
  </OpCard>
</template>
