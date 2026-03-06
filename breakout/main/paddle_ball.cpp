#include "paddle_ball.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
#include "esp_log.h"
#include "esp_random.h"
}

#include "esp_lvgl_port.h"

static const char* TAG = "game";

static Game g;

// Brick row colors (top to bottom)
static const lv_color_t brick_colors[] = {
    lv_color_hex(0xFF4444),  // red
    lv_color_hex(0xFF8800),  // orange
    lv_color_hex(0xFFCC00),  // yellow
    lv_color_hex(0x44BB44),  // green
    lv_color_hex(0x4488FF),  // blue
    lv_color_hex(0xAA44FF),  // purple
};

// Row score values (top rows worth more)
static const int row_scores[] = {50, 40, 30, 20, 15, 10};

// ─── Forward declarations ────────────────────────────────────────────

static void create_menu_screen(void);
static void create_help_screen(void);
static void create_game_screen(void);
static void game_set_state(GameState new_state);
static void game_new(void);
static void game_next_level(void);
static void game_lose_life(void);
static void game_tick(lv_timer_t* timer);
static void dock_ball(void);
static void update_hud(void);
static void build_bricks(void);

// ─── Helpers ─────────────────────────────────────────────────────────

static void show_overlay(const char* text, const char* btn_text) {
    lv_label_set_text(g.overlay_label, text);
    lv_label_set_text(g.overlay_btn_label, btn_text);
    lv_obj_remove_flag(g.overlay, LV_OBJ_FLAG_HIDDEN);
}

static void hide_overlay(void) {
    lv_obj_add_flag(g.overlay, LV_OBJ_FLAG_HIDDEN);
}

static void update_hud(void) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", g.score);
    lv_label_set_text(g.lbl_score, buf);

    snprintf(buf, sizeof(buf), "Lives: %d", g.lives);
    lv_label_set_text(g.lbl_lives, buf);

    snprintf(buf, sizeof(buf), "Lv %d", g.level);
    lv_label_set_text(g.lbl_level, buf);
}

// ─── Brick management ────────────────────────────────────────────────

static void build_bricks(void) {
    // Remove old bricks
    for (int i = 0; i < MAX_BRICKS; i++) {
        if (g.bricks[i].obj != NULL) {
            lv_obj_delete(g.bricks[i].obj);
            g.bricks[i].obj = NULL;
        }
        g.bricks[i].alive = false;
    }

    g.bricks_remaining = 0;

    for (int row = 0; row < BRICK_ROWS; row++) {
        for (int col = 0; col < BRICK_COLS; col++) {
            int idx = row * BRICK_COLS + col;
            int x = BRICK_GAP + col * (BRICK_W + BRICK_GAP);
            int y = BRICK_TOP_MARGIN + row * (BRICK_H + BRICK_GAP);

            lv_obj_t* br = lv_obj_create(g.arena);
            lv_obj_remove_style_all(br);
            lv_obj_set_size(br, BRICK_W, BRICK_H);
            lv_obj_set_pos(br, x, y);
            lv_obj_set_style_bg_opa(br, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(br, brick_colors[row], 0);
            lv_obj_set_style_radius(br, 3, 0);
            lv_obj_remove_flag(br, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(br, LV_OBJ_FLAG_EVENT_BUBBLE);

            g.bricks[idx].obj = br;
            g.bricks[idx].alive = true;
            g.bricks_remaining++;
        }
    }
}

// ─── Ball / Paddle positioning ───────────────────────────────────────

static void dock_ball(void) {
    g.ball_x = static_cast<float>(g.paddle_x + PADDLE_W / 2 - BALL_SIZE / 2);
    g.ball_y = static_cast<float>(ARENA_H - PADDLE_Y_OFFSET - PADDLE_H - BALL_SIZE);
    g.ball_vx = 0;
    g.ball_vy = 0;
    lv_obj_set_pos(g.ball, static_cast<int>(g.ball_x), static_cast<int>(g.ball_y));
}

static void launch_ball(void) {
    // Launch upward with slight random horizontal offset
    float angle_deg = -70.0f + static_cast<float>(esp_random() % 21) - 10.0f;
    float angle_rad = angle_deg * 3.14159f / 180.0f;
    g.ball_vx = g.ball_speed * sinf(angle_rad);
    g.ball_vy = -g.ball_speed * cosf(angle_rad);
}

static void set_paddle_x(int x) {
    if (x < 0) x = 0;
    if (x > ARENA_W - PADDLE_W) x = ARENA_W - PADDLE_W;
    g.paddle_x = x;
    lv_obj_set_pos(g.paddle, g.paddle_x, ARENA_H - PADDLE_Y_OFFSET - PADDLE_H);

    if (g.state == GameState::READY) {
        dock_ball();
    }
}

// ─── Physics tick ────────────────────────────────────────────────────

static void game_tick(lv_timer_t* timer) {
    (void)timer;

    if (g.state != GameState::PLAYING) return;

    float dt = static_cast<float>(TICK_MS) / 1000.0f;
    float nx = g.ball_x + g.ball_vx * dt;
    float ny = g.ball_y + g.ball_vy * dt;

    // Wall collisions — left/right
    if (nx < 0) {
        nx = -nx;
        g.ball_vx = -g.ball_vx;
    }
    if (nx > static_cast<float>(ARENA_W - BALL_SIZE)) {
        nx = 2.0f * static_cast<float>(ARENA_W - BALL_SIZE) - nx;
        g.ball_vx = -g.ball_vx;
    }

    // Top wall
    if (ny < 0) {
        ny = -ny;
        g.ball_vy = -g.ball_vy;
    }

    // Bottom — lose life
    if (ny > static_cast<float>(ARENA_H)) {
        game_lose_life();
        return;
    }

    // Paddle collision
    if (g.ball_vy > 0) {
        float pw = static_cast<float>(PADDLE_W);
        float ph = static_cast<float>(PADDLE_H);
        float px = static_cast<float>(g.paddle_x);
        float py = static_cast<float>(ARENA_H - PADDLE_Y_OFFSET - PADDLE_H);
        float bs = static_cast<float>(BALL_SIZE);

        if (nx + bs > px && nx < px + pw && ny + bs > py && ny < py + ph) {
            // Reflect with angle based on hit position
            float hit_pos = (nx + bs / 2.0f - px) / pw;  // 0..1
            float angle = (hit_pos - 0.5f) * 2.0f * MAX_BOUNCE_ANGLE;
            float rad = angle * 3.14159f / 180.0f;
            g.ball_vx = g.ball_speed * sinf(rad);
            g.ball_vy = -g.ball_speed * cosf(rad);
            ny = py - bs;
        }
    }

    // Brick collisions
    for (int i = 0; i < MAX_BRICKS; i++) {
        if (!g.bricks[i].alive) continue;

        int row = i / BRICK_COLS;
        int col = i % BRICK_COLS;
        float bx = static_cast<float>(BRICK_GAP + col * (BRICK_W + BRICK_GAP));
        float by = static_cast<float>(BRICK_TOP_MARGIN + row * (BRICK_H + BRICK_GAP));
        float bw = static_cast<float>(BRICK_W);
        float bh = static_cast<float>(BRICK_H);
        float bs = static_cast<float>(BALL_SIZE);

        if (nx + bs > bx && nx < bx + bw && ny + bs > by && ny < by + bh) {
            // Determine collision axis
            float overlap_left = (nx + bs) - bx;
            float overlap_right = (bx + bw) - nx;
            float overlap_top = (ny + bs) - by;
            float overlap_bottom = (by + bh) - ny;

            float min_x = (overlap_left < overlap_right) ? overlap_left : overlap_right;
            float min_y = (overlap_top < overlap_bottom) ? overlap_top : overlap_bottom;

            if (min_x < min_y) {
                g.ball_vx = -g.ball_vx;
            } else {
                g.ball_vy = -g.ball_vy;
            }

            // Destroy brick
            g.bricks[i].alive = false;
            lv_obj_add_flag(g.bricks[i].obj, LV_OBJ_FLAG_HIDDEN);
            g.bricks_remaining--;
            g.score += row_scores[row];
            update_hud();

            if (g.bricks_remaining == 0) {
                game_set_state(GameState::LEVEL_CLEAR);
                return;
            }

            break;  // one brick per tick
        }
    }

    g.ball_x = nx;
    g.ball_y = ny;
    lv_obj_set_pos(g.ball, static_cast<int>(g.ball_x), static_cast<int>(g.ball_y));
}

// ─── State machine ───────────────────────────────────────────────────

static void game_new(void) {
    g.score = 0;
    g.lives = START_LIVES;
    g.level = 1;
    g.ball_speed = BASE_BALL_SPEED;
    g.paddle_x = ARENA_W / 2 - PADDLE_W / 2;
    lv_obj_set_pos(g.paddle, g.paddle_x, ARENA_H - PADDLE_Y_OFFSET - PADDLE_H);

    build_bricks();
    dock_ball();
    update_hud();
    lv_obj_remove_flag(g.ball, LV_OBJ_FLAG_HIDDEN);
    game_set_state(GameState::READY);
}

static void game_next_level(void) {
    g.level++;
    g.ball_speed += SPEED_INCREMENT;
    g.paddle_x = ARENA_W / 2 - PADDLE_W / 2;
    lv_obj_set_pos(g.paddle, g.paddle_x, ARENA_H - PADDLE_Y_OFFSET - PADDLE_H);

    build_bricks();
    dock_ball();
    update_hud();
    game_set_state(GameState::READY);
}

static void game_lose_life(void) {
    g.lives--;
    update_hud();
    if (g.lives <= 0) {
        game_set_state(GameState::GAME_OVER);
    } else {
        g.paddle_x = ARENA_W / 2 - PADDLE_W / 2;
        lv_obj_set_pos(g.paddle, g.paddle_x, ARENA_H - PADDLE_Y_OFFSET - PADDLE_H);
        dock_ball();
        game_set_state(GameState::READY);
    }
}

static void game_set_state(GameState new_state) {
    g.state = new_state;

    switch (new_state) {
        case GameState::MENU:
            if (g.tick_timer) {
                lv_timer_pause(g.tick_timer);
            }
            lv_screen_load(g.menu_screen);
            break;

        case GameState::READY:
            hide_overlay();
            if (g.tick_timer) {
                lv_timer_pause(g.tick_timer);
            }
            break;

        case GameState::PLAYING:
            hide_overlay();
            if (g.tick_timer) {
                lv_timer_resume(g.tick_timer);
            }
            break;

        case GameState::PAUSED:
            if (g.tick_timer) {
                lv_timer_pause(g.tick_timer);
            }
            show_overlay("PAUSED", "Resume");
            break;

        case GameState::LEVEL_CLEAR:
            if (g.tick_timer) {
                lv_timer_pause(g.tick_timer);
            }
            show_overlay("LEVEL CLEAR!", "Next Level");
            break;

        case GameState::GAME_OVER: {
            if (g.tick_timer) {
                lv_timer_pause(g.tick_timer);
            }
            char buf[48];
            snprintf(buf, sizeof(buf), "GAME OVER\nScore: %d", g.score);
            show_overlay(buf, "Menu");
            lv_obj_add_flag(g.ball, LV_OBJ_FLAG_HIDDEN);
            break;
        }
    }
}

// ─── Event callbacks ─────────────────────────────────────────────────

static void arena_touch_cb(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t* indev = lv_indev_active();
    if (indev == NULL) return;

    lv_point_t point;
    lv_indev_get_point(indev, &point);
    // Convert to arena-relative coordinates
    int ax = point.x - ARENA_X;

    if (code == LV_EVENT_PRESSED) {
        g.touch_active = true;
        g.touch_start_x = ax;
        g.touch_last_x = ax;
        g.touch_moved = 0;
    } else if (code == LV_EVENT_PRESSING) {
        if (!g.touch_active) return;
        int dx = ax - g.touch_last_x;
        g.touch_last_x = ax;
        int displacement = abs(ax - g.touch_start_x);
        if (displacement > g.touch_moved) g.touch_moved = displacement;
        set_paddle_x(g.paddle_x + dx);
    } else if (code == LV_EVENT_RELEASED) {
        if (!g.touch_active) return;
        g.touch_active = false;

        // Tap detection — launch ball if barely moved
        if (g.touch_moved < TAP_THRESHOLD && g.state == GameState::READY) {
            launch_ball();
            game_set_state(GameState::PLAYING);
        }
    }
}

static void menu_play_cb(lv_event_t* e) {
    (void)e;
    lv_screen_load(g.game_screen);
    game_new();
}

static void menu_help_cb(lv_event_t* e) {
    (void)e;
    lv_screen_load(g.help_screen);
}

static void help_back_cb(lv_event_t* e) {
    (void)e;
    lv_screen_load(g.menu_screen);
}

static void pause_btn_cb(lv_event_t* e) {
    (void)e;
    if (g.state == GameState::PLAYING) {
        game_set_state(GameState::PAUSED);
    } else if (g.state == GameState::READY) {
        game_set_state(GameState::MENU);
    }
}

static void overlay_btn_cb(lv_event_t* e) {
    (void)e;
    switch (g.state) {
        case GameState::PAUSED:
            game_set_state(GameState::PLAYING);
            break;
        case GameState::LEVEL_CLEAR:
            game_next_level();
            break;
        case GameState::GAME_OVER:
            game_set_state(GameState::MENU);
            break;
        default:
            break;
    }
}

// ─── Screen creation ─────────────────────────────────────────────────

static void create_menu_screen(void) {
    g.menu_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g.menu_screen, lv_color_hex(0x1A1A2E), 0);

    // Title
    lv_obj_t* title = lv_label_create(g.menu_screen);
    lv_label_set_text(title, "PADDLE BALL");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 120);

    // Play button
    lv_obj_t* btn_play = lv_btn_create(g.menu_screen);
    lv_obj_set_size(btn_play, 160, 50);
    lv_obj_align(btn_play, LV_ALIGN_CENTER, 0, 20);
    lv_obj_set_style_bg_color(btn_play, lv_color_hex(0x4488FF), 0);
    lv_obj_set_style_radius(btn_play, 8, 0);
    lv_obj_add_event_cb(btn_play, menu_play_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* lbl_play = lv_label_create(btn_play);
    lv_label_set_text(lbl_play, "PLAY");
    lv_obj_set_style_text_font(lbl_play, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_play);

    // Help button
    lv_obj_t* btn_help = lv_btn_create(g.menu_screen);
    lv_obj_set_size(btn_help, 160, 50);
    lv_obj_align(btn_help, LV_ALIGN_CENTER, 0, 90);
    lv_obj_set_style_bg_color(btn_help, lv_color_hex(0x555555), 0);
    lv_obj_set_style_radius(btn_help, 8, 0);
    lv_obj_add_event_cb(btn_help, menu_help_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* lbl_help = lv_label_create(btn_help);
    lv_label_set_text(lbl_help, "HELP");
    lv_obj_set_style_text_font(lbl_help, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_help);
}

static void create_help_screen(void) {
    g.help_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g.help_screen, lv_color_hex(0x1A1A2E), 0);

    lv_obj_t* title = lv_label_create(g.help_screen);
    lv_label_set_text(title, "HOW TO PLAY");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 30);

    lv_obj_t* instructions = lv_label_create(g.help_screen);
    lv_label_set_text(instructions,
                      "Drag left/right to\n"
                      "move the paddle.\n\n"
                      "Tap to launch the ball.\n\n"
                      "Break all the bricks\n"
                      "to clear the level.\n\n"
                      "Don't let the ball\n"
                      "fall off the bottom!\n\n"
                      "Top-row bricks are\n"
                      "worth more points.");
    lv_obj_set_style_text_font(instructions, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(instructions, lv_color_hex(0xCCCCCC), 0);
    lv_obj_set_style_text_align(instructions, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(instructions, LV_ALIGN_CENTER, 0, -10);

    lv_obj_t* btn_back = lv_btn_create(g.help_screen);
    lv_obj_set_size(btn_back, 160, 50);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_MID, 0, -40);
    lv_obj_set_style_bg_color(btn_back, lv_color_hex(0x555555), 0);
    lv_obj_set_style_radius(btn_back, 8, 0);
    lv_obj_add_event_cb(btn_back, help_back_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* lbl_back = lv_label_create(btn_back);
    lv_label_set_text(lbl_back, "BACK");
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_back);
}

static void create_game_screen(void) {
    g.game_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g.game_screen, lv_color_hex(0x000000), 0);
    lv_obj_remove_flag(g.game_screen, LV_OBJ_FLAG_SCROLLABLE);

    // ── HUD bar ──
    lv_obj_t* hud = lv_obj_create(g.game_screen);
    lv_obj_remove_style_all(hud);
    lv_obj_set_size(hud, SCREEN_W, HUD_HEIGHT);
    lv_obj_set_pos(hud, 0, 0);
    lv_obj_set_style_bg_opa(hud, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(hud, lv_color_hex(0x222222), 0);
    lv_obj_remove_flag(hud, LV_OBJ_FLAG_SCROLLABLE);

    g.lbl_score = lv_label_create(hud);
    lv_label_set_text(g.lbl_score, "0");
    lv_obj_set_style_text_color(g.lbl_score, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(g.lbl_score, &lv_font_montserrat_14, 0);
    lv_obj_align(g.lbl_score, LV_ALIGN_LEFT_MID, 10, 0);

    g.lbl_level = lv_label_create(hud);
    lv_label_set_text(g.lbl_level, "Lv 1");
    lv_obj_set_style_text_color(g.lbl_level, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(g.lbl_level, &lv_font_montserrat_14, 0);
    lv_obj_align(g.lbl_level, LV_ALIGN_CENTER, 0, 0);

    g.lbl_lives = lv_label_create(hud);
    lv_label_set_text(g.lbl_lives, "Lives: 3");
    lv_obj_set_style_text_color(g.lbl_lives, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(g.lbl_lives, &lv_font_montserrat_14, 0);
    lv_obj_align(g.lbl_lives, LV_ALIGN_RIGHT_MID, -50, 0);

    // Pause button in HUD
    g.pause_btn = lv_btn_create(hud);
    lv_obj_set_size(g.pause_btn, 36, 30);
    lv_obj_align(g.pause_btn, LV_ALIGN_RIGHT_MID, -6, 0);
    lv_obj_set_style_bg_color(g.pause_btn, lv_color_hex(0x444444), 0);
    lv_obj_set_style_radius(g.pause_btn, 4, 0);
    lv_obj_add_event_cb(g.pause_btn, pause_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* lbl_pause = lv_label_create(g.pause_btn);
    lv_label_set_text(lbl_pause, "||");
    lv_obj_set_style_text_font(lbl_pause, &lv_font_montserrat_14, 0);
    lv_obj_center(lbl_pause);

    // ── Arena ──
    g.arena = lv_obj_create(g.game_screen);
    lv_obj_remove_style_all(g.arena);
    lv_obj_set_size(g.arena, ARENA_W, ARENA_H);
    lv_obj_set_pos(g.arena, ARENA_X, ARENA_Y);
    lv_obj_set_style_bg_opa(g.arena, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(g.arena, lv_color_hex(0x0D0D1A), 0);
    lv_obj_remove_flag(g.arena, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g.arena, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g.arena, arena_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g.arena, arena_touch_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g.arena, arena_touch_cb, LV_EVENT_RELEASED, NULL);

    // ── Paddle ──
    g.paddle = lv_obj_create(g.arena);
    lv_obj_remove_style_all(g.paddle);
    lv_obj_set_size(g.paddle, PADDLE_W, PADDLE_H);
    lv_obj_set_style_bg_opa(g.paddle, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(g.paddle, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_radius(g.paddle, PADDLE_RADIUS, 0);
    lv_obj_remove_flag(g.paddle, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g.paddle, LV_OBJ_FLAG_EVENT_BUBBLE);

    // ── Ball ──
    g.ball = lv_obj_create(g.arena);
    lv_obj_remove_style_all(g.ball);
    lv_obj_set_size(g.ball, BALL_SIZE, BALL_SIZE);
    lv_obj_set_style_bg_opa(g.ball, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(g.ball, lv_color_hex(0xFF4444), 0);
    lv_obj_set_style_radius(g.ball, BALL_RADIUS, 0);
    lv_obj_remove_flag(g.ball, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g.ball, LV_OBJ_FLAG_EVENT_BUBBLE);

    // ── Overlay (pause / game over / level clear) ──
    g.overlay = lv_obj_create(g.arena);
    lv_obj_remove_style_all(g.overlay);
    lv_obj_set_size(g.overlay, ARENA_W - 40, 180);
    lv_obj_align(g.overlay, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_opa(g.overlay, LV_OPA_80, 0);
    lv_obj_set_style_bg_color(g.overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_radius(g.overlay, 12, 0);
    lv_obj_remove_flag(g.overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g.overlay, LV_OBJ_FLAG_HIDDEN);

    g.overlay_label = lv_label_create(g.overlay);
    lv_label_set_text(g.overlay_label, "");
    lv_obj_set_style_text_color(g.overlay_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(g.overlay_label, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(g.overlay_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g.overlay_label, LV_ALIGN_TOP_MID, 0, 30);

    g.overlay_btn = lv_btn_create(g.overlay);
    lv_obj_set_size(g.overlay_btn, 140, 44);
    lv_obj_align(g.overlay_btn, LV_ALIGN_BOTTOM_MID, 0, -25);
    lv_obj_set_style_bg_color(g.overlay_btn, lv_color_hex(0x4488FF), 0);
    lv_obj_set_style_radius(g.overlay_btn, 8, 0);
    lv_obj_add_event_cb(g.overlay_btn, overlay_btn_cb, LV_EVENT_CLICKED, NULL);

    g.overlay_btn_label = lv_label_create(g.overlay_btn);
    lv_label_set_text(g.overlay_btn_label, "");
    lv_obj_set_style_text_font(g.overlay_btn_label, &lv_font_montserrat_14, 0);
    lv_obj_center(g.overlay_btn_label);

    // ── Game tick timer (starts paused) ──
    g.tick_timer = lv_timer_create(game_tick, TICK_MS, NULL);
    lv_timer_pause(g.tick_timer);
}

// ─── Entry point ─────────────────────────────────────────────────────

void paddle_ball_start(void) {
    ESP_LOGI(TAG, "Starting Paddle Ball");
    memset(&g, 0, sizeof(g));

    create_menu_screen();
    create_help_screen();
    create_game_screen();

    lv_screen_load(g.menu_screen);
    g.state = GameState::MENU;
}
