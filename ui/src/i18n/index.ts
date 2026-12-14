// La langue de la page : francais, italiano, english. La page est ecrite en francais, le francais est la cle :
// t('Allumer') rend la traduction de la langue choisie. Les cles sont TYPEES (Message, les cles de DICT) : une cle
// absente du dictionnaire, ou une traduction manquante, est une erreur de compilation, pas un texte reste en
// francais sans que personne le voie. Voir docs/TRADUCTION.md.
//
// Le choix est garde dans le navigateur (rien n'est stocke dans le module). Changer de langue se voit aussitot :
// i18n est reactif, et les textes des composants d'isno-ui suivent (setUiTexts).
import { reactive } from 'vue';
import { setUiTexts, uiTexts, type UiTexts } from '#isno-ui/texts';
import { FALLBACK_LANG, LANG, LANG_STORAGE_KEY, LOCALE, type Lang } from '../domain';
import { DICT, FIRMWARE_TEXTS, UI_TEXTS, type Message, type Translation } from './dict';

type TranslatedLang = Exclude<Lang, typeof LANG.fr>;
/* La place de chaque langue dans une ligne du dictionnaire : [italiano, english]. */
const COLUMN: Record<TranslatedLang, 0 | 1> = { [LANG.it]: 0, [LANG.en]: 1 };
const LANGS: readonly Lang[] = Object.values(LANG);
const isLang = (value: string | null): value is Lang => value !== null && LANGS.some(l => l === value);

/* Les textes francais d'isno-ui, tels qu'il les declare : rendus au retour au francais. */
const FRENCH_UI_TEXTS: UiTexts = { ...uiTexts };

function stored(): string | null {
  try { return localStorage.getItem(LANG_STORAGE_KEY); } catch { return null; }
}
/* Langue gardee, sinon celle du navigateur si la page l'a, sinon l'anglais (comme l'ancienne page). */
function initialLang(): Lang {
  const saved = stored();
  if (isLang(saved)) return saved;
  const nav = (navigator.language || LANG.fr).slice(0, 2).toLowerCase();
  return isLang(nav) ? nav : FALLBACK_LANG;
}

export const i18n = reactive<{ lang: Lang }>({ lang: initialLang() });

/* Les {0}, {1}... d'un texte remplaces par les valeurs, dans l'ordre. */
const fill = (text: string, args: readonly (string | number)[]): string => text.replace(/\{(\d+)\}/g, (_, n: string) => String(args[Number(n)] ?? ''));
const pick = (row: Translation, lang: TranslatedLang): string => row[COLUMN[lang]];

export function t(key: Message, ...args: (string | number)[]): string {
  const lang = i18n.lang;
  return fill(lang === LANG.fr ? key : pick(DICT[key], lang), args);
}

/* Un texte compose par le FIRMWARE (libelle d'etat, jour d'un programme, message du test MQTT) : il arrive en
   francais, dans une chaine que la page ne choisit pas. Connu, il est traduit ; inconnu, il est rendu tel quel. Un
   modele avec {0} reconnait la valeur (« Broker : refuse (CONNACK={0}) ») et la recopie. */
const FIRMWARE_PATTERNS = Object.entries(FIRMWARE_TEXTS).filter(([fr]) => fr.includes('{0}')).map(([fr, row]) => ({
  re: new RegExp(`^${fr.split('{0}').map(part => part.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('(.+?)')}$`),
  row,
}));
export function firmwareText(text: string): string {
  const lang = i18n.lang;
  if (lang === LANG.fr) return text;
  const row = Object.hasOwn(FIRMWARE_TEXTS, text) ? FIRMWARE_TEXTS[text] : undefined;
  if (row) return pick(row, lang);
  for (const p of FIRMWARE_PATTERNS) {
    const m = text.match(p.re);
    if (m) return fill(pick(p.row, lang), m.slice(1));
  }
  return text;
}

export const locale = (): string => LOCALE[i18n.lang];

function apply(lang: Lang): void {
  document.documentElement.lang = lang;
  setUiTexts(lang === LANG.fr ? FRENCH_UI_TEXTS : UI_TEXTS[lang]);
}

export function setLang(lang: Lang): void {
  i18n.lang = lang;
  try { localStorage.setItem(LANG_STORAGE_KEY, lang); } catch { /* navigation privee */ }
  apply(lang);
}

/* Au demarrage : la langue retenue, appliquee a la page et aux composants communs. */
export function startI18n(): void { apply(i18n.lang); }
export { LANGS };
export type { Message };
