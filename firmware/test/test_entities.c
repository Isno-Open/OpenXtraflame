/* La valeur des entités : chacune de entities.yaml a une valeur, ou figure dans la liste de celles qui n'en ont pas encore. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "entities.h"
#include "oic.h"   /* engendré depuis entities.yaml */

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail = 1; printf("ÉCHEC l.%d : ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)

/* Déclarées, pas encore données : une vue qui les montre resterait vide. À vider peu à peu. */
static const char *const NOT_YET[] = {
    "stove.type", "stove.water_temp", "stove.combustion", "stove.params_changed", "stove.hours.", "service.", "pellets.", "program.",
    "network.ssid", "mqtt.connected", "cloud.connected", "device.",
};
static entities_state_t s = {
    .stove = { .online = true, .state = MN_STATE_WORK, .power_level = 3, .power_real = 2, .modulation = 60, .t_ambient = 20.5f, .t_smoke = 168,
               .set_temperature = 21, .hours_total = 1234, .starts_total = 56 },
    .name = "Teodora", .address = "192.168.1.42",
};
static float number(const char *entity) { oic_value_t v = { 0 }; return entities_value(&s, entity, &v) ? v.number : NAN; }
static bool later(const char *name)
{
    for (size_t i = 0; i < sizeof NOT_YET / sizeof NOT_YET[0]; i++) if (strncmp(name, NOT_YET[i], strlen(NOT_YET[i])) == 0) return true;
    return false;
}

int main(void)
{
    for (size_t i = 0; i < OIC_FIRMWARE_ENTITY_COUNT; i++) {
        const oic_entity_t *e = &OIC_FIRMWARE_ENTITIES[i];
        oic_value_t v = { 0 };
        const bool given = entities_value(&s, e->name, &v);
        CHECK(given != later(e->name), "%s : %s", e->name, given ? "donnée, à retirer de NOT_YET" : "déclarée, mais entities.c ne la donne pas");
        CHECK(!given || e->kind != OIC_KIND_ENUM || v.number < e->value_count, "%s : rang hors de sa liste", e->name);
    }
    CHECK(number("stove.room_temp") == 20.5f && number("stove.smoke_temp") == 168 && number("stove.setpoint") == 21, "températures");
    CHECK(number("stove.power") == 3 && number("stove.power_real") == 2 && number("stove.modulation") == 60, "puissances");
    CHECK(number("stove.state") == MN_STATE_WORK && number("stove.alarm.active") == 0 && number("stove.hours_total") == 1234 && number("stove.starts_total") == 56, "état et compteurs");
    CHECK(OIC_FIRMWARE_ENTITY_COUNT > 0 && strcmp(OIC_FIRMWARE, "openxtraflame") == 0, "le nom que cherche le pilote d'un écran");

    /* Chaque bit d'alarme à sa place. */
    bool *const bits[] = { &s.stove.alarm_sonda_fumi, &s.stove.alarm_hot_fumi, &s.stove.alarm_fumi_corto, &s.stove.alarm_aspiratore,
                           &s.stove.alarm_no_accensione, &s.stove.alarm_no_fiamma, &s.stove.alarm_depression, &s.stove.alarm_coclea_cmd };
    static const char *const NAMES[] = { "smoke_probe", "smoke_hot", "smoke_probe_short", "fan", "ignition", "flame", "depression", "auger" };
    for (int i = 0; i < 8; i++) for (int k = 0; k < 8; k++) {
        char name[48];
        snprintf(name, sizeof name, "stove.alarm.%s", NAMES[k]);
        *bits[i] = true;
        CHECK(number(name) == (i == k), "bit %d lu dans %s", i, name);
        *bits[i] = false;
    }
    s.stove.state = MN_STATE_OFF;
    s.stove.alarm_code = 4;
    CHECK(number("stove.alarm.active") == 1 && number("stove.alarm.code") == 4, "un code d'alarme, poêle arrêté");

    /* Hors liaison : aucune vieille température, mais la liaison elle-même se dit. */
    s.stove.online = false;
    CHECK(number("stove.online") == 0 && isnan(number("stove.room_temp")) && isnan(number("stove.state")), "valeurs périmées données");
    s.address[0] = 0;
    CHECK(isnan(number("network.address")), "une adresse vide passe pour une adresse");
    if (!s_fail) puts("Entités : OK");
    return s_fail;
}
