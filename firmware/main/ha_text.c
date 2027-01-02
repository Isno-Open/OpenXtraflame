/**
 * Textes et identité des entités Home Assistant (ha_text.h). Les règles
 * seulement : la publication est dans mqtt_bridge.c.
 */
#include "ha_text.h"

#include <string.h>

static const char *const TEXTS[HA_T_COUNT][HA_LANG_COUNT] = {
#define HA_TEXT_ROW(id, fr, it, en) [HA_T_##id] = { [HA_LANG_FR] = fr, [HA_LANG_IT] = it, [HA_LANG_EN] = en },
    HA_TEXTS(HA_TEXT_ROW)
#undef HA_TEXT_ROW
};

/* Même ordre que les états de micronova.h (0 Off ... 9 alarme en attente). */
static const ha_text_t STATES[HA_STATE_COUNT] = {
    HA_T_STATE_OFF, HA_T_STATE_STARTUP, HA_T_STATE_LOADING, HA_T_STATE_IGNITION, HA_T_STATE_RUNNING,
    HA_T_STATE_BRAZIER, HA_T_STATE_FINAL, HA_T_STATE_STANDBY, HA_T_STATE_ALARM, HA_T_STATE_ALARM_WAIT,
};

ha_lang_t ha_lang_missing(bool provisioned)
{
    return provisioned ? HA_LANG_FR : HA_LANG_EN;
}

const char *ha_stove_name_missing(bool provisioned)
{
    return provisioned ? "poele" : "stove";
}

const char *ha_text(ha_text_t id, uint8_t lang)
{
    if ((unsigned)id >= HA_T_COUNT) return "";
    if (lang >= HA_LANG_COUNT) lang = HA_LANG_FR;
    return TEXTS[id][lang];
}

const char *ha_state_text(int state, uint8_t lang)
{
    if (state < 0 || state >= HA_STATE_COUNT) return ha_text(HA_T_STATE_UNKNOWN, lang);
    return ha_text(STATES[state], lang);
}

/* La lettre sans accent d'un caractère UTF-8 « C3 xx » (Latin-1), ou 0. */
static char unaccent(unsigned char second)
{
    static const char map[65] =
        "aaaaaaaceeeeiiii" "dnooooo_ouuuuyps"    /* C3 80..9F, majuscules */
        "aaaaaaaceeeeiiii" "dnooooo_ouuuuypy";   /* C3 A0..BF, minuscules */
    if (second < 0x80 || second > 0xBF) return 0;
    const char c = map[second - 0x80];
    return c == '_' ? 0 : c;
}

bool ha_slug(const char *name, char *out, size_t cap)
{
    if (name == NULL || out == NULL || cap == 0) return false;
    size_t n = 0;
    bool sep = false;   /* un « _ » attend la prochaine lettre */
    for (const unsigned char *p = (const unsigned char *)name; *p; p++) {
        char c = 0;
        if (*p >= 'a' && *p <= 'z') c = (char)*p;
        else if (*p >= 'A' && *p <= 'Z') c = (char)(*p - 'A' + 'a');
        else if (*p >= '0' && *p <= '9') c = (char)*p;
        else if (*p == 0xC3 && p[1]) c = unaccent(*++p);
        /* Tout autre octet (un autre caractère UTF-8 compris) est un séparateur. */
        if (c == 0) { sep = n > 0; continue; }
        if (sep) {
            if (n + 1 >= cap) return false;
            out[n++] = '_';
            sep = false;
        }
        if (n + 1 >= cap) return false;
        out[n++] = c;
    }
    out[n] = '\0';
    return n > 0;
}
