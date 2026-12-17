/* bus.h bus io for sending receiving packets */
/* author: s0g3king */

#pragma once

#include <pico/types.h>
#include <stdint.h>

// negative return values of the bus_* transfer functions
enum {
    BUS_ERR_NACK = -1,      // address not ACKed: no device, busy, or lost arbitration
    BUS_ERR_TIMEOUT = -2,   // bus stuck, or device stretched the clock too long
    BUS_ERR_NACK_DATA = -3, // address ACKed, but a data byte was NACKed (bus_xfer)
};

// set up the i2c1 on GP2/GP3 at 100kHz
void bus_init(void);

// for switching between modes
void bus_deinit(void);

// fills found[], returns how many
int bus_scan(uint8_t *found, int max);

// reads data of specified size from address, returns count or BUS_ERR_*
int bus_read(uint8_t *buf, uint8_t addr, uint8_t size);

// writes size bytes to address, returns count or BUS_ERR_*
// a count < size means byte <count> was NACKed (0 indexed)
int bus_write(const uint8_t *buf, uint8_t addr, uint8_t size);

// writes wsize bytes, repeated START, reads rsize bytes into rbuf
// returns read count or BUS_ERR_*; on BUS_ERR_NACK_DATA *nack_at = NACKed byte (0 indexed)
int bus_xfer(const uint8_t *wbuf, uint8_t *rbuf, uint8_t addr, uint8_t wsize, uint8_t rsize,
             int *nack_at);
