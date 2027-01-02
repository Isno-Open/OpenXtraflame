#include "stove_command.h"
#include <stddef.h>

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

stove_plan_t stove_plan(stove_request_t request, const stove_switching_t *sw, bool online, uint8_t state,
                        stove_pending_t pending)
{
    if (sw == NULL) return plan_of(STOVE_PLAN_REFUSED, "type sans commande déclarée");
    if (sw->method != STOVE_SWITCH_MANAGED_REGISTER && sw->method != STOVE_SWITCH_STATE_REGISTER) {
        return plan_of(STOVE_PLAN_REFUSED, "façon d'allumer inconnue");
    }
    const bool managed = sw->method == STOVE_SWITCH_MANAGED_REGISTER;

    /* État inconnu (bus muet, ou pas encore relu) : éteindre part quand même
     * par le registre de commande, 0xAA est sans danger et arrêter doit
     * toujours rester possible. Pas par le registre d'état : rien ne dit
     * qu'y écrire sur un état qu'on ne connaît pas soit sans danger. Tout le
     * reste est refusé : allumer à l'aveugle peut tomber sur une alarme. */
    if (!online) {
        if (request != STOVE_REQUEST_OFF) return plan_of(STOVE_PLAN_REFUSED, "état du poêle inconnu");
        if (!managed) return plan_of(STOVE_PLAN_REFUSED, "état du poêle inconnu : ce type ne s'éteint par le registre d'état que sur un état lu");
        stove_plan_t off = plan_of(STOVE_PLAN_WRITE, "extinction par le registre de commande, état inconnu");
        push(&off, sw->reg, sw->off);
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
        push(&p, sw->reg, sw->on);
        p.reason = managed ? "allumage par le registre de commande" : "allumage par le registre d'état";
        return p;

    case STOVE_REQUEST_OFF:
        /* Un allumage en file que l'état ne montre pas encore : éteindre quand
         * même, sinon le poêle démarrerait après un « éteindre » accepté. */
        if (is_stopped(state) && pending != STOVE_PENDING_ON) return plan_of(STOVE_PLAN_NOTHING, "déjà à l'arrêt");
        /* Le registre d'état écrit pendant une alarme a déréglé une Terry Plus
         * (stove_command.h) : par lui, pas d'extinction en alarme. */
        if (!managed && is_alarm(state)) {
            return plan_of(STOVE_PLAN_REFUSED, "poêle en alarme : ce type ne s'éteint pas par le registre d'état pendant une alarme");
        }
        /* Une extinction déjà en file repart quand même : si elle s'est perdue
         * (file pleine, pas de réponse), la répéter est le seul recours, et 0xAA
         * répété est sans danger (revue Codex). En route, en marche, en veille,
         * ou en alarme (8 et 9) : le module d'origine éteint dans tous ces cas. */
        push(&p, sw->reg, sw->off);
        p.reason = managed ? "extinction par le registre de commande" : "extinction par le registre d'état";
        return p;

    case STOVE_REQUEST_CLEAR_ALARM:
        if (!is_alarm(state)) return plan_of(STOVE_PLAN_NOTHING, "pas d'alarme à acquitter");
        /* Le seul acquittement connu est celui du module d'origine. */
        if (!managed) return plan_of(STOVE_PLAN_REFUSED, "acquittement non déclaré pour ce type : l'acquitter sur le poêle");
        if (state == STOVE_STATE_IGNITION_ALARM) {
            push(&p, sw->reg, sw->off);
            push(&p, STOVE_REG_STATE, STOVE_STATE_CLEARED);
            p.reason = "acquittement de l'alarme d'allumage (registre de commande, puis 0x21 = 0)";
            return p;
        }
        /* Le module d'origine n'a que 0xAA ici. Sur la Terry Plus, le poêle
         * l'acquitte sans effet : l'alarme se remet à zéro sur son écran. */
        push(&p, sw->reg, sw->off);
        p.reason = "alarme : extinction, comme le module d'origine (acquittement sur l'écran du poêle)";
        return p;
    }
    return plan_of(STOVE_PLAN_REFUSED, "demande inconnue");
}

stove_request_t stove_request_from_cmd_on(const char *data, size_t len)
{
    return (data != NULL && len == 1 && data[0] == '0') ? STOVE_REQUEST_OFF : STOVE_REQUEST_ON;
}
