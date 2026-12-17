/* bus.h bus io for sending receiving packets */
/* author: s0g3king */

#pragma once

#include <pico/types.h>
#include <stdint.h>

// negative return values of the bus_* transfer functions
enum {
    BUS_ERR_NACK = -1,    // address not ACKed: no device, busy, or lost arbitration
    BUS_ERR_TIMEOUT = -2, // bus stuck, or device stretched the clock too long
};

// set up the i2c1 on GP2/GP3 at 100kHz
void bus_init(void);

// fills found[], returns how many
int bus_scan(uint8_t *found, int max);

// reads data of specified size from address, returns count or BUS_ERR_*
int bus_read(uint8_t *buf, uint8_t addr, uint8_t size);
