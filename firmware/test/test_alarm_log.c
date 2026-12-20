/* Essais de la regle de l'historique d'alarmes du module (alarm_log.c), sans
 * ESP-IDF : un code bref (moins de ALARM_BRIEF_S) n'y entre pas, un code qui
 * dure y entre avec son vrai debut et sa fin. Le firmware lit le code a
 * chaque tour : on l'imite par une lecture par seconde. */
#include <stdio.h>
#include <string.h>
#include "alarm_log.h"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { printf("ÉCHEC : %s\n", msg); failures++; } } while (0)

#define T0 1800000000u
/* L'horloge monotone du module : ici, 100 s apres le demarrage a T0, tant que
 * l'heure n'est pas corrigee. */
#define MONO(t) ((t) - T0 + 100u)

/* Le code `code` lu chaque seconde de `from` a `to` compris ; rend le nombre
 * de lectures qui ont change l'historique (= ecritures NVS). */
static int hold(alarm_log_t *log, uint8_t code, uint32_t from, uint32_t to)
{
    int writes = 0;
    for (uint32_t t = from; t <= to; t++) if (alarm_log_update(log, code, t, MONO(t))) writes++;
    return writes;
}

static const alarm_event_t *last(const alarm_log_t *log)
{
    return &log->buf[(log->head + ALARM_HISTORY_SIZE - 1) % ALARM_HISTORY_SIZE];
}

int main(void)
{
    alarm_log_t log;

    /* Un code 4 de 10 s pendant l'allumage : rien dans l'historique, rien en NVS. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    int w = hold(&log, 0, T0, T0 + 5);
    w += hold(&log, 4, T0 + 6, T0 + 15);
    w += hold(&log, 0, T0 + 16, T0 + 100);
    CHECK(log.count == 0, "un code 4 de 10 s est entré dans l'historique");
    CHECK(w == 0, "un code 4 de 10 s a écrit en NVS");

    /* Juste sous le seuil (29 s) : toujours dehors. */
    w = hold(&log, 4, T0 + 200, T0 + 228);
    w += hold(&log, 0, T0 + 229, T0 + 240);
    CHECK(log.count == 0 && w == 0, "un code de 29 s est entré dans l'historique");

    /* Un code 4 de 40 s : une ligne, ouverte au seuil avec son vrai début,
     * fermée à la fin ; deux écritures NVS en tout. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    w = hold(&log, 0, T0, T0 + 5);
    w += hold(&log, 4, T0 + 6, T0 + 6 + ALARM_BRIEF_S - 1);
    CHECK(log.count == 0, "la ligne est ouverte avant le seuil");
    w += hold(&log, 4, T0 + 6 + ALARM_BRIEF_S, T0 + 45);
    CHECK(log.count == 1 && last(&log)->ts_end == 0, "pas de ligne ouverte une fois le seuil atteint");
    w += hold(&log, 0, T0 + 46, T0 + 60);
    CHECK(log.count == 1, "un code 4 de 40 s n'a pas donné une seule ligne");
    CHECK(last(&log)->code == 4, "mauvais code dans la ligne");
    CHECK(last(&log)->ts_start == T0 + 6, "la ligne ne garde pas le vrai début de l'alarme");
    CHECK(last(&log)->ts_end == T0 + 46, "la ligne n'est pas fermée à la fin de l'alarme");
    CHECK(w == 2, "une alarme de 40 s n'a pas fait exactement deux écritures NVS");

    /* Lectures espacées (seuil franchi entre deux lectures) : la ligne entre complète. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    alarm_log_update(&log, 16, T0, MONO(T0));
    CHECK(alarm_log_update(&log, 0, T0 + 40, MONO(T0 + 40)), "un code de 40 s lu deux fois n'a pas changé l'historique");
    CHECK(log.count == 1 && last(&log)->ts_start == T0 && last(&log)->ts_end == T0 + 40, "ligne complète fausse");

    /* Un code qui en remplace un autre : le premier (long) est fermé, le second (bref) oublié. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    hold(&log, 16, T0, T0 + 59);
    hold(&log, 4, T0 + 60, T0 + 65);
    CHECK(log.count == 1 && last(&log)->code == 16 && last(&log)->ts_end == T0 + 60, "le code remplacé n'est pas fermé");
    hold(&log, 0, T0 + 66, T0 + 80);
    CHECK(log.count == 1, "le code bref qui a suivi est entré dans l'historique");

    /* Redémarrage du module pendant une alarme gardée : pas de seconde ligne,
     * la ligne ouverte est fermée à la fin. */
    alarm_log_t kept;
    memset(&kept, 0, sizeof kept);
    alarm_log_restore(&kept);
    hold(&kept, 16, T0, T0 + 40);
    alarm_log_t after;
    memset(&after, 0, sizeof after);
    memcpy(after.buf, kept.buf, sizeof kept.buf);   /* ce que garde la NVS */
    after.head = kept.head;
    after.count = kept.count;
    alarm_log_restore(&after);
    hold(&after, 16, T0 + 100, T0 + 200);
    CHECK(after.count == 1, "un redémarrage pendant l'alarme a ouvert une seconde ligne");
    hold(&after, 0, T0 + 201, T0 + 210);
    CHECK(last(&after)->ts_start == T0 && last(&after)->ts_end == T0 + 201, "la ligne gardée n'est pas fermée après redémarrage");

    /* Correction SNTP pendant une alarme : la duree se mesure sur l'horloge
     * monotone. L'heure recule de 60 s 5 s apres le debut d'une vraie alarme
     * de 40 s : elle entre quand meme, debut et fin a l'heure lue. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    for (uint32_t m = 0; m <= 40; m++) {
        const uint32_t now = T0 + m - (m >= 5 ? 60u : 0u);
        alarm_log_update(&log, 16, now, 1000 + m);
    }
    alarm_log_update(&log, 0, T0 + 41 - 60, 1041);
    CHECK(log.count == 1, "une heure qui recule a fait oublier une alarme de 40 s");
    CHECK(last(&log)->ts_start == T0 && last(&log)->ts_end == T0 + 41 - 60, "début ou fin faux après une heure qui recule");
    /* L'heure avance de 60 s pendant un code de 10 s : il reste dehors. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    for (uint32_t m = 0; m <= 10; m++) {
        const uint32_t now = T0 + m + (m >= 5 ? 60u : 0u);
        alarm_log_update(&log, 4, now, 2000 + m);
    }
    alarm_log_update(&log, 0, T0 + 71, 2011);
    CHECK(log.count == 0, "une heure qui avance a fait entrer un code de 10 s");

    /* Avant l'heure valide (SNTP), now = 0 : le code est suivi dès sa première
     * lecture. Alarme de 40 s, heure valide à la seconde 20 : elle entre, son
     * début déduit du temps monotone. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    w = 0;
    for (uint32_t m = 0; m <= 40; m++) if (alarm_log_update(&log, 16, m < 20 ? 0 : T0 + m, 3000 + m)) w++;
    if (alarm_log_update(&log, 0, T0 + 41, 3041)) w++;
    CHECK(log.count == 1, "une alarme de 40 s commencée avant l'heure valide est oubliée");
    CHECK(last(&log)->ts_start == T0 && last(&log)->ts_end == T0 + 41, "début déduit faux pour une alarme d'avant l'heure valide");
    CHECK(w == 2, "une alarme d'avant l'heure valide n'a pas fait exactement deux écritures NVS");
    /* Un code de 10 s avant l'heure valide : dehors. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    for (uint32_t m = 0; m <= 10; m++) alarm_log_update(&log, 4, 0, 4000 + m);
    alarm_log_update(&log, 0, 0, 4011);
    alarm_log_update(&log, 0, T0 + 30, 4030);
    CHECK(log.count == 0, "un code de 10 s d'avant l'heure valide est entré");
    /* Une alarme de 40 s finie avant l'heure valide : gardée, ses heures
     * déduites à la synchro (heure valide à la seconde 60). */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    for (uint32_t m = 0; m <= 40; m++) alarm_log_update(&log, 16, 0, 5000 + m);
    for (uint32_t m = 41; m < 60; m++) alarm_log_update(&log, 0, 0, 5000 + m);
    CHECK(log.count == 0, "écrite avant l'heure valide");
    CHECK(alarm_log_update(&log, 0, T0 + 60, 5060), "l'alarme finie avant l'heure valide n'entre pas à la synchro");
    CHECK(log.count == 1 && last(&log)->code == 16 && last(&log)->ts_start == T0 && last(&log)->ts_end == T0 + 41,
          "heures déduites fausses pour une alarme finie avant l'heure valide");
    /* Ligne ouverte gardée en NVS, module redémarré, alarme finie avant
     * l'heure valide : fermée à la synchro, à l'heure déduite. */
    alarm_log_t open_log;
    memset(&open_log, 0, sizeof open_log);
    alarm_log_restore(&open_log);
    hold(&open_log, 16, T0, T0 + 40);
    alarm_log_t reboot;
    memset(&reboot, 0, sizeof reboot);
    memcpy(reboot.buf, open_log.buf, sizeof open_log.buf);
    reboot.head = open_log.head;
    reboot.count = open_log.count;
    alarm_log_restore(&reboot);
    alarm_log_update(&reboot, 16, 0, 1);
    alarm_log_update(&reboot, 0, 0, 5);           /* fin, heure pas encore valide */
    CHECK(last(&reboot)->ts_end == 0, "ligne fermée sans heure valide");
    CHECK(alarm_log_update(&reboot, 0, T0 + 500, 20), "la fin attendue n'est pas écrite à la synchro");
    CHECK(reboot.count == 1 && last(&reboot)->ts_end == T0 + 485, "fin déduite fausse après redémarrage");

    /* Plus de ALARM_HISTORY_SIZE alarmes : les plus anciennes cèdent la place. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    uint32_t t = T0;
    for (int i = 0; i < ALARM_HISTORY_SIZE + 3; i++) {
        hold(&log, (uint8_t)(1 + i), t, t + 40);
        hold(&log, 0, t + 41, t + 50);
        t += 100;
    }
    CHECK(log.count == ALARM_HISTORY_SIZE, "l'historique dépasse sa taille");
    CHECK(last(&log)->code == ALARM_HISTORY_SIZE + 3, "la dernière alarme n'est pas la plus récente");

    /* Valeurs relues de NVS hors bornes : remises d'aplomb. */
    memset(&log, 0, sizeof log);
    log.head = 999;
    log.count = 999;
    alarm_log_restore(&log);
    CHECK(log.head == 0 && log.count == ALARM_HISTORY_SIZE, "bornes relues de NVS non corrigées");

    if (failures == 0) printf("alarm_log : codes brefs hors de l'historique, ligne ouverte après %d s\n", ALARM_BRIEF_S);
    return failures == 0 ? 0 : 1;
}
