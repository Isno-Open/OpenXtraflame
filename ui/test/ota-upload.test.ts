// L'envoi d'une image depuis un fichier, confirme : l'image part dans le corps de /ota/upload, puis la page attend
// le redemarrage. A part de app.test.ts : apres un envoi reussi, la page ne fait plus qu'attendre son rechargement.
import { afterAll, beforeAll, expect, it, vi } from 'vitest';
import OpFileInput from '#isno-ui/components/OpFileInput.vue';
import { state } from '../src/store';
import { bench, type Bench } from './harness';

let b: Bench;
beforeAll(async () => { b = await bench(); });
afterAll(() => { b.app.unmount(); vi.useRealTimers(); });

it('confirme, l\'image part dans le corps de /ota/upload, puis la page attend le redemarrage', async () => {
  await b.go('ota');
  const file = new File([new Uint8Array(8)], 'image.bin');
  b.app.findComponent(OpFileInput).vm.$emit('chosen', file);
  await b.settle();
  expect(await b.answer(true)).toBe('Uploader firmware .bin');
  const sent = b.posted('/ota/upload');
  expect(sent).toHaveLength(1);
  expect(sent[0]?.body).toBe(file);
  expect(state.restarting).toBe('Vérification + application + reboot... NE PAS COUPER L\'ALIM');
});
