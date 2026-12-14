// L'etat partage de l'interface : le statut du module (relu toutes les 5 s, comme l'ancienne page), sa
// configuration, et l'ecran d'attente d'un redemarrage. Les ecrans lisent ici et agissent par la couche api.
import { reactive } from 'vue';
import api, { CONNECTION_LOST } from './api/index';
import type { Config, ConfigUpdate, Status } from './api/types';
import { toast } from '#isno-ui/toast';
import { t, type Message } from './i18n/index';

const STATUS_PERIOD_MS = 5000;          // comme script.js
const OFFLINE_AFTER_FAILURES = 2;       // bandeau « injoignable » apres deux echecs de suite
const SAVE_REBOOT_DELAY_MS = 800;       // la reponse de l'enregistrement part avant le redemarrage
/* Rechargement de la page apres un redemarrage, le temps que le module revienne (memes durees que script.js). */
export const RELOAD_AFTER_MS = { save: 8000, reboot: 10000, rollback: 5000, otaReboot: 12000 } as const;

interface AppState {
  status: Status | null;                // /status.json
  statusOkAt: number | null;            // heure du dernier statut recu
  offline: boolean;                     // le module ne repond plus
  config: Config | null;                // /config.json, lu au demarrage et apres chaque lecture d'un ecran
  restarting: Message | null;           // le module redemarre : ecran d'attente (OpScreen), puis rechargement
}

export const state = reactive<AppState>({ status: null, statusOkAt: null, offline: false, config: null, restarting: null });

/* Le message bref en bas de l'ecran (OpToast) : celui d'isno-ui. */
export { toast };

/* La raison d'un echec de la couche HTTP (code HTTP, ou erreur reseau), pour un message. */
export const failureText = (e: unknown): string => (typeof e === 'number' ? (e === CONNECTION_LOST ? t('Erreur réseau') : `HTTP ${e}`) : e instanceof Error ? e.message : String(e));

let failures = 0, refreshing = false;
export async function refresh(): Promise<void> {
  if (refreshing) return;
  refreshing = true;
  try {
    state.status = await api.status();
    state.statusOkAt = Date.now();
    failures = 0;
    state.offline = false;
    if (!state.config) loadConfig();
  } catch {
    if (++failures >= OFFLINE_AFTER_FAILURES) state.offline = true;
  } finally { refreshing = false; }
}

export async function loadConfig(): Promise<Config | null> {
  const c = await api.config().catch(() => null);
  if (c) state.config = c;
  return c;
}

/* Le module redemarre : l'ecran d'attente masque la page (et garde le clavier), puis la page se recharge. */
export function restartScreen(message: Message, reloadAfterMs: number): void {
  state.restarting = message;
  setTimeout(() => location.reload(), reloadAfterMs);
}

/* Enregistrer puis redemarrer, comme le bouton « Sauver & redemarrer » de l'ancienne page : seuls les champs de
   l'ecran partent, le firmware garde les autres. Rend false si l'enregistrement est refuse (rien ne redemarre). */
export async function saveAndRestart(update: ConfigUpdate): Promise<boolean> {
  try { await api.saveConfig(update); } catch (e) {
    toast(t('Échec sauvegarde : {0}', failureText(e)));
    return false;
  }
  toast(t('Configuration sauvegardée. Redémarrage...'));
  setTimeout(async () => {
    await api.reboot();
    restartScreen('Redémarrage en cours...', RELOAD_AFTER_MS.save);
  }, SAVE_REBOOT_DELAY_MS);
  return true;
}

let started = false;
export async function start(): Promise<void> {
  if (started) return;
  started = true;
  await Promise.all([loadConfig(), refresh()]);
  setInterval(() => { if (!document.hidden) refresh(); }, STATUS_PERIOD_MS);
  document.addEventListener('visibilitychange', () => { if (!document.hidden) refresh(); });
}
