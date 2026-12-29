// Les cles du navigateur (localStorage) : celles de l'ancienne page, pour garder le choix de chacun apres la mise a
// jour. Sans import : vite.config.ts lit THEME_STORAGE_KEY ici pour l'ecrire dans index.html, qui pose le theme
// avant le premier rendu (pas d'eclair sombre pour qui a choisi le clair).
export const THEME_STORAGE_KEY = 'theme';
export const LANG_STORAGE_KEY = 'lang';
/* Le modele commercial choisi (Poele > Configuration) : le firmware ne garde que le type, le nom du modele n'est que
   pour l'affichage. La meme cle que l'ancienne page. */
export const STOVE_MODEL_STORAGE_KEY = 'stove_model_name';
/* Les cases du tableau de bord que l'utilisateur a masquees (gardees par ce navigateur, rien dans le module). */
export const DASHBOARD_HIDDEN_STORAGE_KEY = 'dashboard_hidden';
