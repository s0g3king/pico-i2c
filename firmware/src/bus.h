/* bus.h bus io for sending receiving packets */
/* author: s0g3king */

#pragma once

#include <pico/types.h>

// set up the i2c0 on GP4/GP5 at 100kHz
void bus_init(void);

// fills found[], returns how many
int bus_scan(uint8_t *found, int max);
