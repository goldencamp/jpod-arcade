#pragma once

extern "C" {
#include "lvgl.h"
}

// Display
static const int SCREEN_W = 368;
static const int SCREEN_H = 448;

// HUD
static const int HUD_HEIGHT = 40;

// Arena
static const int ARENA_X = 0;
static const int ARENA_Y = HUD_HEIGHT;
static const int ARENA_W = SCREEN_W;
static const int ARENA_H = SCREEN_H - HUD_HEIGHT;

// Paddle
static const int PADDLE_W = 81;
static const int PADDLE_H = 12;
static const int PADDLE_Y_OFFSET = 30;
static const int PADDLE_RADIUS = 4;

// Ball
static const int BALL_SIZE = 10;
static const int BALL_RADIUS = 5;

// Bricks
static const int BRICK_COLS = 8;
static const int BRICK_ROWS = 6;
static const int BRICK_GAP = 3;
static const int BRICK_TOP_MARGIN = 30;
static const int BRICK_W = (ARENA_W - (BRICK_COLS + 1) * BRICK_GAP) / BRICK_COLS;
static const int BRICK_H = 24;
static const int MAX_BRICKS = BRICK_COLS * BRICK_ROWS;

// Physics
static const int TICK_MS = 20;
static const float BASE_BALL_SPEED = 220.0f;
static const float SPEED_INCREMENT = 20.0f;
static const float MAX_BOUNCE_ANGLE = 60.0f;
static const int TAP_THRESHOLD = 8;

// Game
static const int START_LIVES = 3;

enum class GameState {
    MENU,
    READY,
    PLAYING,
    PAUSED,
    LEVEL_CLEAR,
    GAME_OVER,
};

struct Brick {
    lv_obj_t* obj;
    bool alive;
};

struct Game {
    GameState state;
    int score;
    int lives;
    int level;
    int bricks_remaining;

    float ball_x;
    float ball_y;
    float ball_vx;
    float ball_vy;
    float ball_speed;

    int paddle_x;

    Brick bricks[MAX_BRICKS];

    // Touch tracking
    bool touch_active;
    int touch_start_x;
    int touch_last_x;
    int touch_moved;

    // LVGL objects — game screen
    lv_obj_t* game_screen;
    lv_obj_t* arena;
    lv_obj_t* paddle;
    lv_obj_t* ball;
    lv_obj_t* lbl_score;
    lv_obj_t* lbl_lives;
    lv_obj_t* lbl_level;
    lv_obj_t* overlay;
    lv_obj_t* overlay_label;
    lv_obj_t* overlay_btn;
    lv_obj_t* overlay_btn_label;
    lv_obj_t* pause_btn;

    // LVGL objects — menu screen
    lv_obj_t* menu_screen;

    // LVGL objects — help screen
    lv_obj_t* help_screen;

    // Timer
    lv_timer_t* tick_timer;
};

void paddle_ball_start(void);
