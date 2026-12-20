#pragma once
/* La regle de l'historique d'alarmes du module, sans ESP-IDF (essayee sur
 * l'ordinateur par test/test_alarm_log.c). alarm_history.c la garde en NVS.
 *
 * Un code d'alarme n'entre dans l'historique qu'apres ALARM_BRIEF_S secondes
 * sans interruption. Un code plus bref n'y entre pas du tout : des codes 4 de
 * 4 a 10 s pendant l'allumage, que le poele ne garde pas dans son propre
 * historique, le remplissaient. Le code d'alarme en direct (page, Home
 * Assistant) reste immediat : seul l'historique attend. */
#include <stdbool.h>
#include <stdint.h>

#define ALARM_HISTORY_SIZE 20
#define ALARM_BRIEF_S      30

typedef struct {
    uint32_t ts_start;
    uint32_t ts_end;     /* 0 tant que l'alarme dure */
    uint8_t  code;
    uint8_t  reserved[3];
} alarm_event_t;

typedef struct {
    alarm_event_t buf[ALARM_HISTORY_SIZE];
    uint16_t head;       /* prochaine case ecrite */
    uint16_t count;
    uint8_t  code;       /* code suivi en ce moment (0 = aucune alarme) */
    bool     open;       /* ce code a deja sa ligne (ouverte) dans buf */
    uint32_t since;      /* debut du code suivi, heure (epoch) ; 0 = heure pas encore valide a ce moment */
    uint32_t since_mono; /* le meme debut, horloge monotone : mesure de la duree */
    /* En attente d'une heure valide (avant la synchro SNTP) : la fin d'une ligne
     * ouverte, et une alarme deja assez longue mais finie. Leurs heures sont
     * deduites a la synchro (heure - temps ecoule sur l'horloge monotone). */
    bool     close_due;
    uint32_t close_mono;
    uint8_t  done_code;  /* 0 = rien en attente */
    uint32_t done_since; /* heure du debut si elle etait connue, sinon 0 */
    uint32_t done_start_mono;
    uint32_t done_end_mono;
} alarm_log_t;

/* Apres lecture de buf/head/count en NVS : bornes remises d'aplomb, et une
 * derniere ligne encore ouverte redevient le code suivi (un redemarrage du
 * module pendant une alarme n'en ouvre pas une seconde). */
void alarm_log_restore(alarm_log_t *log);

/* Le code d'alarme lu, a l'heure now (epoch, s) et a l'instant mono (secondes
 * d'une horloge monotone : depuis le demarrage du module). Appele a chaque
 * lecture, meme sans changement : c'est ainsi qu'un code qui dure ALARM_BRIEF_S
 * entre dans l'historique. La duree se mesure sur mono, jamais sur l'heure :
 * une correction SNTP pendant une alarme ne la rend ni plus longue ni plus
 * breve. L'heure ne sert qu'aux debut et fin gardes dans la ligne.
 * now = 0 : heure pas encore valide (avant SNTP). Le code est suivi quand
 * meme, sa duree mesuree des sa premiere lecture ; rien n'est ecrit avant que
 * l'heure arrive, puis debut et fin sont deduits du temps monotone ecoule.
 * Rend true quand buf a change (a garder en NVS), false sinon. */
bool alarm_log_update(alarm_log_t *log, uint8_t code, uint32_t now, uint32_t mono);
