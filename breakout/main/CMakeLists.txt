idf_component_register(
    SRCS "main.cpp" "app_display.cpp" "paddle_ball.cpp"
    INCLUDE_DIRS "." "include"
    PRIV_REQUIRES esp_driver_gpio esp_timer
                  esp_lcd esp_lcd_sh8601
                  esp_driver_i2c esp_driver_spi
)
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)

# Suppress -Wmissing-field-initializers for app_display.cpp because the
# ESP_LCD_TOUCH_IO_I2C_FT5x06_CONFIG() macro from the managed component
# espressif__esp_lcd_touch_ft5x06 triggers it, and we cannot modify that macro.
set_source_files_properties(
    app_display.cpp
    PROPERTIES COMPILE_OPTIONS
    "-Wno-missing-field-initializers"
)
