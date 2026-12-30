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
  duct?: 1 | 2;              // chrono d'un canal : seulement si le type en a au moins autant (stove.chrono_ducts)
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
  {
    id: TAB.schedule, label: 'Programmations', short: 'Horaires', icon: ICON.schedule,
    /* Le chrono du poele, puis celui de chaque canal de ventilation que le type declare. Sans canal, une seule
       section : la barre des sections n'apparait pas. */
    sections: [
      { id: SECTION.scheduleStove, label: 'Poêle' },
      { id: SECTION.duct1, label: 'Canal 1', duct: 1 },
      { id: SECTION.duct2, label: 'Canal 2', duct: 2 },
    ],
  },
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
