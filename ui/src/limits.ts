// La place des champs texte dans la configuration du firmware (app_config_t, config_nvs.h), zero final compris.
// Le firmware copie par strncpy et tronque en silence, parfois au milieu d'un caractere UTF-8 : la page refuse donc
// une saisie qui n'y tient pas, comptee en OCTETS (un « é » en prend deux). Ces tailles sont une copie, que
// test/firmware-contract.test.ts compare a config_nvs.h : une divergence fait echouer les essais.
export const FIELD_BYTES = {
  wifi_ssid: 64,
  wifi_password: 128,
  mqtt_host: 128,
  mqtt_username: 128,
  mqtt_password: 256,
  mqtt_topic_prefix: 64,
  stove_name: 32,
  tc2_username: 64,
  tc2_password: 64,
} as const;
export type TextField = keyof typeof FIELD_BYTES;

/* Le plus de caracteres qu'un champ accepte (le zero final en moins) : la limite de saisie du champ. */
export const maxChars = (field: TextField): number => FIELD_BYTES[field] - 1;
const encoder = new TextEncoder();
/* La saisie tient dans le champ du firmware, en octets UTF-8. */
export const fits = (value: string, field: TextField): boolean => encoder.encode(value).length <= maxChars(field);
