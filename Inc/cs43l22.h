/* CS43L22 audio DAC on the STM32F4-Discovery.
 *
 * Connections:
 *   Control:  I2C1 @ 7-bit addr 0x4A
 *   Audio:    I2S3 (master, MCK enabled, 16-bit, Philips standard)
 *   Reset:    PD4 (active low) -- pulled low at boot, driven high here.
 *
 * The chip auto-detects sample rate from the MCLK/LRCK ratio so we don't
 * need to reconfigure it on rate changes (just stop/start I2S DMA).
 */

#ifndef CS43L22_H
#define CS43L22_H

#include "main.h"

#define CS43L22_I2C_ADDR        (0x4A << 1)

int  cs43l22_init    (uint8_t volume_pct);    /* call after I2C1 + reset GPIO ready */
int  cs43l22_play    (void);                  /* unmute, take out of power-down      */
int  cs43l22_pause   (void);                  /* mute headphones                     */
int  cs43l22_set_vol (uint8_t volume_pct);    /* 0..100                              */

#endif
