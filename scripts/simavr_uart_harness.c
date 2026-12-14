/*
 * Minimal simavr harness for xcmd runtime verification.
 *
 * simavr's stock `simavr` binary does not expose a UART pty; this harness uses
 * libsimavr + uart_pty to create one, then runs the firmware. The verification
 * script connects to the printed /dev/pts/N and drives the xcmd REPL.
 *
 * Build (Debian/Ubuntu):
 *   sudo apt-get install libsimavr-dev libsimavrparts1
 *   gcc -I/usr/include/simavr -I/usr/include/simavr/parts \
 *       scripts/simavr_uart_harness.c -o build/verify/simavr_uart_harness \
 *       -lsimavrparts -lsimavr -lpthread -lutil -lelf -lm
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sim_avr.h"
#include "sim_elf.h"
#include "uart_pty.h"

static void usage(const char *prog)
{
    fprintf(stderr, "usage: %s firmware.elf [mcu] [freq_hz]\n", prog);
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 4) {
        usage(argv[0]);
        return 2;
    }

    elf_firmware_t fw;
    memset(&fw, 0, sizeof(fw));
    if (elf_read_firmware(argv[1], &fw) != 0) {
        fprintf(stderr, "failed to read firmware: %s\n", argv[1]);
        return 1;
    }

    const char *mcu = (argc >= 3) ? argv[2]
                                  : (fw.mmcu[0] ? fw.mmcu : "atmega328p");
    uint32_t freq = (argc >= 4) ? (uint32_t)strtoul(argv[3], NULL, 0)
                                : (fw.frequency ? fw.frequency : 16000000u);

    avr_t *avr = avr_make_mcu_by_name(mcu);
    if (!avr) {
        fprintf(stderr, "unknown MCU: %s\n", mcu);
        return 1;
    }

    avr_init(avr);
    fw.frequency = freq;
    avr_load_firmware(avr, &fw);

    uart_pty_t pty;
    uart_pty_init(avr, &pty);
    uart_pty_connect(&pty, '0');
    fflush(stdout);

    for (;;) {
        int state = avr_run(avr);
        if (state == cpu_Done || state == cpu_Crashed) {
            break;
        }
    }
    return 0;
}
