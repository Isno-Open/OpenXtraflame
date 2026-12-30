<script setup lang="ts">
import { computed, onMounted, ref } from 'vue';
import { state, start } from './store';
import { APP_ICON_SYMBOLS } from './icons';
import { hasDestination, navigate, route } from './router';
import { TABS } from './nav';
import { t, locale } from './i18n/index';
import { SECTION, TAB, THEME, THEME_STORAGE_KEY, type SectionId, type TabId, type Theme } from './domain';
import type { SubtabItem, TabItem } from '#isno-ui/nav';
import IconSprite from '#isno-ui/components/IconSprite.vue';
import OpTabs from '#isno-ui/components/OpTabs.vue';
import OpSubtabs from '#isno-ui/components/OpSubtabs.vue';
import OpToast from '#isno-ui/components/OpToast.vue';
import OpNotice from '#isno-ui/components/OpNotice.vue';
import OpScreen from '#isno-ui/components/OpScreen.vue';
import OpConfirm from '#isno-ui/components/OpConfirm.vue';
import AppHeader from './components/domain/AppHeader.vue';
import DashboardView from './views/DashboardView.vue';
import StoveView from './views/StoveView.vue';
import ScheduleView from './views/ScheduleView.vue';
import NetworkView from './views/NetworkView.vue';
import OtaView from './views/OtaView.vue';
import SystemView from './views/SystemView.vue';
import AboutView from './views/AboutView.vue';

const html = document.documentElement;
const theme = ref<Theme>(html.dataset.theme === THEME.light ? THEME.light : THEME.dark);
function remember(key: string, value: string): void { try { localStorage.setItem(key, value); } catch { /* navigation privee */ } }
function chooseTheme(next: Theme): void { theme.value = next; html.dataset.theme = next; remember(THEME_STORAGE_KEY, next); }

/* La barre d'onglets et celle des sections, traduites. La section Cloud n'existe que si le firmware a le pont
   (cloud_supported, carte d'origine), Carte Click que si la carte a un mikroBUS, le chrono d'un canal que si le type
   en a (stove.chrono_ducts). Une seule section : pas de barre. */
const tabs = computed<TabItem<TabId>[]>(() => TABS.map(x => ({ id: x.id, label: t(x.label), icon: x.icon, ...(x.short ? { short: t(x.short) } : {}) })));
const sections = computed(() => (TABS.find(x => x.id === route.tab)?.sections ?? []).filter(s => (!s.cloudOnly || !!state.config?.cloud_supported) && (!s.mikrobusOnly || !!state.config?.click_available)
  && (!s.duct || (state.status?.stove.chrono_ducts ?? 0) >= s.duct)));
const subtabs = computed<SubtabItem<SectionId>[]>(() => sections.value.map(s => ({ id: s.id, label: t(s.label) })));
const section = computed<SectionId | null>(() => (sections.value.some(s => s.id === route.section) ? route.section : sections.value[0]?.id ?? null));
/* Le chrono affiche : 0 celui du poele, 1 ou 2 celui d'un canal. */
const duct = computed(() => TABS.find(x => x.id === TAB.schedule)?.sections?.find(s => s.id === section.value)?.duct ?? 0);
const lastOkTime = computed(() => (state.statusOkAt ? new Date(state.statusOkAt).toLocaleTimeString(locale()) : ''));

onMounted(async () => {
  await start();
  /* Un module pas encore configure (point d'acces de configuration) : la page s'ouvre sur le Wi-Fi. */
  if (!hasDestination() && state.config && !state.config.provisioned) navigate(`${TAB.network}/${SECTION.wifi}`);
});
</script>

<template>
  <IconSprite :symbols="APP_ICON_SYMBOLS" />
  <div class="page">
    <AppHeader :theme="theme" @toggle-theme="chooseTheme(theme === THEME.dark ? THEME.light : THEME.dark)" />
    <OpNotice v-if="state.offline">{{ t('Module injoignable : nouvelle tentative toutes les 5 s.') }}<template v-if="lastOkTime"> {{ t('Affiché : l\'état de {0}.', lastOkTime) }}</template></OpNotice>
    <!-- Lecture seule (discussion #64) : rien ne part vers le poele, et les valeurs lues avec la table par defaut
         peuvent etre fausses sur un poele non documente. -->
    <OpNotice v-if="state.status?.stove.read_only">{{ t('Lecture seule : le module n\'écrit rien dans le poêle. Les valeurs affichées peuvent être fausses si le poêle n\'est pas documenté.') }}
      <a :href="`#${TAB.system}/${SECTION.bus}`">{{ t('Collecte de données') }}</a></OpNotice>
    <OpTabs :tabs="tabs" :active="route.tab" :bottom-limit="5" @choose="id => navigate(id)" />
    <main class="content">
      <OpSubtabs v-if="subtabs.length > 1" :items="subtabs" :active="section" @choose="id => navigate(`${route.tab}/${id}`)" />
      <DashboardView v-if="route.tab === TAB.dashboard" />
      <StoveView v-else-if="route.tab === TAB.stove" :section="section" />
      <NetworkView v-else-if="route.tab === TAB.network" :section="section" />
      <OtaView v-else-if="route.tab === TAB.ota" />
      <SystemView v-else-if="route.tab === TAB.system" :section="section" />
      <AboutView v-else-if="route.tab === TAB.about" />
      <!-- Les Programmations restent montees, cachees, comme dans l'ancienne page : une saisie non enregistree survit a
           un changement d'onglet (revue Codex). Les autres ecrans se relisent a l'ouverture. Une vue par chrono (poele,
           canal 1, canal 2) : chacune garde ses saisies quand on passe a une autre. -->
      <KeepAlive><ScheduleView v-if="route.tab === TAB.schedule" :key="duct" :duct="duct" /></KeepAlive>
    </main>
  </div>
  <OpScreen v-if="state.restarting" spinner><p>{{ t(state.restarting) }}</p></OpScreen>
  <OpConfirm />
  <OpToast />
</template>
