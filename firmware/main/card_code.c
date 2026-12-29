#include "card_code.h"

#include <stdio.h>
#include <string.h>

static const char ALPHABET[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

bool card_code_valid(const char *code)
{
    return code != NULL && strlen(code) == CARD_CODE_LEN && strspn(code, ALPHABET) == CARD_CODE_LEN;
}

bool card_name_build(const char *board, const uint8_t mac[6], char *out, size_t cap)
{
    if (out == NULL || cap == 0) return false;
    out[0] = '\0';
    if (board == NULL || board[0] == '\0') return false;
    const int n = snprintf(out, cap, "%s-%02X%02X", board, mac[4], mac[5]);
    if (n > 0 && n <= CARD_NAME_MAX && (size_t)n < cap) return true;
    out[0] = '\0';
    return false;
}
