<script setup lang="ts">
// Un flux relu a intervalle regulier (trames du bus, journal du firmware) : la boite qui defile, le compteur, et
// « Defiler automatiquement ». Le meme cadre pour les deux ; seules les lignes et leur couleur changent.
import { nextTick, onMounted, onUnmounted, ref, watch } from 'vue';
import { t } from '../../i18n/index';
import OpSwitch from '#isno-ui/components/OpSwitch.vue';

export interface LogLine { text: string; kind?: string }
const props = defineProps<{ lines: LogLine[]; placeholder: string; label: string; periodMs: number; read: () => Promise<void> }>();
const follow = ref(true);
const box = ref<HTMLElement | null>(null);
let timer: ReturnType<typeof setInterval> | undefined;
onMounted(() => { void props.read(); timer = setInterval(() => { if (!document.hidden) void props.read(); }, props.periodMs); });
onUnmounted(() => clearInterval(timer));
/* Defilement auto : en bas a chaque relecture ; sinon la position est gardee. */
watch(() => props.lines, async () => {
  if (!follow.value) return;
  await nextTick();
  if (box.value) box.value.scrollTop = box.value.scrollHeight;
});
</script>

<template>
  <div class="live">
    <pre ref="box" class="log" tabindex="0" :aria-label="label"><template v-if="lines.length"><span v-for="(l, i) in lines" :key="i" :class="l.kind">{{ l.text }}
</span></template><template v-else>{{ placeholder }}</template></pre>
    <div class="row"><slot /><span class="spacer" /><OpSwitch v-model="follow">{{ t('Auto-scroll') }}</OpSwitch></div>
  </div>
</template>

<style scoped>
.live{display:grid;gap:10px}
.spacer{flex:1}
.log{margin:0;max-height:360px;overflow:auto;padding:12px;border-radius:var(--radius-sm);background:#050a14;color:#c9d6ea;border:1px solid var(--border);font:12.5px/1.55 var(--mono);white-space:pre-wrap;overflow-wrap:anywhere}
.log .rx-read{color:#8ab4ff}
.log .rx-write{color:#ffcf6b}
.log .tx-reply{color:#7ee2a8}
.log .w{color:#ffcf6b}
.log .e{color:#ff8a80}
</style>
