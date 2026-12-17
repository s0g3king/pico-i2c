/* bus.c bus io for sending receiving packets */
/* author: s0g3king */

#include "bus.h"
#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <pico/types.h>
#include <stdbool.h>
#include <stdint.h>

#define BUS_SDA 2
#define BUS_SCL 3
#define BUS_BAUDRATE 100000
#define BUS_SCAN_TIMEOUT_US 10000
#define BUS_I2C i2c1

void bus_init(void) {
    i2c_init(BUS_I2C, BUS_BAUDRATE);
    gpio_set_function(BUS_SDA, GPIO_FUNC_I2C); // GP4 -> I2C0 SDA
    gpio_set_function(BUS_SCL, GPIO_FUNC_I2C); // GP5 -> I2C0 SCL
    gpio_pull_up(BUS_SDA);
    gpio_pull_up(BUS_SCL);
}

int bus_scan(uint8_t *found, int max) {
    int count = 0;
    uint8_t dummy;
    int res;

    if (max <= 0)
        return 0;

    for (uint8_t i = 0x08; i < 0x78; ++i) {
        res = i2c_read_timeout_us(BUS_I2C, i, &dummy, 1, false, BUS_SCAN_TIMEOUT_US);
        if (res == 1) {
            found[count++] = i;
            if (count >= max) {
                return count;
            }
        }
    }

    return count;
}
