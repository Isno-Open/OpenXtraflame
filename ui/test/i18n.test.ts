// La traduction : chaque ligne du dictionnaire garde les valeurs inserees ({0}, {1}...), et une page affichee en
// english ou en italiano ne montre plus aucun texte francais du dictionnaire, sur aucun ecran.
import { afterAll, beforeAll, describe, expect, it, vi } from 'vitest';
import { uiTexts } from '#isno-ui/texts';
import { DICT, FIRMWARE_TEXTS, UI_TEXTS, type Translation } from '../src/i18n/dict';
import { firmwareText, setLang, t } from '../src/i18n/index';
import { LANG, type Lang } from '../src/domain';
import { TABS } from '../src/nav';
import { bench, type Bench } from './harness';

const placeholders = (s: string): string[] => [...s.matchAll(/\{\d+\}/g)].map(m => m[0]).sort();
const rows = (table: Readonly<Record<string, Translation>>): [string, Translation][] => Object.entries(table);

describe('dictionnaire', () => {
  it('chaque traduction existe et garde les memes valeurs inserees', () => {
    for (const [fr, [it, en]] of [...rows(DICT), ...rows(FIRMWARE_TEXTS)]) {
      expect(it.trim(), `${fr} (it)`).not.toBe('');
      expect(en.trim(), `${fr} (en)`).not.toBe('');
      expect(placeholders(it), `${fr} (it)`).toEqual(placeholders(fr));
      expect(placeholders(en), `${fr} (en)`).toEqual(placeholders(fr));
    }
  });
  it('les textes des composants d\'isno-ui sont tous traduits', () => {
    for (const lang of [LANG.it, LANG.en] as const) {
      for (const key of Object.keys(uiTexts)) expect(Object.hasOwn(UI_TEXTS[lang], key), `${lang} ${key}`).toBe(true);
    }
  });
  it('t() insere les valeurs, firmwareText() reconnait un modele', () => {
    setLang(LANG.en);
    expect(t('Version actuelle : {0}', 'v1')).toBe('Current version: v1');
    expect(firmwareText('Broker : refuse (CONNACK=5)')).toBe('Broker: refused (CONNACK=5)');
    expect(firmwareText('En marche')).toBe('Running');
    expect(firmwareText('texte inconnu')).toBe('texte inconnu');
    setLang(LANG.fr);
    expect(firmwareText('En marche')).toBe('En marche');
  });
});

/* Un texte francais du dictionnaire, cherche comme un mot entier (« Fin » ne se trouve pas dans « Final »). Les
   lignes dont la traduction est identique (Wi-Fi, MQTT, OTA...) ne disent rien. */
function frenchLeft(text: string, lang: Exclude<Lang, typeof LANG.fr>): string[] {
  const col = lang === LANG.it ? 0 : 1;
  const all: [string, Translation][] = [...rows(DICT), ...rows(FIRMWARE_TEXTS)];
  return all.filter(([fr, row]) => row[col] !== fr && !fr.includes('{'))
    .filter(([fr]) => new RegExp(`(?<![\\p{L}])${fr.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')}(?![\\p{L}])`, 'u').test(text))
    .map(([fr]) => fr);
}

describe.each([LANG.en, LANG.it] as const)('page en %s', lang => {
  let b: Bench;
  beforeAll(async () => { b = await bench(); setLang(lang); await b.settle(); });
  afterAll(() => { b.app.unmount(); vi.useRealTimers(); setLang(LANG.fr); });
  const screens = TABS.flatMap(tab => (tab.sections?.length ? tab.sections.map(s => `${tab.id}/${s.id}`) : [tab.id]));
  it.each(screens)('%s : aucun texte francais', async screen => {
    await b.go(screen);
    await b.settle(100);
    /* Chaque noeud de texte a part : app.text() les colle (« StoveAllumer »), et un mot ne s'y distinguerait plus. */
    const walker = document.createTreeWalker(b.app.element.parentElement ?? document.body, NodeFilter.SHOW_TEXT);
    const nodes: string[] = [];
    for (let n = walker.nextNode(); n; n = walker.nextNode()) nodes.push(n.textContent ?? '');
    const visible = nodes.join('\n');
    const attrs = b.app.findAll('[placeholder],[aria-label],[title]').map(e => [e.attributes('placeholder'), e.attributes('aria-label'), e.attributes('title')].join('\n')).join('\n');
    expect(nodes.length).toBeGreaterThan(20);
    expect(frenchLeft(`${visible}\n${attrs}`, lang)).toEqual([]);
  });
});
