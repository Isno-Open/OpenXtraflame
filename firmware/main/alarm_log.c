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

/* L'heure qu'il etait a l'instant monotone `then`, vue depuis maintenant
 * (heure now valide, instant mono) : now moins le temps ecoule depuis. */
static uint32_t epoch_at(uint32_t now, uint32_t mono, uint32_t then)
{
    const uint32_t ago = elapsed(then, mono);
    return now > ago ? now - ago : 0;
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
    log->close_due = false;
    log->close_mono = 0;
    log->done_code = 0;
    log->done_since = 0;
    log->done_start_mono = 0;
    log->done_end_mono = 0;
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

/* L'heure vient d'etre valide : ce qui attendait entre, ses heures deduites
 * du temps monotone. D'abord la fin de la ligne ouverte (c'est la derniere),
 * puis l'alarme finie, plus recente. */
static bool flush_pending(alarm_log_t *log, uint32_t now, uint32_t mono)
{
    bool changed = false;
    if (log->close_due) {
        log->buf[last_index(log)].ts_end = epoch_at(now, mono, log->close_mono);
        log->close_due = false;
        changed = true;
    }
    if (log->done_code != 0) {
        const uint32_t start = log->done_since ? log->done_since : epoch_at(now, mono, log->done_start_mono);
        push(log, log->done_code, start, epoch_at(now, mono, log->done_end_mono));
        log->done_code = 0;
        changed = true;
    }
    return changed;
}

bool alarm_log_update(alarm_log_t *log, uint8_t code, uint32_t now, uint32_t mono)
{
    bool changed = (now != 0) && flush_pending(log, now, mono);

    if (code == log->code) {
        /* Le meme code dure : il entre dans l'historique une fois le seuil
         * atteint (et l'heure valide), avec son vrai debut. */
        if (code != 0 && !log->open && now != 0 && elapsed(log->since_mono, mono) >= ALARM_BRIEF_S) {
            push(log, code, log->since ? log->since : epoch_at(now, mono, log->since_mono), 0);
            log->open = true;
            changed = true;
        }
        return changed;
    }

    /* Le code suivi finit (retour a 0, ou un autre code). */
    if (log->code != 0) {
        if (log->open) {
            if (now != 0) {
                log->buf[last_index(log)].ts_end = now;
                changed = true;
            } else {
                /* Ligne d'avant un redemarrage, finie avant la synchro. */
                log->close_due = true;
                log->close_mono = mono;
            }
        } else if (elapsed(log->since_mono, mono) >= ALARM_BRIEF_S) {
            if (now != 0) {
                /* Seuil atteint entre deux lectures : la ligne entre complete. */
                push(log, log->code, log->since ? log->since : epoch_at(now, mono, log->since_mono), now);
                changed = true;
            } else {
                /* Assez longue, finie avant la synchro : gardee pour la
                 * synchro (une seule en attente : la plus recente). */
                log->done_code = log->code;
                log->done_since = log->since;
                log->done_start_mono = log->since_mono;
                log->done_end_mono = mono;
            }
        }
        /* Sinon : alarme breve, oubliee. */
    }
    log->code = code;
    log->open = false;
    log->since = now;
    log->since_mono = mono;
    return changed;
}
