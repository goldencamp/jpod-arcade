#include "app_display.h"

#include "app_config.h"
extern "C" {
#include "driver/i2c.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_io_expander_tca9554.h"
#include "esp_log.h"
}

#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_sh8601.h"
#include "esp_lcd_touch_ft5x06.h"
#include "esp_lvgl_port.h"

static const char* TAG = "display";

static const sh8601_lcd_init_cmd_t lcd_init_cmds[] = {
    {0x11, (uint8_t[]){0x00}, 0, 120},
    {0x44, (uint8_t[]){0x01, 0xD1}, 2, 0},
    {0x35, (uint8_t[]){0x00}, 1, 0},
    {0x53, (uint8_t[]){0x20}, 1, 10},
    {0x2A, (uint8_t[]){0x00, 0x00, 0x01, 0x6F}, 4, 0},
    {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xBF}, 4, 0},
    {0x51, (uint8_t[]){0x00}, 1, 10},
    {0x29, (uint8_t[]){0x00}, 0, 10},
    {0x51, (uint8_t[]){0xFF}, 1, 0},
};

static esp_err_t init_i2c(void) {
    ESP_LOGI(TAG, "Initialize I2C bus");
    i2c_config_t i2c_conf = {};
    i2c_conf.mode = I2C_MODE_MASTER;
    i2c_conf.sda_io_num = PIN_TOUCH_SDA;
    i2c_conf.scl_io_num = PIN_TOUCH_SCL;
    i2c_conf.sda_pullup_en = GPIO_PULLUP_ENABLE;
    i2c_conf.scl_pullup_en = GPIO_PULLUP_ENABLE;
    i2c_conf.master.clk_speed = 200 * 1000;

    ESP_RETURN_ON_ERROR(i2c_param_config(TOUCH_HOST, &i2c_conf), TAG, "I2C param config failed");
    ESP_RETURN_ON_ERROR(i2c_driver_install(TOUCH_HOST, i2c_conf.mode, 0, 0, 0), TAG, "I2C driver install failed");
    return ESP_OK;
}

static esp_err_t init_io_expander(void) {
    ESP_LOGI(TAG, "Initialize IO expander (TCA9554)");
    esp_io_expander_handle_t io_expander = NULL;
    ESP_RETURN_ON_ERROR(
        esp_io_expander_new_i2c_tca9554(TOUCH_HOST, ESP_IO_EXPANDER_I2C_TCA9554_ADDRESS_000, &io_expander), TAG,
        "IO expander init failed");

    ESP_RETURN_ON_ERROR(
        esp_io_expander_set_dir(io_expander, IO_EXPANDER_PIN_NUM_0 | IO_EXPANDER_PIN_NUM_1 | IO_EXPANDER_PIN_NUM_2,
                                IO_EXPANDER_OUTPUT),
        TAG, "IO expander set dir failed");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(io_expander, IO_EXPANDER_PIN_NUM_0, 0), TAG,
                        "IO expander set level failed");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(io_expander, IO_EXPANDER_PIN_NUM_1, 0), TAG,
                        "IO expander set level failed");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(io_expander, IO_EXPANDER_PIN_NUM_2, 0), TAG,
                        "IO expander set level failed");
    vTaskDelay(pdMS_TO_TICKS(200));
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(io_expander, IO_EXPANDER_PIN_NUM_0, 1), TAG,
                        "IO expander set level failed");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(io_expander, IO_EXPANDER_PIN_NUM_1, 1), TAG,
                        "IO expander set level failed");
    ESP_RETURN_ON_ERROR(esp_io_expander_set_level(io_expander, IO_EXPANDER_PIN_NUM_2, 1), TAG,
                        "IO expander set level failed");
    return ESP_OK;
}

static esp_err_t init_lcd_panel(esp_lcd_panel_io_handle_t* io_handle_out, esp_lcd_panel_handle_t* panel_out) {
    ESP_LOGI(TAG, "Initialize SPI bus");
    spi_bus_config_t buscfg = {};
    buscfg.sclk_io_num = PIN_LCD_PCLK;
    buscfg.data0_io_num = PIN_LCD_DATA0;
    buscfg.data1_io_num = PIN_LCD_DATA1;
    buscfg.data2_io_num = PIN_LCD_DATA2;
    buscfg.data3_io_num = PIN_LCD_DATA3;
    buscfg.max_transfer_sz = LCD_H_RES * LCD_V_RES * LCD_BPP / 8;
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_HOST, &buscfg, SPI_DMA_CH_AUTO), TAG, "SPI bus init failed");

    ESP_LOGI(TAG, "Install panel IO");
    esp_lcd_panel_io_spi_config_t io_config = {};
    io_config.cs_gpio_num = PIN_LCD_CS;
    io_config.dc_gpio_num = -1;
    io_config.spi_mode = 0;
    io_config.pclk_hz = 40 * 1000 * 1000;
    io_config.trans_queue_depth = 10;
    io_config.lcd_cmd_bits = 32;
    io_config.lcd_param_bits = 8;
    io_config.flags.quad_mode = true;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_HOST, &io_config, io_handle_out), TAG,
                        "Panel IO init failed");

    sh8601_vendor_config_t vendor_config = {};
    vendor_config.init_cmds = lcd_init_cmds;
    vendor_config.init_cmds_size = sizeof(lcd_init_cmds) / sizeof(lcd_init_cmds[0]);
    vendor_config.flags.use_qspi_interface = 1;

    esp_lcd_panel_dev_config_t panel_config = {};
    panel_config.reset_gpio_num = PIN_LCD_RST;
    panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel_config.bits_per_pixel = LCD_BPP;
    panel_config.vendor_config = &vendor_config;

    ESP_LOGI(TAG, "Install SH8601 panel driver");
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_sh8601(*io_handle_out, &panel_config, panel_out), TAG, "Panel init failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(*panel_out), TAG, "Panel reset failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(*panel_out), TAG, "Panel init sequence failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(*panel_out, true), TAG, "Panel display on failed");
    return ESP_OK;
}

static esp_err_t init_touch(esp_lcd_touch_handle_t* tp_out) {
    ESP_LOGI(TAG, "Initialize touch controller (FT5x06)");
    esp_lcd_panel_io_handle_t tp_io_handle = NULL;
    const esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_FT5x06_CONFIG();
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)TOUCH_HOST, &tp_io_config, &tp_io_handle),
                        TAG, "Touch IO init failed");

    esp_lcd_touch_config_t tp_cfg = {};
    tp_cfg.x_max = LCD_H_RES;
    tp_cfg.y_max = LCD_V_RES;
    tp_cfg.rst_gpio_num = static_cast<gpio_num_t>(PIN_TOUCH_RST);
    tp_cfg.int_gpio_num = PIN_TOUCH_INT;
    tp_cfg.levels.reset = 0;
    tp_cfg.levels.interrupt = 0;
    tp_cfg.flags.swap_xy = 0;
    tp_cfg.flags.mirror_x = 0;
    tp_cfg.flags.mirror_y = 0;

    ESP_RETURN_ON_ERROR(esp_lcd_touch_new_i2c_ft5x06(tp_io_handle, &tp_cfg, tp_out), TAG,
                        "Touch controller init failed");
    return ESP_OK;
}

esp_err_t app_display_init(void) {
    ESP_RETURN_ON_ERROR(init_i2c(), TAG, "I2C init failed");
    ESP_RETURN_ON_ERROR(init_io_expander(), TAG, "IO expander init failed");

    esp_lcd_panel_io_handle_t io_handle = NULL;
    esp_lcd_panel_handle_t panel_handle = NULL;
    ESP_RETURN_ON_ERROR(init_lcd_panel(&io_handle, &panel_handle), TAG, "LCD panel init failed");

    esp_lcd_touch_handle_t tp = NULL;
    ESP_RETURN_ON_ERROR(init_touch(&tp), TAG, "Touch init failed");

    ESP_LOGI(TAG, "Initialize LVGL port");
    const lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    ESP_RETURN_ON_ERROR(lvgl_port_init(&lvgl_cfg), TAG, "LVGL port init failed");

    ESP_LOGI(TAG, "Add display to LVGL");
    lvgl_port_display_cfg_t disp_cfg = {};
    disp_cfg.io_handle = io_handle;
    disp_cfg.panel_handle = panel_handle;
    disp_cfg.buffer_size = LCD_H_RES * LVGL_BUF_HEIGHT;
    disp_cfg.double_buffer = true;
    disp_cfg.hres = LCD_H_RES;
    disp_cfg.vres = LCD_V_RES;
    disp_cfg.rotation.mirror_x = true;
    disp_cfg.color_format = LV_COLOR_FORMAT_RGB565;
    disp_cfg.flags.buff_spiram = 1;
    disp_cfg.flags.swap_bytes = 1;
    disp_cfg.flags.sw_rotate = 1;

    lv_display_t* disp = lvgl_port_add_disp(&disp_cfg);
    if (disp == NULL) {
        ESP_LOGE(TAG, "Failed to add display to LVGL");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Add touch input to LVGL");
    lvgl_port_touch_cfg_t touch_cfg = {};
    touch_cfg.disp = disp;
    touch_cfg.handle = tp;

    lv_indev_t* indev = lvgl_port_add_touch(&touch_cfg);
    if (indev == NULL) {
        ESP_LOGE(TAG, "Failed to add touch to LVGL");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Display initialization complete");
    return ESP_OK;
}
