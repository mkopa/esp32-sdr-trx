# ESP32-WROOM-32 (classic) DevKit: the link

Status: **work in progress, not runnable.** The repository's firmware is for the ESP32-S3. This note records the link chosen for the classic chip, what it can carry,
and what the classic chip still cannot do.

## The link

```
ESP32 (WROOM-32)                      converter (STM32)                PC
UART2  GPIO17 TX  -------------->  UART RX  ... USB CDC  ----------->  /dev/ttyACM0
       GPIO16 RX  <--------------  UART TX  <-- USB CDC  <-----------  espdr-rx / espdr-tx
       5 Mbaud 8N1                 (a transparent byte bridge)

UART0 (the board's CH341 USB-UART): programming the image and the boot log only; the link does not use it.
```

* **Control and stream on one link.** The control protocol (`firmware/protocol/control.h`) and the sample stream (`firmware/protocol/narrowband.h`) are byte
  streams with their own framing and checksums. The FPGA already carries the same control protocol over a UART (1 Mbaud on FT2232 channel B, per `control.h`).
  The converter therefore only moves bytes; it needs no protocol knowledge.
* **Why the on-board bridge is not the link.** A CH341 limit (2 Mbaud in its datasheet) would only matter if the stream went through it. It does not: the stream
  goes to UART2, and the converter gives the PC a serial port. The CH341 carries programming and the log.

### Rate

8N1 frames take 10 bits per byte: 5 Mbaud moves 500 kB/s. The cs8 format uses 2 bytes per sample, cs16 uses 4.

| Stream format | Bytes/s | Samples/s at 5 Mbaud | The S3's rate it matches |
|---|---|---|---|
| cs8 | 500 kB/s | 250 ksps | R2 = 4 (250 ksps), exactly, with no margin |
| cs16 | 500 kB/s | 125 ksps | none |

R2 = 3 (333 ksps, cs8) needs 666 kB/s: out of reach on this link. 5 Mbaud is the ESP32's own maximum (`SOC_UART_BITRATE_MAX`, ESP-IDF v5.5.5).

**The converter must keep up.** It has to accept 500 kB/s from the ESP32 without losing bytes and deliver it on USB CDC. The ESP32 does not check flow control. A
full-speed USB CDC endpoint can carry that, but it must be verified on the converter; the S3's own USB stream measured 0.87 MB/s on a test host.
Control replies go the other way (a few bytes at a time).

### Converter contract

* A common ground between the DevKit and the converter (GND); 8N1, 5 Mbaud on both UART sides, no parity, no flow control, no framing added or removed.
* Every byte from the ESP32 is passed to USB, in order. Every byte from the PC is passed to the ESP32 without delay beyond the rate.
* A PC that stops reading: the converter may drop bytes (the protocol recovers from lost packets through its sequence numbers and timeouts).

## What is in the repository now

| File | What | Checked how |
|---|---|---|
| `firmware/esp32/uart_serial.c` | `serial_write`, `serial_try_write`, `serial_rx_pending`, `serial_read` over UART2 (GPIO16/17), 8N1, 5 Mbaud by default | host test with a UART model (`firmware/tools/uart_serial_selftest.c`): divider for 5, 2 and 1 Mbaud, frame setting, FIFO reset, order in both directions, refusal when full, no hang, random two-way exchange. Two mutants of an earlier version were caught. Clock, reset and pin steps and register names: compiled against ESP-IDF v5.5.5's headers (`IDF_PATH=... make -f checks.mk esp32-check`) |
| `firmware/src/byte_ring.c`, `.h` | byte ring buffer for the queues | `make -f checks.mk host-tests`: 2 million random operations against an array model |
| `firmware/checks.mk` | the host and header checks above | runs without the ESP32 toolchain |
| `src/espdr/board.py` | the CH341 in serial mode (`1a86:5523`) is a known USB-UART bridge | `tests/test_board.py` |

The four `serial_*` functions have the same meaning as the S3's USB versions in `firmware/src/platform.c`, so the radio code that calls them does not change.

**Not run on hardware.** Nothing has been flashed. The sandbox has no xtensa compiler for the classic chip (`dl.espressif.com` is not reachable), so no firmware image
for it has ever been built.

**Service timing.** The TX side is polled. At 5 Mbaud the 128-byte hardware FIFO empties in 256 µs, so `service()` (called by the stream pump and by
`serial_rx_pending()`) must run at least that often while bytes are queued. The stream code runs its decimator in blocks, so this has to be measured. If it is
not enough, the fix is the UART's TX-empty interrupt (not written yet).

## What the classic ESP32 cannot take over yet

1. **The I/Q source.** Nothing in this repository produces I/Q on a classic ESP32. The S3 receiver uses the S3's ADC dump registers (`DUMP_*` in
   `firmware/src/board.h`), its PHY library and its PLL registers; the transmitter uses the S3's test-tone path. None of these exist on the classic chip, and no
   equivalent is documented here. A classic board needs another source, for example an external ADC behind an RF front end, and its own receive chain.
2. **Boot and platform.** `startup.S`, `vectors.S`, `memory.ld`, `platform_init()` (RTC clocks, system timer) and the second-core start are S3-specific.
3. **DSP.** `firmware/src/dsp.c` has an S3 SIMD path (`ee.*` PIE instructions). The C path next to it is bit-exact on the S3 (`dsp_selftest`), but its speed on
   the classic core is not measured. At 250 ksps the decimator's budget must be checked.
4. **USB in the S3 code.** `firmware/src/stream.c` writes the USB Serial/JTAG FIFO registers directly for its packets, and `firmware/src/capture.c` checks
   `USB_SERIAL_JTAG_*` for a stop request during a run. A classic build must use `serial_try_write()` and `serial_rx_pending()` in their place.
5. **Host loading.** `src/espdr/board.py` loads the image with `esptool --chip esp32s3` and then waits for the S3's native port (`303a:1001`). For the classic
   board the image would need `--chip esp32`, and the converter's port has no `303a:1001`. Once the firmware runs, the tools can use the link with
   `--port /dev/ttyACM0 --no-load`. Loading through the CH341 is not supported yet.

## Open questions

* **Where does the I/Q come from?** Your answer named the transport (UART, any port except the board's). The source on the classic chip is still open, and it
  decides items 1 and 3 above. Possible options: an external ADC (the samples go out on the same link), or a built-in test-pattern source that lets the
  converter and the host tools be tested end to end without a radio.
* At 250 ksps cs8 the link has no margin (500 kB/s of 500 kB/s). Is R2 = 4 the target, or is something lower (125 ksps, cs8) enough to start?
