# STM32H503 ESP32 <-> USB audio bridge. See docs/esp32-wroom32.md for the link.
#
#   make fetch        download the pinned vendor sources into deps/ (network, git)
#   make check        compile every source of this firmware for Cortex-M33 against those headers
#   make host-tests   the host tests of the protocol, the FIFO and the USB descriptors
#
# The compiler is zig (its C front end, 'zig cc', targets Cortex-M33). Set ZIG to
# another invocation if you have one, for example ZIG="python3 -m ziglang".

ZIG ?= zig
HOST_CC ?= cc
DEPS ?= $(CURDIR)/deps
BUILD ?= $(CURDIR)/build
CUBE_H5 ?= $(DEPS)/cube
HAL ?= $(DEPS)/hal
CMSIS_DEV ?= $(DEPS)/cmsis_h5
USBX ?= $(DEPS)/usbx
THREADX ?= $(DEPS)/threadx
ROOT := $(CURDIR)/..

SRC := $(wildcard $(CURDIR)/*.c)
SHARED_SRC := $(ROOT)/src/esp_link.c $(ROOT)/src/sample_fifo.c $(ROOT)/src/byte_ring.c

HAL_CONF_TEMPLATE := $(HAL)/Inc/stm32h5xx_hal_conf_template.h

INCLUDES := \
	-I$(CURDIR)/config \
	-I$(CURDIR) \
	-I$(ROOT)/src \
	-I$(ROOT)/protocol \
	-I$(HAL)/Inc \
	-I$(CMSIS_DEV)/Include \
	-I$(CUBE_H5)/Drivers/CMSIS/Include \
	-I$(THREADX)/common/inc \
	-I$(THREADX)/ports/cortex_m33/gnu/inc \
	-I$(USBX)/common/core/inc \
	-I$(USBX)/common/usbx_device_classes/inc \
	-I$(USBX)/common/usbx_stm32_device_controllers \
	-I$(USBX)/ports/generic/inc

DEFINES := -DSTM32H503xx -DUSE_HAL_DRIVER -DTX_INCLUDE_USER_DEFINE_FILE -DUX_INCLUDE_USER_DEFINE_FILE \
	'-DAPP_HAL_CONF_TEMPLATE="$(HAL_CONF_TEMPLATE)"'

# The target is 'thumb-linux-musleabihf' only for its C library headers (ThreadX includes
# <stdlib.h>); 'check' compiles and never links, so no Linux code is produced.
ARM_CFLAGS := -target thumb-linux-musleabi -mcpu=cortex_m33-fp_armv8 -std=gnu11 -O2 -g0 \
	-ffunction-sections -fdata-sections -fno-builtin \
	-Wall -Wextra -Werror -Wno-missing-field-initializers

HOST_CFLAGS := -std=gnu11 -O2 -Wall -Wextra -Werror

.PHONY: fetch check host-tests image clean

# ---- image: vendor sources + our sources, linked with the ST example's linker script ----
CUBE_EX := $(CUBE_H5)/Projects/NUCLEO-H503RB/Applications/USBX/Ux_Device_CDC_ACM
LINKER ?= $(CURDIR)/linker/stm32h503rb.ld
STARTUP := $(CUBE_EX)/STM32CubeIDE/Application/User/Startup/startup_stm32h503rbtx.s
TIMEBASE := $(CUBE_EX)/Core/Src/stm32h5xx_hal_timebase_tim.c
# Only the parts the firmware uses: USBX core without host/simulation/DPUMP/PCI, the audio and
# CDC-ACM classes, the STM32 DCD; ThreadX without TrustZone secure-stack code.
# (make allows one % per pattern, so the exclusions are file lists from wildcard.)
USBX_EX := $(wildcard $(USBX)/common/core/src/ux_hcd_* $(USBX)/common/core/src/ux_dcd_sim_* \
	$(USBX)/common/core/src/ux_device_class_dpump_* $(USBX)/common/core/src/ux_utility_pci_*)
TX_SECURE := $(wildcard $(THREADX)/ports/cortex_m33/gnu/src/*secure_stack* $(THREADX)/common/src/*secure_stack*)
USBX_CORE_C := $(filter-out $(USBX_EX),$(wildcard $(USBX)/common/core/src/*.c))
USBX_CLASS_C := $(wildcard $(USBX)/common/usbx_device_classes/src/ux_device_class_audio*.c) \
	$(wildcard $(USBX)/common/usbx_device_classes/src/ux_device_class_cdc_acm*.c)
TX_C := $(filter-out $(TX_SECURE),$(wildcard $(THREADX)/common/src/*.c) $(wildcard $(THREADX)/ports/cortex_m33/gnu/src/*.c))
TX_S := $(filter-out $(TX_SECURE),$(wildcard $(THREADX)/ports/cortex_m33/gnu/src/*.S))
VENDOR_C := $(wildcard $(HAL)/Src/stm32h5xx_hal*.c) $(HAL)/Src/stm32h5xx_ll_usb.c \
	$(CMSIS_DEV)/Source/Templates/system_stm32h5xx.c $(TIMEBASE) \
	$(USBX_CORE_C) $(USBX_CLASS_C) $(wildcard $(USBX)/common/usbx_stm32_device_controllers/ux_dcd_stm32*.c) \
	$(TX_C)
VENDOR_C := $(sort $(filter-out %_template.c,$(VENDOR_C)))
OUR_C := $(SRC) $(SHARED_SRC)
IMG_OBJS := $(patsubst %.c,$(BUILD)/img/%.o,$(OUR_C) $(VENDOR_C)) \
	$(patsubst %.s,$(BUILD)/img/%.o,$(STARTUP)) \
	$(patsubst %.S,$(BUILD)/img/%.o,$(TX_S))

VENDOR_CFLAGS := $(filter-out -Werror -Wall -Wextra,$(ARM_CFLAGS)) -w

$(BUILD)/img/%.o: %.c
	@mkdir -p $(dir $@)
	$(ZIG) cc $(if $(filter $(OUR_C),$<),$(ARM_CFLAGS),$(VENDOR_CFLAGS)) $(DEFINES) $(INCLUDES) -c $< -o $@

$(BUILD)/img/%.o: %.s
	@mkdir -p $(dir $@)
	$(ZIG) cc -target thumb-linux-musleabi -mcpu=cortex_m33-fp_armv8 -c $< -o $@

$(BUILD)/img/%.o: %.S
	@mkdir -p $(dir $@)
	$(ZIG) cc -target thumb-linux-musleabi -mcpu=cortex_m33-fp_armv8 $(DEFINES) $(INCLUDES) -w -c $< -o $@

image: $(IMG_OBJS)
	$(ZIG) cc -target thumb-freestanding-eabi -mcpu=cortex_m33-fp_armv8 -nostdlib -static \
		-Wl,-T,$(LINKER) -Wl,-e,Reset_Handler -Wl,--gc-sections -o $(BUILD)/espdr-bridge.elf $(IMG_OBJS)
	@echo "image: $(BUILD)/espdr-bridge.elf"

fetch:
	./fetch-deps.sh

# Every .c of this firmware plus the shared frame code, compiled but not linked.
check: $(BUILD)/arm
	@test -d $(DEPS) || { echo "run 'make fetch' first"; exit 1; }
	@for f in $(SRC) $(SHARED_SRC); do \
		o=$(BUILD)/arm/$$(echo $$f | tr '/' '_' ).o; \
		echo "  CC   $$f"; \
		$(ZIG) cc $(ARM_CFLAGS) $(DEFINES) $(INCLUDES) -c $$f -o $$o || exit 1; \
	done
	@echo "check ok: $(words $(SRC) $(SHARED_SRC)) files compile for Cortex-M33"

$(BUILD)/arm:
	mkdir -p $@

host-tests:
	mkdir -p $(BUILD)/host
	$(HOST_CC) $(HOST_CFLAGS) -I$(ROOT)/src -I$(ROOT)/protocol -o $(BUILD)/host/esp_link_selftest \
		$(ROOT)/src/esp_link.c $(ROOT)/src/sample_fifo.c $(ROOT)/tools/esp_link_selftest.c
	$(BUILD)/host/esp_link_selftest
	$(HOST_CC) $(HOST_CFLAGS) -I$(CURDIR) -o $(BUILD)/host/usb_desc_selftest \
		$(CURDIR)/usb_desc.c $(ROOT)/tools/usb_desc_selftest.c
	$(BUILD)/host/usb_desc_selftest

clean:
	rm -rf $(BUILD)
