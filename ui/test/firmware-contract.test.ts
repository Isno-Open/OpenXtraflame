// @vitest-environment node
/// <reference types="node" />
// Le contrat entre la page et le firmware, verifie dans les SOURCES du firmware : les valeurs numerotees que la
// page nomme (etats OTA, sens des trames), les textes francais que le firmware compose et que la page traduit, les
// routes et les champs JSON. Le firmware change une valeur, renomme un champ ou retire une route : ces essais
// echouent, au lieu d'une page qui affiche « Etat 3 » ou qui envoie un champ que plus personne ne lit.
import { readFileSync } from 'node:fs';
import { describe, expect, it } from 'vitest';
import { COLLECT_ERROR, COLLECT_SPACE, FAN_MODE, FAN_TARGET, FRAME_DIR, HA_LANG, OTA_STATE, READ_ONLY_MODE, STOVE_COMMAND, STOVE_STATE, STOVE_TABLE_STATUS } from '../src/domain';
import { FIRMWARE_TEXTS } from '../src/i18n/dict';
import type { ConfigUpdate, PelletConfig } from '../src/api/types';
import { ALARM_KEY_LABEL, MODEL_EXTRA } from '../src/model';
import { FIELD_BYTES } from '../src/limits';
import { POWER_LEVELS } from '../src/pellet';
import { config, fakeBox, status, stoveModel } from './fakebox';

const main = new URL('../../firmware/main/', import.meta.url);
const read = (file: string): string => readFileSync(new URL(file, main), 'utf8');
const otaH = read('ota.h'), micronovaH = read('micronova.h'), micronovaC = read('micronova.c'), webUi = read('web_ui.c');
const configH = read('config_nvs.h'), stoveMapH = read('stove_map.h'), stoveMapC = read('stove_map.c');
const firmwareC = ['micronova.c', 'mqtt_bridge.c', 'web_ui.c', 'ota.c'].map(read).join('\n');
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
  it('STOVE_STATE suit mn_stove_state_t (MN_STATE_*) de micronova.h, entree pour entree', () => {
    for (const [key, value] of Object.entries(STOVE_STATE)) expect(define(micronovaH, `MN_STATE_${upper(key)}`), key).toBe(value);
    expect((micronovaH.match(/\bMN_STATE_[A-Z_]+\s*=/g) ?? []).length).toBe(Object.keys(STOVE_STATE).length);
  });
  it('STOVE_TABLE_STATUS suit les `status` de stoves/stove.schema.json, entree pour entree', () => {
    const schema = JSON.parse(readFileSync(new URL('../../stoves/stove.schema.json', import.meta.url), 'utf8')) as
      { properties: { status: { oneOf: { const: string }[] } } };
    expect(Object.values(STOVE_TABLE_STATUS).sort()).toEqual(schema.properties.status.oneOf.map(o => o.const).sort());
    expect(micronovaC.includes('(o, "status", stove_map_status_name(m->status))')).toBe(true);
    expect(webUi.includes('(stove, "chrono_supported", mn_chrono_supported())')).toBe(true);
  });
  it('HA_LANG suit ha_lang_t de ha_text.h, entree pour entree', () => {
    const haTextH = read('ha_text.h');
    for (const [key, value] of Object.entries(HA_LANG)) expect(define(haTextH, `HA_LANG_${upper(key)}`), key).toBe(value);
    expect((haTextH.match(/\bHA_LANG_(?:FR|IT|EN)\s*=/g) ?? []).length).toBe(Object.keys(HA_LANG).length);
  });
  it('READ_ONLY_MODE suit read_only_mode_t de read_only.h, entree pour entree', () => {
    const readOnlyH = read('read_only.h');
    for (const [key, value] of Object.entries(READ_ONLY_MODE)) expect(define(readOnlyH, `READ_ONLY_${upper(key)}`), key).toBe(value);
    expect((readOnlyH.match(/\bREAD_ONLY_(?:AUTO|ON|OFF)\s*=/g) ?? []).length).toBe(Object.keys(READ_ONLY_MODE).length);
  });
  it('COLLECT_SPACE suit les noms d\'espace de bus_scan.c, dans l\'ordre', () => {
    const names = read('bus_scan.c').match(/space_names\[[^\]]*\]\s*=\s*\{([^}]*)\}/)?.[1] ?? '';
    expect([...names.matchAll(/"([a-z0-9_]+)"/g)].map(m => m[1])).toEqual(Object.values(COLLECT_SPACE));
  });
  it('COLLECT_ERROR suit les echecs que rend collect_run.c', () => {
    const collectC = read('collect_run.c');
    for (const e of Object.values(COLLECT_ERROR).filter(Boolean)) expect(collectC.includes(`error = "${e}"`), e).toBe(true);
    expect(new Set([...collectC.matchAll(/error = "([a-z_]*)"/g)].map(m => m[1]))).toEqual(new Set(Object.values(COLLECT_ERROR)));
  });
  it('FAN_MODE suit les SM_FAN_MODE_* de stove_map.h, entree pour entree', () => {
    for (const [key, value] of Object.entries(FAN_MODE)) expect(define(stoveMapH, `SM_FAN_MODE_${upper(key)}`), key).toBe(value);
    expect((stoveMapH.match(/\bSM_FAN_MODE_[A-Z_]+\s*=/g) ?? []).length).toBe(Object.keys(FAN_MODE).length);
  });
  it('FAN_TARGET suit les noms de route de duct.c, et les modes ceux de duct.h', () => {
    const names = read('duct.c').match(/names\[DUCT_FAN_COUNT\] = \{([^}]*)\}/)?.[1] ?? '';
    expect([...names.matchAll(/"([a-z0-9]+)"/g)].map(m => m[1])).toEqual(Object.values(FAN_TARGET));
    const ductH = read('duct.h');
    for (const [key, value] of Object.entries(FAN_MODE)) expect(define(ductH, `DUCT_MODE_${upper(key)}`), key).toBe(value);
  });
});

/* Le bloc model (mn_stove_extra_json) : les cles que la page nomme sont celles que le firmware ecrit, dans les deux
   sens. Une cle ajoutee au firmware sans libelle se verrait sous son nom brut ; une cle retiree laisserait un libelle
   mort. */
describe('type de poele', () => {
  const extraKeys = [...micronovaC.matchAll(/\bX_(?:RAW|HALF|RPM|DUCT|VALUED)\s*\(\s*"([a-z0-9_]+)"/g)].map(m => m[1] ?? '');
  const x4 = micronovaC.match(/cJSON_AddNumberToObject\(x, "([a-z0-9_]+)"/g) ?? [];
  const firmwareExtra = new Set([...extraKeys, ...x4.map(m => m.replace(/.*"([a-z0-9_]+)"/, '$1'))]);
  it('chaque registre du bloc extra a son libelle, et chaque libelle sa cle', () => {
    expect(firmwareExtra.size).toBeGreaterThan(15);
    expect([...firmwareExtra].filter(k => !Object.hasOwn(MODEL_EXTRA, k))).toEqual([]);
    expect(Object.keys(MODEL_EXTRA).filter(k => !firmwareExtra.has(k))).toEqual([]);
  });
  it('chaque cle d\'alarme de stove_map.c a son libelle, et chaque libelle sa cle', () => {
    const body = stoveMapC.slice(stoveMapC.indexOf('const char *stove_map_alarm_key'));
    const keys = new Set([...body.matchAll(/(?:return|,)\s*"([a-z0-9_]+)"/g)].map(m => m[1] ?? ''));
    expect(keys.size).toBeGreaterThan(20);
    expect([...keys].filter(k => !Object.hasOwn(ALARM_KEY_LABEL, k))).toEqual([]);
    expect(Object.keys(ALARM_KEY_LABEL).filter(k => !keys.has(k))).toEqual([]);
  });
  it('chaque champ du bloc model est ecrit par mn_stove_extra_json', () => {
    const fn = micronovaC.slice(micronovaC.indexOf('char *mn_stove_extra_json(void)'), micronovaC.indexOf('char *mn_chrono_json(void)'));
    for (const key of Object.keys(stoveModel())) expect(new RegExp(`\\((?:o|ck), "${key}"`).test(fn), key).toBe(true);
    for (const key of Object.keys(stoveModel().clock ?? {})) expect(fn.includes(`(ck, "${key}"`), key).toBe(true);
    for (const key of Object.keys(stoveModel().alarm_log?.[0] ?? {})) expect(fn.includes(`(e, "${key}"`), key).toBe(true);
  });
  it('les commandes que la page active sont celles que le statut annonce, une par route', () => {
    for (const cmd of Object.values(STOVE_COMMAND)) expect(webUi.includes(`(commands, "${cmd}",`), cmd).toBe(true);
    expect((webUi.match(/cJSON_AddBoolToObject\(commands, "/g) ?? []).length).toBe(Object.values(STOVE_COMMAND).length);
  });
  it('allumer et acquitter sont decides par stove_plan, comme a l\'execution', () => {
    expect(webUi).toContain('mn_command_would_write(STOVE_REQUEST_ON)');
    expect(webUi).toContain('mn_command_would_write(STOVE_REQUEST_OFF)');
    expect(webUi).toContain('mn_command_would_write(STOVE_REQUEST_CLEAR_ALARM)');
    expect(micronovaC).toContain('const bool writes = stove_plan(request, &mn_stove_map()->switching, v.known, v.state, v.pending).kind == STOVE_PLAN_WRITE;');
  });
  it('la liste des types et l\'heure du module sont ecrites par web_ui.c', () => {
    expect(webUi).toContain('(o, "time_epoch"');
    for (const key of ['stove_types', 'stove_type_default'] satisfies (keyof ReturnType<typeof config>)[]) expect(webUi.includes(`(o, "${key}"`), key).toBe(true);
    for (const key of Object.keys(config().stove_types[0] ?? {})) expect(webUi.includes(`(e, "${key}"`), key).toBe(true);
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
    stove_name: true, stove_type: true, read_only_mode: true, ha_discovery: true, ha_lang: true, publish_interval_ms: true, cloud_enabled: true, tc2_username: true, tc2_password: true, pellet: true,
  } as const satisfies Record<keyof ConfigUpdate, true>;
  const PELLET_KEYS = {
    tank_capacity_kg: true, sack_size_kg: true, price_per_sack: true, winter_days: true,
    stove_nominal_kw: true, stove_min_kw: true, stove_efficiency: true, pellet_calorific: true,
  } as const satisfies Record<keyof NonNullable<ConfigUpdate['pellet']>, true>;
  const post = webUi.slice(webUi.indexOf('static esp_err_t handle_config_post'), webUi.indexOf('static esp_err_t handle_reboot'));
  it('chaque champ envoye est lu par handle_config_post', () => {
    for (const key of Object.keys(UPDATE_KEYS)) expect(post.includes(`"${key}"`), key).toBe(true);
    for (const key of Object.keys(PELLET_KEYS)) expect(post.includes(`"${key}"`), key).toBe(true);
  });
  /* Le Guardian Mode (carte d'origine, EXPERIMENTAL) : le firmware ne lit aucun de ses reglages, la page montre donc
     la carte sans enregistrement (DeviceSection.vue). Cet essai echouera le jour ou le firmware les lira, pour
     rebrancher l'enregistrement. */
  it('le firmware ne lit pas encore les reglages du Guardian Mode', () => {
    expect(post.includes('"guardian_')).toBe(false);
  });
  it('la consommation par niveau n\'est jamais envoyee : le firmware la calcule', () => {
    const computed: (keyof PelletConfig)[] = ['consumption_p1', 'consumption_p2', 'consumption_p3', 'consumption_p4', 'consumption_p5'];
    for (const key of computed) expect(Object.hasOwn(PELLET_KEYS, key)).toBe(false);
  });
});


describe('tailles et niveaux', () => {
  it('la place de chaque champ texte (limits.ts) est celle de app_config_t (config_nvs.h)', () => {
    /* Les cles de FIELD_BYTES sont les noms des champs C. */
    for (const [field, bytes] of Object.entries(FIELD_BYTES)) {
      const declared = configH.match(new RegExp(`\\bchar\\s+${field}\\[(\\d+)\\]`))?.[1];
      expect(declared, field).toBeDefined();
      expect(Number(declared), field).toBe(bytes);
    }
  });
  it('les niveaux de puissance P1-P5 sont MN_POWER_MIN..MN_POWER_MAX', () => {
    const min = define(micronovaH, 'MN_POWER_MIN'), max = define(micronovaH, 'MN_POWER_MAX');
    expect([...POWER_LEVELS]).toEqual(Array.from({ length: (max ?? 0) - (min ?? 0) + 1 }, (_, i) => (min ?? 0) + i));
  });
});

/* La table routes[] de web_ui.c est la seule declaration des routes : max_uri_handlers est sa taille, et ESP-IDF
   abandonne en silence (un « not registered » au journal) toute route au-dela, ou un doublon uri + methode.
   firmware/test/run.sh prouve deja que tout passe par la table et que la capacite est sa taille ; ces essais
   ajoutent ce qu'il ne voit pas : les doublons, et une route GET pour chaque fichier embarque de l'interface. */
describe('table des routes', () => {
  const start = webUi.indexOf('static const httpd_uri_t routes[] = {');
  const body = webUi.slice(start, webUi.indexOf('};', start));
  const entries = [...body.matchAll(/\.uri = "([^"]+)",\s*\.method = HTTP_(GET|POST)/g)].map(m => `${m[2]} ${m[1]}`);
  it('chaque entree de la table se lit', () => {
    expect(start).toBeGreaterThan(0);
    expect((body.match(/\.uri\s*=/g) ?? []).length).toBe(entries.length);
  });
  it('aucun doublon uri + methode (le second ne serait pas enregistre)', () => {
    expect(entries.filter((e, i) => entries.indexOf(e) !== i)).toEqual([]);
  });
  it('chaque fichier embarque de l\'interface a sa route GET dans la table', () => {
    const cmake = read('CMakeLists.txt');
    const embedded = [...cmake.matchAll(/\$\{WEB_GZ_DIR\}\/([^"]+)\.gz/g)].map(m => m[1] ?? '');
    expect(embedded.length).toBeGreaterThanOrEqual(3);
    for (const file of embedded) expect(entries, file).toContain(`GET /${file === 'index.html' ? '' : file}`);
  });
});
