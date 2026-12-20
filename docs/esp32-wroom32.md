# ESP32-WROOM-32 (classic) DevKit: the link

Status: **work in progress, not runnable.** The repository's radio firmware is for the ESP32-S3. The STM32H503 converter that the classic chip now talks to is written and compiles; the classic ESP32 side of the SPI link is not written yet.

## The link

The ESP32 is the SPI master. The STM32H503 is the converter: it is a slave on SPI, and to the PC it is a USB sound card with a line input plus a serial port for control. This replaces the earlier UART2 plan (see "Why SPI" below).

```
ESP32-WROOM-32 (SPI master)          STM32H503 converter                    PC
SCK / MOSI / MISO / CS  <------->   SPI1 slave, full duplex, GPDMA
                                    I2S2 master RX  <-- codec (line-in L/R)
                                    USB FS device  --- audio IN, 125 ksps --->  sound card
                                                   <-- CDC ACM serial ----->  control
UART0 (the DevKit's CH341 USB-UART): programming and the boot log only.
```

The H503 pins are in `firmware/stm32h503/board.h`. The ESP32 pins are not chosen yet.

### Frame

Every SPI transfer is one frame in each direction. The ESP32 clocks it, so the ESP32 sets the frame rate. The layout is in `firmware/protocol/esp_link.h`:

| Bytes | Field |
|---|---|
| 0-1 | magic `0xA5 0x3C` |
| 2-3 | sequence number, u16 little-endian |
| 4 | flags: bit 0 overrun, bit 1 underrun |
| 5 | control length, 0..16 |
| 6-7 | CRC-16/CCITT-FALSE over bytes 0..5 and 8..end |
| 8-23 | control slot, zero-padded |
| 24-1047 | 256 stereo samples, int16 little-endian |

* ESP32 to H503: samples are (I, Q). The H503 puts I on the left USB channel and Q on the right, so the PC sees cs16 at 125 ksps, stereo.
* H503 to ESP32: samples are (L, R) from the line-in codec.
* Both directions carry the control protocol (`firmware/protocol/control.h`) as a plain byte stream in the 16-byte slot. The link does not interpret it.

### Rates

| Stream | Rate | Per frame (2.048 ms) |
|---|---|---|
| I/Q, ESP32 to H503 | 125 ksps x 4 B = 500 kB/s | 256 samples |
| Line-in, H503 to ESP32 | 125 ksps x 4 B = 500 kB/s | 256 samples |
| Control, each way | 16 B per frame, about 7.8 kB/s | 16 bytes |

A 1048-byte frame every 2.048 ms is about 4.1 Mbit/s of SPI clock. The ESP32 chooses the clock; the H503 slave takes any clock the ESP32 can produce up to its own limit.

### Converter behaviour

* A frame with a bad magic or CRC is dropped and counted. A missing sequence number up to four frames long is filled with silence, so the time base stays right. A longer gap is treated as a restart.
* If the line-in FIFO has too few samples, the reply carries silence and sets the underrun flag. An overrun of the line-in FIFO sets the overrun flag on the next reply.
* The I/Q FIFO (768 frames, 6.1 ms) feeds the USB audio endpoint. The audio thread takes one millisecond of samples per USB frame.
* **Clock limit:** the PC is clocked by the H503 (through the USB frame clock and the HSI48 trimmed by CRS). The I/Q arrives at the ESP32's clock. There is no USB feedback endpoint yet, so any difference between the two clocks shows up as a slow drift of the FIFO, and the converter drops or repeats samples when the FIFO runs out. For a 50 ppm difference (6.25 frames per second at 125 ksps) the 768-frame FIFO wraps about every 768 / 6.25 = 123 seconds, and each wrap costs a burst of samples. The fix is an adaptive feedback endpoint, or a shared clock. Not written yet.

### USB device (what the PC sees)

One composite device, VID `0x1209` / PID `0x0001` (the pid.codes test pair, for development only), full speed, bus-powered.

| Interface | Function | Endpoints |
|---|---|---|
| 0 | Audio control | none |
| 1 | Audio streaming, 2 channels, 16 bit, 125000 Hz | `0x81` isochronous IN, 500 bytes per 1 ms |
| 2 | CDC ACM communication | `0x83` interrupt IN, 16 bytes |
| 3 | CDC ACM data | `0x84` bulk IN, `0x02` bulk OUT, 64 bytes |

The descriptors are in `firmware/stm32h503/usb_desc.c`. Their layout and values are checked on the host by `firmware/tools/usb_desc_selftest.c`.

### Why SPI

The first plan was a 5 Mbaud UART2 link. At R2 = 8 (125 ksps), cs16 I/Q needs 5.02 to 5.10 Mbaud on the wire with the narrowband headers, which is above the ESP32's 5 Mbaud. cs8 at 125 ksps fits, but the stream is then 8-bit. SPI carries the full cs16 stream with margin and needs no baud-rate tolerance.

## What is in the repository now

| Path | What | Checked how |
|---|---|---|
| `firmware/protocol/esp_link.h`, `firmware/src/esp_link.{h,c}` | frame layout, CRC, encode and decode | `make -f checks.mk host-tests` (`esp_link_selftest`) |
| `firmware/src/sample_fifo.{h,c}` | stereo FIFO with overrun and underrun counters | same test |
| `firmware/stm32h503/usb_desc.{h,c}` | USB descriptors, no HAL dependency | `usb_desc_selftest` |
| `firmware/stm32h503/` | the converter firmware: SPI slave, I2S line-in, USB audio and CDC, ThreadX, linker script | `make -C firmware/stm32h503 check` compiles all 13 sources for Cortex-M33 with `-Werror`; `make image` links `build/espdr-bridge.elf` |
| `firmware/stm32h503/fetch-deps.sh` | fetches the pinned HAL, CMSIS, USBX, ThreadX and the STM32CubeH5 example used for the startup file and linker reference | run once; sources go to `deps/` (not in Git) |
| `firmware/esp32/uart_serial.c`, `firmware/tools/uart_serial_selftest.c` | the earlier classic-ESP32 UART layer, kept for reference; not reworked for SPI yet | host model test |
| `firmware/checks.mk` | the host checks above, runnable without a chip toolchain | `make -f checks.mk host-tests` |

Build of the converter: `make -C firmware/stm32h503 check ZIG="python3 -m ziglang"` (zig 0.14.1 is used for the cross compile; `make fetch` first). The image is linked with the LLD linker in `firmware/stm32h503/linker/stm32h503rb.ld` (same memory map as the ST example).

Memory on the H503RB (32 KB SRAM): the image uses 32332 bytes including a 2 KB stack, so about 436 bytes are left. Flash: 56.8 KB of 128 KB.

**Not run on hardware.** The converter has never run on a board, and no ESP32 side exists for it yet. The cross-compile proves the code links against the pinned vendor headers; it does not prove the clocks, pins, DMA timing or the USB enumeration.

## What the classic ESP32 cannot take over yet

1. **The I/Q source.** Nothing in this repository produces I/Q on a classic ESP32. The S3 receiver uses the S3's ADC dump registers (`DUMP_*` in `firmware/src/board.h`), its PHY library and its PLL registers; the transmitter uses the S3's test-tone path. None of these exist on the classic chip. A classic board needs another source, for example an external ADC behind an RF front end.
2. **Boot and platform.** `startup.S`, `vectors.S`, `memory.ld`, `platform_init()` (RTC clocks, system timer) and the second-core start are S3-specific.
3. **DSP.** `firmware/src/dsp.c` has an S3 SIMD path (`ee.*` PIE instructions). The C path next to it is bit-exact on the S3 (`dsp_selftest`), but its speed on the classic core is not measured. At 250 ksps the decimator's budget must be checked.
4. **The link on the S3.** `firmware/src/stream.c` writes the USB Serial/JTAG FIFO registers directly, and `firmware/src/capture.c` checks `USB_SERIAL_JTAG_*` for a stop request. A classic build talks to the H503 over SPI instead, which needs an ESP32 SPI master that implements the frame in `esp_link.h`. That master is not written.
5. **Host loading.** `src/espdr/board.py` loads the image with `esptool --chip esp32s3` and then waits for the S3's native port (`303a:1001`). For the classic board the image would need `--chip esp32`, and the converter's port is not `303a:1001`. Loading through the CH341 is not supported yet.

## Open questions

* **Board clock.** The converter's PLL is fed by a 24 MHz crystal, the same as the ST NUCLEO-H503RB reference. If your board has a different crystal, change the PLL values in `firmware/stm32h503/board.c`. The I2S bit clock is exact at 248 MHz SYSCLK, and the PLL gives 248 MHz on PLL1Q.
* **Pins.** `firmware/stm32h503/board.h` lists the pins used. They follow the datasheet alternate-function numbers, but they must be checked against your schematic.
* **125 ksps over USB.** This is not a standard host rate. The PC's sound stack must accept it for an SDR application to use the device. To check on a PC.
* **Frame layout.** The SPI frame in `esp_link.h` is a proposal. It needs a decision before the ESP32 side is written.
* **Where does the I/Q come from on the classic chip?** See item 1 above. A built-in test pattern would let the converter and the host tools be tested end to end without a radio.
