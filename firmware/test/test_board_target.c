/* Lit TARGET_NAME et OTA_ASSET_NAME tels que le firmware les compile, depuis un
 * board_pins.h engendré par tools/gen_board.py (voir ota_target.sh). Les deux
 * doivent être des chaînes C valides : c'est ce que web_ui.c envoie à la page. */
#include <stdio.h>
#include "board_pins.h"

int main(void)
{
    printf("%s %s\n", TARGET_NAME, OTA_ASSET_NAME);
    return 0;
}
