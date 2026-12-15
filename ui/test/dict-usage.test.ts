// @vitest-environment node
// Le dictionnaire ne garde que ce que la page affiche : une cle que plus aucun fichier de ui/src ne cite est un
// texte mort, qu'un traducteur traduirait pour rien.
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { expect, it } from 'vitest';
import { DICT } from '../src/i18n/dict';

const SRC = join(process.cwd(), 'src');
const files = (dir: string): string[] => readdirSync(dir, { withFileTypes: true })
  .flatMap(e => (e.isDirectory() ? files(join(dir, e.name)) : [join(dir, e.name)]));

it('chaque cle du dictionnaire est citee dans ui/src', () => {
  const sources = files(SRC).filter(f => !f.endsWith(join('i18n', 'dict.ts')) && /\.(ts|vue)$/.test(f)).map(f => readFileSync(f, 'utf8')).join('\n');
  const quoted = (key: string): string => `'${key.replace(/\\/g, '\\\\').replace(/'/g, "\\'")}'`;
  expect(Object.keys(DICT).filter(k => !sources.includes(quoted(k)))).toEqual([]);
});
