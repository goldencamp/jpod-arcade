# jPod Arcade - AI Assistant Notes

> Quick reference for AI coding assistants. See [README.md](README.md) for full hardware specs and project overview.

## Quick Start

```bash
# ALWAYS source export.sh first before idf.py commands
source ~/esp/esp-idf/export.sh

# Build & flash from within a game directory
cd twenty48   # or breakout
idf.py build flash monitor
```

## Project Structure

Each game is a **standalone ESP-IDF project** with its own `CMakeLists.txt`, `sdkconfig.defaults`, and `idf_component.yml`.

```
twenty48/              # 2048 sliding-tile puzzle
breakout/              # Brick-breaker game
  main/
    main.cpp           # Entry point: init display, then start game
    app_display.cpp    # LCD + touch + LVGL initialization (shared pattern)
    game_*.cpp         # Game logic and UI
    include/
      app_config.h     # Pin definitions and display constants
      app_display.h
      game_*.h
```

## Shared Patterns

### Display Init (`app_display.cpp`)

All games share the same display initialization sequence:
1. I2C bus -> IO expander (TCA9554) -> QSPI LCD panel (SH8601) -> Touch (FT5x06)
2. LVGL port init -> add display -> add touch input
3. Returns `esp_err_t`; caller uses `ESP_ERROR_CHECK(app_display_init())`

### Entry Point Pattern (`main.cpp`)

```cpp
extern "C" void app_main(void) {
    ESP_ERROR_CHECK(app_display_init());
    lvgl_port_lock(portMAX_DELAY);
    game_start();  // creates all LVGL objects
    lvgl_port_unlock();
}
```

LVGL is **not thread-safe** -- wrap all LVGL calls in `lvgl_port_lock()` / `lvgl_port_unlock()`.

### Pin Config (`app_config.h`)

Identical across games. Display: 368x448, RGB565, QSPI on SPI2. Touch: FT5x06 on I2C0.

## Component Dependencies

Managed via `main/idf_component.yml`:
- `lvgl/lvgl: ~9.4.0`
- `espressif/esp_lvgl_port: ~2.7.0`
- `espressif/esp_lcd_sh8601: ^1.0.0`
- `espressif/esp_lcd_touch_ft5x06: *`
- `espressif/esp_io_expander_tca9554: ^1.0.1`

---

## C++ Development

### ESP-IDF Header Pattern
```cpp
// Wrap C-only ESP-IDF headers in extern "C"
extern "C" {
#include "esp_log.h"
#include "driver/gpio.h"
}

// C++-compatible ESP-IDF headers go outside
#include "esp_lvgl_port.h"
#include "esp_lcd_sh8601.h"
```

### CMakeLists.txt Template
```cmake
idf_component_register(
    SRCS "main.cpp" "app_display.cpp" "game_logic.cpp"
    INCLUDE_DIRS "." "include"
    PRIV_REQUIRES esp_driver_gpio esp_timer
                  esp_lcd esp_lcd_sh8601
                  esp_driver_i2c esp_driver_spi
)
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
```

### Key Constraints
| Feature | Status | Notes |
|---------|--------|-------|
| C++17 | Enabled | Full support |
| Exceptions | Disabled | Use `esp_err_t` return codes |
| RTTI | Disabled | No `dynamic_cast` or `typeid` |
| STL | Careful | Limited RAM -- avoid large containers |

### Error Handling Pattern
```cpp
esp_err_t initialize_device() {
    ESP_RETURN_ON_ERROR(some_call(), TAG, "descriptive message");
    return ESP_OK;
}
```

## Game Architecture

- **Callback-driven UI**: LVGL event callbacks handle touch/swipe input
- **State machine**: Game state (score, board, level) in a struct; UI updates via LVGL object manipulation
- **Layered design**: `app_display` owns hardware init; `game_*.cpp` owns all game logic and LVGL UI creation
