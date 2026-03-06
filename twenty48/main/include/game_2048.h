#pragma once

extern "C" {
#include "lvgl.h"
}

// Display
static const int SCREEN_W = 368;
static const int SCREEN_H = 448;

// HUD
static const int HUD_HEIGHT = 60;

// Grid
static const int GRID_SIZE = 4;
static const int GRID_PAD = 8;
static const int TILE_GAP = 8;
static const int GRID_PX = SCREEN_W;
static const int TILE_SIZE = (GRID_PX - GRID_PAD * 2 - TILE_GAP * (GRID_SIZE - 1)) / GRID_SIZE;
static const int GRID_Y = HUD_HEIGHT;

// Swipe
static const int SWIPE_THRESHOLD = 30;

enum class GameState { MENU, PLAYING, WON, GAME_OVER };

enum class Direction { UP, DOWN, LEFT, RIGHT };

struct Game2048 {
    GameState state;
    int board[GRID_SIZE][GRID_SIZE];
    int score;
    int best;
    bool won_acknowledged;

    // Touch tracking
    int touch_start_x;
    int touch_start_y;

    // LVGL objects — game screen
    lv_obj_t* game_screen;
    lv_obj_t* grid_bg;
    lv_obj_t* tiles[GRID_SIZE][GRID_SIZE];
    lv_obj_t* tile_labels[GRID_SIZE][GRID_SIZE];
    lv_obj_t* lbl_score;
    lv_obj_t* lbl_score_val;
    lv_obj_t* lbl_best;
    lv_obj_t* lbl_best_val;
    lv_obj_t* overlay;
    lv_obj_t* overlay_label;
    lv_obj_t* overlay_btn;
    lv_obj_t* overlay_btn_label;

    // LVGL objects — menu screen
    lv_obj_t* menu_screen;

    // LVGL objects — help screen
    lv_obj_t* help_screen;
};

void game_2048_start(void);
