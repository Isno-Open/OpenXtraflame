/*
 * L'appui long sur le bouton de la carte : la decision, sans la puce. Essayee sur
 * l'ordinateur (firmware/test/test_button_hold.c) ; launcher_return.c lit la broche
 * et agit.
 *
 * Demande d'Olivier, le 2026-12-19 : un appui de 3 s sur le bouton (SW2 de la Super),
 * pendant que le firmware tourne, ramene au launcher. Meme comportement dans
 * OpenProfalux.
 *
 * Regles :
 *  - l'appui doit COMMENCER pendant que le firmware tourne : un bouton deja enfonce
 *    au depart (ou colle) n'arme rien tant qu'il n'a pas ete relache une fois ;
 *  - le relacher avant 3 s annule, sans rien faire ;
 *  - au bout de 3 s, une seule decision de retour, meme si le doigt reste dessus.
 */
#ifndef OPENXFLAME_BUTTON_HOLD_H
#define OPENXFLAME_BUTTON_HOLD_H

#include <stdbool.h>
#include <stdint.h>

/* La duree de l'appui long. Un choix d'interface, commun aux deux firmwares, pas une
 * propriete de la carte. */
#define BUTTON_HOLD_MS 3000u

typedef enum {
    BUTTON_IDLE = 0,    /* rien en cours */
    BUTTON_HOLDING,     /* appui en cours, pas encore 3 s : la LED le montre */
    BUTTON_FIRE,        /* 3 s atteintes : retourner au launcher, une seule fois */
} button_event_t;

typedef struct {
    bool armed;         /* un relachement a ete vu depuis le depart */
    bool pressed;       /* appui en cours */
    bool fired;         /* la decision de cet appui est deja rendue */
    uint32_t since_ms;  /* debut de l'appui */
} button_hold_t;

/* Etat de depart : pas arme, pour qu'un bouton deja enfonce ne declenche rien. */
void button_hold_init(button_hold_t *h);

/* Un pas : `pressed` est l'etat du bouton (polarite deja appliquee), `now_ms` l'heure
 * monotone. Rend ce qu'il faut faire maintenant. */
button_event_t button_hold_step(button_hold_t *h, bool pressed, uint32_t now_ms);

#endif /* OPENXFLAME_BUTTON_HOLD_H */
