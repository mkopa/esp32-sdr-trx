# Checks that need no ESP32 toolchain. Run from firmware/:
#   make -f checks.mk host-tests        byte ring, UART model, ESP32 SPI link codec, sample FIFO
#                                       and USB descriptor tests, on this machine
#   IDF_PATH=... make -f checks.mk esp32-check
#                                       syntax of the classic ESP32 UART link against ESP-IDF v5.5's
#                                       register headers (no compiler for the chip needed)
# The image build is in Makefile and is unchanged.

HOST_CC ?= cc
HOST_BUILD ?= build-host
HOST_CFLAGS := -std=gnu11 -O2 -Wall -Wextra -Werror -ffreestanding -fno-builtin

.PHONY: host-tests esp32-check
host-tests:
	mkdir -p $(HOST_BUILD)
	$(HOST_CC) $(HOST_CFLAGS) -Isrc -o $(HOST_BUILD)/byte_ring_selftest src/byte_ring.c tools/byte_ring_selftest.c
	$(HOST_BUILD)/byte_ring_selftest
	$(HOST_CC) $(HOST_CFLAGS) -Isrc -o $(HOST_BUILD)/uart_serial_selftest src/byte_ring.c tools/uart_serial_selftest.c
	$(HOST_BUILD)/uart_serial_selftest
	$(HOST_CC) $(HOST_CFLAGS) -Isrc -Iprotocol -o $(HOST_BUILD)/esp_link_selftest src/esp_link.c src/sample_fifo.c tools/esp_link_selftest.c
	$(HOST_BUILD)/esp_link_selftest
	$(HOST_CC) $(HOST_CFLAGS) -Isrc -Istm32h503 -o $(HOST_BUILD)/usb_desc_selftest stm32h503/usb_desc.c tools/usb_desc_selftest.c
	$(HOST_BUILD)/usb_desc_selftest

IDF ?= $(IDF_PATH)/components
# ESP-IDF headers as system headers; -Wno-cpp: soc_caps.h #warns about ECO versions the check does not need.
ESP32_INCLUDES := -Isrc -isystem $(IDF)/soc/esp32/register -isystem $(IDF)/soc/esp32/include -isystem $(IDF)/soc/include -isystem $(IDF)/esp_common/include
esp32-check:
	@test -n "$(IDF_PATH)" || { echo "set IDF_PATH to an ESP-IDF v5.5 tree"; exit 1; }
	$(HOST_CC) -std=gnu11 -fsyntax-only -Wall -Wextra -Werror -Wno-cpp -ffreestanding -fno-builtin $(ESP32_INCLUDES) esp32/uart_serial.c src/byte_ring.c
