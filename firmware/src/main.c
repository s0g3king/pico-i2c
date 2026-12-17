/* main.c entry point for pico firmware */
/* author: s0g3king */

#include "pico/stdlib.h"
#include <stdio.h>

int main(void) {
    stdio_init_all(); // start USB stdio (TinyUSB runs in background)

    gpio_init(25);              // give GP25 to the SIO block (software control)
    gpio_set_dir(25, GPIO_OUT); // make it an output

    int n = 0;
    while (true) {
        gpio_put(25, n % 2);
        printf("hello %d\n", n++);
        sleep_ms(500);
    }
}
