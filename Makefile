# STM32F4-Discovery USB Audio interface
#
# Requires arm-none-eabi-gcc and STM32CubeF4 (HAL + CMSIS + USB Device Library).
# Point STM32CUBE_PATH at the root of STM32Cube_FW_F4_Vxx.

STM32CUBE_PATH ?= $(HOME)/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.1

# Targets that don't need the Cube package (just read from a running chip
# or operate on already-built artifacts).
NO_CUBE_TARGETS := dump dump-reset erase flash flash-stutil
NEEDS_CUBE := $(filter-out $(NO_CUBE_TARGETS),$(or $(MAKECMDGOALS),all))
ifneq ($(NEEDS_CUBE),)
ifeq ("$(wildcard $(STM32CUBE_PATH)/Drivers)","")
$(error STM32CUBE_PATH=$(STM32CUBE_PATH) does not look like a STM32CubeF4 \
package (no Drivers/ subdir). Download STM32CubeF4 and set STM32CUBE_PATH.)
endif
endif

# Set TONE=1 to build the standalone DAC tone-generator firmware instead of
# the USB audio interface. Useful for isolating DAC/I2S issues from USB.
TONE ?= 0

ifeq ($(TONE),1)
TARGET    := usb_audio_tone
BUILD_DIR := build_tone
else
TARGET    := usb_audio
BUILD_DIR := build
endif

# -----------------------------------------------------------------------------
# Toolchain
# -----------------------------------------------------------------------------
PREFIX  := arm-none-eabi-
CC      := $(PREFIX)gcc
AS      := $(PREFIX)gcc -x assembler-with-cpp
OBJCOPY := $(PREFIX)objcopy
SIZE    := $(PREFIX)size
# gdb: prefer arm-none-eabi-gdb if present, else gdb-multiarch (Debian default)
GDB     := $(shell command -v arm-none-eabi-gdb 2>/dev/null || command -v gdb-multiarch 2>/dev/null)

# -----------------------------------------------------------------------------
# CPU / FPU
# -----------------------------------------------------------------------------
CPU   := -mcpu=cortex-m4
FPU   := -mfpu=fpv4-sp-d16
FLOAT := -mfloat-abi=hard
MCU   := $(CPU) -mthumb $(FPU) $(FLOAT)

# -----------------------------------------------------------------------------
# Sources from this repo
# -----------------------------------------------------------------------------
ifeq ($(TONE),1)
C_SOURCES := \
  Src/main_tone.c \
  Src/system_stm32f4xx.c \
  Src/stm32f4xx_it.c \
  Src/stm32f4xx_hal_msp.c \
  Src/cs43l22.c \
  Src/audio_sync.c \
  Src/ringbuf.c
else
C_SOURCES := \
  Src/main.c \
  Src/system_stm32f4xx.c \
  Src/stm32f4xx_it.c \
  Src/stm32f4xx_hal_msp.c \
  Src/usbd_conf.c \
  Src/usbd_desc.c \
  Src/usbd_audio.c \
  Src/cs43l22.c \
  Src/pdm_filter.c \
  Src/audio_sync.c \
  Src/ringbuf.c
endif

ASM_SOURCES := startup/startup_stm32f407xx.s

# -----------------------------------------------------------------------------
# Sources from STM32CubeF4
# -----------------------------------------------------------------------------
HAL_SRC := $(STM32CUBE_PATH)/Drivers/STM32F4xx_HAL_Driver/Src
USBD_SRC := $(STM32CUBE_PATH)/Middlewares/ST/STM32_USB_Device_Library/Core/Src

HAL_C_SOURCES := \
  $(HAL_SRC)/stm32f4xx_hal.c \
  $(HAL_SRC)/stm32f4xx_hal_cortex.c \
  $(HAL_SRC)/stm32f4xx_hal_rcc.c \
  $(HAL_SRC)/stm32f4xx_hal_rcc_ex.c \
  $(HAL_SRC)/stm32f4xx_hal_gpio.c \
  $(HAL_SRC)/stm32f4xx_hal_dma.c \
  $(HAL_SRC)/stm32f4xx_hal_dma_ex.c \
  $(HAL_SRC)/stm32f4xx_hal_pwr.c \
  $(HAL_SRC)/stm32f4xx_hal_pwr_ex.c \
  $(HAL_SRC)/stm32f4xx_hal_pcd.c \
  $(HAL_SRC)/stm32f4xx_hal_pcd_ex.c \
  $(HAL_SRC)/stm32f4xx_ll_usb.c \
  $(HAL_SRC)/stm32f4xx_hal_i2c.c \
  $(HAL_SRC)/stm32f4xx_hal_i2s.c \
  $(HAL_SRC)/stm32f4xx_hal_i2s_ex.c \
  $(HAL_SRC)/stm32f4xx_hal_tim.c \
  $(HAL_SRC)/stm32f4xx_hal_tim_ex.c

USBD_C_SOURCES := \
  $(USBD_SRC)/usbd_core.c \
  $(USBD_SRC)/usbd_ctlreq.c \
  $(USBD_SRC)/usbd_ioreq.c

C_SOURCES += $(HAL_C_SOURCES)
ifneq ($(TONE),1)
C_SOURCES += $(USBD_C_SOURCES)
endif

# -----------------------------------------------------------------------------
# Includes
# -----------------------------------------------------------------------------
C_INCLUDES := \
  -IInc \
  -I$(STM32CUBE_PATH)/Drivers/STM32F4xx_HAL_Driver/Inc \
  -I$(STM32CUBE_PATH)/Drivers/CMSIS/Device/ST/STM32F4xx/Include \
  -I$(STM32CUBE_PATH)/Drivers/CMSIS/Include \
  -I$(STM32CUBE_PATH)/Middlewares/ST/STM32_USB_Device_Library/Core/Inc

# -----------------------------------------------------------------------------
# Defines
# -----------------------------------------------------------------------------
C_DEFS := \
  -DUSE_HAL_DRIVER \
  -DSTM32F407xx \
  -DHSE_VALUE=8000000 \
  -DUSE_USB_FS

# -----------------------------------------------------------------------------
# Flags
# -----------------------------------------------------------------------------
OPT     := -O2 -g3
WARN    := -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wno-strict-aliasing
CFLAGS  := $(MCU) $(C_DEFS) $(C_INCLUDES) $(OPT) $(WARN) -ffunction-sections -fdata-sections -fno-common -fstack-usage -std=gnu11 -MMD -MP $(EXTRA_CFLAGS)
ASFLAGS := $(MCU) $(OPT) -Wall -ffunction-sections -fdata-sections -MMD -MP

LDSCRIPT := ld/stm32f407vg.ld
LIBS     := -lc -lm -lnosys
LDFLAGS  := $(MCU) -specs=nano.specs -T$(LDSCRIPT) $(LIBS) \
            -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref \
            -Wl,--gc-sections \
            -Wl,--print-memory-usage

# -----------------------------------------------------------------------------
# Object files
# -----------------------------------------------------------------------------
OBJECTS := $(addprefix $(BUILD_DIR)/,$(notdir $(C_SOURCES:.c=.o)))
vpath %.c $(sort $(dir $(C_SOURCES)))

OBJECTS += $(addprefix $(BUILD_DIR)/,$(notdir $(ASM_SOURCES:.s=.o)))
vpath %.s $(sort $(dir $(ASM_SOURCES)))

# -----------------------------------------------------------------------------
# Rules
# -----------------------------------------------------------------------------
.PHONY: all clean flash erase size

all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).bin $(BUILD_DIR)/$(TARGET).hex size

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	@echo "  CC   $<"
	@$(CC) -c $(CFLAGS) -Wa,-a,-ad,-alms=$(BUILD_DIR)/$(notdir $(<:.c=.lst)) $< -o $@

$(BUILD_DIR)/%.o: %.s | $(BUILD_DIR)
	@echo "  AS   $<"
	@$(AS) -c $(ASFLAGS) $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS) $(LDSCRIPT) | $(BUILD_DIR)
	@echo "  LD   $@"
	@$(CC) $(OBJECTS) $(LDFLAGS) -o $@

$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf
	@$(OBJCOPY) -O binary -S $< $@

$(BUILD_DIR)/%.hex: $(BUILD_DIR)/%.elf
	@$(OBJCOPY) -O ihex $< $@

$(BUILD_DIR):
	@mkdir -p $@

size: $(BUILD_DIR)/$(TARGET).elf
	@$(SIZE) --format=berkeley $<

flash: $(BUILD_DIR)/$(TARGET).elf
	openocd -f interface/stlink.cfg -f target/stm32f4x.cfg \
	  -c "program $< verify reset exit"

# stlink-tools alternative -- in our experience the V2J25 ST-LINK firmware on
# the F4-Discovery wedges in LIBUSB_ERROR_IO after USB audio sessions when
# driven by st-flash, requiring a physical replug. openocd avoids this.
flash-stutil: $(BUILD_DIR)/$(TARGET).bin
	st-flash --reset write $< 0x08000000

erase:
	openocd -f interface/stlink.cfg -f target/stm32f4x.cfg \
	  -c "init" -c "reset halt" -c "stm32f4x mass_erase 0" -c "exit"

# Snapshot the diagnostic counters from the running chip without resetting it.
# Connects via OpenOCD as a gdb pipe subprocess, halts briefly, prints,
# resumes. Run while audio is playing -- after a buzz event. Uses the
# already-built ELF without rebuilding (so the Cube package isn't needed).
dump:
	@$(GDB) -batch -nx -q $(BUILD_DIR)/$(TARGET).elf \
	  -ex "set confirm off" \
	  -ex "target extended-remote | openocd -f interface/stlink.cfg -f target/stm32f4x.cfg -c 'gdb_port pipe' -c 'log_output /dev/null' 2>/dev/null" \
	  -ex "monitor halt" \
	  -ex "printf \"\\n=== OUT path (speaker) ===\\n\"" \
	  -ex "printf \"  usb_out_packets    = %u\\n\", usb_out_packets" \
	  -ex "printf \"  usb_out_incomplete = %u\\n\", usb_out_incomplete" \
	  -ex "printf \"  out_ring_overruns  = %u  (dropped %u samples)\\n\", out_ring_overruns, out_dropped_samples" \
	  -ex "printf \"  out_ring_underruns = %u\\n\", out_ring_underruns" \
	  -ex "printf \"  out_ring fill      min=%u  max=%u  (target=%u, size=%u)\\n\", out_ring_min_fill, out_ring_max_fill, (unsigned)4096, (unsigned)8192" \
	  -ex "printf \"  feedback value     = 0x%x (Q10.14 = %u.%04u samples/ms)\\n\", audio_fb_value_q10_14, audio_fb_value_q10_14>>14, ((audio_fb_value_q10_14 & 0x3FFF)*10000)>>14" \
	  -ex "printf \"  packet size stereo  min=%u  max=%u  (nominal 48 @ 48 kHz)\\n\", usb_out_min_stereo, usb_out_max_stereo" \
	  -ex "printf \"  total samples recvd = %u  (host avg = %u.%03u stereo-frames/packet)\\n\", usb_out_samples_total, (usb_out_packets ? (usb_out_samples_total/2 / usb_out_packets) : 0), (usb_out_packets ? ((usb_out_samples_total/2 % usb_out_packets) * 1000 / usb_out_packets) : 0)" \
	  -ex "printf \"\\n=== IN path (mic) ===\\n\"" \
	  -ex "printf \"  in_ring_overruns   = %u  (dropped %u samples)\\n\", in_ring_overruns, pdm_dropped_samples" \
	  -ex "printf \"  in_ring_underruns  = %u\\n\", in_ring_underruns" \
	  -ex "printf \"  in_ring min fill   = %u  (size=512)\\n\", in_ring_min_fill" \
	  -ex "printf \"  pdm_peak_abs       = %d (int16 max=32767)\\n\", pdm_peak_abs" \
	  -ex "monitor resume" -ex "quit"

# Reset just the diagnostic counters back to 0 without rebooting the chip.
# Useful for clearing the count after debugging a previous glitch.
dump-reset:
	@$(GDB) -batch -nx -q $(BUILD_DIR)/$(TARGET).elf \
	  -ex "set confirm off" \
	  -ex "target extended-remote | openocd -f interface/stlink.cfg -f target/stm32f4x.cfg -c 'gdb_port pipe' -c 'log_output /dev/null' 2>/dev/null" \
	  -ex "monitor halt" \
	  -ex "set usb_out_packets=0" -ex "set usb_out_incomplete=0" \
	  -ex "set out_ring_overruns=0" -ex "set out_ring_underruns=0" \
	  -ex "set out_dropped_samples=0" \
	  -ex "set out_ring_min_fill=0xFFFFFFFF" -ex "set out_ring_max_fill=0" \
	  -ex "set usb_out_samples_total=0" \
	  -ex "set usb_out_min_stereo=0xFFFFFFFF" -ex "set usb_out_max_stereo=0" \
	  -ex "set in_ring_overruns=0" -ex "set in_ring_underruns=0" \
	  -ex "set in_ring_min_fill=0xFFFFFFFF" -ex "set pdm_dropped_samples=0" \
	  -ex "set pdm_peak_abs=0" \
	  -ex "monitor resume" -ex "quit"
	@echo "counters reset"

clean:
	rm -rf $(BUILD_DIR)

-include $(wildcard $(BUILD_DIR)/*.d)
