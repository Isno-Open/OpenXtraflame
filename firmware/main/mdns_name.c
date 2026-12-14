/* mdns_name : voir mdns_name.h. */
#include "mdns_name.h"
#include <stdio.h>

size_t mdns_name_default(const char *product, const uint8_t mac[6], char *out, size_t cap)
{
    if (!out || cap == 0) return 0;
    char suffix[8];
    snprintf(suffix, sizeof(suffix), "-%02x%02x", mac[4], mac[5]);
    size_t k = 0;
    for (const char *c = product ? product : ""; *c; c++) {
        if (k + 1 >= cap || k >= MDNS_NAME_MAX) { out[0] = '\0'; return 0; }
        out[k++] = (*c >= 'A' && *c <= 'Z') ? (char)(*c - 'A' + 'a') : *c;
    }
    for (const char *c = suffix; *c; c++) {
        if (k + 1 >= cap || k >= MDNS_NAME_MAX) { out[0] = '\0'; return 0; }
        out[k++] = *c;
    }
    out[k] = '\0';
    return k;
}
