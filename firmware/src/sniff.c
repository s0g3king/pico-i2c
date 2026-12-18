/* sniff.c handles the sniff mode */
/* author: s0g3king */

#include "sniff.h"
#include "sniff.pio.h"
#include <hardware/dma.h>
#include <hardware/gpio.h>
#include <hardware/pio.h>
#include <hardware/timer.h>
#include <pico/stdio.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <tusb.h>

#define SNIFF_SDA 2
#define SNIFF_PIO pio0
#define SNIFF_SM 0

static bool active;      // sniff mode is running
static uint offset;      // pio program offset
static int8_t prev = -1; // previous state of SDA SCL
static bool in_txn = false;
static int nbits;
static uint8_t byte;
static int nbytes;       // bytes in the current frame

// DMA copies the PIO FIFO in here, so USB interrupts can't lose edges
// 2^15 bytes is the largest DMA ring: 8192 edges, ~37 ms at 100 kHz
#define EDGE_BITS 15
#define EDGE_WORDS ((1u << EDGE_BITS) / 4)
#define EDGE_MASK (EDGE_WORDS - 1)
static uint32_t edges[EDGE_WORDS] __attribute__((aligned(1u << EDGE_BITS))); // DMA ring must be aligned
#define DMA_COUNT 0x0FFFFFFFu // top 4 bits are a mode field on the RP2350
static int dma_ch;
static uint32_t dma_base; // words from earlier DMA runs
static uint32_t consumed; // words read by the decoder

// current capture line, a 1024 byte read needs ~4120 chars
static char line[8192];
static int line_len;

// finished lines wait here until USB has room
#define RING_SIZE 65536 // power of 2
#define RING_MASK (RING_SIZE - 1)
static char ring[RING_SIZE];
static uint32_t head;  // write position, only counts up
static uint32_t tail;  // read position, only counts up
static bool dropped;   // a line didn't fit, send @ !DROP

// append to line like printf, a piece that doesn't fit is left out
#define LINE_RESERVE 8 // room for " P\r\n"
static void line_add(const char *fmt, ...) {
    int room = (int)sizeof(line) - LINE_RESERVE - line_len;
    if (room <= 0)
        return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line + line_len, room, fmt, ap);
    va_end(ap);
    if (n > 0 && n < room)
        line_len += n;
}

static uint32_t ring_free(void) { return RING_SIZE - (head - tail); }

// copy a line into the ring, or drop it if it doesn't fit
static void ring_put(const char *s, int len) {
    static const char drop[] = "@ !DROP\r\n";
    if (dropped) {
        if (ring_free() < sizeof(drop) - 1 + (uint32_t)len)
            return;
        for (int i = 0; i < (int)sizeof(drop) - 1; i++)
            ring[head++ & RING_MASK] = drop[i];
        dropped = false;
    }
    if (ring_free() < (uint32_t)len) {
        dropped = true;
        return;
    }
    for (int i = 0; i < len; i++)
        ring[head++ & RING_MASK] = s[i];
}

// send what USB takes right now, never blocks
static void ring_drain(void) {
    uint32_t used = head - tail;
    if (!used)
        return;
    uint32_t n = tud_cdc_write_available();         // free space in the USB buffer
    uint32_t to_end = RING_SIZE - (tail & RING_MASK); // bytes until the ring wraps
    if (n > used)
        n = used;
    if (n > to_end)
        n = to_end;
    if (!n)
        return;
    // raw write, lines already end in \r\n
    stdio_put_string(&ring[tail & RING_MASK], n, false, false);
    tail += n;
}

void sniff_start(void) {
    prev = -1;
    in_txn = false;
    byte = 0;
    nbits = 0;
    line_len = 0;
    head = tail = 0;
    dropped = false;
    nbytes = 0;
    dma_base = 0;
    consumed = 0;

    gpio_init(SNIFF_SDA); // init pins
    gpio_init(SNIFF_SDA + 1);
    gpio_disable_pulls(SNIFF_SDA); // no pulls, a sniffer must not load the bus
    gpio_disable_pulls(SNIFF_SDA + 1);

    offset = pio_add_program(SNIFF_PIO, &sniff_program);

    pio_sm_config c = sniff_program_get_default_config(offset);
    sm_config_set_in_pins(&c, SNIFF_SDA); // starts at GP2
    sm_config_set_in_shift(&c, false, false, 32); // shift left, no autopush
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);

    pio_sm_init(SNIFF_PIO, SNIFF_SM, offset, &c);
    pio_sm_exec(SNIFF_PIO, SNIFF_SM, pio_encode_mov_not(pio_y, pio_null)); // set y = ~0

    // DMA: FIFO -> edges[], started before the PIO
    dma_ch = dma_claim_unused_channel(true);
    dma_channel_config d = dma_channel_get_default_config(dma_ch);
    channel_config_set_transfer_data_size(&d, DMA_SIZE_32);
    channel_config_set_read_increment(&d, false); // always the FIFO register
    channel_config_set_write_increment(&d, true);
    channel_config_set_dreq(&d, pio_get_dreq(SNIFF_PIO, SNIFF_SM, false)); // only when RX has data
    channel_config_set_ring(&d, true, EDGE_BITS); // wrap the write address
    dma_channel_configure(dma_ch, &d, edges, &SNIFF_PIO->rxf[SNIFF_SM], DMA_COUNT, true);

    pio_sm_set_enabled(SNIFF_PIO, SNIFF_SM, true);
    active = true;
}

// total words the DMA has written
static uint32_t dma_produced(void) {
    if (!dma_channel_is_busy(dma_ch)) { // count ran out, restart
        dma_base += DMA_COUNT;
        dma_channel_set_trans_count(dma_ch, DMA_COUNT, true);
    }
    return dma_base + (DMA_COUNT - dma_channel_hw_addr(dma_ch)->transfer_count);
}

void sniff_poll(void) {
    if (!active)
        return;
    uint32_t produced = dma_produced();
    if (produced - consumed > EDGE_WORDS) {
        // decoder fell behind, oldest edges are overwritten
        char msg[32];
        int n = snprintf(msg, sizeof(msg), "@ !OVF %lu\r\n",
                         (unsigned long)(produced - consumed - EDGE_WORDS));
        ring_put(msg, n);
        consumed = produced - EDGE_WORDS;
        in_txn = false;
        prev = -1;
    }
    while (consumed != produced) {
        uint32_t w = edges[consumed++ & EDGE_MASK];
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
                nbytes = 0;
                line_add("@ %llu S", time_us_64());
            }
            in_txn = true;
            nbits = 0;
            byte = 0;
        } else if (pscl && scl && !psda && sda) {
            // STOP
            if (in_txn && nbytes) { // no bytes: glitch, not a transfer
                line_len += snprintf(line + line_len, LINE_RESERVE, " P\r\n");
                ring_put(line, line_len);
            }
            in_txn = false;
        } else if (!pscl && scl && in_txn) {
            // SCL rising: bits 1-8 -> shift into byte, 9th -> ACK/NACK, output " %02x+" or "-"
            if (nbits < 8) {
                byte = (byte << 1) | sda;
                ++nbits;
            } else {
                line_add(" %02x%c", byte, sda ? '-' : '+'); // ACK / NACK
                nbytes++;
                nbits = 0;
                byte = 0;
            }
        }
    }
    ring_drain();
}

void sniff_stop(void) {
    active = false;
    pio_sm_set_enabled(SNIFF_PIO, SNIFF_SM, false);
    dma_channel_abort(dma_ch);
    dma_channel_unclaim(dma_ch);
    pio_sm_clear_fifos(SNIFF_PIO, SNIFF_SM);
    pio_remove_program(SNIFF_PIO, &sniff_program, offset);
}
