# pico-i2c

Turn a Raspberry Pi Pico (RP2040) into a USB I2C tool:

- **master mode**: scan the bus, read, write, and write-then-read (`xfer`) from the host
- **sniff mode**: passively capture all bus traffic, decoded into START / bytes / ACK / STOP

The Pico shows up as a USB serial port and speaks a simple line-based text
protocol, so you can drive it from a terminal or a script.

## Wiring

| Pico pin        | Bus |
|-----------------|-----|
| GP2 (pin 4)     | SDA |
| GP3 (pin 5)     | SCL |
| GND (pin 3 / 8) | GND |

The bus runs at 100 kHz in master mode. In sniff mode both pins are plain
inputs without pull-ups, so the Pico never drives or loads the bus.

> Always connect GND. Check that the bus uses 3.3 V logic: the RP2040 pins are
> not 5 V tolerant.

## Build and flash

Needs the [Pico SDK](https://github.com/raspberrypi/pico-sdk) (`PICO_SDK_PATH` set),
`arm-none-eabi-gcc` and CMake.

```sh
cmake -S firmware -B build -DPICO_BOARD=pico
cmake --build build
picotool load -f -x build/pico_i2c.uf2   # or copy the .uf2 to the RPI-RP2 drive in BOOTSEL mode
```

## Usage

```sh
python -m serial.tools.miniterm /dev/ttyACM0 --echo
```

```
> scan
OK 50
> read 50 04
OK de ad be ef
> mode sniff
OK sniff
@ 7176932 S a0+ 00+ 10+ Sr a1+ de+ ad+ be+ ef- P
```

Addresses are 7-bit hex, data and sizes are hex without `0x`.
The full command and reply format is in [docs/PROTOCOL.md](docs/PROTOCOL.md).

## Repository layout

```
firmware/        Pico firmware (C, Pico SDK)
  src/main.c       USB line input loop
  src/cmd.c        command parser
  src/bus.c        I2C master (hardware I2C1)
  src/sniff.c      sniff mode: PIO capture + decoder
  src/sniff.pio    PIO program: pushes SDA/SCL on every change
docs/PROTOCOL.md serial protocol
```

## Status

Work in progress. Master mode `write` / `xfer` are not tested on hardware yet,
and very long reads in sniff mode can get cut off.

## License

MIT, see [LICENSE](LICENSE).
