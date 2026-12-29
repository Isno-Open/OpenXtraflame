#pragma once
/* La valeur des entités de ce firmware (entities.yaml), pour tout ce qui les demande par leur nom : une Click à écran
 * aujourd'hui. Rien ici ne sait qui les montre, ni comment. Pur, essayé sur PC. */
#include "micronova.h"
#include "oic_plugin.h"

typedef struct {
    mn_stove_state_snapshot_t stove;
    const char *name;      /* le nom donné au poêle */
    char address[16];      /* vide : pas sur le réseau */
} entities_state_t;

/* Nombre : tel quel. Enum : le rang dans ses `values`. Binaire : 0 ou 1. Texte : `text`. Faux : pas de valeur en ce moment. */
bool entities_value(const entities_state_t *s, const char *entity, oic_value_t *out);
