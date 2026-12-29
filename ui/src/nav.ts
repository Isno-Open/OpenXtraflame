// Les onglets et leurs sections, dans le cadre commun d'isno-ui (OpTabs, OpSubtabs). Les libelles sont des cles du
// dictionnaire : la barre se traduit avec le reste (App.vue les passe par t()).
import { SECTION, TAB, type SectionId, type TabId } from './domain';
import { ICON, type IconName } from './icons';
import type { Message } from './i18n/index';

export interface Section {
  id: SectionId;
  label: Message;
  mikrobusOnly?: boolean;    // seulement si la carte a un mikroBUS (click_available)
  cloudOnly?: boolean;       // section montree seulement si le firmware dit avoir le pont cloud (cloud_supported)
}
export interface Tab {
  id: TabId;
  label: Message;
  short?: Message;           // libelle de la barre du bas, sur telephone
  icon: IconName;
  sections?: Section[];
}

export const TABS: Tab[] = [
  { id: TAB.dashboard, label: 'Tableau de bord', short: 'Accueil', icon: ICON.gauge },
  {
    id: TAB.stove, label: 'Poêle', icon: ICON.stove,
    sections: [
      { id: SECTION.consumption, label: 'Consommation' },
      { id: SECTION.maintenance, label: 'Maintenance' },
      { id: SECTION.settings, label: 'Configuration' },
    ],
  },
  { id: TAB.schedule, label: 'Programmations', short: 'Horaires', icon: ICON.schedule },
  {
    id: TAB.network, label: 'Réseau', icon: ICON.network,
    sections: [{ id: SECTION.wifi, label: 'Wi-Fi' }, { id: SECTION.mqtt, label: 'MQTT' }, { id: SECTION.cloud, label: 'Cloud', cloudOnly: true }],
  },
  { id: TAB.ota, label: 'OTA', icon: ICON.ota },
  {
    id: TAB.system, label: 'Système', icon: ICON.system,
    sections: [{ id: SECTION.device, label: 'Appareil' }, { id: SECTION.click, label: 'Carte Click', mikrobusOnly: true }, { id: SECTION.bus, label: 'Bus Micronova' }, { id: SECTION.log, label: 'Journal' }],
  },
  { id: TAB.about, label: 'À propos', icon: ICON.info },
];
