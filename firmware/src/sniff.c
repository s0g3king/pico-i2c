/* sniff.c handles the sniff mode */
/* author: s0g3king */

#include "sniff.h"
#include "sniff.pio.h"
#include <hardware/gpio.h>
#include <hardware/pio.h>
#include <hardware/timer.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define SNIFF_SDA 2
#define SNIFF_PIO pio0
#define SNIFF_SM 0

static uint offset;      // pio program offset
static int8_t prev = -1; // previous state of SDA SCL
static bool in_txn = false;
static int nbits;
static uint8_t byte;

// one capture line is built here and printed in one go at STOP: no USB output
// during a transfer, which would take longer than the 8 entry FIFO lasts
static char line[1024]; // a 128 byte read is ~540 chars
static int line_len;

// append to line like printf, stops at the end of the buffer instead of overflowing
static void line_add(const char *fmt, ...) {
    if (line_len >= (int)sizeof(line) - 1)
        return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line + line_len, sizeof(line) - line_len, fmt, ap);
    va_end(ap);
    if (n > 0)
        line_len += n;
    if (line_len > (int)sizeof(line) - 1)
        line_len = sizeof(line) - 1; // truncated: vsnprintf returns the untruncated length
}

void sniff_start(void) {
    prev = -1;
    in_txn = false;
    byte = 0;
    nbits = 0;
    line_len = 0;

    gpio_init(SNIFF_SDA); // init pins
    gpio_init(SNIFF_SDA + 1);
    gpio_disable_pulls(SNIFF_SDA); // disable pins: a sniffer must not load the bus
    gpio_disable_pulls(SNIFF_SDA + 1);

    offset = pio_add_program(SNIFF_PIO, &sniff_program);

    pio_sm_config c = sniff_program_get_default_config(offset);
    sm_config_set_in_pins(&c, SNIFF_SDA); // starts at GP2
    sm_config_set_in_shift(&c, false, false,
                           32); // shift left, no autopush (the program pushes itself)
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);

    pio_sm_init(SNIFF_PIO, SNIFF_SM, offset, &c);
    pio_sm_exec(SNIFF_PIO, SNIFF_SM, pio_encode_mov_not(pio_y, pio_null)); // set y = ~0
    pio_sm_set_enabled(SNIFF_PIO, SNIFF_SM, true);
}

void sniff_poll(void) {
    while (!pio_sm_is_rx_fifo_empty(SNIFF_PIO, SNIFF_SM)) {
        uint w = pio_sm_get(SNIFF_PIO, SNIFF_SM);
        int cur = w & 0x3; // save only 2 bits
        if (prev < 0) {
            prev = cur;
            continue;
        }
        int sda = cur & 1, scl = (cur >> 1) & 1;
        int psda = prev & 1, pscl = (prev >> 1) & 1;
        prev = cur;

        if (pscl && scl && psda && !sda) {
            // START or Sr
            if (in_txn) {
                line_add(" Sr");
            } else {
                line_len = 0;
                line_add("@ %llu S", time_us_64());
            }
            in_txn = true;
            nbits = 0;
            byte = 0;
        } else if (pscl && scl && !psda && sda) {
            // STOP
            if (in_txn) {
                line_add(" P");
                printf("%s\n", line); // the only USB output: after the transfer
            }
            in_txn = false;
        } else if (!pscl && scl && in_txn) {
            // SCL rising: bits 1-8 -> shift into byte, 9th -> ACK/NACK, output " %02x+" or "-"
            if (nbits < 8) {
                byte = (byte << 1) | sda;
                ++nbits;
            } else {
                line_add(" %02x%c", byte, sda ? '-' : '+'); // ACK / NACK
                nbits = 0;
                byte = 0;
            }
        }
    }
}

void sniff_stop(void) {
    pio_sm_set_enabled(SNIFF_PIO, SNIFF_SM, false);
    pio_sm_clear_fifos(SNIFF_PIO, SNIFF_SM);
    pio_remove_program(SNIFF_PIO, &sniff_program, offset);
}
