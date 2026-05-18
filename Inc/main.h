#ifndef MAIN_H
#define MAIN_H

#include "stm32f4xx_hal.h"

/* Handles shared between MSP, IT, and application code. */
extern PCD_HandleTypeDef hpcd_USB_OTG_FS;
extern I2C_HandleTypeDef hi2c1;        /* CS43L22 control          */
extern I2S_HandleTypeDef hi2s2;        /* MP45DT02 PDM mic input   */
extern I2S_HandleTypeDef hi2s3;        /* CS43L22 audio output     */

/* Board LEDs */
#define LED_GREEN_Pin       GPIO_PIN_12
#define LED_ORANGE_Pin      GPIO_PIN_13
#define LED_RED_Pin         GPIO_PIN_14
#define LED_BLUE_Pin        GPIO_PIN_15
#define LED_GPIO_Port       GPIOD

/* CS43L22 reset (active low) -- PD4 */
#define CS43L22_RESET_Pin   GPIO_PIN_4
#define CS43L22_RESET_Port  GPIOD

/* USER button (B1) -- PA0, active HIGH (external 100k pull-down) */
#define USER_BUTTON_Pin     GPIO_PIN_0
#define USER_BUTTON_Port    GPIOA

void Error_Handler(void);

#endif /* MAIN_H */
