// Le banc des essais d'interface : l'application montee contre le faux module, et les gestes d'un utilisateur
// (aller a un onglet, cliquer un bouton par son texte, repondre a une confirmation posee dans la page).
import { vi } from 'vitest';
import { flushPromises, mount, type VueWrapper } from '@vue/test-utils';
import { nextTick } from 'vue';
import App from '../src/App.vue';
import { askState } from '#isno-ui/ask';
import { setLang } from '../src/i18n/index';
import { LANG } from '../src/domain';
import { fakeBox, fakeXhr, type FakeBox } from './fakebox';

export interface Bench {
  box: FakeBox;
  app: VueWrapper;
  downloads: string[];
  settle: (ms?: number) => Promise<void>;
  go: (path: string) => Promise<void>;
  click: (text: string) => Promise<void>;
  answer: (yes: boolean) => Promise<string>;
  posted: (path: string) => FakeBox['calls'];
  got: (path: string) => FakeBox['calls'];
}

export async function bench(): Promise<Bench> {
  vi.useFakeTimers({ toFake: ['setTimeout', 'setInterval', 'clearTimeout', 'clearInterval'] });
  const box = fakeBox();
  vi.stubGlobal('fetch', box.fetch);
  vi.stubGlobal('XMLHttpRequest', fakeXhr(box));
  const downloads: string[] = [];
  URL.createObjectURL = () => 'blob:snapshot';
  URL.revokeObjectURL = () => {};
  /* Le telechargement de l'instantane : note, sans quitter la page (happy-dom suivrait le lien). */
  HTMLAnchorElement.prototype.click = function (this: HTMLAnchorElement) { downloads.push(this.download); };
  setLang(LANG.fr);
  location.hash = '';
  const app = mount(App, { attachTo: document.body });
  async function settle(ms = 0): Promise<void> {
    for (let i = 0; i < 3; i++) { await flushPromises(); await nextTick(); }
    if (ms) { await vi.advanceTimersByTimeAsync(ms); for (let i = 0; i < 3; i++) { await flushPromises(); await nextTick(); } }
  }
  async function go(path: string): Promise<void> {
    location.hash = path;
    dispatchEvent(new HashChangeEvent('hashchange'));
    await settle();
  }
  function button(text: string) {
    const found = app.findAll('button').filter(b => b.text().trim() === text);
    if (found.length !== 1) throw new Error(`bouton « ${text} » : ${found.length} trouves (${app.findAll('button').map(b => b.text().trim()).join(' | ')})`);
    return found[0]!;
  }
  async function click(text: string): Promise<void> { await button(text).trigger('click'); await settle(); }
  /* La question posee dans la page : il y en a une, puis on y repond. Rend son titre. */
  async function answer(yes: boolean): Promise<string> {
    const q = askState.question;
    if (!q) throw new Error('aucune confirmation demandee');
    const title = q.title;
    q.answer(yes);
    await settle();
    return title;
  }
  await settle();
  return { box, app, downloads, settle, go, click, answer, posted: p => box.hit('POST', p), got: p => box.hit('GET', p) };
}
