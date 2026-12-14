/*
 * Arduino port using the two-callback API.
 *
 * Run `python3 init.py` first: it copies the core C sources and headers into
 * this sketch directory. Then open this file in the Arduino IDE.
 */
#define XCMD_CONFG_FILE "xcmd_confg.h"
#include <Arduino.h>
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
    return Serial.write(ch) == 1 ? 1 : -1;
}

void setup() {
    Serial.begin(115200);
    if (xcmd_session_init_simple(&session, cmd_get_char, cmd_put_char,
                                 xcmd_term_get_ansi_ops()) != 0) {
        Serial.println("xcmd init failed");
        return;
    }
    xcmd_session_exec(&session, "logo");
}

void loop() {
    xcmd_session_task(&session);
}
