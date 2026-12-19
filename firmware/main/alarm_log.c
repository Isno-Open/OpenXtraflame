#include "alarm_log.h"

static uint16_t last_index(const alarm_log_t *log)
{
    return (log->head == 0) ? (ALARM_HISTORY_SIZE - 1) : (uint16_t)(log->head - 1);
}

/* Duree ecoulee sur l'horloge monotone (elle ne recule pas ; le garde-fou ne
 * coute rien). */
static uint32_t elapsed(uint32_t since, uint32_t now)
{
    return now >= since ? now - since : 0;
}

static void push(alarm_log_t *log, uint8_t code, uint32_t start, uint32_t end)
{
    alarm_event_t *e = &log->buf[log->head];
    e->code = code;
    e->ts_start = start;
    e->ts_end = end;
    e->reserved[0] = e->reserved[1] = e->reserved[2] = 0;
    log->head = (uint16_t)((log->head + 1) % ALARM_HISTORY_SIZE);
    if (log->count < ALARM_HISTORY_SIZE) log->count++;
}

void alarm_log_restore(alarm_log_t *log)
{
    if (log->head >= ALARM_HISTORY_SIZE) log->head = 0;
    if (log->count > ALARM_HISTORY_SIZE) log->count = ALARM_HISTORY_SIZE;
    log->code = 0;
    log->open = false;
    log->since = 0;
    log->since_mono = 0;
    if (log->count > 0) {
        const alarm_event_t *last = &log->buf[last_index(log)];
        if (last->ts_end == 0 && last->code != 0) {
            /* Deja gardee : sa duree n'a plus a etre mesuree. */
            log->code = last->code;
            log->open = true;
            log->since = last->ts_start;
        }
    }
}

bool alarm_log_update(alarm_log_t *log, uint8_t code, uint32_t now, uint32_t mono)
{
    if (code == log->code) {
        /* Le meme code dure : il entre dans l'historique une fois le seuil
         * atteint, avec son vrai debut. */
        if (code != 0 && !log->open && elapsed(log->since_mono, mono) >= ALARM_BRIEF_S) {
            push(log, code, log->since, 0);
            log->open = true;
            return true;
        }
        return false;
    }

    /* Le code suivi finit (retour a 0, ou un autre code). */
    bool changed = false;
    if (log->code != 0) {
        if (log->open) {
            log->buf[last_index(log)].ts_end = now;
            changed = true;
        } else if (elapsed(log->since_mono, mono) >= ALARM_BRIEF_S) {
            /* Seuil atteint entre deux lectures : la ligne entre complete. */
            push(log, log->code, log->since, now);
            changed = true;
        }
        /* Sinon : alarme breve, oubliee. */
    }
    log->code = code;
    log->open = false;
    log->since = now;
    log->since_mono = mono;
    return changed;
}
