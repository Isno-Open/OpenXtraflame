/* Voir entities.h. */
#include "entities.h"

#include <math.h>
#include <string.h>

static bool alarm_on(const mn_stove_state_snapshot_t *s)
{
    return s->state == MN_STATE_ALARM || s->state == MN_STATE_MEMORY_ALARM || s->alarm_code != 0;
}

bool entities_value(const entities_state_t *s, const char *entity, oic_value_t *out)
{
    const mn_stove_state_snapshot_t *v = &s->stove;
    const struct { const char *name; float value; } numbers[] = {
        { "stove.state", (float)v->state },
        { "stove.power", v->power_level },
        { "stove.power_real", v->power_real },
        { "stove.modulation", v->modulation },
        { "stove.setpoint", v->set_temperature },
        { "stove.room_temp", v->t_ambient },
        { "stove.smoke_temp", v->t_smoke },
        { "stove.alarm.active", alarm_on(v) },
        { "stove.alarm.code", v->alarm_code },
        { "stove.alarm.smoke_probe", v->alarm_sonda_fumi },
        { "stove.alarm.smoke_hot", v->alarm_hot_fumi },
        { "stove.alarm.smoke_probe_short", v->alarm_fumi_corto },
        { "stove.alarm.fan", v->alarm_aspiratore },
        { "stove.alarm.ignition", v->alarm_no_accensione },
        { "stove.alarm.flame", v->alarm_no_fiamma },
        { "stove.alarm.depression", v->alarm_depression },
        { "stove.alarm.auger", v->alarm_coclea_cmd },
        { "stove.hours_total", v->hours_total },
        { "stove.starts_total", v->starts_total },
    };
    const struct { const char *name, *text; } texts[] = { { "stove.name", s->name }, { "network.address", s->address } };
    if (strcmp(entity, "stove.online") == 0) { out->number = v->online; return true; }
    /* Hors liaison, les dernières valeurs lues ne disent plus rien du poêle. */
    for (size_t i = 0; v->online && i < sizeof numbers / sizeof numbers[0]; i++)
        if (strcmp(entity, numbers[i].name) == 0) { out->number = numbers[i].value; return isfinite(numbers[i].value); }
    for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        if (strcmp(entity, texts[i].name) != 0 || !texts[i].text) continue;
        strncpy(out->text, texts[i].text, sizeof out->text - 1);
        return out->text[0] != 0;
    }
    return false;
}
