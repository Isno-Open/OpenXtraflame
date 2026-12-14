// Les cles du navigateur (localStorage) : celles de l'ancienne page, pour garder le choix de chacun apres la mise a
// jour. Sans import : vite.config.ts lit THEME_STORAGE_KEY ici pour l'ecrire dans index.html, qui pose le theme
// avant le premier rendu (pas d'eclair sombre pour qui a choisi le clair).
export const THEME_STORAGE_KEY = 'theme';
export const LANG_STORAGE_KEY = 'lang';
