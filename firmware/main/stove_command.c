#include "stove_command.h"

static stove_plan_t plan_of(stove_plan_kind_t kind, const char *reason)
{
    stove_plan_t p = { .kind = kind, .count = 0, .reason = reason };
    return p;
}

static void push(stove_plan_t *p, uint16_t reg, uint8_t value)
{
    if (p->count < STOVE_PLAN_MAX_WRITES) {
        p->writes[p->count].reg = reg;
        p->writes[p->count].value = value;
        p->count++;
    }
}

static bool is_stopped(uint8_t s)  { return s == STOVE_STATE_OFF || s == STOVE_STATE_FINAL_CLEANING; }
static bool is_alarm(uint8_t s)    { return s == STOVE_STATE_ALARM || s == STOVE_STATE_IGNITION_ALARM; }
/* 1 à 5 et 7 : en route, en marche, en nettoyage ou en veille. */
static bool is_running(uint8_t s)  { return (s >= 1 && s <= 5) || s == 7; }

stove_plan_t stove_plan(stove_request_t request, bool online, uint8_t state, stove_pending_t pending)
{
    /* État inconnu (bus muet, ou pas encore relu) : éteindre part quand même,
     * 0xAA est sans danger et arrêter doit toujours rester possible. Tout le
     * reste est refusé : allumer à l'aveugle peut tomber sur une alarme. */
    if (!online) {
        if (request != STOVE_REQUEST_OFF) return plan_of(STOVE_PLAN_REFUSED, "état du poêle inconnu");
        stove_plan_t off = plan_of(STOVE_PLAN_WRITE, "extinction par 0xE8, état inconnu");
        push(&off, STOVE_REG_MANAGED, STOVE_CMD_OFF);
        return off;
    }
    if (state > STOVE_STATE_IGNITION_ALARM) return plan_of(STOVE_PLAN_REFUSED, "état inconnu (au-delà de 9)");

    stove_plan_t p = plan_of(STOVE_PLAN_WRITE, "");
    switch (request) {
    case STOVE_REQUEST_ON:
        /* Jamais d'allumage pendant une alarme : elle s'acquitte d'abord, sur le
         * poêle ou par reset_alarm. C'est la raison d'être de ce fichier. */
        if (is_alarm(state)) return plan_of(STOVE_PLAN_REFUSED, "poêle en alarme : l'acquitter avant d'allumer");
        if (pending == STOVE_PENDING_OFF) return plan_of(STOVE_PLAN_REFUSED, "extinction en cours : attendre qu'elle aboutisse");
        if (is_running(state)) return plan_of(STOVE_PLAN_NOTHING, "déjà en route");
        push(&p, STOVE_REG_MANAGED, STOVE_CMD_ON);
        p.reason = "allumage par 0xE8";
        return p;

    case STOVE_REQUEST_OFF:
        /* Un allumage en file que l'état ne montre pas encore : éteindre quand
         * même, sinon le poêle démarrerait après un « éteindre » accepté. */
        if (is_stopped(state) && pending != STOVE_PENDING_ON) return plan_of(STOVE_PLAN_NOTHING, "déjà à l'arrêt");
        /* Une extinction déjà en file repart quand même : si elle s'est perdue
         * (file pleine, pas de réponse), la répéter est le seul recours, et 0xAA
         * répété est sans danger (revue Codex). */
        /* En route, en marche, en veille, ou en alarme (8 et 9) : le module
         * d'origine éteint dans tous ces cas, toujours par 0xE8. */
        push(&p, STOVE_REG_MANAGED, STOVE_CMD_OFF);
        p.reason = "extinction par 0xE8";
        return p;

    case STOVE_REQUEST_CLEAR_ALARM:
        if (state == STOVE_STATE_IGNITION_ALARM) {
            push(&p, STOVE_REG_MANAGED, STOVE_CMD_OFF);
            push(&p, STOVE_REG_STATE, STOVE_STATE_CLEARED);
            p.reason = "acquittement de l'alarme d'allumage (0xE8 puis 0x21 = 0)";
            return p;
        }
        if (state == STOVE_STATE_ALARM) {
            /* Le module d'origine n'a que 0xAA ici. Sur la Terry Plus, le poêle
             * l'acquitte sans effet : l'alarme se remet à zéro sur son écran. */
            push(&p, STOVE_REG_MANAGED, STOVE_CMD_OFF);
            p.reason = "alarme : 0xAA, comme le module d'origine (acquittement sur l'écran du poêle)";
            return p;
        }
        return plan_of(STOVE_PLAN_NOTHING, "pas d'alarme à acquitter");
    }
    return plan_of(STOVE_PLAN_REFUSED, "demande inconnue");
}
