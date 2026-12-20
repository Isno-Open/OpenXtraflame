#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "alarm_log.h"   /* alarm_event_t, ALARM_HISTORY_SIZE, la regle des alarmes breves */

void alarm_history_init(void);
void alarm_history_on_code_change(uint8_t new_code, uint32_t now_epoch);
char *alarm_history_dump_json(void);
uint16_t alarm_history_count(void);
