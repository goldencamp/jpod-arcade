#pragma once

extern "C" {
#include "driver/gpio.h"
#include "driver/i2c.h"
#include "driver/spi_master.h"
}

// LCD Pin Configuration (QSPI)
#define LCD_HOST SPI2_HOST
#define PIN_LCD_CS GPIO_NUM_12
#define PIN_LCD_PCLK GPIO_NUM_11
#define PIN_LCD_DATA0 GPIO_NUM_4
#define PIN_LCD_DATA1 GPIO_NUM_5
#define PIN_LCD_DATA2 GPIO_NUM_6
#define PIN_LCD_DATA3 GPIO_NUM_7
#define PIN_LCD_RST GPIO_NUM_NC

// Touch Pin Configuration (I2C)
#define TOUCH_HOST I2C_NUM_0
#define PIN_TOUCH_SCL GPIO_NUM_14
#define PIN_TOUCH_SDA GPIO_NUM_15
#define PIN_TOUCH_RST GPIO_NUM_NC
#define PIN_TOUCH_INT GPIO_NUM_21

// Display Resolution
#define LCD_H_RES 368
#define LCD_V_RES 448
#define LCD_BPP 16

// LVGL Buffer Configuration
#define LVGL_BUF_HEIGHT (LCD_V_RES / 4)
