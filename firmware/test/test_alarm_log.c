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

/* Le code `code` lu chaque seconde de `from` a `to` compris ; rend le nombre
 * de lectures qui ont change l'historique (= ecritures NVS). */
static int hold(alarm_log_t *log, uint8_t code, uint32_t from, uint32_t to)
{
    int writes = 0;
    for (uint32_t t = from; t <= to; t++) if (alarm_log_update(log, code, t)) writes++;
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
    alarm_log_update(&log, 16, T0);
    CHECK(alarm_log_update(&log, 0, T0 + 40), "un code de 40 s lu deux fois n'a pas changé l'historique");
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

    /* Une heure qui recule (SNTP) ne fait pas passer un code bref pour long. */
    memset(&log, 0, sizeof log);
    alarm_log_restore(&log);
    alarm_log_update(&log, 4, T0 + 100);
    alarm_log_update(&log, 4, T0 + 50);
    alarm_log_update(&log, 0, T0 + 55);
    CHECK(log.count == 0, "une heure qui recule a fait entrer un code bref");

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
