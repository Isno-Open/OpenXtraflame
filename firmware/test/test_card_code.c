#include "card_code.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    assert(card_code_valid("K7M2PQ9XWZ34"));
    static const char *const BAD[] = { "", "K7M2PQ9XWZ3", "K7M2PQ9XWZ345", "K7M2PQ9XWZ3O", "k7m2pq9xwz34", "K7M2 PQ9XWZ3" };
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++) assert(!card_code_valid(BAD[i]));
    assert(!card_code_valid(NULL));

    const uint8_t mac[6] = { 0x24, 0x0A, 0xC4, 0x12, 0x59, 0xE1 };
    char out[CARD_NAME_BUF];
    assert(card_name_build("ISNO-Link", mac, out, sizeof out) && strcmp(out, "ISNO-Link-59E1") == 0);
    assert(!card_name_build("", mac, out, sizeof out) && out[0] == '\0');
    assert(!card_name_build("Un-nom-de-carte-trop-long", mac, out, sizeof out) && out[0] == '\0');
    assert(!card_name_build("ISNO-Link", mac, out, 10) && out[0] == '\0');
    puts("card_code : ok");
    return 0;
}
