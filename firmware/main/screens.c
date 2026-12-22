/* Voir screens.h. */
#include "screens.h"

#include <math.h>
#include <string.h>

#define SCREEN_STOVE   "stove"     /* screens/stove.yaml */
#define SCREEN_NETWORK "network"

#define ADDRESS_MS (15 * 1000u)
#define BRIGHT_MS  (60 * 1000u)
#define OFF_MS     (10 * 60 * 1000u)
#define BRIGHT     100
#define DIM        20

static bool alarm_on(const mn_stove_state_snapshot_t *s)
{
    return s->state == MN_STATE_ALARM || s->state == MN_STATE_MEMORY_ALARM || s->alarm_code != 0;
}
static bool asleep(const mn_stove_state_snapshot_t *s)
{
    return !s->online || ((s->state == MN_STATE_OFF || s->state == MN_STATE_STANDBY) && !alarm_on(s));
}

bool screens_value(const screens_state_t *s, const char *entity, oic_value_t *out)
{
    const mn_stove_state_snapshot_t *v = &s->stove;
    /* Hors liaison, les dernières valeurs lues ne disent plus rien du poêle. */
    const struct { const char *name; float value; } numbers[] = {
        { "stove.state", (float)v->state },
        { "stove.power", v->power_level },
        { "stove.setpoint", v->set_temperature },
        { "stove.room_temp", v->t_ambient },
        { "stove.smoke_temp", v->t_smoke },
        { "stove.alarm.active", alarm_on(v) },
        { "stove.alarm.code", v->alarm_code },
    };
    const struct { const char *name, *text; } texts[] = { { "stove.name", s->name }, { "network.address", s->address } };
    if (strcmp(entity, "stove.online") == 0) { out->number = v->online; return true; }
    for (size_t i = 0; v->online && i < sizeof numbers / sizeof numbers[0]; i++)
        if (strcmp(entity, numbers[i].name) == 0) { out->number = numbers[i].value; return isfinite(numbers[i].value); }
    for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        if (strcmp(entity, texts[i].name) != 0 || !texts[i].text) continue;
        strncpy(out->text, texts[i].text, sizeof out->text - 1);
        return out->text[0] != 0;
    }
    return false;
}

const char *screens_pick(const screens_state_t *s, screens_memory_t *m, uint32_t now_ms, uint8_t *brightness)
{
    const mn_stove_state_snapshot_t *v = &s->stove;
    const bool moved = strcmp(m->address, s->address) != 0;
    if (!m->begun || moved || m->online != v->online || m->state != (uint8_t)v->state || m->power != v->power_level || m->setpoint != v->set_temperature)
        m->changed_ms = now_ms;
    if (!m->begun || moved) m->address_ms = now_ms;
    m->begun = true;
    m->online = v->online;
    m->state = (uint8_t)v->state;
    m->power = v->power_level;
    m->setpoint = v->set_temperature;
    memcpy(m->address, s->address, sizeof m->address);

    const uint32_t still = now_ms - m->changed_ms;   /* juste aussi après le tour des 32 bits */
    if (v->online && alarm_on(v)) *brightness = BRIGHT;
    else *brightness = still < BRIGHT_MS ? BRIGHT : still < OFF_MS || !asleep(v) ? DIM : 0;
    return !s->address[0] || now_ms - m->address_ms < ADDRESS_MS ? SCREEN_NETWORK : SCREEN_STOVE;
}
