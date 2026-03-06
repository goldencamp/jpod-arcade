#include "app_display.h"
#include "game_2048.h"

extern "C" {
#include "esp_log.h"
}

#include "esp_lvgl_port.h"

static const char* TAG = "main";

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "2048 game starting");

    ESP_ERROR_CHECK(app_display_init());

    lvgl_port_lock(portMAX_DELAY);
    game_2048_start();
    lvgl_port_unlock();

    ESP_LOGI(TAG, "Initialization complete");
}
