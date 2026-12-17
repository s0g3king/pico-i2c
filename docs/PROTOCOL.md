# pico-i2c protocol

The host talks to the Pico firmware over USB serial (`/dev/ttyACM0`) with one
text command per line.

## Conventions

| What                  | Format                                       | Example             |
|-----------------------|----------------------------------------------|---------------------|
| Addresses             | 7-bit, hex, no `0x` prefix, range `08`–`77`  | `50`                |
| Data bytes            | hex, no `0x` prefix, one byte per word       | `00 10 ab`          |
| Sizes / counts        | hex, like data bytes                         | `04` = 4, `10` = 16 |

## Replies

Every reply line starts with one of:

| Prefix | Meaning                                            |
|--------|----------------------------------------------------|
| `OK`   | the command worked, followed by its result, if any |
| `ERR`  | something went wrong, see [Errors](#errors)        |
| `#`    | info / debug output, safe to ignore                |
| `@`    | captured bus traffic, only in sniff mode, see [Capture lines](#capture-lines) |

`#` lines only come **before** the `OK` or `ERR` line.
Only **one** `OK` or `ERR` per response.
`@` lines can arrive at any time in sniff mode, also between a command and its
`OK` / `ERR`.

```
> scan
# starting scan
OK 22 33 48
```

## Commands

| Command | Arguments                                   | Does                                   |
|---------|---------------------------------------------|----------------------------------------|
| `scan`  | —                                           | list every address that ACKs           |
| `write` | `<addr> <byte> [<byte> ...]`                | write bytes                            |
| `read`  | `<addr> <size>`                             | read `<size>` bytes                    |
| `xfer`  | `<addr> <byte> [<byte> ...] <size>`         | write, repeated START (Sr), then read  |
| `mode`  | `[master \| sniff]`                         | switch mode, or show the current one   |

`scan`, `write`, `read` and `xfer` only work in master mode.

### `scan`

```
> scan
OK 22 33 48
```
```
> scan
# no devices
OK
```

### `write <addr> <byte> [<byte> ...]`

```
> write 50 00 10 ab
OK
```

### `read <addr> <size>`

```
> read 50 04
OK de ad be ef
```
```
> read 50 00
ERR syntax can't read 0 bytes
```

### `xfer <addr> <byte> [<byte> ...] <size>`

The last word is the read size; everything between the address and it is
written. On the wire: `S addr+W bytes... Sr addr+R data... P`.

```
> xfer 50 00 10 04
OK de ad be ef
```

### `mode [master | sniff]`

Switches the mode, see [Modes](#modes). Switching to the mode that is
already active just replies `OK`. Without an argument it shows the current
mode.

```
> mode sniff
OK
> mode
OK sniff
> read 50 04
ERR mode sniff
> mode master
OK
```
```
> mode foo
ERR syntax mode must be master or sniff
```

## Errors

| Reply               | Meaning                                    |
|---------------------|--------------------------------------------|
| `ERR nack addr`     | no device at that address, or it is busy   |
| `ERR nack data <i>` | device refused the i-th data byte (0 index)|
| `ERR arblost`       | another master won the bus                 |
| `ERR timeout`       | bus stuck, or device stretched too long    |
| `ERR bus low`       | SDA or SCL held low before we started      |
| `ERR syntax ...`    | bad command or argument                    |
| `ERR line too long` | command line too long                      |
| `ERR mode sniff`    | bus command refused, sniff mode is active  |

## Modes
There are 2 modes: `master` and `sniff`.
In master mode the pico will act as a second master. In sniffer mode the pico will listen to the traffic and send everything.

| Mode     | SDA / SCL (GP2 / GP3)                       | Bus commands |
|----------|---------------------------------------------|--------------|
| `master` | I2C controller (default after power-on)     | yes          |
| `sniff`  | plain inputs, **no pull-ups**: never drives or loads the bus | no: `ERR mode sniff` |

## Capture lines

In sniff mode every transfer on the bus becomes one `@` line:

```
@ <t_us> S <byte><ack> ... [Sr <byte><ack> ...] P
```

| Part       | Meaning                                                   |
|------------|-----------------------------------------------------------|
| `<t_us>`   | **decimal** µs since the Pico booted (everything else is hex) |
| `S`        | START                                                     |
| `Sr`       | repeated START                                            |
| `P`        | STOP; missing if the capture was cut off                  |
| `<byte>`   | 2 hex digits as on the wire: the **address byte includes the R/W bit** (`a0` = write to `50`, `a1` = read from `50`) |
| `<ack>`    | `+` ACK, `-` NACK                                         |

```
@ 25327638 S a0+ 00+ 10+ Sr a1+ de+ ad+ be+ ef- P
@ 25334408 S a1- P
```

Special lines:

| Line          | Meaning                                              |
|---------------|------------------------------------------------------|
| `@ !OVF <n>`  | `<n>` edges lost, the decoder fell behind            |
| `@ !DROP`     | USB too slow, captured text was lost                 |
