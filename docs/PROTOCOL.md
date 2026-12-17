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

`#` lines only come **before** the `OK` or `ERR` line.
Only **one** `OK` or `ERR` per response.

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
