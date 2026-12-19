/* La LED d'etat RGB : la decision, sans la puce. Voir status_led.h. */
#include "status_led.h"

wifi_link_t wifi_link_from(bool sta_configured, bool sta_has_ip)
{
    if (!sta_configured) {
        return WIFI_LINK_AWAITING_SETUP;
    }
    return sta_has_ip ? WIFI_LINK_CONNECTED : WIFI_LINK_CONNECTING;
}

led_status_t led_status_derive(wifi_link_t link, bool button_held)
{
    if (button_held) {
        return LED_STATUS_BUTTON_HELD;
    }
    switch (link) {
    case WIFI_LINK_CONNECTED:
        return LED_STATUS_WIFI_CONNECTED;
    case WIFI_LINK_CONNECTING:
        return LED_STATUS_WIFI_CONNECTING;
    case WIFI_LINK_AWAITING_SETUP:
    default:
        return LED_STATUS_WIFI_UNCONFIGURED;
    }
}

/* LA table etat vers couleur : le seul endroit ou le code couleur s'ecrit. */
static const led_look_t STATUS_LOOK[LED_STATUS_COUNT] = {
    [LED_STATUS_WIFI_UNCONFIGURED] = { LED_COLOR_MAGENTA, LED_STEADY },
    [LED_STATUS_WIFI_CONNECTING]   = { LED_COLOR_BLUE,    LED_BLINK },
    [LED_STATUS_WIFI_CONNECTED]    = { LED_COLOR_BLUE,    LED_STEADY },
    [LED_STATUS_BUTTON_HELD]       = { LED_COLOR_MAGENTA, LED_BLINK_FAST },
};

/* Et la composition de chaque couleur en canaux. */
static const bool COLOR_CHANNELS[LED_COLOR_COUNT][LED_CH_COUNT] = {
    [LED_COLOR_OFF]     = { [LED_CH_RED] = false, [LED_CH_GREEN] = false, [LED_CH_BLUE] = false },
    [LED_COLOR_MAGENTA] = { [LED_CH_RED] = true,  [LED_CH_GREEN] = false, [LED_CH_BLUE] = true },
    [LED_COLOR_BLUE]    = { [LED_CH_RED] = false, [LED_CH_GREEN] = false, [LED_CH_BLUE] = true },
};

led_look_t led_status_look(led_status_t status)
{
    if ((unsigned)status >= LED_STATUS_COUNT) {
        return (led_look_t){ LED_COLOR_OFF, LED_STEADY };
    }
    return STATUS_LOOK[status];
}

bool led_color_has(led_color_t color, led_channel_t ch)
{
    if ((unsigned)color >= LED_COLOR_COUNT || (unsigned)ch >= LED_CH_COUNT) {
        return false;
    }
    return COLOR_CHANNELS[color][ch];
}

led_color_t led_color_at(led_look_t look, uint32_t now_ms)
{
    if (look.rhythm == LED_BLINK && (now_ms / LED_BLINK_HALF_MS) % 2u == 1u) {
        return LED_COLOR_OFF;
    }
    if (look.rhythm == LED_BLINK_FAST && (now_ms / LED_BLINK_FAST_HALF_MS) % 2u == 1u) {
        return LED_COLOR_OFF;
    }
    return look.color;
}

uint32_t led_duty(bool lit, unsigned brightness_pct, bool active_high, uint32_t duty_full)
{
    if (brightness_pct > 100u) {
        brightness_pct = 100u;
    }
    /* Le temps ou la LED brille, arrondi au plus proche. */
    uint32_t on = lit ? (uint32_t)(((uint64_t)duty_full * brightness_pct + 50u) / 100u) : 0u;
    /* Allumee a l'etat bas : la broche est BASSE pendant `on`, haute le reste. */
    return active_high ? on : duty_full - on;
}

const char *led_status_str(led_status_t status)
{
    switch (status) {
    case LED_STATUS_WIFI_UNCONFIGURED: return "Wi-Fi non configure (magenta fixe)";
    case LED_STATUS_WIFI_CONNECTING:   return "connexion Wi-Fi (bleu clignotant)";
    case LED_STATUS_WIFI_CONNECTED:    return "connecte (bleu fixe)";
    case LED_STATUS_BUTTON_HELD:       return "appui long, retour au launcher (magenta rapide)";
    default:                           return "inconnu";
    }
}
