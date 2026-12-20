# ESP32-WROOM-32 (classic) DevKit: the UART link

Status: **work in progress, not runnable.** The repository's firmware is for the ESP32-S3. This note records what the classic
ESP32 can take over, what it cannot, and the link that was chosen for the host connection.

## The link: UART0 over the DevKit's own USB-UART bridge

The classic ESP32 has no native USB. A WROOM-32 DevKit has a USB-UART bridge (CH340, CP2102 or CH343, depending on the board) on UART0. That port already
carries the board's programming and is the simplest host link:

* The control protocol (`firmware/protocol/control.h`) is a byte stream with its own CRC; it does not care whether the bytes come over USB Serial/JTAG
  (S3), a UART (FPGA: FT2232 channel B, 1 Mbaud, per `control.h`) or any other serial port. The same framing works on UART0.
* The sample stream (`firmware/protocol/narrowband.h`) is packets with their own header and checksum, so it runs on the same byte stream.
* No converter is needed for the link. An SPI link with an STM32 converter was considered and dropped: the UART already exists on the board.

### What the bridge limits

8N1 frames take 10 bits per byte, so a baud rate B moves B/10 bytes per second. The cs8 format uses 2 bytes per sample, cs16 4 bytes.

| Bridge (DevKit) | Max baud | Bytes/s | cs8 samples/s | cs16 samples/s |
|---|---|---|---|---|
| CP2102 | 1 Mbaud | 100 kB/s | 50 k | 25 k |
| CH340 | 2 Mbaud | 200 kB/s | 100 k | 50 k |
| CH343 | 6 Mbaud (datasheet advises under 3 Mbaud sustained) | about 300 kB/s at 3 Mbaud | 150 k | 75 k |
| ESP32 UART0 limit | 5 Mbaud (`SOC_UART_BITRATE_MAX`) | 500 kB/s | 250 k | 125 k |

Sources: the CH340 datasheet lists 2 Mbps ([CH340 datasheet](https://cdn.sparkfun.com/assets/5/0/a/8/5/CH340DS1.PDF)); the CP2102 1 Mbps and CP2102N 3 Mbps
figures are in a [comparison of USB-UART bridges](https://www.sjoerdlangkemper.nl/2019/03/20/usb-to-serial-uart/); the CH343 datasheet gives up to 6 Mbps and advises
under 3 Mbps sustained ([CH343 datasheet](https://cdn-learn.adafruit.com/assets/assets/000/134/549/original/CH343DS1.PDF?1737477957=)); the ESP32 limit is in
`components/soc/esp32/include/soc/soc_caps.h` of ESP-IDF v5.5.5.

**Consequence.** The S3's stream rates (250 ksps at R2=4, 333 ksps at R2=3, cs8) need 500 and 666 kB/s. Over UART the
classic board tops out at about **100 ksps cs8** (CH340) or **150 ksps** (CH343 at 3 Mbaud). Because the S3 decimator only accepts R2 2 to 4 (`NB_SET_DECIM`),
a UART build needs a wider decimation range. No bridge on these boards carries that sustained, and the CH343 datasheet itself advises under 3 Mbaud. Full rate needs a faster path (a converter with USB full-speed bulk, or the FPGA as before).

## What is in the repository now

| File | What | Checked how |
|---|---|---|
| `firmware/src/byte_ring.c`, `.h` | byte ring buffer for the serial queues | `make -f checks.mk host-tests`: 2 million random operations against an array model |
| `firmware/esp32/uart_serial.c` | `serial_write`, `serial_try_write`, `serial_rx_pending`, `serial_read` over UART0, 8N1 | host test with a UART model (`firmware/tools/uart_serial_selftest.c`): divider and frame setting, order in both directions, refusal when full, no hang, random two-way exchange. Two mutants of the file were caught. Register names: `IDF_PATH=... make -f checks.mk esp32-check` (syntax against ESP-IDF v5.5.5 headers) |
| `firmware/checks.mk` | the host and header checks above | runs without the ESP32 toolchain |

The four `serial_*` functions have the same meaning as the S3's USB versions in `firmware/src/platform.c`, so the radio code that calls them does not change.

**Not run on hardware.** The register names and bit positions are copied from ESP-IDF's headers and the logic is tested against a model, but nothing has been
flashed. The sandbox has no xtensa compiler for the classic chip (`dl.espressif.com` is not reachable), so the firmware image itself has never been built for it.

Polling: `service()` moves bytes between the rings and the 128-byte hardware FIFOs. At 2 Mbaud the TX FIFO empties in 640 µs, so it must run at least that
often while bytes are queued (the stream pump and `serial_rx_pending()` call it).

## What the classic ESP32 cannot take over yet

1. **The radio.** Nothing in this repository produces I/Q on a classic ESP32. The S3 receiver uses the S3's own ADC dump registers (`DUMP_*` in `firmware/src/board.h`),
   its PHY library and its PLL registers; the transmitter uses the S3's test-tone path. None of these addresses exist on the classic chip, and no equivalent is
   documented here. A classic board needs another I/Q source (for example an external ADC behind an RF front end) and its own receive chain.
2. **Boot and platform.** `startup.S`, `vectors.S`, `memory.ld`, `platform_init()` (RTC clocks, system timer) and the second-core start are S3-specific.
3. **DSP.** `firmware/src/dsp.c` has an S3 SIMD path (`ee.*` PIE instructions). The C path next to it is bit-exact on the S3 (`dsp_selftest`), but its speed on a
   classic core has not been measured.
4. **USB in the S3 code.** `firmware/src/stream.c` writes the USB Serial/JTAG FIFO registers directly for its packets, and `firmware/src/capture.c` checks
   `USB_SERIAL_JTAG_*` for a stop request during a run. A classic build must use `serial_try_write()` and `serial_rx_pending()` in their place.
5. **The host.** `src/espdr/board.py` looks for the board by its S3 USB id (303a:1001) and load the image with `esptool --chip esp32s3`. The tools
   accept `--port` for the link, but loading a classic image needs `--chip esp32` and the bridge's port. Nothing is changed there yet.

## Open questions

* Where should the I/Q come from on the classic board (for example an external ADC behind an RF front end, or something else)? This decides almost everything above.
* Which bridge chip is on your DevKit? (The marking on the USB chip: CH340, CP2102/CP2102N, CH343.) This sets the rate ceiling in the table.
* Is about 100 to 150 ksps cs8 enough, or do you need the full 250 ksps? The latter needs a faster path than the DevKit's own bridge.
