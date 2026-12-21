// Les icones de l'interface : celles communes a toutes les interfaces ISNO (isno-ui, ui/shared : Reseau, OTA,
// Systeme, A propos, Programmations...), plus celles d'OpenXtraflame (assets/icons.svg.txt, symboles « i-<nom> »,
// posees par IconSprite dans App.vue).
import { ISNO_ICON } from '#isno-ui/icons';
import symbols from './assets/icons.svg.txt?raw';

/* Les icones des onglets : au trait, de la couleur du libelle (gris, bleu a l'onglet ouvert). */
const APP_ICON = {
  gauge: 'gauge', stove: 'stove',
  tabDashboard: 'tab-dashboard', tabStove: 'tab-stove', tabSchedule: 'tab-schedule', tabNetwork: 'tab-network',
  tabOta: 'tab-ota', tabSystem: 'tab-system', tabAbout: 'tab-about',
} as const;
type AppIconName = (typeof APP_ICON)[keyof typeof APP_ICON];

/* Les noms d'OpenXtraflame entrent au registre d'isno-ui : OpIcon, OpButton... refusent un nom dessine nulle part. */
declare module '#isno-ui/icons' {
  interface IconRegistry extends Record<AppIconName, true> {}
}

export const ICON = { ...ISNO_ICON, ...APP_ICON } as const;
export type { IconName } from '#isno-ui/icons';

/* Les dessins des icones d'OpenXtraflame, ajoutes par IconSprite a ceux d'isno-ui. */
export const APP_ICON_SYMBOLS: string = symbols;
