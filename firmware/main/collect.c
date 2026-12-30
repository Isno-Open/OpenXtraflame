/**
 * Collecte de données (collect.h). Aucun accès au bus ni à la NVS ici.
 */
#include "collect.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool collect_label_valid(const char *label)
{
    if (label == NULL) return false;
    const size_t n = strlen(label);
    if (n == 0 || n >= COLLECT_LABEL_MAX) return false;
    bool visible = false;
    for (size_t i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)label[i];
        if (c < 0x20 || c == 0x7F) return false;
        if (c != ' ') visible = true;
    }
    return visible;
}

static void copy_text(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    if (src) for (; src[i] && i + 1 < cap; i++) dst[i] = src[i];
    dst[i] = '\0';
}

void collect_record_init(collect_record_t *r, const char *label, const char *firmware,
                         uint16_t stove_type, bool read_only, int64_t started_unix, uint32_t uptime_s)
{
    memset(r, 0, sizeof(*r));
    r->version = COLLECT_RECORD_VERSION;
    r->read_only = read_only ? 1 : 0;
    r->stove_type = stove_type;
    r->started_unix = started_unix;
    r->uptime_s = uptime_s;
    copy_text(r->label, sizeof(r->label), collect_label_valid(label) ? label : "?");
    copy_text(r->firmware, sizeof(r->firmware), firmware);
    /* Rien n'est lu tant qu'un balayage n'est pas rangé : BUS_CELL_NOT_READ vaut 0. */
}

static void set_status(collect_space_t *sp, int addr, uint8_t st)
{
    const int shift = (addr % 4) * 2;
    sp->status[addr / 4] = (uint8_t)((sp->status[addr / 4] & ~(3u << shift)) | ((st & 3u) << shift));
}

void collect_record_space(collect_record_t *r, const bus_scan_t *s)
{
    if ((unsigned)s->space >= COLLECT_SPACES) return;
    collect_space_t *sp = &r->space[s->space];
    memset(sp, 0, sizeof(*sp));
    sp->complete = s->next >= BUS_SCAN_ADDR_COUNT ? 1 : 0;
    sp->aborted = s->aborted ? 1 : 0;
    sp->duration_ms = s->duration_ms > 0 ? (uint32_t)s->duration_ms : 0;
    for (int a = 0; a < BUS_SCAN_ADDR_COUNT; a++) {
        const uint8_t st = s->cells[a].status < BUS_CELL_STATUS_COUNT ? s->cells[a].status : BUS_CELL_NO_REPLY;
        set_status(sp, a, st);
        sp->value[a] = (st == BUS_CELL_OK || st == BUS_CELL_BAD_CHECKSUM) ? s->cells[a].value : 0;
    }
}

bus_cell_status_t collect_cell_status(const collect_record_t *r, int space, int addr)
{
    if ((unsigned)space >= COLLECT_SPACES || (unsigned)addr >= BUS_SCAN_ADDR_COUNT) return BUS_CELL_NOT_READ;
    return (bus_cell_status_t)((r->space[space].status[addr / 4] >> ((addr % 4) * 2)) & 3u);
}

collect_slot_t collect_slot_classify(collect_read_t read, bool valid)
{
    switch (read) {
    case COLLECT_READ_OK:      return valid ? COLLECT_SLOT_KEPT : COLLECT_SLOT_EMPTY;
    case COLLECT_READ_ABSENT:
    case COLLECT_READ_FOREIGN: return COLLECT_SLOT_EMPTY;
    default:                   return COLLECT_SLOT_UNREADABLE;
    }
}

int collect_pick_slot(const collect_slot_t states[COLLECT_MAX])
{
    int slot = COLLECT_PICK_FULL;
    for (int i = 0; i < COLLECT_MAX; i++) {
        if (states[i] == COLLECT_SLOT_UNREADABLE) return COLLECT_PICK_FAILED;
        if (states[i] == COLLECT_SLOT_EMPTY && slot < 0) slot = i;
    }
    return slot;
}

bool collect_record_valid(const void *blob, size_t len)
{
    if (blob == NULL || len != sizeof(collect_record_t)) return false;
    const collect_record_t *r = blob;
    if (r->version != COLLECT_RECORD_VERSION) return false;
    /* Les textes doivent finir dans leur tampon : un blob abîmé ne fait pas déborder le JSON. */
    return memchr(r->label, '\0', sizeof(r->label)) != NULL
        && memchr(r->firmware, '\0', sizeof(r->firmware)) != NULL;
}

void collect_space_counts(const collect_record_t *r, int space, int counts[BUS_CELL_STATUS_COUNT])
{
    for (int i = 0; i < BUS_CELL_STATUS_COUNT; i++) counts[i] = 0;
    for (int a = 0; a < BUS_SCAN_ADDR_COUNT; a++) counts[collect_cell_status(r, space, a)]++;
}

/* Écrit s en chaîne JSON (guillemets compris) ; rend la longueur, -1 si cap ne suffit pas. */
static int json_string(char *out, size_t cap, const char *s)
{
    size_t n = 0;
    if (cap < 3) return -1;
    out[n++] = '"';
    for (const unsigned char *p = (const unsigned char *)(s ? s : ""); *p; p++) {
        char esc[8];
        size_t k;
        if (*p == '"' || *p == '\\') { esc[0] = '\\'; esc[1] = (char)*p; k = 2; }
        else if (*p < 0x20) { k = (size_t)snprintf(esc, sizeof esc, "\\u%04x", *p); }
        else { esc[0] = (char)*p; k = 1; }
        if (n + k + 2 > cap) return -1;
        memcpy(out + n, esc, k);
        n += k;
    }
    out[n++] = '"';
    out[n] = '\0';
    return (int)n;
}

/* Ajout borné : faux dès que la place manque (le JSON est alors abandonné, jamais tronqué). */
typedef struct { char *buf; size_t cap, n; bool ok; } jbuf_t;

static void jb_printf(jbuf_t *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void jb_printf(jbuf_t *b, const char *fmt, ...)
{
    if (!b->ok) return;
    va_list ap;
    va_start(ap, fmt);
    const int k = vsnprintf(b->buf + b->n, b->cap - b->n, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= b->cap - b->n) { b->ok = false; return; }
    b->n += (size_t)k;
}

static void jb_string(jbuf_t *b, const char *s)
{
    if (!b->ok) return;
    const int k = json_string(b->buf + b->n, b->cap - b->n, s);
    if (k < 0) { b->ok = false; return; }
    b->n += (size_t)k;
}

/* Une valeur au plus "255," et une adresse douteuse au plus {"addr":255,"value":255}, : de quoi tout écrire. */
#define VALUE_JSON_MAX 5
#define DOUBTFUL_JSON_MAX 28
#define SPACE_HEAD_JSON_MAX 200
#define RECORD_HEAD_JSON_MAX 1024

char *collect_record_json(const collect_record_t *r, int id, const char *stove_type_name, bool with_values)
{
    size_t cap = RECORD_HEAD_JSON_MAX;
    for (int s = 0; s < COLLECT_SPACES; s++) {
        int counts[BUS_CELL_STATUS_COUNT];
        collect_space_counts(r, s, counts);
        cap += SPACE_HEAD_JSON_MAX;
        if (with_values) cap += 32 + (size_t)BUS_SCAN_ADDR_COUNT * VALUE_JSON_MAX
                              + (size_t)counts[BUS_CELL_BAD_CHECKSUM] * DOUBTFUL_JSON_MAX;
    }
    jbuf_t b = { .buf = malloc(cap), .cap = cap, .n = 0, .ok = true };
    if (!b.buf) return NULL;
    b.buf[0] = '\0';
    jb_printf(&b, "{\"id\":%d,\"label\":", id);
    jb_string(&b, r->label);
    jb_printf(&b, ",\"started_unix\":%lld,\"uptime_s\":%lu,\"firmware\":",
              (long long)r->started_unix, (unsigned long)r->uptime_s);
    jb_string(&b, r->firmware);
    jb_printf(&b, ",\"stove_type\":");
    jb_string(&b, stove_type_name);
    jb_printf(&b, ",\"read_only\":%s,\"spaces\":[", r->read_only ? "true" : "false");
    for (int s = 0; s < COLLECT_SPACES; s++) {
        const collect_space_t *sp = &r->space[s];
        int counts[BUS_CELL_STATUS_COUNT];
        collect_space_counts(r, s, counts);
        jb_printf(&b, "%s{\"space\":\"%s\",\"read_loc\":%u,\"complete\":%s,\"aborted\":%s,\"duration_ms\":%lu,"
                  "\"%s\":%d,\"%s\":%d,\"%s\":%d,\"%s\":%d",
                  s ? "," : "", bus_scan_space_name((bus_scan_space_t)s),
                  (unsigned)bus_scan_read_loc((bus_scan_space_t)s),
                  sp->complete ? "true" : "false", sp->aborted ? "true" : "false",
                  (unsigned long)sp->duration_ms,
                  bus_cell_status_name(BUS_CELL_OK), counts[BUS_CELL_OK],
                  bus_cell_status_name(BUS_CELL_NO_REPLY), counts[BUS_CELL_NO_REPLY],
                  bus_cell_status_name(BUS_CELL_BAD_CHECKSUM), counts[BUS_CELL_BAD_CHECKSUM],
                  bus_cell_status_name(BUS_CELL_NOT_READ), counts[BUS_CELL_NOT_READ]);
        if (with_values) {
            /* values[adresse] : la valeur lue, null si l'adresse n'a pas répondu, n'a pas
             * été lue, ou a répondu avec une somme fausse (rangée dans "doubtful"). */
            jb_printf(&b, ",\"values\":[");
            for (int a = 0; a < BUS_SCAN_ADDR_COUNT; a++) {
                const char *sep = a ? "," : "";
                if (collect_cell_status(r, s, a) == BUS_CELL_OK) jb_printf(&b, "%s%u", sep, sp->value[a]);
                else jb_printf(&b, "%snull", sep);
            }
            jb_printf(&b, "],\"doubtful\":[");
            bool first = true;
            for (int a = 0; a < BUS_SCAN_ADDR_COUNT; a++) {
                if (collect_cell_status(r, s, a) != BUS_CELL_BAD_CHECKSUM) continue;
                jb_printf(&b, "%s{\"addr\":%d,\"value\":%u}", first ? "" : ",", a, sp->value[a]);
                first = false;
            }
            jb_printf(&b, "]");
        }
        jb_printf(&b, "}");
    }
    jb_printf(&b, "]}");
    if (!b.ok) { free(b.buf); return NULL; }   /* jamais un JSON tronqué */
    return b.buf;
}

int collect_package_head(char *out, size_t cap, const char *board, const char *firmware)
{
    jbuf_t b = { .buf = out, .cap = cap, .n = 0, .ok = cap > 0 };
    jb_printf(&b, "{\"format\":\"%s\",\"format_version\":%d,\"board\":", COLLECT_FORMAT_NAME, COLLECT_FORMAT_VERSION);
    jb_string(&b, board);
    jb_printf(&b, ",\"firmware\":");
    jb_string(&b, firmware);
    jb_printf(&b, ",\"collections\":[");
    return b.ok ? (int)b.n : -1;
}

int collect_package_tail(char *out, size_t cap)
{
    jbuf_t b = { .buf = out, .cap = cap, .n = 0, .ok = cap > 0 };
    jb_printf(&b, "]}");
    return b.ok ? (int)b.n : -1;
}
