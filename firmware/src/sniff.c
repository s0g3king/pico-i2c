/* sniff.c handles the sniff mode */
/* author: s0g3king */

#include "sniff.h"
#include "sniff.pio.h"
#include <hardware/gpio.h>
#include <hardware/pio.h>
#include <stdbool.h>
#include <stdio.h>

#define SNIFF_SDA 2
#define SNIFF_PIO pio0
#define SNIFF_SM 0

static uint offset;

void sniff_start(void) {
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
        printf("# edge SDA=%u SCL=%u\n", w & 1, (w >> 1) & 1);
    }
}

void sniff_stop(void) {
    pio_sm_set_enabled(SNIFF_PIO, SNIFF_SM, false);
    pio_sm_clear_fifos(SNIFF_PIO, SNIFF_SM);
    pio_remove_program(SNIFF_PIO, &sniff_program, offset);
}
