// L'interface entiere, montee contre le faux module : chaque ecran, chaque appel d'API et chaque confirmation.
// Un geste confirme part ; le meme geste refuse ne part pas. A la fin, chaque route du faux module a ete appelee
// au moins une fois, et aucune route inconnue ne l'a ete.
import { afterAll, beforeAll, describe, expect, it, vi } from 'vitest';
import type { VueWrapper } from '@vue/test-utils';
import OpFileInput from '#isno-ui/components/OpFileInput.vue';
import { askState } from '#isno-ui/ask';
import { toastState } from '#isno-ui/toast';
import { loadConfig, state } from '../src/store';
import { CLICK_KIND, LANG, OTA_STATE, READ_ONLY_MODE, STOVE_STATE } from '../src/domain';
import { setLang } from '../src/i18n/index';
import { OTA_ASSET, collection, stoveModel, type FakeBox } from './fakebox';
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
    await app.find('button[aria-label="Monter la consigne"]').trigger('click');   // 21 -> 22
    await app.find('button[aria-label="Monter la consigne"]').trigger('click');   // -> 23
    await app.find('button[aria-label="Monter la consigne"]').trigger('click');   // -> 24
    await app.find('button[aria-label="Baisser la consigne"]').trigger('click');  // -> 23
    const [setpoint, power] = app.findAll('button').filter(b => b.text().trim() === '✓');
    await setpoint!.trigger('click');
    await app.find('button[aria-label="Niveau 4"]').trigger('click');
    expect(app.text()).toContain('Poêle : P3');                                   // choisi, pas encore envoye
    await power!.trigger('click');
    await settle();
    expect(posted('/api/stove/setpoint/23')).toHaveLength(1);
    expect(posted('/api/stove/power/4')).toHaveLength(1);
  });
});

describe('tableau de bord, selon le poele', () => {
  it('une commande que le module dit inutile est inactive, et ne part pas', async () => {
    box.stove = { commands: { on: false, off: true, reset_alarm: false } };
    await settle(5000);
    const disabled = (text: string): boolean => app.findAll('button').find(x => x.text().trim() === text)?.attributes('disabled') !== undefined;
    expect(disabled('Allumer')).toBe(true);
    expect(disabled('Reset alarme')).toBe(true);
    expect(disabled('Éteindre')).toBe(false);
    const before = posted('/api/stove/on').length;
    await click('Allumer');
    expect(posted('/api/stove/on')).toHaveLength(before);
    box.stove = {};
    await settle(5000);
  });
  it('en alarme, la case Etat dit seulement Alarme et son nom ; elle mene a Maintenance, avec l\'aide du manuel', async () => {
    box.stove = { state: STOVE_STATE.alarm, alarm_code: 144 };
    await settle(5000);
    expect(app.text()).toContain('Porte ouverte (réservoir, foyer ou tiroir à cendres)');
    expect(app.text()).not.toContain('Bien fermer le réservoir');               // l'aide reste dans Maintenance
    expect(app.text()).not.toContain('Chaque bouton n\'est actif');
    await app.find('button.alarm').trigger('click');
    await settle();
    expect(location.hash).toBe('#stove/maint');
    await settle(5000);
    expect(app.text()).toContain('à acquitter sur l\'écran du poêle');          // etat 8 : sur l'ecran du poele
    expect(app.text()).toContain('Bien fermer le réservoir, la porte et le tiroir à cendres');
    await go('dashboard');
    box.stove = { state: 1, alarm_code: 4 };                                    // allumage : le registre vaut 4 un instant
    await settle(5000);
    expect(app.find('button.alarm').exists()).toBe(false);
    box.stove = {};
    await settle(5000);
  });
  it('sans consigne reglable (I_CALD), la consigne disparait', async () => {
    expect(app.text()).toContain('Consigne ambiance');
    box.stove = { setpoint_settable: false };
    await settle(5000);
    expect(app.text()).not.toContain('Consigne ambiance');
    box.stove = {};
    await settle(5000);
  });
  it('la puissance reelle se lit sous les segments, niveau pour niveau', async () => {
    expect(app.findAll('.real span.on')).toHaveLength(3);                       // power_real 3
    box.stove = { power_real: 1 };
    await settle(5000);
    expect(app.findAll('.real span.on')).toHaveLength(1);
    box.stove = {};
    await settle(5000);
  });
  it('la puissance reelle se lit aussi au lecteur d\'ecran', () => {
    const real = app.find('.real');
    expect(real.attributes('role')).toBe('meter');
    expect(real.attributes('aria-label')).toBe('Puissance réelle');
    expect(real.attributes('aria-valuenow')).toBe('3');
    expect(real.attributes('aria-valuetext')).toBe('P3');
  });
  it('une consigne choisie pendant un envoi reste a l\'ecran quand la reponse arrive', async () => {
    let release!: () => void;
    box.settingHold = new Promise<void>(r => { release = r; });
    const shown = () => app.find('.dial .big').text();
    await app.find('button[aria-label="Monter la consigne"]').trigger('click');   // 21 -> 22
    await app.find('button[aria-label="Envoyer la consigne"]').trigger('click');  // part, la reponse attend
    await app.find('button[aria-label="Monter la consigne"]').trigger('click');   // -> 23, pendant l'envoi
    box.settingHold = null;
    release();
    await settle(5000);                                                          // le statut redit 21
    expect(shown()).toContain('23');
    await app.find('button[aria-label="Baisser la consigne"]').trigger('click');
    await app.find('button[aria-label="Baisser la consigne"]').trigger('click');  // de retour a 21
    await settle(5000);
  });
  it('le bouton d\'envoi devient principal tant que le choix differe du poele', async () => {
    const sendSetpoint = () => app.find('button[aria-label="Envoyer la consigne"]');
    expect(sendSetpoint().classes()).not.toContain('primary');
    await app.find('button[aria-label="Monter la consigne"]').trigger('click');
    expect(sendSetpoint().classes()).toContain('primary');
    await app.find('button[aria-label="Baisser la consigne"]').trigger('click');  // de retour a la valeur du poele
    expect(sendSetpoint().classes()).not.toContain('primary');
  });
  const fans = () => app.findAll('.op-card').find(c => c.text().includes('Ventilations'));
  const modeChip = (fan: string, mode: string) =>
    fans()!.find(`[aria-label="Mode de la ventilation ${fan}"]`).findAll('.op-chip').find(c => c.text() === mode)!;
  const withExtra = async (extra: Record<string, number>, more: FakeBox['stove'] = {}): Promise<void> => {
    box.stove = { ...more, model: { ...stoveModel(), extra } };
    await settle(5000);
  };
  it('les ventilations du type se montrent, chacune avec son mode choisi', async () => {
    expect(fans()?.text()).toContain('Canal 1');
    expect(modeChip('Canal 1', 'AUTO').attributes('aria-pressed')).toBe('true');   // fan_can1 2, type en modes
    expect(modeChip('Canal 1', 'OFF').attributes('aria-pressed')).toBe('false');
    expect(fans()?.text()).not.toContain('Canal 2');                               // pas dans le bloc extra du type
    await withExtra({});                                                           // aucune ventilation : la case disparait
    expect(fans()).toBeUndefined();
    box.stove = {};
    await settle(5000);
  });
  it('sans sonde lue, un canal ne montre ni temperature ni consigne', async () => {
    await withExtra({ fan_can1: 1, set_can1: 24 });
    expect(modeChip('Canal 1', 'COMFORT').attributes('aria-pressed')).toBe('true');
    expect(fans()?.text()).not.toContain('24');
    expect(fans()?.find('.duct').exists()).toBe(false);
    box.stove = {};
    await settle(5000);
  });
  it('le mode se choisit comme sur la telecommande : OFF seulement pour un canal', async () => {
    await withExtra({ fan_amb: 2, fan_can1: 2 });
    const amb = fans()!.find('[aria-label="Mode de la ventilation Ambiance"]').findAll('.op-chip').map(c => c.text());
    expect(amb).toEqual(['COMFORT', 'AUTO']);
    const sent = () => box.calls.filter(c => c.path.startsWith('/api/stove/fan/')).map(c => c.path);
    await modeChip('Canal 1', 'AUTO').trigger('click');                            // deja choisi : rien ne part
    expect(sent()).toEqual([]);
    await modeChip('Canal 1', 'OFF').trigger('click');
    await modeChip('Ambiance', 'COMFORT').trigger('click');
    await settle(0);
    expect(sent()).toEqual(['/api/stove/fan/can1/0', '/api/stove/fan/amb/1']);
    box.stove = {};
    await settle(5000);
  });
  it('un type en niveaux garde le niveau lu, sans choix de mode', async () => {
    box.stove = { model: { ...stoveModel(), fan_modes: false, extra: { fan_amb: 3 } } };
    await settle(5000);
    expect(fans()?.findAll('.op-chip')).toHaveLength(0);
    expect(fans()?.find('.op-badge').exists()).toBe(true);
    box.stove = {};
    await settle(5000);
  });
  it('avec sa sonde lue, un canal montre sa temperature et regle sa consigne dans les bornes du type', async () => {
    await withExtra({ fan_can2: 2, set_can2: 36, t_can2: 19.5 });
    expect(fans()?.find('.duct-temp').text()).toBe('19.5°C');
    expect(fans()?.text()).toContain('consigne 36 °C');
    const plus = () => fans()!.find('button[aria-label="Monter la consigne de Canal 2"]');
    const send = () => fans()!.find('button[aria-label="Envoyer la consigne de Canal 2"]');
    expect(send().classes()).not.toContain('primary');
    expect(send().attributes('disabled')).toBeDefined();                          // rien de neuf : rien a reecrire
    await plus().trigger('click');                                                 // 37, la borne du type
    expect(plus().attributes('disabled')).toBeDefined();
    expect(send().classes()).toContain('primary');
    await send().trigger('click');
    await settle(0);
    expect(posted('/api/stove/duct_setpoint/2/37')).toHaveLength(1);
    await fans()!.find('button[aria-label="Baisser la consigne de Canal 2"]').trigger('click');
    box.stove = {};
    await settle(70 * 1000);                                                       // le choix non envoye reprend la valeur du poele
  });
  it('une consigne de canal pas encore lue ne se regle pas a partir de 0', async () => {
    await withExtra({ fan_can2: 2, t_can2: 19.5 });                               // sonde lue, consigne pas encore
    expect(fans()?.find('.duct').exists()).toBe(false);
    expect(fans()?.text()).not.toContain('consigne 0');
    box.stove = {};
    await settle(5000);
  });
  it('une sonde lue sur un type sans consigne de canal reglable ne donne pas de reglage', async () => {
    box.stove = { model: { ...stoveModel(), duct_temp_max: 0, extra: { fan_can2: 2, set_can2: 30, t_can2: 19.5 } } };
    await settle(5000);
    expect(fans()?.find('.duct').exists()).toBe(false);
    box.stove = {};
    await settle(5000);
  });
  it('en lecture seule, ni mode ni consigne de canal ne partent', async () => {
    await withExtra({ fan_can2: 2, set_can2: 30, t_can2: 19.5 }, { read_only: true });
    expect(modeChip('Canal 2', 'OFF').attributes('disabled')).toBeDefined();
    for (const label of ['Monter la consigne de Canal 2', 'Baisser la consigne de Canal 2', 'Envoyer la consigne de Canal 2'])
      expect(fans()!.find(`button[aria-label="${label}"]`).attributes('disabled'), label).toBeDefined();
    box.stove = {};
    await settle(5000);
  });
  it('Personnaliser masque une case, et ce navigateur s\'en souvient', async () => {
    const tile = (title: string) => app.findAll('.op-card h2').some(h => h.text() === title);
    expect(tile('Allumages')).toBe(true);
    await click('Personnaliser');
    const chip = () => app.findAll('.op-chip').find(c => c.text() === 'Allumages')!;
    await chip().trigger('click');
    expect(tile('Allumages')).toBe(false);
    expect(chip().attributes('aria-pressed')).toBe('false');
    expect(JSON.parse(localStorage.getItem('dashboard_hidden') ?? '[]')).toEqual(['starts']);
    await chip().trigger('click');
    expect(tile('Allumages')).toBe(true);
    expect(JSON.parse(localStorage.getItem('dashboard_hidden') ?? '[]')).toEqual([]);
    await click('Personnaliser');
  });
  it('l\'en-tete montre l\'heure du module et l\'horloge du poele, avec son ecart', () => {
    expect(app.text()).toContain('Horloge poêle');
    expect(app.text()).toContain('décalée de');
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
    box.prWrite = true;   // le firmware actuel la coupe : l'essai de l'ecriture la suppose ouverte
    await go('stove/maint');
    expect(got('/api/params/tech').length).toBeGreaterThan(0);
    expect(got('/api/history/alarms').length).toBeGreaterThan(0);
    expect(app.text()).toContain('Coclea (vis pellet) fortement sous factory');
    expect(app.text()).toContain('Échec allumage');
  });
  it('maintenance : les registres propres au type, nommes, en mode ou en position', () => {
    const text = app.text();
    expect(text).toContain('Température chambre (sonde K)');
    expect(text).toContain('410 °C');
    expect(text).toContain('AUTO');                 // fan_can1 = 2, ventilation en mode sur ce type
    expect(text).toContain('fermé (0 %)');          // brazier_pos = 0
    expect(text).toContain('1650 tr/min');
    expect(text).toContain('mystere');              // cle inconnue de la page : montree sous son nom
    expect(text).toContain('Température fumées');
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
  it('maintenance : sans table Pr pour le type, pas de parametres techniciens, diagnostic sans conseil Pr, instantane toujours la', async () => {
    box.prTable = false;
    await click('Rafraîchir valeurs');
    const text = app.text();
    expect(text).not.toContain('Paramètres techniciens (UT04)');
    expect(text).not.toContain('Coclea (vis pellet) fortement sous factory');
    expect(app.findAll('button').filter(x => x.attributes('aria-label')?.startsWith('Modifier'))).toHaveLength(0);
    expect(text).toContain('Snapshot EEPROM complet');
    // L'historique se relit sur place, sans la carte UT04 et son bouton.
    const history = () => app.findAll('.op-card').find(c => c.text().includes('Historique alarmes'))?.text() ?? '';
    expect(history()).not.toContain('Porte ouverte');
    box.alarms = [{ code: 144, ts_start: 1700000000, ts_end: 1700000060 }];
    await click('Rafraîchir');
    expect(history()).toContain('Porte ouverte');
    box.alarms = null;
    box.prTable = true;
    await go('stove/conso');   // la carte a disparu avec son bouton : la page se relit en revenant
    await go('stove/maint');
    expect(app.text()).toContain('Paramètres techniciens (UT04)');
  });
  it('maintenance : un premier chargement en echec se relance sur place', async () => {
    box.techFails = true;
    await go('stove/conso');
    await go('stove/maint');
    expect(app.text()).toContain('Erreur chargement');
    expect(app.text()).not.toContain('Paramètres techniciens (UT04)');
    box.techFails = false;
    await click('Réessayer');
    expect(app.text()).not.toContain('Erreur chargement');
    expect(app.text()).toContain('Paramètres techniciens (UT04)');
  });
  it('maintenance : sans ecriture acceptee par le firmware, aucun parametre ne se modifie', async () => {
    box.prWrite = false;
    await click('Rafraîchir valeurs');
    expect(app.text()).toContain('Coclea (vis pellet) fortement sous factory');
    expect(app.findAll('button').filter(x => x.attributes('aria-label')?.startsWith('Modifier'))).toHaveLength(0);
  });
  it('maintenance : historique, libelle selon le type ; cle inconnue et code inconnu se disent', async () => {
    box.alarms = [{ code: 16, ts_start: 1, ts_end: 2 }, { code: 145, ts_start: 3, ts_end: 4 }, { code: 99, ts_start: 5, ts_end: 6 }, { code: 144, ts_start: 7, ts_end: 8 }];
    await click('Rafraîchir valeurs');
    const text = app.text();
    expect(text).toContain('Échec allumage');
    expect(text).toContain('Porte ouverte (réservoir, foyer ou tiroir à cendres)');
    expect(text).toContain('cle_inconnue');
    expect(text).toContain('code 99 (inconnu pour ce type)');
    box.alarms = null;
  });
  it('maintenance : historique du poele, mois deduits de son horloge, libelles selon le type', () => {
    const card = app.findAll('.op-card').find(c => c.text().includes('Historique du poêle'));
    expect(card).toBeDefined();
    const text = card?.text() ?? '';
    expect(text).toMatch(/12\/12\D+09:05/);
    expect(text).toMatch(/28\/11\D+20:10/);
    expect(text).toMatch(/30\/10\D+07:00/);
    expect(text).toContain('Échec allumage');
    expect(text).toContain('Porte ouverte (réservoir, foyer ou tiroir à cendres)');
  });
  it('maintenance : des fumees froides ne se signalent que poele en marche', async () => {
    box.stove = { state: STOVE_STATE.off, t_smoke: 40 };
    await settle(5000);
    expect(app.text()).not.toContain('Températures fumées basses');
    box.stove = { state: STOVE_STATE.work, t_smoke: 40 };
    await settle(5000);
    expect(app.text()).toContain('Températures fumées basses');
    box.stove = {};
    await settle(5000);
  });
  it('maintenance : alarme active, nommee selon le type', async () => {
    box.stove = { state: STOVE_STATE.alarm, alarm_code: 144 };
    await settle(5000);
    expect(app.text()).toContain('Code alarme actuel: 0x90 (Porte ouverte (réservoir, foyer ou tiroir à cendres)). Réservoir, porte ou tiroir à cendres ouverts');
    expect(app.text()).toContain('vérifier l\'entrée d\'air.');   // le conseil vient du manuel
    box.stove = {};
    await settle(5000);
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
  it('configuration : le modele de poele, choisi parmi ceux du firmware, part sans redemarrage', async () => {
    await go('stove/config');
    const select = app.find('#stove-model');
    const labels = select.findAll('option').map(o => o.text());
    expect(labels).toEqual(['Aucun choix (I_VENT_2 par défaut)', 'Autre modèle I_CALD', 'Terry Plus (I_CANAL_2)', 'Autre modèle I_CANAL_2', 'Teodora Evo (I_VENT)', 'Amika (I_VENT)', 'Autre modèle I_VENT', 'Autre modèle MCZ_MICRONOVA (relevé par un tiers, non vérifié)']);
    expect((select.element as HTMLSelectElement).selectedIndex).toBe(3);   // type 3 choisi, modele pas encore garde
    expect(app.text()).toContain('Table active : I_CANAL_2');
    await select.setValue('4');
    const reboots = posted('/reboot').length;
    await click('Enregistrer le modèle');
    expect(posted('/config.json').at(-1)?.body).toEqual({ stove_type: 8 });
    expect(localStorage.getItem('stove_model_name')).toBe('Teodora Evo');
    await settle(2000);
    expect(posted('/reboot')).toHaveLength(reboots);
    expect(app.text()).toContain('Enregistré, pris en compte sans redémarrage');
  });
  it('configuration : sur Black Label (type lu dans secret1), pas de choix du modele', async () => {
    box.stove = { model: { ...stoveModel(), type_selectable: false } };
    await settle(5000);
    expect(app.find('#stove-model').exists()).toBe(false);
    box.stove = {};
    await settle(5000);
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
  it('un type sans programmes declares (MCZ_MICRONOVA) : la page le dit et n\'ecrit rien', async () => {
    box.stove = { chrono_supported: false };
    await settle(5000);
    await go('chrono');
    expect(app.text()).toContain('Les programmes horaires ne sont pas déclarés pour ce type de poêle');
    expect(app.findAll('button').some(b => b.text() === 'Enregistrer chrono')).toBe(false);
    box.stove = {};
    await settle(5000);
  });
  it('lit le chrono, et ecrit les 4 programmes modifies', async () => {
    await go('chrono');
    expect(got('/api/chrono').length).toBeGreaterThan(0);
    const sunday = app.findAll('.program button.op-chip').filter(b => b.text() === 'dim');
    await sunday[0]!.trigger('click');
    await click('Enregistrer chrono');
    const body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1, enabled: true, start: '06:30', stop: '08:00', temp_c: 21, power: 3, days: [true, true, true, true, true, false, true] }, { id: 2 }, { id: 3 }, { id: 4 }] });
    expect(app.text()).toContain('3 écritures');
  });
  it('la puissance d\'un programme se choisit dans les bornes du statut et part avec le programme', async () => {
    await go('chrono');
    const power = app.find('#chrono-2-power');
    expect(power.findAll('option').map(o => o.text())).toEqual(['1', '2', '3', '4', '5']);
    await power.setValue('5');
    await click('Enregistrer chrono');
    const body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1, power: 3 }, { id: 2, power: 5 }, { id: 3 }, { id: 4 }] });
  });
  it('OFF a la place d\'une heure : lu, garde a l\'envoi, et decoche rend une heure', async () => {
    await go('chrono');
    const off = app.find('#chrono-3-start-off');
    expect((off.element as HTMLInputElement).checked).toBe(true);
    expect(app.find('#chrono-3-start').attributes('disabled')).toBeDefined();
    expect((app.find('#chrono-1-start-off').element as HTMLInputElement).checked).toBe(false);
    await app.find('#chrono-1-stop-off').setValue(true);
    await click('Enregistrer chrono');
    let body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1, start: '06:30', stop: 'OFF' }, { id: 2 }, { id: 3, start: 'OFF' }, { id: 4 }] });
    await app.find('#chrono-1-stop-off').setValue(false);
    await off.setValue(false);
    await click('Enregistrer chrono');
    body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1, stop: '08:00' }, { id: 2 }, { id: 3, start: '00:00' }, { id: 4 }] });
  });
  it('une heure se choisit en heures et en minutes de 10 en 10, le pas du poele', async () => {
    await go('chrono');
    const hour = app.find('#chrono-2-start'), min = app.find('#chrono-2-start-min');
    expect(hour.findAll('option')).toHaveLength(24);
    expect(min.findAll('option').map(o => o.text())).toEqual(['00', '10', '20', '30', '40', '50']);
    expect((hour.element as HTMLSelectElement).value).toBe('06');
    expect((min.element as HTMLSelectElement).value).toBe('30');
    await hour.setValue('10');
    await min.setValue('10');
    await app.find('#chrono-2-stop-min').setValue('50');
    await click('Enregistrer chrono');
    const body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1 }, { id: 2, start: '10:10', stop: '08:50' }, { id: 3 }, { id: 4 }] });
  });
  it('le cadran dessine les programmes du jour et regle le programme choisi, au pas de 10 minutes', async () => {
    await go('chrono');
    const dayChip = (name: string) => app.findAll('.dial-box button.op-chip').find(b => b.text() === name)!;
    await dayChip('lun').trigger('click');
    expect(app.findAll('.dial .prog.on')).toHaveLength(1);           // P1, actif du lundi au vendredi
    await dayChip('sam').trigger('click');                             // (le premier essai coche le dimanche du P1)
    expect(app.findAll('.dial .prog.on')).toHaveLength(0);
    expect(app.find('.chrono-dial .c-warn').exists()).toBe(true);           // P1 choisi, mais pas le samedi
    expect(app.findAll('.dial .handle.idle')).toHaveLength(2);              // poignees grisees, toujours reglables
    await dayChip('lun').trigger('click');
    expect(app.findAll('.dial .handle.idle')).toHaveLength(0);
    // Clavier : fleche = 10 minutes, la liste suit.
    await app.find('.dial .handle.start').trigger('keydown', { key: 'ArrowUp' });
    expect((app.find('#chrono-1-start-min').element as HTMLSelectElement).value).toBe('40');
    // Pointeur : 00 en haut, 06 a droite, arrondi au pas de 10.
    const svg = app.find('svg.dial');
    (svg.element as SVGSVGElement).getBoundingClientRect = () => ({ left: 0, top: 0, width: 300, height: 300, right: 300, bottom: 300, x: 0, y: 0, toJSON: () => ({}) });
    await app.find('.dial .handle.stop').trigger('pointerdown', { pointerId: 1 });
    await svg.trigger('pointermove', { clientX: 290, clientY: 152 });
    await svg.trigger('pointerup');
    expect((app.find('#chrono-1-stop').element as HTMLSelectElement).value).toBe('06');
    expect((app.find('#chrono-1-stop-min').element as HTMLSelectElement).value).toBe('00');
    // Un autre programme se choisit par son nom ; ses poignees le reglent.
    await app.find('.program:nth-of-type(2) button.name').trigger('click');
    expect(app.find('.dial .handle.start').attributes('aria-label')).toContain('P2');
    await click('Enregistrer chrono');
    const body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1, start: '06:40', stop: '06:00' }, { id: 2 }, { id: 3 }, { id: 4 }] });
  });
  it('jours d\'un coup, boutons - / +, et la barre compte les modifications', async () => {
    await go('chrono');
    await click('Recharger depuis poêle');
    await settle(100);
    await app.find('.program:nth-of-type(4) button.name').trigger('click');   // P4
    expect(app.find('.savebar .state').text()).toBe('Aucune modification');
    const p4 = app.find('.program:nth-of-type(4)');
    await p4.findAll('button.preset').find(b => b.text() === 'Week-end')!.trigger('click');
    await p4.findAll('button.step')[1]!.trigger('click');                    // consigne +1
    await p4.findAll('button.step')[3]!.trigger('click');                    // puissance +1
    expect(app.find('.savebar .state').text()).toBe('9 modifications non enregistrées');  // 7 jours, consigne, puissance
    await click('Enregistrer chrono');
    const body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1 }, { id: 2 }, { id: 3 }, { id: 4, temp_c: 22, power: 4, days: [false, false, false, false, false, true, true] }] });
  });
  it('chevauchement et jours vides sont signales ; un programme se copie sur un autre', async () => {
    await go('chrono');
    await click('Recharger depuis poêle');
    await settle(100);
    const card = (n: number) => app.find(`.program:nth-of-type(${n})`);
    await card(1).find('button.name').trigger('click');
    await card(1).findAll('button.preset').find(b => b.text() === 'P2')!.trigger('click');   // P1 -> P2
    expect(app.find('.dial .handle.start').attributes('aria-label')).toContain('P2');      // la cible est choisie
    await card(2).find('input[role="switch"]').setValue(true);
    expect(card(2).find('.warn').text()).toContain('P1');
    expect(card(1).find('.warn').text()).toContain('P2');
    for (const chip of card(2).findAll('.days button.op-chip').filter(c => c.classes('on'))) await chip.trigger('click');
    expect(card(2).find('.warn').text()).toContain('aucun jour');
    await click('Enregistrer chrono');
    const body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1 }, { id: 2, enabled: true, start: '06:30', stop: '08:00', temp_c: 21, power: 3 }, { id: 3 }, { id: 4 }] });
    await click('Recharger depuis poêle');   // la page reprend le chrono du faux module pour les essais suivants
    await settle(100);
  });
  it('un programme qui passe minuit se compare au lendemain', async () => {
    await go('chrono');
    await click('Recharger depuis poêle');
    await settle(100);
    const p2 = app.find('.program:nth-of-type(2)');
    const time = async (field: string, h: string, m: string): Promise<void> => {
      await app.find(`#chrono-2-${field}`).setValue(h);
      await app.find(`#chrono-2-${field}-min`).setValue(m);
    };
    await p2.find('input[role="switch"]').setValue(true);
    await time('start', '22', '00');
    await time('stop', '07', '00');
    // Week-end seulement : dimanche 22:00 -> lundi 07:00 croise P1 (lun-ven 06:30 -> 08:00), sans jour commun.
    await p2.findAll('button.preset').find(b => b.text() === 'Week-end')!.trigger('click');
    expect(p2.find('.warn').text()).toContain('P1');
    await time('stop', '06', '00');   // lundi 06:00 : finit avant P1
    expect(p2.find('.warn').exists()).toBe(false);
    // Vendredi seulement : vendredi 22:00 -> samedi 07:00, P1 ne tourne pas le samedi.
    await time('stop', '07', '00');
    for (const chip of p2.findAll('.days button.op-chip')) if (chip.classes('on') !== (chip.text() === 'ven')) await chip.trigger('click');
    expect(p2.find('.warn').exists()).toBe(false);
    await click('Recharger depuis poêle');
    await settle(100);
  });
  it('une modification apres un enregistrement efface son resultat', async () => {
    await go('chrono');
    await app.find('#chrono-1-power').setValue('4');
    await click('Enregistrer chrono');
    expect(app.find('.savebar .state').text()).toBe('3 écritures');
    await app.find('#chrono-1-power').setValue('2');
    expect(app.find('.savebar .state').text()).toBe('1 modifications non enregistrées');
    await click('Recharger depuis poêle');
    await settle(100);
  });
  it('apres un envoi reussi, la barre compte par rapport a ce qui est parti', async () => {
    await go('chrono');
    await app.find('#chrono-1-power').setValue('4');   // 3 -> 4
    await click('Enregistrer chrono');
    await app.find('#chrono-1-power').setValue('3');   // de retour a 3 avant la relecture : 4 est dans le poele
    expect(app.find('.savebar .state').text()).toBe('1 modifications non enregistrées');
    await click('Recharger depuis poêle');
    await settle(100);
  });
  it('apres un envoi en partie refuse, un champ envoye compte tant qu\'il n\'est pas confirme', async () => {
    await go('chrono');
    await click('Recharger depuis poêle');
    await settle(100);
    box.chronoFailed = 1;
    await app.find('#chrono-1-power').setValue('4');   // 3 -> 4, peut-etre ecrit
    await click('Enregistrer chrono');
    await app.find('#chrono-1-power').setValue('3');   // retour a la valeur lue : le poele a peut-etre 4
    expect(app.find('.savebar .state').text()).toBe('1 modifications non enregistrées');
    box.chronoFailed = 0;
    await click('Recharger depuis poêle');
    await settle(100);
    expect(app.find('.savebar .state').text()).toBe('Aucune modification');
  });
  it('une modification faite pendant l\'envoi reste comptee quand la reponse arrive', async () => {
    await go('chrono');
    await click('Recharger depuis poêle');
    await settle(100);
    let release!: () => void;
    box.chronoHold = new Promise<void>(r => { release = r; });
    await app.find('#chrono-1-power').setValue('4');
    await click('Enregistrer chrono');                 // la reponse attend
    await app.find('#chrono-2-power').setValue('5');   // modifie pendant l'envoi
    box.chronoHold = null;
    release();
    await settle();
    expect(app.find('.savebar .state').text()).toBe('1 modifications non enregistrées');
    await click('Recharger depuis poêle');
    await settle(100);
  });
  it('apres une reponse perdue, un champ envoye compte tant qu\'il n\'est pas confirme', async () => {
    await go('chrono');
    await click('Recharger depuis poêle');
    await settle(100);
    box.chronoLost = true;
    await app.find('#chrono-1-power').setValue('4');   // 3 -> 4, le module a pu l'ecrire avant la coupure
    await click('Enregistrer chrono');
    box.chronoLost = false;
    await app.find('#chrono-1-power').setValue('3');   // retour a la valeur lue : le poele a peut-etre 4
    expect(app.find('.savebar .state').text()).toBe('1 modifications non enregistrées');
    await click('Recharger depuis poêle');
    await settle(100);
    expect(app.find('.savebar .state').text()).toBe('Aucune modification');
  });
  it('un programme de nuit coche deux jours de suite ne couvre pas deux fois le matin du cadran', async () => {
    await go('chrono');
    await click('Recharger depuis poêle');
    await settle(100);
    const p2 = app.find('.program:nth-of-type(2)');
    await p2.find('button.name').trigger('click');
    await p2.find('input[role="switch"]').setValue(true);
    for (const chip of p2.findAll('.days button.op-chip')) if (chip.classes('on') !== ['lun', 'mar'].includes(chip.text())) await chip.trigger('click');
    await app.find('#chrono-2-start').setValue('22');
    await app.find('#chrono-2-start-min').setValue('00');
    await app.find('#chrono-2-stop').setValue('06');
    await app.find('#chrono-2-stop-min').setValue('00');
    await app.findAll('.days-bar button.op-chip').find(b => b.text() === 'mar')!.trigger('click');
    // Mardi : la fin de lundi (00:00 -> 06:00) et le debut de mardi (22:00 -> minuit), pas 22:00 -> 06:00 en plus.
    const paths = app.findAll('.dial .prog').filter(g => g.find('.tag').text() === 'P2').map(g => g.find('.arc').attributes('d') ?? '');
    expect(paths).toHaveLength(2);
    const MIDNIGHT = '160.00 52.00';
    expect(paths.filter(d => d.startsWith(`M ${MIDNIGHT}`))).toHaveLength(1);   // la fin de la veille
    expect(paths.filter(d => !d.startsWith(`M ${MIDNIGHT}`)).every(d => d.endsWith(MIDNIGHT))).toBe(true);   // le jour s'arrete a minuit
    await click('Recharger depuis poêle');
    await settle(100);
  });
  it('le cadran du lendemain montre la fin d\'un programme qui passe minuit', async () => {
    await go('chrono');
    await click('Recharger depuis poêle');
    await settle(100);
    const p2 = app.find('.program:nth-of-type(2)');
    await p2.find('button.name').trigger('click');
    await p2.find('input[role="switch"]').setValue(true);
    for (const chip of p2.findAll('.days button.op-chip')) if (chip.classes('on') !== (chip.text() === 'lun')) await chip.trigger('click');
    await app.find('#chrono-2-start').setValue('22');
    await app.find('#chrono-2-start-min').setValue('00');
    await app.find('#chrono-2-stop').setValue('06');
    await app.find('#chrono-2-stop-min').setValue('00');
    const dayChip = (name: string) => app.findAll('.days-bar button.op-chip').find(b => b.text() === name)!;
    await dayChip('mar').trigger('click');
    // Mardi : P2 (coche lundi seulement) tourne de 00:00 a 06:00 ; le cadran le dit, sans « ne tourne pas ».
    expect(app.findAll('.dial .prog.on .tag').map(x => x.text())).toContain('P2');
    expect(app.find('.c-warn').exists()).toBe(false);
    await dayChip('mer').trigger('click');
    expect(app.find('.c-warn').exists()).toBe(true);   // mercredi : plus rien de P2
    await click('Recharger depuis poêle');
    await settle(100);
  });
  it('des ecritures refusees par le module sont dites, et les modifs restent dans la page', async () => {
    box.chronoFailed = 4;
    await go('chrono');
    const power = app.find('#chrono-3-power');
    await power.setValue('1');
    await click('Enregistrer chrono');
    expect(app.text()).toContain('4 écritures non envoyées au poêle : enregistre à nouveau');
    await settle(15000);
    expect((app.find('#chrono-3-power').element as HTMLSelectElement).value).toBe('1');
    box.chronoFailed = 0;
  });
  it('une modification non enregistree survit a un changement d\'onglet', async () => {
    await go('chrono');
    const monday = app.findAll('.program button.op-chip').filter(b => b.text() === 'lun');
    await monday[1]!.trigger('click');   // programme 2, lundi : retire
    await go('about');
    await settle(15000);
    await go('chrono');
    await settle(15000);
    await click('Enregistrer chrono');
    const body = posted('/api/chrono').at(-1)?.body;
    expect(body).toMatchObject({ programs: [{ id: 1 }, { id: 2, days: [false, true, true, true, true, false, false] }, { id: 3 }, { id: 4 }] });
  });
  it('la consigne d\'un programme a les bornes du type (eau sur chaudiere), pas celles de la consigne ambiante', async () => {
    box.stove = { chrono_temp_min: 65, chrono_temp_max: 80 };
    await settle(5000);
    const temp = app.find('#chrono-1-temp');
    expect([temp.attributes('min'), temp.attributes('max')]).toEqual(['65', '80']);
    box.stove = {};
    await settle(5000);
  });
  it('consigne sans puissance par programme (I_VENT_5) : le cadran montre la consigne, les heures dessous', async () => {
    box.chronoNoPower = true;
    await go('chrono');
    await click('Recharger depuis poêle');
    expect(app.find('.chrono-dial .c-temp').exists()).toBe(true);
    expect(app.find('.chrono-dial .c-range').exists()).toBe(false);           // pas par-dessus la consigne
    expect(app.find('.chrono-dial .c-sub').text()).toBe('06:30 → 08:00');
    box.chronoNoPower = false;
    await click('Recharger depuis poêle');
  });
  it('sans canal declare par le type, une seule section : pas de barre', async () => {
    await go('chrono');
    expect(app.find('.op-subtabs').exists()).toBe(false);
    expect(got('/api/chrono').every(c => c.query === undefined)).toBe(true);
  });
  it('canaux de ventilation : une section par canal, le chrono du canal en lecture seule, sans consigne ni puissance', async () => {
    box.stove = { chrono_ducts: 2 };
    await settle(5000);
    const posts = posted('/api/chrono').length;
    await go('chrono');
    expect(app.findAll('.op-subtabs .subtab').map(b => b.text())).toEqual(['Poêle', 'Canal 1', 'Canal 2']);
    await go('chrono/can1');
    expect(got('/api/chrono').at(-1)?.query).toBe('duct=1');
    expect(app.text()).toContain('Chrono du canal 1');
    expect(app.find('.chrono-dial .c-range').text()).toBe('18:00 → 22:00');
    expect(app.find('#can1-1-start').exists()).toBe(false);                 // rien a regler
    expect(app.find('#can1-1-temp').exists()).toBe(false);
    expect(app.find('.program .op-switch input').attributes('disabled')).toBeDefined();
    expect(app.findAll('.program .days button.op-chip').every(b => b.attributes('disabled') !== undefined)).toBe(true);
    expect(app.find('.savebar .state').text()).toBe('Lecture seule · lu il y a 3 min');   // l'age des valeurs, dit
    expect(app.findAll('button').some(b => b.text() === 'Enregistrer chrono')).toBe(false);
    expect(posted('/api/chrono')).toHaveLength(posts);
  });
  it('chrono d\'un canal pas encore lu par le module : chargement, puis affiche a la relecture', async () => {
    box.ductLoaded = false;
    await go('chrono/can2');
    expect(got('/api/chrono').at(-1)?.query).toBe('duct=2');
    expect(app.text()).toContain('Chargement...');
    box.ductLoaded = true;
    await settle(11000);
    expect(app.text()).not.toContain('Chargement...');
    expect(app.findAll('.program')).toHaveLength(4);
  });
  it('recharger un canal demande au module de relire le poele, et suit la lecture jusqu\'au bout', async () => {
    await go('chrono/can1');
    box.ductReading = true;
    await click('Recharger depuis poêle');
    expect(got('/api/chrono').at(-1)?.query).toBe('duct=1&refresh=1');
    expect(app.find('.savebar .state').text()).toBe('Lecture du poêle...');
    const asked = got('/api/chrono').length;
    box.ductReading = false;
    await settle(2500);
    expect(got('/api/chrono').length).toBeGreaterThan(asked);                  // redemande sans attendre les 10 s
    expect(got('/api/chrono').at(-1)?.query).toBe('duct=1');                  // sans relancer de lecture
    expect(app.find('.savebar .state').text()).toBe('Lecture seule · lu il y a 3 min');   // l'age des valeurs, dit
  });
  it('une lecture de canal qui repond apres la sortie de l\'ecran ne relance pas le suivi', async () => {
    await go('chrono/can1');
    box.ductReading = true;
    let release = (): void => {};
    box.chronoReadHold = new Promise<void>(r => { release = r; });
    await click('Recharger depuis poêle');                  // la reponse reste en route
    await go('dashboard');                                  // on quitte l'ecran avant qu'elle arrive
    box.chronoReadHold = null;
    release();
    await settle();
    const asked = got('/api/chrono').length;
    await settle(6500);                                     // plus de trois READING_MS
    expect(got('/api/chrono')).toHaveLength(asked);         // la vue cachee ne redemande rien
    box.ductReading = false;
  });
  it('le chrono du poele reste modifiable a cote des canaux', async () => {
    await go('chrono/main');
    expect(app.find('#chrono-1-start').exists()).toBe(true);
    expect(app.find('.savebar .state').text()).not.toBe('Lecture seule');
    expect(app.findAll('button').some(b => b.text() === 'Enregistrer chrono')).toBe(true);
    box.stove = {};
    await settle(5000);
  });
});

describe('a propos', () => {
  it('l\'identite du poele dit si sa table est verifiee, et ou se choisit le type', async () => {
    await go('about');
    expect(app.text()).toContain('adresses vérifiées sur un poêle réel');
    expect(app.text()).toContain('(sans choix : I_VENT_2)');
    expect(app.text()).toContain('matricola');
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
    expect(posted('/config.json').at(-1)?.body).toMatchObject({ mqtt_host: '192.168.1.20', mqtt_port: 1884, publish_interval_ms: 5000, stove_name: 'Salon', ha_lang: 0 });
    state.restarting = null;
  });
  it('MQTT : la langue des noms dans Home Assistant part avec la configuration', async () => {
    await go('network/wifi');
    await go('network/mqtt');
    expect((app.find('#ha-lang').element as HTMLSelectElement).value).toBe('0');
    await app.find('#ha-lang').setValue('1');
    await click('Sauver & redémarrer');
    expect(posted('/config.json').at(-1)?.body).toMatchObject({ ha_lang: 1 });
    state.restarting = null;
  });
  it('MQTT : un firmware sans langue Home Assistant ne la voit pas envoyer', async () => {
    box.config.ha_lang = undefined;   /* la reponse JSON n'a pas le champ */
    await go('network/wifi');
    await go('network/mqtt');
    expect(app.find('#ha-lang').exists()).toBe(false);
    await click('Sauver & redémarrer');
    expect(posted('/config.json').at(-1)?.body).not.toHaveProperty('ha_lang');
    state.restarting = null;
    delete box.config.ha_lang;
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
  it('Carte Click : ses mesures dans la langue de la page, et le choix enregistre', async () => {
    await go('system/click');
    expect(app.text()).toContain('Ambient 6 Click');
    expect(app.text()).toContain('Luminosité : 412 lx');
    setLang(LANG.en);
    await settle();
    expect(app.text()).toContain('Illuminance : 412 lx');
    setLang(LANG.fr);
    await settle();
    await app.find('#click-select').setValue('none');
    await click('Enregistrer');
    expect(posted('/api/click').at(-1)?.body).toEqual({ choice: 'none' });
  });
  it('Carte Click : un relais et une lumiere se commandent, l\'etat montre est celui du module', async () => {
    box.click = { ...box.click, id: 'relay-click', name: 'Relay Click', values: [
      { label: 'Relais 1', label_en: 'Relay 1', value: 'OFF', unit: '', order: 'relay_1', kind: CLICK_KIND.switch },
      { label: 'Lampe', label_en: 'Lamp', value: '40', unit: '', order: 'lamp', kind: CLICK_KIND.light }] };
    await settle(5000);
    const relay = app.find<HTMLInputElement>('.control input[role=switch]');
    expect(relay.element.checked).toBe(false);
    await relay.setValue(true);
    await settle(500);
    expect(posted('/api/click').at(-1)?.body).toEqual({ order: 'relay_1', value: 'ON' });
    expect(app.find<HTMLInputElement>('.control input[role=switch]').element.checked).toBe(true);
    const lamp = app.find<HTMLInputElement>('.control input[type=range]');
    lamp.element.value = '75';
    await lamp.trigger('change');
    await settle(500);
    expect(posted('/api/click').at(-1)?.body).toEqual({ order: 'lamp', value: '75' });
    expect(app.text()).toContain('Lampe : 75 %');
  });
  it('Carte Click : absente d\'une carte sans mikroBUS', async () => {
    box.mikrobus = false;
    await loadConfig();
    await settle();
    expect(app.text()).not.toContain('Carte Click');
    box.mikrobus = true;
    await loadConfig();
    await settle();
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

describe('poele non documente (discussion #64)', () => {
  it('la lecture seule se choisit dans Bus Micronova, et part telle quelle', async () => {
    await go('system/bus');
    expect(app.text()).toContain('Pas en vigueur : les commandes écrivent dans le poêle.');
    await app.find('#read-only-mode').setValue(String(READ_ONLY_MODE.on));
    await click('Enregistrer');
    expect(posted('/config.json').at(-1)?.body).toEqual({ read_only_mode: READ_ONLY_MODE.on });
  });
  it('un reglage de lecture seule que le module n\'a pas pu enregistrer n\'est pas annonce enregistre', async () => {
    await go('system/bus');
    box.configSaveFails = true;
    await app.find('#read-only-mode').setValue(String(READ_ONLY_MODE.off));
    await click('Enregistrer');
    await settle(0);
    expect(app.text()).not.toContain('✓ Enregistré');
    expect(app.text()).toContain('✗');
    box.configSaveFails = false;
  });
  it('en lecture seule : un bandeau, aucune commande ni reglage, les programmes sans enregistrement', async () => {
    box.stove = { read_only: true, commands: { on: false, off: false, reset_alarm: false } };
    await settle(5000);
    expect(app.text()).toContain('Lecture seule : le module n\'écrit rien dans le poêle.');
    expect(app.find('.notice a').attributes('href')).toBe('#system/bus');
    await go('dashboard');
    for (const label of ['Monter la consigne', 'Baisser la consigne', 'Monter la puissance', 'Baisser la puissance'])
      expect(app.find(`button[aria-label="${label}"]`).attributes('disabled'), label).toBeDefined();
    await go('chrono');
    expect(app.text()).toContain('Lecture seule : les programmes sont affichés');
    expect(app.find('.savebar').exists()).toBe(false);
    await go('system/bus');
    expect(app.text()).toContain('En vigueur : le module n\'écrit rien dans le poêle.');
    box.stove = {};
    await settle(5000);
  });
  it('le choix du modele mene a la collecte', async () => {
    await go('stove/config');
    const link = app.findAll('a').find(a => a.text() === 'Collecte de données, en lecture seule');
    expect(link?.attributes('href')).toBe('#system/bus');
  });
  it('une collecte part avec son etiquette et l\'heure du navigateur, suit son avancement, puis se range', async () => {
    await go('system/bus');
    expect(app.text()).toContain('Viviana 0');
    box.collectChanges = { 0x21: 4, 0x5A: 182 };
    await click('Poêle en marche');                       // la suggestion remplit l'etiquette
    expect(app.find<HTMLInputElement>('#collect-label').element.value).toBe('Poêle en marche');
    await click('Lancer la collecte');
    const body = posted('/api/collect').at(-1)?.body;
    expect(body).toMatchObject({ label: 'Poêle en marche' });
    expect(Reflect.get(Object(body), 'client_unix')).toBeGreaterThan(1700000000);
    expect(app.text()).toContain('Collecte « Poêle en marche » en cours');
    expect(app.text()).toContain('EEPROM : 128 / 256 adresses (2 sur 3)');
    expect(app.findAll('button').find(x => x.text() === 'Lancer la collecte')?.attributes('disabled')).toBeDefined();
    await settle(2000);
    expect(app.text()).not.toContain('en cours');
    expect(app.text()).toContain('RAM 255/256');
    expect(app.findAll('a').find(a => a.text() === 'Télécharger le paquet')?.attributes('href')).toBe('/api/collect/package');
  });
  it('deux collectes se comparent : seuls les registres qui changent, lus des deux cotes', async () => {
    await click('Comparer');
    expect(got('/api/collect/package').length).toBeGreaterThan(0);
    expect(app.text()).toContain('2 registres différents');
    const rows = app.findAll('.op-table tbody tr').map(r => r.text());
    expect(rows.some(r => r.includes('0x21') && r.includes('33 (0x21)') && r.includes('4 (0x04)'))).toBe(true);
    expect(rows.some(r => r.includes('0x5A') && r.includes('182 (0xB6)'))).toBe(true);
    expect(rows.some(r => r.includes('0x11'))).toBe(false);   // sans reponse d'un cote : pas une difference
  });
  it('une collecte arrivee apres la comparaison n\'est pas comparee sur des valeurs jamais lues', async () => {
    box.collectChanges = { 0x30: 7 };
    await click('Allumage');
    await click('Lancer la collecte');
    await settle(2000);                                        // la collecte 2 est gardee
    expect(app.text()).not.toContain('registres différents');  // l'ancien paquet ne vaut plus
    await app.find('#compare-b').setValue('2');
    expect(app.text()).not.toContain('0 registres différents');
    const reads = got('/api/collect/package').length;
    await click('Comparer');
    expect(got('/api/collect/package')).toHaveLength(reads + 1);
    expect(app.findAll('.op-table tbody tr').map(r => r.text()).some(r => r.includes('0x30') && r.includes('7 (0x07)'))).toBe(true);
  });
  it('une etiquette trop longue ne part pas ; le module plein ou occupe le dit', async () => {
    const before = posted('/api/collect').length;
    await app.find('#collect-label').setValue('é'.repeat(16));   // 32 octets
    expect(app.findAll('button').find(x => x.text() === 'Lancer la collecte')?.attributes('disabled')).toBeDefined();
    await app.find('#collect-label').setValue('Allumage');
    box.collectBusy = true;
    await click('Lancer la collecte');
    expect(app.text()).toContain('Une collecte ou un balayage est déjà en cours.');
    box.collectBusy = false;
    box.collections.push(collection(3, 'y'));
    await go('system/device');
    await go('system/bus');
    expect(app.text()).toContain('Le module garde déjà 4 collectes');
    expect(app.findAll('button').find(x => x.text() === 'Lancer la collecte')?.attributes('disabled')).toBeDefined();
    expect(posted('/api/collect')).toHaveLength(before + 1);
  });
  it('effacer une collecte se confirme', async () => {
    const before = posted('/api/collect/delete').length;
    const del = (): ReturnType<VueWrapper['findAll']>[number] => app.findAll('.list button').at(-1)!;
    await del().trigger('click');
    await settle();
    await answer(false);
    expect(posted('/api/collect/delete')).toHaveLength(before);
    await del().trigger('click');
    await settle();
    await answer(true);
    expect(posted('/api/collect/delete').at(-1)?.body).toEqual({ id: 3 });
    expect(app.text()).not.toContain('Le module garde déjà 4 collectes');
  });
  it('une lecture de l\'avancement qui repond apres la sortie de la section ne relance pas le suivi', async () => {
    await click('Nettoyage final');
    await click('Lancer la collecte');
    box.collectPolls = 10;                                     // la collecte dure
    let release = (): void => {};
    box.collectHold = new Promise<void>(r => { release = r; });
    await settle(2000);                                        // une relecture part et reste en route
    await go('system/device');                                 // on quitte la section avant sa reponse
    box.collectHold = null;
    release();
    await settle();
    const asked = got('/api/collect').length;
    await settle(6500);
    expect(got('/api/collect')).toHaveLength(asked);           // la section quittee ne redemande rien
    box.collectPolls = 0;
  });
});

describe('contrat', () => {
  it('chaque route du faux module a ete appelee, et aucune inconnue', () => {
    expect(box.unknown).toEqual([]);
    /* /ota/launcher : une carte installee par ISNO Launcher, essayee dans ota-launcher.test.ts. */
    const missed = box.routes.filter(r => r.path !== '/ota/launcher' && !box.calls.some(c => c.method === r.method && (typeof r.path === 'string' ? c.path === r.path : r.path.test(c.path))));
    expect(missed.map(r => `${r.method} ${String(r.path)}`)).toEqual([]);
  });
});
