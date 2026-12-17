/* cmd.c command parsing and dispatch for the host protocol (docs/PROTOCOL.md) */
/* author: s0g3king */

#include "cmd.h"
#include "bus.h"
#include "sniff.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ARGS (LINE_SIZE / 2 + 1)

static bool master = true; // master or sniff mode

static void cmd_mode(int argc, char **argv) {
    printf("# cmd: parsed mode\n");
    if (argc == 1) {
        printf("OK %s\n", master ? "master" : "sniff");
        return;
    } else if (argc == 2) {
        if (!strcmp(argv[1], "master")) {
            if (!master) {
                sniff_stop();
                bus_init();
            }

            master = true;
        } else if (!strcmp(argv[1], "sniff")) {
            if (master) {
                bus_deinit();
                sniff_start();
            }
            master = false;
        } else {
            printf("ERR syntax mode must be master or sniff\n");
            return;
        }
    } else {
        printf("ERR syntax mode takes one argument master or sniff\n");
        return;
    }
    printf("OK %s\n", master ? "master" : "sniff");
    return;
}

// prints ERR and returns false if the bus commands are not allowed right now
static bool require_master(void) {
    if (!master) {
        printf("ERR mode sniff\n");
        return false;
    }
    return true;
}

// parse a hex byte of 1-2 digits, no 0x prefix ("5", "50", "ab").
// returns true and sets *out on success; false (and *out untouched) otherwise.
static bool parse_hex_byte(const char *s, uint8_t *out) {
    size_t n = strlen(s);
    if (n < 1 || n > 2)
        return false;
    for (size_t i = 0; i < n; i++)
        if (!isxdigit((unsigned char)s[i]))
            return false;
    *out = (uint8_t)strtoul(s, NULL, 16); // can't exceed 0xff: max 2 hex digits
    return true;
}

// print the ERR line for a negative bus_* result (docs/PROTOCOL.md, Errors)
static void print_bus_err(int res) {
    switch (res) {
    case BUS_ERR_NACK:
        printf("ERR nack addr\n");
        break;
    case BUS_ERR_TIMEOUT:
        printf("ERR timeout\n");
        break;
    default:
        printf("ERR bus %d\n", res); // unknown code: still exactly one ERR line
        break;
    }
}

static void cmd_scan(int argc, char **argv) {
    printf("# cmd: parsed scan\n");
    if (!require_master())
        return;
    if (argc != 1) {
        printf("ERR syntax scan does not take arguments\n");
        return;
    }

    uint8_t found[112];
    int num = bus_scan(found, sizeof(found));

    printf("OK");

    for (int i = 0; i < num; ++i) {
        printf(" %02x", found[i]);
    }
    printf("\n");
}

static void cmd_read(int argc, char **argv) {
    printf("# cmd: parsed read\n");
    if (!require_master())
        return;
    if (argc != 3) {
        printf("ERR syntax read needs <addr> <size>\n");
        return;
    }

    uint8_t addr;
    uint8_t size;
    if (!parse_hex_byte(argv[1], &addr) || !parse_hex_byte(argv[2], &size)) {
        printf("ERR syntax addr and size must be single hex bytes\n");
        return;
    }

    if (addr < 0x08 || addr > 0x77) {
        printf("ERR syntax addr out of range\n");
        return;
    }

    if (size < 1) {
        printf("ERR syntax size must be > 0\n");
        return;
    }

    uint8_t buf[255];
    int res = bus_read(buf, addr, size);

    if (res < 0) {
        print_bus_err(res);
        return;
    }

    printf("OK");

    for (uint8_t i = 0; i < res; ++i) {
        printf(" %02x", buf[i]);
    }
    printf("\n");
}

static void cmd_write(int argc, char **argv) {
    printf("# cmd: parsed write\n");
    if (!require_master())
        return;
    if (argc < 3) {
        printf("ERR syntax write needs <addr> <byte> [<byte> ...]\n");
        return;
    }

    uint8_t addr;
    if (!parse_hex_byte(argv[1], &addr)) {
        printf("ERR syntax addr must be a single hex byte\n");
        return;
    }

    if (addr < 0x08 || addr > 0x77) {
        printf("ERR syntax addr out of range\n");
        return;
    }

    // argv[2] .. argv[argc - 1] are the data bytes
    uint8_t data[MAX_ARGS];
    uint8_t size = argc - 2;
    for (uint8_t i = 0; i < size; ++i) {
        if (!parse_hex_byte(argv[2 + i], &data[i])) {
            printf("ERR syntax data byte %u is not a single hex byte\n", i);
            return;
        }
    }

    int res = bus_write(data, addr, size);

    if (res < 0) {
        print_bus_err(res);
        return;
    }

    if (res < size) {
        printf("ERR nack data %d\n", res);
        return;
    }

    printf("OK\n");
}

static void cmd_xfer(int argc, char **argv) {
    printf("# cmd: parsed xfer\n");
    if (!require_master())
        return;
    if (argc < 4) {
        printf("ERR syntax xfer needs <addr> <byte> [<byte> ...] <size>\n");
        return;
    }

    uint8_t addr;
    uint8_t rsize;
    if (!parse_hex_byte(argv[1], &addr) || !parse_hex_byte(argv[argc - 1], &rsize)) {
        printf("ERR syntax addr and size must be single hex bytes\n");
        return;
    }

    if (addr < 0x08 || addr > 0x77) {
        printf("ERR syntax addr out of range\n");
        return;
    }

    if (rsize < 1) {
        printf("ERR syntax size must be > 0\n");
        return;
    }

    // argv[2] .. argv[argc - 2] are the bytes to write, the last word is the size
    uint8_t wbuf[MAX_ARGS];
    uint8_t wsize = argc - 3;
    for (uint8_t i = 0; i < wsize; ++i) {
        if (!parse_hex_byte(argv[2 + i], &wbuf[i])) {
            printf("ERR syntax data byte %u is not a single hex byte\n", i);
            return;
        }
    }

    uint8_t rbuf[255];
    int nack_at = 0;
    int res = bus_xfer(wbuf, rbuf, addr, wsize, rsize, &nack_at);

    if (res == BUS_ERR_NACK_DATA) {
        printf("ERR nack data %d\n", nack_at);
        return;
    }

    if (res < 0) {
        print_bus_err(res);
        return;
    }

    printf("OK");

    for (uint8_t i = 0; i < res; ++i) {
        printf(" %02x", rbuf[i]);
    }
    printf("\n");
}

void cmd_handle(char *line) {
    char *argv[MAX_ARGS];
    int argc = 0;
    char *save;
    for (char *w = strtok_r(line, " ", &save); w && argc < MAX_ARGS; w = strtok_r(NULL, " ", &save))
        argv[argc++] = w;

    if (argc == 0)
        return;

    if (strcmp(argv[0], "scan") == 0) {
        cmd_scan(argc, argv);
    } else if (strcmp(argv[0], "read") == 0) {
        cmd_read(argc, argv);
    } else if (strcmp(argv[0], "write") == 0) {
        cmd_write(argc, argv);
    } else if (strcmp(argv[0], "xfer") == 0) {
        cmd_xfer(argc, argv);
    } else if (strcmp(argv[0], "mode") == 0) {
        cmd_mode(argc, argv);
    } else {
        printf("ERR syntax unknown command\n");
    }
}
