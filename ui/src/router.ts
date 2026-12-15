// Un routeur minimal par le hash de l'adresse, comme OpenProfalux : #onglet/section. Une adresse inconnue mene au
// premier onglet, une section inconnue a la premiere section de l'onglet.
import { reactive } from 'vue';
import type { SectionId, TabId } from './domain';
import { TABS, type Tab } from './nav';

interface Route { tab: TabId; section: SectionId | null }
const first: Tab | undefined = TABS[0];
if (!first) throw new Error('nav.ts ne declare aucun onglet');
export const route = reactive<Route>({ tab: first.id, section: null });

function read(): void {
  const [tabId, sectionId] = location.hash.slice(1).split('/');
  const tab = TABS.find(t => t.id === tabId) ?? first;
  if (!tab) return;
  const sections = tab.sections ?? [];
  route.tab = tab.id;
  route.section = (sections.find(s => s.id === sectionId) ?? sections[0])?.id ?? null;
}

export function navigate(path: string): void {
  if (location.hash.slice(1) === path) read();
  else location.hash = path;
}
/* Une adresse sans ancre : la page vient d'etre ouverte sans destination choisie. */
export const hasDestination = (): boolean => location.hash.length > 1;

addEventListener('hashchange', read);
read();
