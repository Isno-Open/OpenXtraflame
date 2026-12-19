/* L'appui long sur le bouton : la decision, sans la puce. Voir button_hold.h. */
#include "button_hold.h"

void button_hold_init(button_hold_t *h)
{
    h->armed = false;
    h->pressed = false;
    h->fired = false;
    h->since_ms = 0;
}

button_event_t button_hold_step(button_hold_t *h, bool pressed, uint32_t now_ms)
{
    if (!pressed) {
        h->armed = true;
        h->pressed = false;
        h->fired = false;
        return BUTTON_IDLE;
    }
    if (!h->armed) {
        return BUTTON_IDLE;   /* enfonce depuis le depart : on attend un relachement */
    }
    if (!h->pressed) {
        h->pressed = true;
        h->since_ms = now_ms;
    }
    if (h->fired) {
        return BUTTON_IDLE;
    }
    /* Difference non signee : juste au passage de l'horloge a zero. */
    if ((uint32_t)(now_ms - h->since_ms) >= BUTTON_HOLD_MS) {
        h->fired = true;
        return BUTTON_FIRE;
    }
    return BUTTON_HOLDING;
}
