/* openextraflame - langue de la page (français / italiano / english).
 *
 * La page est écrite en français : le français est la clé. Ce fichier
 * remplace à l'affichage chaque texte connu par sa traduction, y compris
 * les textes ajoutés plus tard par script.js (MutationObserver), et rend
 * l'original quand on revient au français. Rien n'est stocké dans le
 * module : la langue est gardée dans le navigateur (localStorage).
 *
 * Le dictionnaire est dans i18n-dict.js (window.I18N_DICT), chargé avant.
 * Clés :
 *   - texte exact, espaces normalisés ; un préfixe sans lettre (emoji,
 *     « ✓ », « ⏳ ») est conservé tel quel et la suite est cherchée ;
 *   - modèle avec {} : chaque {} capture une valeur (nombre, nom...)
 *     recopiée dans la traduction, et traduite elle-même si elle est connue.
 *   - t('... {0} ...', a) pour les textes composés dans script.js.
 */
(function () {
'use strict';

const LANGS = ['fr', 'it', 'en'];
const LOCALES = { fr: 'fr-FR', it: 'it-IT', en: 'en-GB' };

/* 'français': ['italiano', 'english'] : voir i18n-dict.js */
const D = window.I18N_DICT || {};

/* Index : clés exactes et modèles avec {} */
const EXACT = new Map();
const PATTERNS = [];
const norm = s => s.replace(/\s+/g, ' ').trim();
for (const [fr, tr] of Object.entries(D)) {
    const k = norm(fr);
    if (k.includes('{}')) {
        const re = new RegExp('^' + k.split('{}').map(p => p.replace(/[.*+?^$()|[\]\\]/g, '\\$&')).join('(.+?)') + '$');
        PATTERNS.push({ re, tr, lit: k.replace(/\{\}/g, '').length });
    } else {
        EXACT.set(k, tr);
    }
}
/* Le modèle le plus précis (le plus de texte fixe) d'abord : « Envoi vers
 * module : {}% » avant « Envoi {}% ». */
PATTERNS.sort((a, b) => b.lit - a.lit);

let lang = 'fr';
const idx = () => LANGS.indexOf(lang) - 1;   /* it = 0, en = 1 */
/* Traduction de la langue choisie ; null si la ligne ne l'a pas encore. */
const pick = tr => (tr && tr[idx()]) || null;

/* Traduction -> français pour la langue choisie. script.js remet parfois
 * un texte qu'il a lu dans la page (libellé d'un bouton après une action) :
 * ce texte est déjà traduit, on retrouve son original pour qu'il suive
 * encore les changements de langue. Clés exactes seulement, préfixe
 * d'icônes compris. Reconstruit à chaque changement de langue. */
let REV = null, revLang = null;
function source(s) {
    if (lang === 'fr') return s;
    if (revLang !== lang) {
        REV = new Map();
        for (const [fr, tr] of EXACT) { const v = pick(tr); if (v) REV.set(norm(v), fr); }
        revLang = lang;
    }
    const k = norm(s);
    let fr = REV.get(k);
    if (!fr) {
        const m = k.match(/^((?:\p{Extended_Pictographic}|[^\p{L}\p{N}(«])+)(.+)$/u);
        if (m && REV.has(m[2])) fr = m[1] + REV.get(m[2]);
    }
    if (!fr) return s;
    return s.match(/^\s*/)[0] + fr + s.match(/\s*$/)[0];
}

/* Traduit une chaîne française ; rend null si inconnue. */
function lookup(s, depth = 0) {
    const k = norm(s);
    if (!k || lang === 'fr') return null;
    let tr = pick(EXACT.get(k));
    if (tr) return tr;
    /* Préfixe d'icônes (emoji, ✓, ⏳...) gardé tel quel. Certaines icônes
     * sont des « lettres » pour Unicode (ℹ️ U+2139) : on les reconnaît
     * comme pictogrammes. */
    const m = k.match(/^((?:\p{Extended_Pictographic}|[^\p{L}\p{N}(«])+)(.+)$/u);
    if (m) {
        tr = pick(EXACT.get(m[2]));
        if (tr) return m[1] + tr;
    }
    if (depth > 1) return null;
    for (const p of PATTERNS) {
        const mm = k.match(p.re) || (m && m[2].match(p.re));
        if (!mm || !pick(p.tr)) continue;
        const pre = (!k.match(p.re) && m) ? m[1] : '';
        let i = 1;
        const out = pick(p.tr).replace(/\{\}/g, () => {
            const v = mm[i++] ?? '';
            return lookup(v, depth + 1) ?? v;
        });
        return pre + out;
    }
    return null;
}

/* t('texte {0} ...', a, b) : pour les textes composés dans script.js. */
function t(fr, ...args) {
    let s = fr;
    if (lang !== 'fr') {
        const tr = pick(EXACT.get(norm(fr)));
        if (tr) s = tr;
        /* Pas de clé exacte : un texte déjà composé (« code 144 (inconnu
         * pour ce type) ») peut répondre à un modèle avec {}. */
        else if (!args.length) s = lookup(fr) ?? fr;
    }
    return s.replace(/\{(\d+)\}/g, (_, n) => (args[n] ?? ''));
}

/* --- DOM --- */
/* <code> n'est pas exclu : seuls ses textes présents au dictionnaire (la
 * formule de consommation) sont traduits, le reste (adresses, routes) n'y
 * est pas et reste tel quel. */
const SKIP = new Set(['SCRIPT', 'STYLE', 'TEXTAREA']);
const ATTRS = ['placeholder', 'title'];
const MAX_LEN = 600;   /* les journaux (debug, logs) ne sont jamais des clés */

function doText(node) {
    const p = node.parentNode;
    if (!p || SKIP.has(p.nodeName)) return;
    const cur = node.nodeValue;
    if (node.__set !== undefined && cur === node.__set) return;  /* notre propre écriture */
    if (cur.length > MAX_LEN || !/\p{L}/u.test(cur)) { node.__fr = undefined; return; }
    /* Trames du bus (une ligne par trame, chaque seconde) : seul le message
     * d'attente entre parenthèses est un texte de la page. */
    if (p.closest && p.closest('.debug-log') && !cur.trim().startsWith('(')) { node.__fr = undefined; return; }
    node.__fr = source(cur);   /* texte posé par la page : c'est l'original */
    apply(node);
}

function apply(node) {
    const fr = node.__fr;
    if (fr === undefined) return;
    const tr = lookup(fr);
    const lead = fr.match(/^\s*/)[0], trail = fr.match(/\s*$/)[0];
    const out = tr != null ? lead + tr + trail : fr;
    node.__set = out;
    if (node.nodeValue !== out) node.nodeValue = out;
}

function doAttrs(el) {
    if (!el.getAttribute) return;
    for (const a of ATTRS) {
        const v = el.getAttribute(a);
        if (v == null) continue;
        el.__set = el.__set || {};
        el.__fr = el.__fr || {};
        if (el.__set[a] === v) continue;
        el.__fr[a] = v;
        applyAttr(el, a);
    }
}

function applyAttr(el, a) {
    const fr = el.__fr && el.__fr[a];
    if (fr === undefined) return;
    const out = lookup(fr) ?? fr;
    el.__set[a] = out;
    if (el.getAttribute(a) !== out) el.setAttribute(a, out);
}

function walk(root) {
    if (root.nodeType === Node.TEXT_NODE) { doText(root); return; }
    if (root.nodeType !== Node.ELEMENT_NODE || SKIP.has(root.nodeName)) return;
    doAttrs(root);
    const it = document.createTreeWalker(root, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT);
    let n;
    while ((n = it.nextNode())) {
        if (n.nodeType === Node.TEXT_NODE) doText(n);
        else doAttrs(n);
    }
}

/* Changement de langue : re-traduit depuis les originaux gardés. */
function retranslate() {
    const it = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT);
    let n;
    while ((n = it.nextNode())) {
        if (n.nodeType === Node.TEXT_NODE) apply(n);
        else if (n.__fr) for (const a of ATTRS) applyAttr(n, a);
    }
}

function setLang(l) {
    if (!LANGS.includes(l)) l = 'fr';
    lang = l;
    localStorage.setItem('lang', l);
    document.documentElement.lang = l;
    retranslate();
    const sel = document.getElementById('lang-select');
    if (sel && sel.value !== l) sel.value = l;
    document.dispatchEvent(new CustomEvent('langchange', { detail: l }));
}

function initialLang() {
    const saved = localStorage.getItem('lang');
    if (LANGS.includes(saved)) return saved;
    const nav = (navigator.language || 'fr').slice(0, 2).toLowerCase();
    return LANGS.includes(nav) ? nav : 'en';
}

lang = initialLang();

document.addEventListener('DOMContentLoaded', () => {
    document.documentElement.lang = lang;
    walk(document.body);
    new MutationObserver(muts => {
        for (const m of muts) {
            if (m.type === 'childList') m.addedNodes.forEach(walk);
            else if (m.type === 'characterData') doText(m.target);
            else if (m.type === 'attributes') doAttrs(m.target);
        }
    }).observe(document.body, { subtree: true, childList: true, characterData: true,
                                attributes: true, attributeFilter: ATTRS });
    const sel = document.getElementById('lang-select');
    if (sel) {
        sel.value = lang;
        sel.addEventListener('change', () => setLang(sel.value));
    }
});

window.I18N = { t, setLang, lookup, get lang() { return lang; }, get locale() { return LOCALES[lang]; } };
window.t = t;
})();
