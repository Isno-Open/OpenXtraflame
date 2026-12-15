// Le retour a la version precedente du firmware, propose a deux endroits (OTA, Poele › Maintenance) : une seule
// definition, confirmee dans la page.
import { ask } from '#isno-ui/ask';
import api from './api/index';
import { RELOAD_AFTER_MS, restartScreen, toast } from './store';
import { t } from './i18n/index';

export async function rollbackFirmware(): Promise<void> {
  if (!await ask(t('Rollback firmware'), t('Retour à la version précédente ? Le module va rebooter sur le slot OTA d\'avant.'), t('Revenir'), true)) return;
  await api.otaRollback();
  toast(t('Rollback en cours, reboot dans quelques secondes'));
  restartScreen('Rollback en cours, reboot dans quelques secondes', RELOAD_AFTER_MS.rollback);
}
