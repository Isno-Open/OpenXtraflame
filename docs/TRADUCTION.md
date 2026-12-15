# Traduire la page web

La page du module est écrite en français. La langue se choisit dans
**Système › Appareil › Langue** (Français, Italiano, English) ; le choix est
gardé dans le navigateur (localStorage), rien n'est écrit dans le module. Au
premier chargement, la langue du navigateur est prise si la page la connaît,
sinon l'anglais.

## Les fichiers

| Fichier | Rôle |
|---|---|
| `ui/src/i18n/dict.ts` | Le dictionnaire : `'texte français': ['italiano', 'english']`. C'est le seul fichier à toucher pour traduire. Il porte aussi `FIRMWARE_TEXTS` (les textes que le firmware compose lui-même) et `UI_TEXTS` (les textes des composants d'isno-ui). |
| `ui/src/i18n/index.ts` | `t()`, `firmwareText()`, le choix de la langue et sa mémoire. |

Le dictionnaire est compilé dans l'interface (`ui/dist/app.js`), que le
firmware embarque compressée.

## Ajouter ou modifier un texte

1. Écrire le texte en français dans le composant, par `t()` :

   ```vue
   <OpButton @click="scan">{{ t('Scan') }}</OpButton>
   ```

2. Ajouter sa ligne dans `DICT` (`ui/src/i18n/dict.ts`) :

   ```ts
   'Durée nettoyage brasero': ['Durata pulizia braciere', 'Brazier cleaning duration'],
   ```

**Une clé absente du dictionnaire est une erreur de compilation**, pas un
texte resté en français : `t()` n'accepte que les clés de `DICT` (type
`Message`). Une ligne avec une seule traduction aussi (`Translation`).

### Règles des clés

- **Valeurs insérées, `{0}`, `{1}`.** La page passe les valeurs à `t()` ; la
  traduction les reprend, dans l'ordre qu'elle veut :

  ```ts
  t('Version actuelle : {0}', version)
  'Version actuelle : {0}': ['Versione attuale: {0}', 'Current version: {0}'],
  ```

  Une traduction qui perd ou invente une valeur fait échouer les essais
  (`ui/test/i18n.test.ts`).
- **Textes du firmware.** Le libellé d'état du poêle, les jours du chrono et
  les messages du test MQTT arrivent en français depuis le firmware. Ils se
  traduisent dans `FIRMWARE_TEXTS`, par `firmwareText()`. Un modèle avec
  `{0}` reconnaît la valeur (`'Broker : refuse (CONNACK={0})'`). Les essais
  vérifient que chacun existe encore dans les sources du firmware
  (`ui/test/firmware-contract.test.ts`).
- **Non traduit.** Le contenu des journaux (bus Micronova, journal du
  firmware) reste brut, comme les noms propres et les valeurs techniques
  (`MQTT`, `TotalControl 2`, adresses, commandes).

## Ajouter une langue

1. `ui/src/domain.ts` : ajouter le code à `LANG` et sa locale à `LOCALE`
   (par exemple `de` et `de-DE`).
2. `ui/src/i18n/dict.ts` : élargir `Translation` d'une colonne, puis la
   remplir. Le compilateur désigne chaque ligne incomplète.
3. `ui/src/i18n/index.ts` : donner sa colonne dans `COLUMN`, et `UI_TEXTS`
   dans `dict.ts`. Là aussi, le compilateur refuse un oubli.
4. `ui/src/views/system/DeviceSection.vue` : son nom dans `LANG_NAME`.

## Vérifier

```bash
cd ui && npm run typecheck && npm test
```

`ui/test/i18n.test.ts` affiche chaque écran en english puis en italiano et
échoue s'il y reste un texte français du dictionnaire.
