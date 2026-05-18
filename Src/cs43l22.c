/* CS43L22 DAC driver -- init sequence from datasheet rev 4.11 §4.11. */

#include "cs43l22.h"

#define CS43L22_REG_ID                      0x01
#define CS43L22_REG_POWER_CTL1              0x02
#define CS43L22_REG_POWER_CTL2              0x04
#define CS43L22_REG_CLOCKING_CTL            0x05
#define CS43L22_REG_INTERFACE_CTL1          0x06
#define CS43L22_REG_PASSTHR_A_SEL           0x08
#define CS43L22_REG_PASSTHR_B_SEL           0x09
#define CS43L22_REG_ANALOG_ZC_SR_SETT       0x0A
#define CS43L22_REG_PASSTHR_GANG_CTL        0x0C
#define CS43L22_REG_PLAYBACK_CTL1           0x0D
#define CS43L22_REG_MISC_CTL                0x0E
#define CS43L22_REG_PLAYBACK_CTL2           0x0F
#define CS43L22_REG_MASTER_A_VOL            0x20
#define CS43L22_REG_MASTER_B_VOL            0x21
#define CS43L22_REG_HEADPHONE_A_VOL         0x22
#define CS43L22_REG_HEADPHONE_B_VOL         0x23
#define CS43L22_REG_LIMIT_CTL1              0x27
#define CS43L22_REG_TONE_CTL                0x1F
#define CS43L22_REG_BEEP_FREQ_ON_TIME       0x1C
#define CS43L22_REG_BEEP_VOL_OFF_TIME       0x1D
#define CS43L22_REG_BEEP_TONE_CFG           0x1E

static int reg_write(uint8_t reg, uint8_t val)
{
    return HAL_I2C_Mem_Write(&hi2c1, CS43L22_I2C_ADDR, reg,
                             I2C_MEMADD_SIZE_8BIT, &val, 1, 100) == HAL_OK ? 0 : -1;
}

static int reg_read(uint8_t reg, uint8_t *val)
{
    return HAL_I2C_Mem_Read(&hi2c1, CS43L22_I2C_ADDR, reg,
                            I2C_MEMADD_SIZE_8BIT, val, 1, 100) == HAL_OK ? 0 : -1;
}

int cs43l22_set_vol(uint8_t volume_pct)
{
    /* Master volume reg is signed 8-bit, 0.5 dB/LSB, 0x00 = 0 dB,
     * 0x01..0x18 = +0.5..+12 dB, 0x19..0xFF = -101.5..-0.5 dB.
     * Map 0..100 % -> -50..0 dB. */
    int8_t vol_db = (int8_t)(((int)volume_pct - 100) / 2);
    uint8_t code = (uint8_t)(vol_db * 2);
    if (reg_write(CS43L22_REG_MASTER_A_VOL, code) < 0) return -1;
    if (reg_write(CS43L22_REG_MASTER_B_VOL, code) < 0) return -1;
    return 0;
}

int cs43l22_init(uint8_t volume_pct)
{
    /* Hold reset low for a moment, then release. */
    HAL_GPIO_WritePin(CS43L22_RESET_Port, CS43L22_RESET_Pin, GPIO_PIN_RESET);
    HAL_Delay(10);
    HAL_GPIO_WritePin(CS43L22_RESET_Port, CS43L22_RESET_Pin, GPIO_PIN_SET);
    HAL_Delay(10);

    uint8_t id;
    if (reg_read(CS43L22_REG_ID, &id) < 0) return -1;
    if ((id & 0xF8) != 0xE0) return -2;          /* chip ID 11100xxx */

    /* Datasheet recommended init sequence */
    reg_write(0x00, 0x99);
    reg_write(0x47, 0x80);
    uint8_t v; reg_read(0x32, &v); reg_write(0x32, v | 0x80);
    reg_read(0x32, &v); reg_write(0x32, v & ~0x80);
    reg_write(0x00, 0x00);

    /* Route to headphones, speakers off */
    reg_write(CS43L22_REG_POWER_CTL2, 0xAF);
    /* Auto-detect MCLK */
    reg_write(CS43L22_REG_CLOCKING_CTL, 0x81);
    /* INTERFACE_CTL1: slave mode, I2S Philips, 16-bit audio word length.
     * Bits 3-2 = DAC_DIF = 01 (I2S), bits 1-0 = AWL = 11 (16-bit). */
    reg_write(CS43L22_REG_INTERFACE_CTL1, 0x07);
    /* Disable analog and digital soft ramp / zero cross (per ST BSP) */
    reg_write(CS43L22_REG_ANALOG_ZC_SR_SETT, 0x00);
    reg_write(CS43L22_REG_MISC_CTL, 0x04);
    /* Disable limiter */
    reg_write(CS43L22_REG_LIMIT_CTL1, 0x00);
    /* Mute beep */
    reg_write(CS43L22_REG_BEEP_FREQ_ON_TIME, 0x00);
    reg_write(CS43L22_REG_BEEP_VOL_OFF_TIME, 0x00);
    reg_write(CS43L22_REG_BEEP_TONE_CFG,     0x00);

    cs43l22_set_vol(volume_pct);
    return 0;
}

int cs43l22_play(void)
{
    /* Unmute headphones, power up. */
    reg_write(CS43L22_REG_POWER_CTL1, 0x9E);
    return 0;
}

int cs43l22_pause(void)
{
    reg_write(CS43L22_REG_POWER_CTL1, 0x9F);     /* power down */
    return 0;
}
