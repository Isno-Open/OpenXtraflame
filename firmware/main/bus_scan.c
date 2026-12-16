/**
 * Balayage en lecture seule (bus_scan.h). Aucun accès au bus ici : la seule
 * porte vers le poêle est le lecteur reçu par bus_scan_step.
 */
#include "bus_scan.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

static const char *const space_names[BUS_SCAN_SPACE_COUNT] = {
    [BUS_SCAN_RAM]    = "ram",
    [BUS_SCAN_EEPROM] = "eeprom",
    [BUS_SCAN_EEPROM_BANK1] = "eeprom_bank1",
};

static const uint8_t space_locs[BUS_SCAN_SPACE_COUNT] = {
    [BUS_SCAN_RAM]    = MN_LOC_RAM_READ,
    [BUS_SCAN_EEPROM] = MN_LOC_EEPROM_READ,
    [BUS_SCAN_EEPROM_BANK1] = MN_LOC_EEPROM_BANK1_READ,
};

static const char *const status_names[BUS_CELL_STATUS_COUNT] = {
    [BUS_CELL_NOT_READ]     = "not_read",
    [BUS_CELL_OK]           = "ok",
    [BUS_CELL_NO_REPLY]     = "no_reply",
    [BUS_CELL_BAD_CHECKSUM] = "bad_checksum",
};

uint8_t bus_scan_read_loc(bus_scan_space_t space)
{
    /* Hors table : la lecture de la RAM, jamais un code inventé. */
    return (unsigned)space < BUS_SCAN_SPACE_COUNT ? space_locs[space] : MN_LOC_RAM_READ;
}

const char *bus_scan_space_name(bus_scan_space_t space)
{
    return (unsigned)space < BUS_SCAN_SPACE_COUNT ? space_names[space] : "?";
}

const char *bus_cell_status_name(bus_cell_status_t status)
{
    return (unsigned)status < BUS_CELL_STATUS_COUNT ? status_names[status] : "?";
}

uint8_t bus_reply_checksum(uint8_t loc, uint8_t addr, uint8_t value)
{
    return (uint8_t)((loc + addr + value) & 0xFF);
}

bus_scan_cell_t bus_scan_decode(uint8_t loc, uint8_t addr, const uint8_t rx[2], bool got)
{
    bus_scan_cell_t c = { .status = BUS_CELL_NO_REPLY };
    if (!got) return c;
    c.checksum = rx[0];
    c.value    = rx[1];
    c.status   = rx[0] == bus_reply_checksum(loc, addr, rx[1]) ? BUS_CELL_OK : BUS_CELL_BAD_CHECKSUM;
    return c;
}

void bus_scan_reset(bus_scan_t *s, bus_scan_space_t space)
{
    *s = (bus_scan_t){ .space = space };
}

bool bus_scan_step(bus_scan_t *s, bus_scan_reader_t read)
{
    if (s->aborted || s->next >= BUS_SCAN_ADDR_COUNT) return true;
    const bus_scan_cell_t c = read(s->space, (uint8_t)s->next);
    s->cells[s->next++] = c;
    s->no_reply_streak = c.status == BUS_CELL_NO_REPLY ? s->no_reply_streak + 1 : 0;
    if (s->no_reply_streak >= BUS_SCAN_ABORT_STREAK) s->aborted = true;
    return s->aborted || s->next >= BUS_SCAN_ADDR_COUNT;
}

/* Une case de JSON fait au plus ~70 octets ; l'en-tête ~300. */
#define CELL_JSON_MAX 80
#define HEAD_JSON_MAX 400

char *bus_scan_json(const bus_scan_t *s)
{
    int counts[BUS_CELL_STATUS_COUNT] = {0};
    for (int i = 0; i < BUS_SCAN_ADDR_COUNT; i++) {
        if (s->cells[i].status < BUS_CELL_STATUS_COUNT) counts[s->cells[i].status]++;
    }
    const size_t cap = HEAD_JSON_MAX + (size_t)BUS_SCAN_ADDR_COUNT * CELL_JSON_MAX;
    char *out = malloc(cap);
    if (!out) return NULL;
    size_t n = 0;
    n += (size_t)snprintf(out + n, cap - n,
        "{\"space\":\"%s\",\"read_loc\":%u,\"first_addr\":0,\"last_addr\":%d,"
        "\"started_unix\":%lld,\"started_uptime_ms\":%lld,\"duration_ms\":%lld,"
        "\"complete\":%s,\"aborted\":%s,\"%s\":%d,\"%s\":%d,\"%s\":%d,\"%s\":%d,\"cells\":[",
        bus_scan_space_name(s->space), (unsigned)bus_scan_read_loc(s->space),
        BUS_SCAN_ADDR_COUNT - 1,
        (long long)s->started_unix, (long long)s->started_uptime_ms, (long long)s->duration_ms,
        s->next >= BUS_SCAN_ADDR_COUNT ? "true" : "false", s->aborted ? "true" : "false",
        status_names[BUS_CELL_OK], counts[BUS_CELL_OK],
        status_names[BUS_CELL_NO_REPLY], counts[BUS_CELL_NO_REPLY],
        status_names[BUS_CELL_BAD_CHECKSUM], counts[BUS_CELL_BAD_CHECKSUM],
        status_names[BUS_CELL_NOT_READ], counts[BUS_CELL_NOT_READ]);
    for (int i = 0; i < BUS_SCAN_ADDR_COUNT && n < cap; i++) {
        const bus_scan_cell_t *c = &s->cells[i];
        const char *sep = i ? "," : "";
        const char *st = bus_cell_status_name((bus_cell_status_t)c->status);
        if (c->status == BUS_CELL_OK) {
            n += (size_t)snprintf(out + n, cap - n, "%s{\"addr\":%d,\"status\":\"%s\",\"value\":%u}",
                                  sep, i, st, c->value);
        } else if (c->status == BUS_CELL_BAD_CHECKSUM) {
            n += (size_t)snprintf(out + n, cap - n,
                                  "%s{\"addr\":%d,\"status\":\"%s\",\"value\":%u,\"checksum\":%u}",
                                  sep, i, st, c->value, c->checksum);
        } else {
            n += (size_t)snprintf(out + n, cap - n, "%s{\"addr\":%d,\"status\":\"%s\"}", sep, i, st);
        }
    }
    if (n < cap) n += (size_t)snprintf(out + n, cap - n, "]}");
    if (n >= cap) { free(out); return NULL; }   /* jamais un JSON tronqué */
    return out;
}

static atomic_flag scan_busy = ATOMIC_FLAG_INIT;

bool bus_scan_claim(void)   { return !atomic_flag_test_and_set(&scan_busy); }
void bus_scan_release(void) { atomic_flag_clear(&scan_busy); }
