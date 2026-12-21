// Les icones de l'interface : celles communes a toutes les interfaces ISNO (isno-ui, ui/shared : Reseau, OTA,
// Systeme, A propos, Programmations...), plus celles d'OpenXtraflame (assets/icons.svg.txt, symboles « i-<nom> »,
// posees par IconSprite dans App.vue).
import { ISNO_ICON } from '#isno-ui/icons';
import symbols from './assets/icons.svg.txt?raw';

const APP_ICON = { gauge: 'gauge', stove: 'stove' } as const;
type AppIconName = (typeof APP_ICON)[keyof typeof APP_ICON];

/* Les noms d'OpenXtraflame entrent au registre d'isno-ui : OpIcon, OpButton... refusent un nom dessine nulle part. */
declare module '#isno-ui/icons' {
  interface IconRegistry extends Record<AppIconName, true> {}
}

export const ICON = { ...ISNO_ICON, ...APP_ICON } as const;
export type { IconName } from '#isno-ui/icons';

/* Les dessins des icones d'OpenXtraflame, ajoutes par IconSprite a ceux d'isno-ui. */
export const APP_ICON_SYMBOLS: string = symbols;
