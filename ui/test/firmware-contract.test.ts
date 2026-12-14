// @vitest-environment node
/// <reference types="node" />
// Le contrat entre la page et le firmware, verifie dans les SOURCES du firmware : les valeurs numerotees que la
// page nomme (etats OTA, sens des trames), les textes francais que le firmware compose et que la page traduit, les
// routes et les champs JSON. Le firmware change une valeur, renomme un champ ou retire une route : ces essais
// echouent, au lieu d'une page qui affiche « Etat 3 » ou qui envoie un champ que plus personne ne lit.
import { readFileSync } from 'node:fs';
import { describe, expect, it } from 'vitest';
import { FRAME_DIR, OTA_STATE } from '../src/domain';
import { FIRMWARE_TEXTS } from '../src/i18n/dict';
import type { ConfigUpdate, PelletConfig } from '../src/api/types';
import { fakeBox, status } from './fakebox';

const main = new URL('../../firmware/main/', import.meta.url);
const read = (file: string): string => readFileSync(new URL(file, main), 'utf8');
const otaH = read('ota.h'), micronovaH = read('micronova.h'), micronovaC = read('micronova.c'), webUi = read('web_ui.c');
const firmwareC = ['micronova.c', 'mqtt_bridge.c', 'web_ui.c'].map(read).join('\n');
/* Le nom C d'une cle camelCase : rxRead -> RX_READ. */
const upper = (key: string): string => key.replace(/[A-Z]/g, c => `_${c}`).toUpperCase();
const define = (src: string, name: string): number | null => {
  const m = src.match(new RegExp(`\\b${name}\\s*=?\\s*(\\d+)`));
  return m?.[1] ? Number(m[1]) : null;
};

describe('valeurs numerotees', () => {
  it('OTA_STATE suit l\'enum de ota.h, entree pour entree', () => {
    for (const [key, value] of Object.entries(OTA_STATE)) expect(define(otaH, `OTA_STATE_${upper(key)}`), key).toBe(value);
    expect((otaH.match(/\bOTA_STATE_[A-Z]+\s*=/g) ?? []).length).toBe(Object.keys(OTA_STATE).length);
  });
  it('FRAME_DIR suit les MN_DIR_* de micronova.h', () => {
    for (const [key, value] of Object.entries(FRAME_DIR)) expect(define(micronovaH, `MN_DIR_${upper(key)}`), key).toBe(value);
  });
});

describe('textes composes par le firmware', () => {
  it('chaque texte traduit existe encore dans le firmware (un modele {0} comme un printf)', () => {
    for (const fr of Object.keys(FIRMWARE_TEXTS)) {
      const literal = JSON.stringify(fr).replace('{0}', '%d');
      expect(firmwareC.includes(literal), fr).toBe(true);
    }
  });
  it('chaque libelle d\'etat et chaque jour du chrono a sa traduction', () => {
    const table = (name: string): string[] => {
      const m = micronovaC.match(new RegExp(`${name}[^=]*=\\s*\\{([^}]*)\\}`));
      if (!m?.[1]) throw new Error(`${name} introuvable dans micronova.c`);
      return [...m[1].matchAll(/"((?:[^"\\]|\\.)*)"/g)].map(x => x[1] ?? '');
    };
    const labels = [...table('mn_state_labels'), ...table('day_names'), 'Inconnu'];
    expect(labels.length).toBeGreaterThan(10);
    for (const l of labels) expect(Object.hasOwn(FIRMWARE_TEXTS, l), l).toBe(true);
  });
});

describe('routes et champs', () => {
  /* Les routes que la page appelle (celles du faux module, que app.test.ts appelle toutes) sont dans la table du
     firmware, avec la bonne methode. La derniere version publiee est lue chez GitHub, pas sur le module. */
  const table = [...webUi.matchAll(/\.uri = "([^"]+)",\s*\.method = HTTP_(GET|POST)/g)].map(m => ({ uri: m[1] ?? '', method: m[2] ?? '' }));
  it('la table des routes du firmware se lit', () => { expect(table.length).toBeGreaterThan(30); });
  it('chaque route appelee par la page existe dans web_ui.c', () => {
    const local = fakeBox().routes.filter(r => typeof r.path !== 'string' || r.path.startsWith('/'));
    for (const r of local) {
      const served = table.filter(t => t.method === r.method).some(t => (typeof r.path === 'string'
        ? t.uri === r.path
        : r.path.test(t.uri.replace('*', '1'))));
      expect(served, `${r.method} ${String(r.path)}`).toBe(true);
    }
    expect(table.some(t => t.method === 'POST' && t.uri === '/ota/upload')).toBe(true);
    expect(table.some(t => t.method === 'GET' && t.uri === '/app.js')).toBe(true);
  });
  it('chaque champ du statut du poele est ecrit par web_ui.c', () => {
    for (const key of Object.keys(status().stove) satisfies string[]) expect(webUi.includes(`(stove, "${key}"`), key).toBe(true);
  });
  it('les bornes du choix de puissance viennent de micronova.h', () => {
    expect(webUi).toContain('cJSON_AddNumberToObject(stove, "power_min", MN_POWER_MIN);');
    expect(webUi).toContain('cJSON_AddNumberToObject(stove, "power_max", MN_POWER_MAX);');
  });
  /* Chaque champ que la page peut envoyer : la liste est verifiee COMPLETE par le compilateur (satisfies). */
  const UPDATE_KEYS = {
    wifi_ssid: true, wifi_pwd: true, mqtt_host: true, mqtt_port: true, mqtt_user: true, mqtt_pwd: true, mqtt_prefix: true, mqtt_tls: true,
    stove_name: true, ha_discovery: true, publish_interval_ms: true, cloud_enabled: true, tc2_username: true, tc2_password: true, pellet: true,
    guardian_enabled: false, guardian_url: false, guardian_token: false, guardian_action: false,
  } as const satisfies Record<keyof ConfigUpdate, boolean>;
  const PELLET_KEYS = {
    tank_capacity_kg: true, sack_size_kg: true, price_per_sack: true, winter_days: true,
    stove_nominal_kw: true, stove_min_kw: true, stove_efficiency: true, pellet_calorific: true,
  } as const satisfies Record<keyof NonNullable<ConfigUpdate['pellet']>, true>;
  const post = webUi.slice(webUi.indexOf('static esp_err_t handle_config_post'), webUi.indexOf('static esp_err_t handle_reboot'));
  it('chaque champ envoye est lu par handle_config_post', () => {
    for (const [key, read] of Object.entries(UPDATE_KEYS)) if (read) expect(post.includes(`"${key}"`), key).toBe(true);
    for (const key of Object.keys(PELLET_KEYS)) expect(post.includes(`"${key}"`), key).toBe(true);
  });
  /* Le Guardian Mode (carte d'origine, EXPERIMENTAL) : l'ancienne page envoyait deja ces champs, et le firmware ne
     les lit pas. La page garde la meme carte ; cet essai echouera le jour ou le firmware les lira, pour que la liste
     ci-dessus soit alors corrigee. */
  it('les champs du Guardian Mode ne sont pas encore lus par le firmware', () => {
    for (const [key, read] of Object.entries(UPDATE_KEYS)) if (!read) expect(post.includes(`"${key}"`), key).toBe(false);
  });
  it('la consommation par niveau n\'est jamais envoyee : le firmware la calcule', () => {
    const computed: (keyof PelletConfig)[] = ['consumption_p1', 'consumption_p2', 'consumption_p3', 'consumption_p4', 'consumption_p5'];
    for (const key of computed) expect(Object.hasOwn(PELLET_KEYS, key)).toBe(false);
  });
});

