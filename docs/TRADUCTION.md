# Traduire la page web

La page du module est écrite en français. Un sélecteur **FR / IT / EN** en
haut à droite change la langue d'affichage ; le choix est gardé dans le
navigateur (localStorage), rien n'est écrit dans le module. Au premier
chargement, la langue du navigateur est prise si elle est connue, sinon
l'anglais.

## Les fichiers

| Fichier | Rôle |
|---|---|
| `firmware/main/web/i18n-dict.js` | Le dictionnaire : `'texte français': ['italiano', 'english']`, rangé par section de la page. C'est le seul fichier à toucher pour traduire. |
| `firmware/main/web/i18n.js` | Le moteur : remplace à l'affichage chaque texte connu, y compris ceux que `script.js` ajoute plus tard, et remet le français quand on y revient. |
| `index.html` | Le sélecteur `#lang-select` et le chargement des deux scripts, avant `script.js`. |

Les deux fichiers sont embarqués dans le firmware (`CMakeLists.txt`,
`EMBED_FILES`) et servis par `web_ui.c` sur `/i18n-dict.js` et `/i18n.js`.

## Ajouter ou modifier un texte

1. Écrire le texte en français dans `index.html` ou `script.js`, comme
   d'habitude.
2. Ajouter une ligne dans la section correspondante de `i18n-dict.js` :

   ```js
   'Durée nettoyage brasero': ['Durata pulizia braciere', 'Brazier cleaning duration'],
   ```

Un texte absent du dictionnaire reste en français : rien ne casse.

### Règles des clés

- **Texte exact.** Les espaces et retours à la ligne sont normalisés, donc un
  paragraphe sur plusieurs lignes de `index.html` s'écrit sur une ligne.
- **Icônes en tête.** Un préfixe sans lettre (emoji, `✓`, `⏳`, `⚠️`) est
  gardé tel quel : `'🔍 Détecter HA'` se traduit avec la clé `'Détecter HA'`.
- **Balises.** Le moteur traduit les nœuds de texte un par un. Un paragraphe
  coupé par `<code>`, `<strong>` ou `<a>` donne plusieurs clés, une par
  morceau (voir « Cloud Extraflame » dans la section *Avancé*). La traduction
  de chaque morceau doit rester lisible autour du texte de la balise.
- **Valeurs variables, `{}`.** Pour un texte construit avec une valeur et
  posé dans la page (`textContent`, `innerHTML`), chaque `{}` capture la
  valeur :

  ```js
  'Pr03 = {} min (défaut 60 min). Signal combustion salissante.': ['Pr03 = {} min (predefinito 60 min). ...', 'Pr03 = {} min (default 60 min). ...'],
  ```

  La valeur est recopiée, et traduite elle-même si elle est connue.
- **Fenêtres natives, `{0}`.** `confirm()`, `alert()` et `prompt()` ne
  passent pas par la page : le texte doit être traduit dans `script.js` avec
  `t()`, et la clé utilise `{0}`, `{1}` :

  ```js
  // script.js
  confirm(t('Confirmer écriture Pr addr={0} valeur={1} ?', '0x' + addr.toString(16), val));
  // i18n-dict.js
  'Confirmer écriture Pr addr={0} valeur={1} ?': ['Confermi la scrittura Pr addr={0} valore={1}?', 'Confirm writing Pr addr={0} value={1}?'],
  ```

- **Attributs.** `title` et `placeholder` sont traduits aussi ; les autres
  attributs non.
- **Non traduit.** Le contenu des journaux (onglet *Debug*) reste brut, comme
  les noms propres et les valeurs techniques (`MQTT`, `TotalControl 2`,
  adresses, commandes).

## Ajouter une langue

1. `i18n.js` : ajouter le code à `LANGS` et sa locale à `LOCALES`
   (par exemple `'de'` et `'de-DE'`).
2. `index.html` : ajouter `<option value="de">DE</option>` dans
   `#lang-select`.
3. `i18n-dict.js` : ajouter la traduction en fin de chaque tableau, dans le
   même ordre que `LANGS` : `['italiano', 'english', 'deutsch']`.

Une ligne qui n'a pas encore la nouvelle langue reste en français : on peut
traduire petit à petit.

## Vérifier

- `node --check firmware/main/web/i18n-dict.js` attrape une virgule ou une
  apostrophe oubliée (les `'` dans le texte s'écrivent `\'`).
- Une clé en double : la dernière gagne, sans erreur. Chercher la clé avant
  d'en ajouter une.
- Dans le navigateur, passer en IT puis en EN et parcourir les onglets : un
  texte resté en français est une clé manquante ou différente d'un caractère.
