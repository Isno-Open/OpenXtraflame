// Une carte installee par ISNO Launcher se met a jour par les MEMES gestes que les autres : l'utilisateur ne voit
// aucune difference, seule la route change. A part de app.test.ts : apres une mise a jour, la page ne fait plus
// qu'attendre son rechargement.
import { afterAll, beforeAll, expect, it, vi } from 'vitest';
import { loadConfig, state } from '../src/store';
import { toastState } from '#isno-ui/toast';
import { bench, type Bench } from './harness';

let b: Bench;
beforeAll(async () => { b = await bench(); await b.go('ota'); });
afterAll(() => { b.app.unmount(); vi.useRealTimers(); });

const setCard = async (config: Bench['box']['config']): Promise<void> => { b.box.config = config; await loadConfig(); await b.settle(); };
const hasPull = (): boolean => b.app.findAll('button').some(x => x.text().trim() === 'Pull');

it('launcher ancien : la page dit comment y revenir, et ne propose rien qu\'elle ne sache faire', async () => {
  await setCard({ ota_by_launcher: true, launcher_update: false });
  expect(b.app.text()).toContain('trois fois de suite');
  expect(hasPull()).toBe(false);
});

it('le launcher n\'a pas pu : la page le dit, et le bouton reste', async () => {
  await setCard({ ota_by_launcher: true, launcher_update: true });
  expect(b.app.text()).not.toContain('ISNO Launcher');
  b.box.launcherInstalls = 'v0.1.0';
  await b.click('Vérifier version disponible');
  await b.click('Pull');
  await b.answer(true);
  b.box.offline = true;
  await b.settle(3500);
  b.box.offline = false;
  await b.settle(3500);
  expect(toastState.text).toContain('le module est resté sur la version v0.1.0');
  expect(state.restarting).toBeNull();
  expect(hasPull()).toBe(true);
});

it('les memes gestes qu\'ailleurs, et c\'est le launcher qui installe', async () => {
  b.box.launcherInstalls = 'v0.2.0';
  const asked = b.posted('/ota/launcher').length;
  await b.click('Pull');
  expect(await b.answer(false)).toBe('Pull');
  expect(b.posted('/ota/launcher')).toHaveLength(asked);
  await b.click('Pull');
  await b.answer(true);
  expect(b.posted('/ota/launcher')).toHaveLength(asked + 1);
  expect(b.posted('/ota/pull')).toHaveLength(0);
  await b.settle(3500);
  expect(state.restarting).toBe('Reboot en cours, patiente ~10 s...');
});
