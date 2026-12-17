/* main.c entry point for pico firmware */
/* author: s0g3king */

#include "bus.h"
#include "cmd.h"
#include "sniff.h"

#include <pico/error.h>
#include <pico/stdio.h>
#include <stdbool.h>
#include <stdio.h>

int main(void) {
    stdio_init_all(); // start USB stdio (TinyUSB runs in background)
    bus_init();

    int c;
    char line[LINE_SIZE + 1];
    int len = 0;
    bool ready = 0;
    bool overflow = 0;

    while (true) {
        sniff_poll();
        // get user input
        c = getchar_timeout_us(0);
        if (c == PICO_ERROR_TIMEOUT)
            continue;
        if (c == '\n' || c == '\r') {
            // line was too long
            if (overflow) {
                printf("ERR line too long\n");
                len = 0;
                overflow = 0;
            }
            line[len] = 0;
            if (len)
                ready = 1;
        } else if (len < LINE_SIZE) {
            line[len] = c;
            ++len;
        } else {
            overflow = 1;
        }

        // input ready, process it
        if (ready) {
            printf("# cmd: %s\n", line);
            cmd_handle(line);
            len = 0;
            ready = 0;
        }
    }
}
