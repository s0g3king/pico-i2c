/* bus.c bus io for sending receiving packets */
/* author: s0g3king */

#include "bus.h"
#include <hardware/gpio.h>
#include <hardware/i2c.h>
#include <pico/error.h>
#include <pico/types.h>
#include <stdbool.h>
#include <stdint.h>

#define BUS_SDA 2
#define BUS_SCL 3
#define BUS_BAUDRATE 100000
#define BUS_SCAN_TIMEOUT_US 10000
#define BUS_XFER_TIMEOUT_US 50000 // whole transfer; 255 bytes at 100 kHz take ~23 ms
#define BUS_I2C i2c1

// map an SDK result (byte count or PICO_ERROR_*) to a byte count or BUS_ERR_*
static int map_result(int res) {
    if (res >= 0)
        return res;
    if (res == PICO_ERROR_TIMEOUT)
        return BUS_ERR_TIMEOUT;
    return BUS_ERR_NACK; // PICO_ERROR_GENERIC: the SDK can't tell NACK from lost arbitration
}

void bus_init(void) {
    i2c_init(BUS_I2C, BUS_BAUDRATE);
    gpio_set_function(BUS_SDA, GPIO_FUNC_I2C); // GP2 -> I2C1 SDA
    gpio_set_function(BUS_SCL, GPIO_FUNC_I2C); // GP3 -> I2C1 SCL
    gpio_pull_up(BUS_SDA);
    gpio_pull_up(BUS_SCL);
}

void bus_deinit(void) { i2c_deinit(BUS_I2C); }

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

int bus_read(uint8_t *buf, uint8_t addr, uint8_t size) {
    int res = i2c_read_timeout_us(BUS_I2C, addr, buf, size, false, BUS_XFER_TIMEOUT_US);
    return map_result(res);
}

int bus_write(const uint8_t *buf, uint8_t addr, uint8_t size) {
    // on a data NACK the SDK returns how many bytes were ACKed = index of the NACKed one
    int res = i2c_write_timeout_us(BUS_I2C, addr, buf, size, false, BUS_XFER_TIMEOUT_US);
    return map_result(res);
}

int bus_xfer(const uint8_t *wbuf, uint8_t *rbuf, uint8_t addr, uint8_t wsize, uint8_t rsize,
             int *nack_at) {
    // nostop = true: keep the bus, so the read below starts with a repeated START
    int res = i2c_write_timeout_us(BUS_I2C, addr, wbuf, wsize, true, BUS_XFER_TIMEOUT_US);
    if (res != wsize) {
        // the hardware already sent a STOP when it aborted, but the SDK still
        // remembers nostop and would start the next transfer with a RESTART
        BUS_I2C->restart_on_next = false;
        if (res >= 0) {
            *nack_at = res;
            return BUS_ERR_NACK_DATA;
        }
        return map_result(res);
    }

    res = i2c_read_timeout_us(BUS_I2C, addr, rbuf, rsize, false, BUS_XFER_TIMEOUT_US);
    return map_result(res);
}
