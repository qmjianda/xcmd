/*
 * @Author: your name
 * @Date: 2021-09-22 22:54:42
 * @Description: Arduino port using the two-callback API
 */
#include <Arduino.h>

/* xcmd_confg.h is auto-detected by GCC (__has_include). For older
 * toolchains, add -DXCMD_CONFG_FILE='"xcmd_confg.h"' globally. */
#include "xcmd.h"

static xcmd_session_t session;

int cmd_get_char(uint8_t *ch)
{
    if (Serial.available())
    {
        *ch = Serial.read();
        return 1;
    }
    else
    {
        return 0;
    }
}

int cmd_put_char(uint8_t ch)
{
    Serial.write(ch);
    return 1;
}

void setup() {
    Serial.begin(115200);
    xcmd_session_init_simple(&session, cmd_get_char, cmd_put_char,
                             xcmd_term_get_ansi_ops());
}

void loop() {
    xcmd_session_task(&session);
}
