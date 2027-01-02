#include "duct.h"

#include <string.h>

bool duct_probe_present(uint8_t raw)
{
    return raw > 0 && raw <= DUCT_PROBE_RAW_MAX;
}

bool duct_fan_mode_allowed(duct_fan_t fan, int mode)
{
    switch (fan) {
    case DUCT_FAN_AMB:
        return mode == DUCT_MODE_COMFORT || mode == DUCT_MODE_AUTO;
    case DUCT_FAN_CAN1:
    case DUCT_FAN_CAN2:
        return mode == DUCT_MODE_OFF || mode == DUCT_MODE_COMFORT || mode == DUCT_MODE_AUTO;
    default:
        return false;
    }
}

duct_fan_t duct_fan_from_name(const char *name, int len)
{
    static const char *const names[DUCT_FAN_COUNT] = { "amb", "can1", "can2" };
    if (name == NULL || len <= 0) return DUCT_FAN_COUNT;
    for (int i = 0; i < DUCT_FAN_COUNT; i++)
        if ((int)strlen(names[i]) == len && strncmp(name, names[i], (size_t)len) == 0) return (duct_fan_t)i;
    return DUCT_FAN_COUNT;
}

/* 1 ou 2 chiffres jusqu'à la fin du texte. */
static bool parse_small(const char *s, int *out)
{
    int n = 0, v = 0;
    for (; s[n] != '\0'; n++) {
        if (n >= 2 || s[n] < '0' || s[n] > '9') return false;
        v = v * 10 + (s[n] - '0');
    }
    if (n == 0) return false;
    *out = v;
    return true;
}

bool duct_cmd_parse(const char *cmd, duct_cmd_t *out)
{
    if (cmd == NULL || out == NULL) return false;
    static const char fan[] = "fan/", sp[] = "duct_setpoint/";
    if (strncmp(cmd, fan, sizeof fan - 1) == 0) {
        const char *name = cmd + sizeof fan - 1;
        const char *slash = strchr(name, '/');
        if (slash == NULL) return false;
        duct_fan_t f = duct_fan_from_name(name, (int)(slash - name));
        int v;
        if (f == DUCT_FAN_COUNT || !parse_small(slash + 1, &v)) return false;
        out->kind = DUCT_CMD_FAN_MODE; out->target = (int)f; out->value = v;
        return true;
    }
    if (strncmp(cmd, sp, sizeof sp - 1) == 0) {
        const char *d = cmd + sizeof sp - 1;
        int v;
        if ((d[0] != '1' && d[0] != '2') || d[1] != '/' || !parse_small(d + 2, &v)) return false;
        out->kind = DUCT_CMD_SETPOINT; out->target = d[0] - '0'; out->value = v;
        return true;
    }
    return false;
}

bool duct_write_needed(bool known, uint8_t current, uint8_t wanted)
{
    return !known || current != wanted;
}
