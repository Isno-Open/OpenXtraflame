// L'interface entiere, montee contre le faux module : chaque ecran, chaque appel d'API et chaque confirmation.
// Un geste confirme part ; le meme geste refuse ne part pas. A la fin, chaque route du faux module a ete appelee
// au moins une fois, et aucune route inconnue ne l'a ete.
import { afterAll, beforeAll, describe, expect, it, vi } from 'vitest';
import type { VueWrapper } from '@vue/test-utils';
import OpFileInput from '#isno-ui/components/OpFileInput.vue';
import { askState } from '#isno-ui/ask';
import { toastState } from '#isno-ui/toast';
import { state } from '../src/store';
import { OTA_STATE } from '../src/domain';
import { OTA_ASSET, type FakeBox } from './fakebox';
import { bench, type Bench } from './harness';

let b: Bench;
let box: FakeBox, app: VueWrapper, downloads: string[];
let settle: Bench['settle'], go: Bench['go'], click: Bench['click'], answer: Bench['answer'], posted: Bench['posted'], got: Bench['got'];

beforeAll(async () => {
  b = await bench();
  ({ box, app, downloads, settle, go, click, answer, posted, got } = b);
});
afterAll(() => { app.unmount(); vi.useRealTimers(); });

describe('demarrage', () => {
  it('lit le statut et la configuration, et montre le tableau de bord', () => {
    expect(got('/status.json').length).toBeGreaterThan(0);
    expect(got('/config.json').length).toBeGreaterThan(0);
    expect(app.text()).toContain('En marche');
    expect(app.text()).toContain('OpenXtraflame');
  });
});

describe('tableau de bord', () => {
  it('Allumer, Eteindre, Reset alarme partent sur leurs routes', async () => {
    await click('Allumer');
    await click('Éteindre');
    await click('Reset alarme');
    expect(posted('/api/stove/on')).toHaveLength(1);
    expect(posted('/api/stove/off')).toHaveLength(1);
    expect(posted('/api/stove/reset_alarm')).toHaveLength(1);
  });
  it('un refus du module (409) se dit', async () => {
    box.stoveRefuses = true;
    await click('Allumer');
    expect(toastState.text).toContain('Commande refusée');
    box.stoveRefuses = false;
  });
  it('la consigne et la puissance partent avec leur valeur', async () => {
    await app.find('input[type=number]').setValue(23);
    const [setpoint, power] = app.findAll('button').filter(b => b.text().trim() === '✓');
    await setpoint!.trigger('click');
    await app.find('select').setValue('4');
    await power!.trigger('click');
    await settle();
    expect(posted('/api/stove/setpoint/23')).toHaveLength(1);
    expect(posted('/api/stove/power/4')).toHaveLength(1);
  });
});

describe('tableau de bord, bornes', () => {
  it('une puissance hors des bornes annoncees ne part pas', async () => {
    box.stovePower = 0;
    await go('about');
    await go('dashboard');
    await settle(5000);
    const sends = app.findAll('button').filter(b => b.text().trim() === '✓');
    expect(sends[1]?.attributes('disabled')).toBeDefined();
    const before = box.calls.filter(c => c.path.startsWith('/api/stove/power/')).length;
    await sends[1]!.trigger('click');
    await settle();
    expect(box.calls.filter(c => c.path.startsWith('/api/stove/power/'))).toHaveLength(before);
    box.stovePower = null;
    await settle(5000);
  });
});

describe('poele', () => {
  it('consommation : la repartition par niveau vient de la configuration', async () => {
    await go('stove/conso');
    expect(app.text()).toContain('Répartition par niveau');
    expect(app.text()).toContain('P5');
    expect(app.text()).toContain('1.80');
  });
  it('maintenance : lit les parametres et l\'historique, diagnostique', async () => {
    await go('stove/maint');
    expect(got('/api/params/tech').length).toBeGreaterThan(0);
    expect(got('/api/history/alarms').length).toBeGreaterThan(0);
    expect(app.text()).toContain('Coclea (vis pellet) fortement sous factory');
    expect(app.text()).toContain('Échec allumage');
  });
  it('maintenance : remise a zero des compteurs, refusee puis confirmee', async () => {
    await click('Reset compteur service');
    expect(await answer(false)).toBe('Reset compteur service');
    expect(posted('/api/maint/reset_service')).toHaveLength(0);
    await click('Reset compteur service');
    await answer(true);
    expect(posted('/api/maint/reset_service')).toHaveLength(1);
    await click('Reset compteur nettoyage');
    await answer(true);
    expect(posted('/api/maint/reset_cleaning')).toHaveLength(1);
  });
  it('maintenance : instantane de l\'EEPROM', async () => {
    await click('Snapshot EEPROM complet');
    expect(got('/api/eeprom/snapshot')).toHaveLength(1);
    expect(app.text()).toContain('Snapshot téléchargé (256 bytes)');
    expect(downloads).toHaveLength(1);
    expect(downloads[0]).toMatch(/^eeprom-snapshot-\d+\.json$/);
  });
  it('maintenance : ecrire un parametre technicien, refuse puis confirme, jamais en zone danger', async () => {
    const edit = app.findAll('button').filter(b => b.attributes('aria-label') === 'Modifier Pr01');
    expect(edit).toHaveLength(1);
    expect(app.findAll('button').filter(b => b.attributes('aria-label') === 'Modifier Pr11')).toHaveLength(0);
    await edit[0]!.trigger('click');
    await settle();
    await app.find('#pr-value').setValue(17);
    await click('Écrire');
    await answer(false);
    expect(posted('/api/params/tech/write')).toHaveLength(0);
    await click('Écrire');
    await answer(true);
    expect(posted('/api/params/tech/write').map(c => c.body)).toEqual([{ addr: 0x40, value: 17 }]);
  });
  it('maintenance : une valeur hors 0-255 ne part pas', async () => {
    const edit = app.findAll('button').filter(b => b.attributes('aria-label') === 'Modifier Pr02');
    await edit[0]!.trigger('click');
    await settle();
    await app.find('#pr-value').setValue(300);
    await click('Écrire');
    expect(askState.question).toBeNull();
    expect(toastState.text).toContain('Valeur invalide');
    await click('Annuler');
  });
  it('maintenance : retour a la version precedente, confirme', async () => {
    await click('Rollback firmware');
    await answer(false);
    expect(posted('/ota/rollback')).toHaveLength(0);
    await click('Rollback firmware');
    await answer(true);
    expect(posted('/ota/rollback')).toHaveLength(1);
    state.restarting = null;
  });
  it('configuration : enregistre les seuls champs du poele, puis redemarre', async () => {
    await go('stove/config');
    await app.find('#pl-price_per_sack').setValue(6.2);
    await click('Sauver & redémarrer');
    await settle(1000);
    const last = posted('/config.json').at(-1);
    expect(last?.body).toEqual({ pellet: {
      stove_nominal_kw: 8, stove_min_kw: 2.5, stove_efficiency: 90, pellet_calorific: 4.9,
      tank_capacity_kg: 15, sack_size_kg: 15, price_per_sack: 6.2, winter_days: 180,
    } });
    expect(posted('/reboot').length).toBeGreaterThan(0);
    state.restarting = null;
  });
});

describe('programmations', () => {
  it('lit le chrono, et ecrit les 4 programmes modifies', async () => {
    await go('chrono');
    expect(got('/api/chrono').length).toBeGreaterThan(0);
    const sunday = app.findAll('button.op-chip').filter(b => b.text() === 'dim');
    await sunday[0]!.trigger('click');
    await click('Enregistrer chrono');
    const body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1, enabled: true, start: '06:30', stop: '08:00', temp_c: 21, days: [true, true, true, true, true, false, true] }, { id: 2 }, { id: 3 }, { id: 4 }] });
    expect(app.text()).toContain('3 écritures');
  });
});

describe('reseau', () => {
  it('Wi-Fi : scan, choix d\'un reseau, enregistrement', async () => {
    await go('network/wifi');
    await click('Scan');
    expect(got('/ap.json')).toHaveLength(1);
    await app.find('#ssid-select').setValue('maison');
    await app.find('#wifi-pwd').setValue('secret');
    await click('Sauver & redémarrer');
    expect(posted('/config.json').at(-1)?.body).toEqual({ wifi_ssid: 'maison', wifi_pwd: 'secret' });
    state.restarting = null;
  });
  it('MQTT : detection, test, enregistrement', async () => {
    await go('network/mqtt');
    await click('Détecter HA');
    expect(got('/mqtt/discover')).toHaveLength(1);
    await click('Tester la connexion');
    expect(posted('/mqtt/test').at(-1)?.body).toEqual({ host: '192.168.1.20', port: 1884, user: 'ha', pwd: '', tls: false });
    expect(app.text()).toContain('Broker : refuse (CONNACK=5)');
    await click('Sauver & redémarrer');
    expect(posted('/config.json').at(-1)?.body).toMatchObject({ mqtt_host: '192.168.1.20', mqtt_port: 1884, publish_interval_ms: 5000, stove_name: 'Salon' });
    state.restarting = null;
  });
  it('MQTT : un nom trop long en octets ne part pas', async () => {
    await go('network/wifi');
    await go('network/mqtt');
    const before = posted('/config.json').length;
    await app.find('#stove-name').setValue('é'.repeat(16));
    await click('Sauver & redémarrer');
    expect(toastState.text).toContain('Trop long');
    expect(posted('/config.json')).toHaveLength(before);
    await go('network/wifi');
  });
  it('Cloud : proposee sur la carte qui l\'a, et enregistree', async () => {
    await go('network/cloud');
    expect(app.text()).toContain('Cloud Extraflame');
    await click('Sauver & redémarrer');
    expect(posted('/config.json').at(-1)?.body).toEqual({ cloud_enabled: false, tc2_username: 'moi@exemple.com', tc2_password: '' });
    state.restarting = null;
  });
});

describe('ota', () => {
  it('verifie la derniere version et ne propose que l\'image de cette carte', async () => {
    await go('ota');
    await click('Vérifier version disponible');
    expect(app.find<HTMLInputElement>('#ota-url').element.value).toBe(`https://example.invalid/${OTA_ASSET}`);
  });
  it('envoi d\'un fichier refuse : rien ne part (l\'envoi confirme : ota-upload.test.ts)', async () => {
    app.findComponent(OpFileInput).vm.$emit('chosen', new File([new Uint8Array(8)], 'image.bin'));
    await settle();
    expect(await answer(false)).toBe('Uploader firmware .bin');
    expect(posted('/ota/upload')).toHaveLength(0);
  });
  it('Pull refuse par le module : l\'echec se dit aussitot', async () => {
    box.pullRefused = true;
    const polls = got('/ota/status').length;
    await click('Pull');
    await answer(true);
    expect(toastState.text).toContain('HTTP 400');
    await settle(3000);
    expect(got('/ota/status').length - polls).toBeLessThanOrEqual(1);
    box.pullRefused = false;
  });
  it('Pull : confirme, puis suit /ota/status jusqu\'au redemarrage', async () => {
    const pulls = posted('/ota/pull').length;
    await click('Pull');
    await answer(false);
    expect(posted('/ota/pull')).toHaveLength(pulls);
    box.otaStates = [OTA_STATE.receiving, OTA_STATE.verifying, OTA_STATE.rebooting];
    await click('Pull');
    await answer(true);
    expect(posted('/ota/pull').at(-1)?.body).toEqual({ url: `https://example.invalid/${OTA_ASSET}` });
    await settle(3000);
    expect(got('/ota/status').length).toBeGreaterThanOrEqual(3);
    expect(state.restarting).toBe('Reboot en cours, patiente ~10 s...');
    state.restarting = null;
  });
});

describe('systeme', () => {
  it('safe mode, redemarrage, reset usine : chacun confirme', async () => {
    await go('system/device');
    for (const [label, path] of [['Activer safe mode + reboot', '/api/safe_mode'], ['Redémarrer', '/reboot'], ['Reset usine', '/factory']] as const) {
      const before = posted(path).length;
      await click(label);
      await answer(false);
      expect(posted(path)).toHaveLength(before);
      await click(label);
      await answer(true);
      expect(posted(path)).toHaveLength(before + 1);
      state.restarting = null;
    }
  });
  it('Guardian Mode : montre, sans rien enregistrer (le firmware ne lit pas encore ses reglages)', async () => {
    const before = posted('/config.json').length;
    expect(app.text()).toContain('Pas encore pris en compte par le firmware');
    expect(app.find<HTMLInputElement>('input[role=switch]').element.disabled).toBe(true);
    expect(posted('/config.json')).toHaveLength(before);
  });
  it('bus Micronova et journal : relus en direct', async () => {
    await go('system/bus');
    expect(got('/debug/uart').length).toBeGreaterThan(0);
    expect(app.text()).toContain('RX-READ');
    await go('system/log');
    expect(got('/debug/logs').length).toBeGreaterThan(0);
    expect(app.find('.log .e').text()).toContain('MQTT: refuse');
  });
});

describe('contrat', () => {
  it('chaque route du faux module a ete appelee, et aucune inconnue', () => {
    expect(box.unknown).toEqual([]);
    const missed = box.routes.filter(r => !box.calls.some(c => c.method === r.method && (typeof r.path === 'string' ? c.path === r.path : r.path.test(c.path))));
    expect(missed.map(r => `${r.method} ${String(r.path)}`)).toEqual([]);
  });
});
