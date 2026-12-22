#pragma once
/* Ce que montre un écran posé sur le mikroBUS. Les écrans sont décrits dans screens/, et dessinés par OpenIsnoClick ;
 * ici, la valeur de leurs entités (entities.yaml), lequel montrer, et quand la dalle s'éteint. Pur, essayé sur PC. */
#include "micronova.h"
#include "oic_view.h"

typedef struct {
    mn_stove_state_snapshot_t stove;
    const char *name;      /* le nom donné au poêle */
    char address[16];      /* vide : pas sur le réseau */
} screens_state_t;

/* La valeur d'une entité. Faux : le poêle ne la donne pas en ce moment, ou aucun écran ne la montre. */
bool screens_value(const screens_state_t *s, const char *entity, oic_value_t *out);

/* Ce qui a changé, pour savoir depuis quand plus rien ne bouge. À zéro au démarrage. */
typedef struct {
    bool begun, online;
    uint8_t state, power;
    uint16_t setpoint;
    char address[16];
    uint32_t changed_ms, address_ms;
} screens_memory_t;

/* L'écran à montrer, et sa luminosité : un OLED garde la trace d'une image fixe. Vive un moment après un changement,
 * puis basse ; éteinte quand le poêle l'est depuis longtemps ; jamais pendant une alarme. */
const char *screens_pick(const screens_state_t *s, screens_memory_t *m, uint32_t now_ms, uint8_t *brightness);
