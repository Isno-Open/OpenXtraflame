/* Les écrans du poêle : chaque donnée qu'ils montrent existe, le bon écran, la bonne lumière. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "screens.h"

static int s_fail;
#define CHECK(c, ...) do { if (!(c)) { s_fail = 1; printf("ÉCHEC l.%d : ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
#define MINUTE 60000u

static screens_state_t s = {
    .stove = { .online = true, .state = MN_STATE_WORK, .power_level = 3, .t_ambient = 20.5f, .t_smoke = 168, .set_temperature = 21 },
    .name = "Teodora", .address = "192.168.1.42",
};
static void given(const char *screen, const char *entity)
{
    oic_value_t v = { 0 };
    CHECK(!entity || screens_value(&s, entity, &v), "%s montre %s, que screens.c ne donne pas", screen, entity);
}
static float number(const char *entity) { oic_value_t v = { 0 }; return screens_value(&s, entity, &v) ? v.number : NAN; }
static uint8_t light(screens_memory_t *m, uint32_t now) { uint8_t b = 77; screens_pick(&s, m, now, &b); return b; }
static bool shows(screens_memory_t *m, uint32_t now, const char *name)
{
    uint8_t b;
    const char *got = screens_pick(&s, m, now, &b);
    bool exists = false;
    for (size_t i = 0; i < OIC_SCREEN_COUNT; i++) exists |= strcmp(OIC_SCREENS[i].name, got) == 0;
    CHECK(exists, "%s : pas d'écran de ce nom dans screens/", got);
    return strcmp(got, name) == 0;
}

int main(void)
{
    CHECK(OIC_SCREEN_COUNT > 0, "aucun écran");
    for (size_t i = 0; i < OIC_SCREEN_COUNT; i++)
        for (size_t k = 0; k < OIC_SCREENS[i].count; k++) {
            const oic_widget_t *w = &OIC_SCREENS[i].widgets[k];
            given(OIC_SCREENS[i].name, w->entity);
            for (int n = 0; n < w->parts_count; n++) given(OIC_SCREENS[i].name, w->parts[n].entity);
            for (int n = 0; n < w->when_count; n++) given(OIC_SCREENS[i].name, w->when[n].entity);
            for (int n = 0; n < w->color_if_count; n++) given(OIC_SCREENS[i].name, w->color_if[n].entity);
        }
    CHECK(number("stove.room_temp") == 20.5f && number("stove.smoke_temp") == 168 && number("stove.setpoint") == 21, "températures");
    CHECK(number("stove.power") == 3 && number("stove.state") == MN_STATE_WORK && number("stove.alarm.active") == 0, "état");

    /* Hors liaison : aucune vieille température, mais la liaison elle-même se dit. */
    s.stove.online = false;
    CHECK(number("stove.online") == 0 && isnan(number("stove.room_temp")) && isnan(number("stove.state")), "valeurs périmées montrées");
    s.stove.online = true;

    screens_memory_t m = { 0 };
    const uint32_t t = 0u - 5000;   /* l'horloge fait le tour pendant l'essai */
    CHECK(shows(&m, t, "network") && shows(&m, t + 14000, "network"), "l'adresse d'abord");
    CHECK(shows(&m, t + 15000, "stove"), "puis le poêle");
    CHECK(light(&m, t + 59000) == 100 && light(&m, t + MINUTE) == 20, "basse après une minute");
    CHECK(light(&m, t + 60 * MINUTE) == 20, "en marche, elle reste lisible");
    s.stove.set_temperature = 22;
    CHECK(light(&m, t + 61 * MINUTE) == 100, "la consigne change : vive");
    s.stove.state = MN_STATE_OFF;
    CHECK(light(&m, t + 70 * MINUTE) == 100 && light(&m, t + 75 * MINUTE) == 20 && light(&m, t + 80 * MINUTE) == 0, "éteinte avec le poêle");
    s.stove.state = MN_STATE_ALARM;
    CHECK(light(&m, t + 90 * MINUTE) == 100 && light(&m, t + 900 * MINUTE) == 100, "une alarme reste vive");
    CHECK(number("stove.alarm.active") == 1, "l'alarme se dit");
    s.stove.state = MN_STATE_OFF;
    s.stove.alarm_code = 4;
    CHECK(light(&m, t + 1000 * MINUTE) == 100 && light(&m, t + 1100 * MINUTE) == 100 && number("stove.alarm.code") == 4, "un code d'alarme, poêle arrêté");
    s.address[0] = 0;
    CHECK(shows(&m, t + 1200 * MINUTE, "network"), "réseau perdu");
    if (!s_fail) puts("Écrans : OK");
    return s_fail;
}
