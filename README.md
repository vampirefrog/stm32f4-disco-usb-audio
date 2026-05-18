# STM32F4-Discovery USB Audio Interface

USB Audio Class 1.0 interface for the [STM32F4-Discovery board](https://www.st.com/en/evaluation-tools/stm32f4discovery.html):

- **Speaker out**: 16-bit stereo PCM at 8 / 16 / 22.05 / 32 / 44.1 / 48 / 88.2 / 96 kHz
  through the on-board CS43L22 DAC to the 3.5 mm jack.
- **Microphone in**: 16-bit mono PCM at 16 kHz from the on-board MP45DT02 PDM mic
  (decimated in software).
- **USB**: User USB connector (OTG_FS, PA11/PA12). ST-LINK USB stays as
  programmer/SWO.

## Clock-drift handling

Three sync strategies are implemented and switchable at compile time via the
`USB_SYNC_MODE` macro in `Inc/audio_config.h`:

| Mode                  | Endpoint sync type | Audio clock         | Notes                                                    |
| --------------------- | ------------------ | ------------------- | -------------------------------------------------------- |
| `USB_SYNC_ASYNC`      | Asynchronous       | Free-running PLLI2S | Device reports actual rate via feedback EP 0x81 (Q10.14) |
| `USB_SYNC_ADAPTIVE`   | Adaptive           | Re-tuned PLLI2S     | PLLI2S_N nudged from ring fill level                     |
| `USB_SYNC_SYNCHRONOUS`| Synchronous        | SOF-locked PLLI2S   | Software PLL trims PLLI2S_N from USB SOF interval        |

Default is `USB_SYNC_ASYNC` (cleanest in practice).

## Build

You need `arm-none-eabi-gcc` and the STM32CubeF4 firmware package. The Makefile
expects `STM32CUBE_PATH` to point at the root of `STM32Cube_FW_F4_Vxx` (the
directory that contains `Drivers/` and `Middlewares/`).

```sh
sudo apt update
sudo apt install gcc-arm-none-eabi openocd
# Get STM32CubeF4 from https://www.st.com/en/embedded-software/stm32cubef4.html
# Unzip it somewhere, then:
export STM32CUBE_PATH=$HOME/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.1
make
make flash       # uses openocd
make flash-stutil  # alternative via st-flash (may wedge on older ST-LINK firmware)
```

The build produces `build/usb_audio.elf`, `.bin`, and `.hex`.

## Wiring

The Discovery board is self-contained — no external wiring is needed. Plug the
*user* USB micro-B (CN5, labeled USB USER) into the host; the ST-LINK USB
(CN1) provides power + flashing.

## Layout

```
Src/        application code
Inc/        application headers
ld/         linker script
startup/    Cortex-M4 startup
old/        original sketch from before this rewrite (ignored by Makefile)
```
