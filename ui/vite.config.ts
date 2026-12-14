/// <reference types="vitest/config" />
import { defineConfig, type Plugin } from 'vite';
import vue from '@vitejs/plugin-vue';
import { readFileSync } from 'node:fs';
import { THEME_STORAGE_KEY } from './src/storage-keys.ts';

// L'interface du module OpenXtraflame. La construction donne trois fichiers aux noms fixes, index.html, app.js et
// style.css, que le firmware compresse et embarque (firmware/main/CMakeLists.txt, tools/gzip_web.py) et sert sous
// ces memes noms (web_ui.c). Un seul fichier JavaScript : pas de morceaux charges a la demande, pas de route en plus.
//
//   npm run build                    ce qu'embarque le firmware (par tools/build_ui.sh, qui controle le sous-module)
//   BOX=192.168.1.50 npm run dev     developpement contre un vrai module, l'API relayee vers lui
//   npm test                         les essais (Vitest), contre une fausse API (test/fakebox.ts)

/* Les routes du firmware relayees au module en developpement : tout ce que la page appelle (src/api/index.ts). */
const BOX_ROUTES = ['/api', '/status.json', '/config.json', '/ap.json', '/reboot', '/factory', '/ota', '/debug', '/mqtt'];
const vueVersion = (JSON.parse(readFileSync(new URL('./node_modules/vue/package.json', import.meta.url), 'utf8')) as { version: string }).version;

/* La cle du theme vient de src/storage-keys.ts, la ou l'application la lit : le script d'index.html, qui pose le
   theme avant le premier rendu, ne la recopie pas. */
function themeKey(): Plugin {
  return {
    name: 'theme-key',
    transformIndexHtml: html => {
      if (!html.includes('__THEME_STORAGE_KEY__')) throw new Error('index.html : __THEME_STORAGE_KEY__ absent du script de theme');
      return html.replaceAll('__THEME_STORAGE_KEY__', JSON.stringify(THEME_STORAGE_KEY));
    },
  };
}

export default defineConfig(() => {
  const box = process.env.BOX;
  return {
    base: '/',
    publicDir: false,
    plugins: [vue(), themeKey()],
    /* Les composants communs aux interfaces ISNO viennent d'isno-ui, sous-module git en ui/shared, par les imports
       #isno-ui de package.json : une seule Vue, celle de ui/node_modules. */
    resolve: { dedupe: ['vue'] },
    server: {
      host: '0.0.0.0',
      fs: { allow: ['..'] },
      proxy: box ? Object.fromEntries(BOX_ROUTES.map(path => [path, { target: `http://${box}`, changeOrigin: false }])) : undefined,
    },
    build: {
      outDir: 'dist',
      emptyOutDir: true,
      assetsInlineLimit: 0,
      cssCodeSplit: false,
      modulePreload: false,
      rolldownOptions: {
        output: {
          /* Avis du composant tiers embarque (licence MIT), pose en tete de app.js APRES la minification. */
          postBanner: `/*! OpenXtraflame, interface du module. Embarque : Vue ${vueVersion}, (c) 2018-present Yuxi (Evan) You and Vue contributors, `
            + 'licence MIT : https://opensource.org/licenses/MIT. */',
          entryFileNames: 'app.js',
          codeSplitting: false,
          assetFileNames: info => (info.names.some(name => name.endsWith('.css')) ? 'style.css' : '[name][extname]'),
        },
      },
    },
    test: {
      environment: 'happy-dom',
      include: ['test/**/*.test.ts'],
    },
  };
});
