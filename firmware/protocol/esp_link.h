/*
 * SPI link between the ESP32 (SPI master) and the STM32H503 (SPI slave, full duplex).
 *
 * Every transfer is one frame in each direction. The ESP32 clocks it, so the
 * ESP32 sets the frame rate: one frame carries ESP_LINK_FRAMES stereo samples,
 * which is 2.048 ms at 125 ksps.
 *
 *   ESP32 -> STM32: I/Q. Each sample pair is (I, Q), int16 little-endian. The
 *                   STM32 sends I on the left USB audio channel, Q on the right.
 *   STM32 -> ESP32: line-in. Each sample pair is (L, R), int16 little-endian.
 *
 * Both directions also carry a 16-byte control slot: a plain byte stream of the
 * control protocol (protocol/control.h). The host sends requests to the STM32
 * over its CDC port and the STM32 forwards the bytes in the slot; responses come
 * back the same way. The control bytes are not split or interpreted by the
 * link, so the request and response framing of control.h applies unchanged.
 *
 * Frame (ESP_LINK_FRAME_BYTES long, always the same size):
 *   byte 0-1  magic 0xA5 0x3C
 *   byte 2-3  seq: frame sequence number, u16 little-endian (wraps)
 *   byte 4    flags (ESP_LINK_F_*)
 *   byte 5    ctl_len: valid bytes in the control slot, 0..16
 *   byte 6-7  crc16: CRC-16/CCITT-FALSE over bytes 0..5 and 8..end
 *             (poly 0x1021, init 0xFFFF, no reflection, no final XOR)
 *   byte 8-23 control slot, zero-padded past ctl_len
 *   byte 24-  payload, ESP_LINK_FRAMES x (left, right) int16 little-endian
 *
 * The STM32 answers every frame it receives, so the ESP32 sees a frame every
 * time it clocks one. A frame whose CRC or magic is wrong is dropped by the
 * receiver; the receiver counts it, and the next good frame continues the stream.
 */
#ifndef IQSTREAM_ESP_LINK_H
#define IQSTREAM_ESP_LINK_H

#define ESP_LINK_MAGIC0 0xA5
#define ESP_LINK_MAGIC1 0x3C
#define ESP_LINK_HDR_BYTES 8
#define ESP_LINK_CTL_BYTES 16
#define ESP_LINK_FRAMES 256
#define ESP_LINK_PAYLOAD_BYTES (ESP_LINK_FRAMES * 4)
#define ESP_LINK_FRAME_BYTES (ESP_LINK_HDR_BYTES + ESP_LINK_CTL_BYTES + ESP_LINK_PAYLOAD_BYTES)

/* Sample rate that the frame rate and the STM32 I2S clocks are built around. */
#define ESP_LINK_SAMPLE_RATE_HZ 125000

/* flags */
#define ESP_LINK_F_OVERRUN 0x01  /* the sender dropped samples since its previous frame */
#define ESP_LINK_F_UNDERRUN 0x02 /* the sender had no samples: the payload is silence */

#endif
