#!/bin/bash
# Downloads the vendor sources the STM32H503 firmware builds against, at the
# revisions pinned by STM32CubeH5 (the gitlinks of its main branch). They are
# not committed: deps/ is in .gitignore.
#
#   STM32CubeH5 main         Drivers/CMSIS (core), linker script and startup of the USBX example
#   stm32h5xx_hal_driver     Drivers/STM32H5xx_HAL_Driver
#   cmsis_device_h5          Drivers/CMSIS/Device/ST/STM32H5xx
#   stm32-mw-usbx            Middlewares/ST/usbx (USBX, the USB device stack)
#   stm32-mw-threadx         Middlewares/ST/threadx (ThreadX, the RTOS)
#
# The pins below are the revisions those gitlinks point to. Update them together
# with the Cube version you build against.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
deps="$here/deps"
mkdir -p "$deps"

fetch_pinned() { # dir url sha
    local dir="$deps/$1" url="$2" sha="$3"
    if [ -d "$dir/.git" ] && [ "$(git -C "$dir" rev-parse HEAD 2>/dev/null)" = "$sha" ]; then
        echo "$1 up to date"
        return
    fi
    rm -rf "$dir"
    mkdir -p "$dir"
    git -C "$dir" init -q
    git -C "$dir" remote add origin "$url"
    git -C "$dir" fetch -q --depth 1 --filter=blob:none origin "$sha"
    git -C "$dir" checkout -q FETCH_HEAD
    echo "$1 $sha"
}

# STM32CubeH5: only the CMSIS core and the Cube example files used for the linker script and startup.
cube="$deps/cube"
if [ ! -d "$cube/.git" ]; then
    rm -rf "$cube"
    git clone -q --filter=blob:none --sparse --depth 1 https://github.com/STMicroelectronics/STM32CubeH5 "$cube"
fi
git -C "$cube" sparse-checkout set --skip-checks Drivers/CMSIS \
    Projects/NUCLEO-H503RB/Applications/USBX/Ux_Device_CDC_ACM >/dev/null
git -C "$cube" checkout -q
echo "STM32CubeH5 $(git -C "$cube" rev-parse --short HEAD)"

fetch_pinned hal https://github.com/STMicroelectronics/stm32h5xx_hal_driver.git d38485c51f33402422a2e439e85ce86a110eb28d
fetch_pinned cmsis_h5 https://github.com/STMicroelectronics/cmsis_device_h5.git 884b8dc78e41cbfca008363342b17f4a9e8641f7
fetch_pinned usbx https://github.com/STMicroelectronics/stm32-mw-usbx.git 9c353dc0767254d75ff6a11b29fad87f7d86502d
fetch_pinned threadx https://github.com/STMicroelectronics/stm32-mw-threadx.git b44bdbbbb5a9e4fb56728d2932236564c89db29a
