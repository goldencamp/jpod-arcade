# jpod-arcade

Touch-screen games for the jPod, built with ESP-IDF and LVGL.

## Games

### twenty48

The classic 2048 sliding-tile puzzle. Swipe to merge matching numbers and reach the 2048 tile.

### breakout

A brick-breaker game with multiple levels. Drag the paddle to bounce the ball and destroy all bricks. Top-row bricks are worth more points. Speed increases each level.

## Hardware

- **MCU:** ESP32-S3 with 8 MB octal PSRAM
- **Display:** 368x448 QSPI LCD (SH8601 driver)
- **Touch:** FT5x06 capacitive touch over I2C
- **Flash:** 16 MB

## Build

Each game is a standalone ESP-IDF project. From within a game directory:

```
cd twenty48   # or breakout
idf.py build
idf.py flash monitor
```

Requires ESP-IDF v5.x with the components listed in each game's `main/idf_component.yml` (LVGL 9.4, esp_lvgl_port, SH8601 LCD driver, FT5x06 touch driver).

## Project Structure

```
jpod-arcade/
  twenty48/
    main/
      main.cpp           # entry point
      app_display.cpp    # LCD + touch init
      game_2048.cpp      # game logic and UI
      include/
        app_config.h     # pin definitions and display config
        app_display.h
        game_2048.h
  breakout/
    main/
      main.cpp           # entry point
      app_display.cpp    # LCD + touch init
      paddle_ball.cpp    # game logic and UI
      include/
        app_config.h     # pin definitions and display config
        app_display.h
        paddle_ball.h
```
