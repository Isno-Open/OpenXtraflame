/**
 * Mode lecture seule (read_only.h). Les règles seulement : l'appel est dans
 * micronova.c (mn_read_only, mn_do_transaction, mn_uart_send).
 */
#include "read_only.h"
#include "bus_scan.h"

read_only_mode_t read_only_mode_missing(bool provisioned)
{
    return provisioned ? READ_ONLY_OFF : READ_ONLY_AUTO;
}

read_only_mode_t read_only_mode_load(read_only_stored_t stored, uint8_t value, bool provisioned)
{
    if (stored == READ_ONLY_STORED_MISSING) return read_only_mode_missing(provisioned);
    if (stored == READ_ONLY_STORED_OK && value < READ_ONLY_MODE_COUNT) return (read_only_mode_t)value;
    return READ_ONLY_ON;
}

bool read_only_effective(uint8_t mode, bool type_selectable, bool type_chosen)
{
    switch (mode) {
    case READ_ONLY_OFF:  return false;
    case READ_ONLY_AUTO: return type_selectable && !type_chosen;
    default:             return true;   /* READ_ONLY_ON, ou réglage inconnu */
    }
}

bool read_only_frame_allowed(const uint8_t *tx, size_t len)
{
    if (tx == NULL || len != 2) return false;
    return tx[0] == MN_LOC_RAM_READ || tx[0] == MN_LOC_EEPROM_READ || tx[0] == MN_LOC_EEPROM_BANK1_READ;
}
