#include "game_2048.h"

#include <cstdio>
#include <cstring>

extern "C" {
#include "esp_log.h"
#include "esp_random.h"
}

#include "esp_lvgl_port.h"

static const char* TAG = "game";

static Game2048 g;

// ─── Tile color palette ──────────────────────────────────────────────

struct TileStyle {
    uint32_t bg;
    uint32_t fg;
};

static TileStyle tile_style_for(int value) {
    switch (value) {
        case 0:
            return {0xCDC1B4, 0x776E65};
        case 2:
            return {0xEEE4DA, 0x776E65};
        case 4:
            return {0xEDE0C8, 0x776E65};
        case 8:
            return {0xF2B179, 0xF9F6F2};
        case 16:
            return {0xF59563, 0xF9F6F2};
        case 32:
            return {0xF67C5F, 0xF9F6F2};
        case 64:
            return {0xF65E3B, 0xF9F6F2};
        case 128:
            return {0xEDCF72, 0xF9F6F2};
        case 256:
            return {0xEDCC61, 0xF9F6F2};
        case 512:
            return {0xEDC850, 0xF9F6F2};
        case 1024:
            return {0xEDC53F, 0xF9F6F2};
        case 2048:
            return {0xEDC22E, 0xF9F6F2};
        default:
            return {0x3C3A32, 0xF9F6F2};
    }
}

// ─── Forward declarations ────────────────────────────────────────────

static void create_menu_screen(void);
static void create_help_screen(void);
static void create_game_screen(void);
static void update_board_ui(void);
static void update_hud(void);
static void spawn_tile(void);
static bool move_board(Direction dir);
static bool has_moves(void);
static void new_game(void);
static void show_overlay(const char* text, const char* btn_text);
static void hide_overlay(void);

// ─── Board logic ─────────────────────────────────────────────────────

static void spawn_tile(void) {
    // Count empty cells
    int empty[16];
    int count = 0;
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            if (g.board[r][c] == 0) {
                empty[count++] = r * GRID_SIZE + c;
            }
        }
    }
    if (count == 0) return;

    int idx = static_cast<int>(esp_random() % static_cast<uint32_t>(count));
    int pos = empty[idx];
    int value = (esp_random() % 10 == 0) ? 4 : 2;
    g.board[pos / GRID_SIZE][pos % GRID_SIZE] = value;
}

static bool slide_and_merge(int line[GRID_SIZE], int* merge_score) {
    int original[GRID_SIZE];
    memcpy(original, line, sizeof(original));

    // Compact non-zero values to the front
    int temp[GRID_SIZE] = {};
    int pos = 0;
    for (int i = 0; i < GRID_SIZE; i++) {
        if (line[i] != 0) {
            temp[pos++] = line[i];
        }
    }

    // Merge adjacent equal tiles
    for (int i = 0; i < GRID_SIZE - 1; i++) {
        if (temp[i] != 0 && temp[i] == temp[i + 1]) {
            temp[i] *= 2;
            *merge_score += temp[i];
            temp[i + 1] = 0;
        }
    }

    // Compact again after merging
    pos = 0;
    for (int i = 0; i < GRID_SIZE; i++) {
        if (temp[i] != 0) {
            line[pos++] = temp[i];
        }
    }
    for (; pos < GRID_SIZE; pos++) {
        line[pos] = 0;
    }

    return memcmp(original, line, sizeof(original)) != 0;
}

static bool move_board(Direction dir) {
    bool changed = false;
    int merge_score = 0;

    for (int i = 0; i < GRID_SIZE; i++) {
        int line[GRID_SIZE];

        switch (dir) {
            case Direction::LEFT:
                for (int j = 0; j < GRID_SIZE; j++) line[j] = g.board[i][j];
                if (slide_and_merge(line, &merge_score)) {
                    changed = true;
                    for (int j = 0; j < GRID_SIZE; j++) g.board[i][j] = line[j];
                }
                break;

            case Direction::RIGHT:
                for (int j = 0; j < GRID_SIZE; j++) line[j] = g.board[i][GRID_SIZE - 1 - j];
                if (slide_and_merge(line, &merge_score)) {
                    changed = true;
                    for (int j = 0; j < GRID_SIZE; j++) g.board[i][GRID_SIZE - 1 - j] = line[j];
                }
                break;

            case Direction::UP:
                for (int j = 0; j < GRID_SIZE; j++) line[j] = g.board[j][i];
                if (slide_and_merge(line, &merge_score)) {
                    changed = true;
                    for (int j = 0; j < GRID_SIZE; j++) g.board[j][i] = line[j];
                }
                break;

            case Direction::DOWN:
                for (int j = 0; j < GRID_SIZE; j++) line[j] = g.board[GRID_SIZE - 1 - j][i];
                if (slide_and_merge(line, &merge_score)) {
                    changed = true;
                    for (int j = 0; j < GRID_SIZE; j++) g.board[GRID_SIZE - 1 - j][i] = line[j];
                }
                break;
        }
    }

    g.score += merge_score;
    return changed;
}

static bool has_moves(void) {
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            if (g.board[r][c] == 0) return true;
            if (c < GRID_SIZE - 1 && g.board[r][c] == g.board[r][c + 1]) return true;
            if (r < GRID_SIZE - 1 && g.board[r][c] == g.board[r + 1][c]) return true;
        }
    }
    return false;
}

static bool check_win(void) {
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            if (g.board[r][c] == 2048) return true;
        }
    }
    return false;
}

// ─── UI helpers ──────────────────────────────────────────────────────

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
    lv_label_set_text(g.lbl_score_val, buf);

    snprintf(buf, sizeof(buf), "%d", g.best);
    lv_label_set_text(g.lbl_best_val, buf);
}

static void update_board_ui(void) {
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            int val = g.board[r][c];
            TileStyle style = tile_style_for(val);

            lv_obj_set_style_bg_color(g.tiles[r][c], lv_color_hex(style.bg), 0);

            if (val == 0) {
                lv_label_set_text(g.tile_labels[r][c], "");
            } else {
                char buf[8];
                snprintf(buf, sizeof(buf), "%d", val);
                lv_label_set_text(g.tile_labels[r][c], buf);
                lv_obj_set_style_text_color(g.tile_labels[r][c], lv_color_hex(style.fg), 0);

                if (val >= 128) {
                    lv_obj_set_style_text_font(g.tile_labels[r][c], &lv_font_montserrat_14, 0);
                } else {
                    lv_obj_set_style_text_font(g.tile_labels[r][c], &lv_font_montserrat_20, 0);
                }
            }
        }
    }
}

// ─── Game state management ───────────────────────────────────────────

static void new_game(void) {
    memset(g.board, 0, sizeof(g.board));
    g.score = 0;
    g.won_acknowledged = false;
    spawn_tile();
    spawn_tile();
    update_board_ui();
    update_hud();
    hide_overlay();
    g.state = GameState::PLAYING;
}

static void handle_move(Direction dir) {
    if (g.state != GameState::PLAYING) return;

    if (!move_board(dir)) return;

    if (g.score > g.best) {
        g.best = g.score;
    }

    spawn_tile();
    update_board_ui();
    update_hud();

    if (!g.won_acknowledged && check_win()) {
        g.state = GameState::WON;
        show_overlay("You Win!", "Continue");
        return;
    }

    if (!has_moves()) {
        g.state = GameState::GAME_OVER;
        char buf[48];
        snprintf(buf, sizeof(buf), "Game Over!\nScore: %d", g.score);
        show_overlay(buf, "Try Again");
    }
}

// ─── Event callbacks ─────────────────────────────────────────────────

static void game_touch_cb(lv_event_t* e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t* indev = lv_indev_active();
    if (indev == NULL) return;

    lv_point_t point;
    lv_indev_get_point(indev, &point);

    if (code == LV_EVENT_PRESSED) {
        g.touch_start_x = point.x;
        g.touch_start_y = point.y;
    } else if (code == LV_EVENT_RELEASED) {
        int dx = point.x - g.touch_start_x;
        int dy = point.y - g.touch_start_y;
        int abs_dx = dx < 0 ? -dx : dx;
        int abs_dy = dy < 0 ? -dy : dy;
        int magnitude = abs_dx > abs_dy ? abs_dx : abs_dy;

        if (magnitude > SWIPE_THRESHOLD) {
            Direction dir;
            if (abs_dx > abs_dy) {
                dir = dx > 0 ? Direction::RIGHT : Direction::LEFT;
            } else {
                dir = dy > 0 ? Direction::DOWN : Direction::UP;
            }
            handle_move(dir);
        }
    }
}

static void menu_play_cb(lv_event_t* e) {
    (void)e;
    lv_screen_load(g.game_screen);
    new_game();
}

static void menu_help_cb(lv_event_t* e) {
    (void)e;
    lv_screen_load(g.help_screen);
}

static void help_back_cb(lv_event_t* e) {
    (void)e;
    lv_screen_load(g.menu_screen);
}

static void overlay_btn_cb(lv_event_t* e) {
    (void)e;
    switch (g.state) {
        case GameState::WON:
            g.won_acknowledged = true;
            g.state = GameState::PLAYING;
            hide_overlay();
            break;
        case GameState::GAME_OVER:
            new_game();
            break;
        default:
            break;
    }
}

static void new_game_btn_cb(lv_event_t* e) {
    (void)e;
    new_game();
}

// ─── Screen creation ─────────────────────────────────────────────────

static void create_menu_screen(void) {
    g.menu_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g.menu_screen, lv_color_hex(0xFAF8EF), 0);

    lv_obj_t* title = lv_label_create(g.menu_screen);
    lv_label_set_text(title, "2048");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x776E65), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 120);

    lv_obj_t* btn_play = lv_btn_create(g.menu_screen);
    lv_obj_set_size(btn_play, 160, 50);
    lv_obj_align(btn_play, LV_ALIGN_CENTER, 0, 20);
    lv_obj_set_style_bg_color(btn_play, lv_color_hex(0x8F7A66), 0);
    lv_obj_set_style_radius(btn_play, 8, 0);
    lv_obj_add_event_cb(btn_play, menu_play_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* lbl_play = lv_label_create(btn_play);
    lv_label_set_text(lbl_play, "PLAY");
    lv_obj_set_style_text_font(lbl_play, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_play, lv_color_hex(0xF9F6F2), 0);
    lv_obj_center(lbl_play);

    lv_obj_t* btn_help = lv_btn_create(g.menu_screen);
    lv_obj_set_size(btn_help, 160, 50);
    lv_obj_align(btn_help, LV_ALIGN_CENTER, 0, 90);
    lv_obj_set_style_bg_color(btn_help, lv_color_hex(0xBBADA0), 0);
    lv_obj_set_style_radius(btn_help, 8, 0);
    lv_obj_add_event_cb(btn_help, menu_help_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* lbl_help = lv_label_create(btn_help);
    lv_label_set_text(lbl_help, "HELP");
    lv_obj_set_style_text_font(lbl_help, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_help, lv_color_hex(0xF9F6F2), 0);
    lv_obj_center(lbl_help);
}

static void create_help_screen(void) {
    g.help_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g.help_screen, lv_color_hex(0xFAF8EF), 0);

    lv_obj_t* title = lv_label_create(g.help_screen);
    lv_label_set_text(title, "HOW TO PLAY");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x776E65), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 30);

    lv_obj_t* instructions = lv_label_create(g.help_screen);
    lv_label_set_text(instructions,
                      "Swipe up, down, left,\n"
                      "or right to move tiles.\n\n"
                      "When two tiles with the\n"
                      "same number touch, they\n"
                      "merge into one!\n\n"
                      "Combine tiles to reach\n"
                      "the 2048 tile to win.\n\n"
                      "The game ends when no\n"
                      "more moves are possible.");
    lv_obj_set_style_text_font(instructions, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(instructions, lv_color_hex(0x776E65), 0);
    lv_obj_set_style_text_align(instructions, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(instructions, LV_ALIGN_CENTER, 0, -10);

    lv_obj_t* btn_back = lv_btn_create(g.help_screen);
    lv_obj_set_size(btn_back, 160, 50);
    lv_obj_align(btn_back, LV_ALIGN_BOTTOM_MID, 0, -40);
    lv_obj_set_style_bg_color(btn_back, lv_color_hex(0x8F7A66), 0);
    lv_obj_set_style_radius(btn_back, 8, 0);
    lv_obj_add_event_cb(btn_back, help_back_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* lbl_back = lv_label_create(btn_back);
    lv_label_set_text(lbl_back, "BACK");
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_back, lv_color_hex(0xF9F6F2), 0);
    lv_obj_center(lbl_back);
}

static void create_game_screen(void) {
    g.game_screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(g.game_screen, lv_color_hex(0xFAF8EF), 0);
    lv_obj_remove_flag(g.game_screen, LV_OBJ_FLAG_SCROLLABLE);

    // ── HUD ──
    lv_obj_t* hud = lv_obj_create(g.game_screen);
    lv_obj_remove_style_all(hud);
    lv_obj_set_size(hud, SCREEN_W, HUD_HEIGHT);
    lv_obj_set_pos(hud, 0, 0);
    lv_obj_set_style_bg_opa(hud, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(hud, lv_color_hex(0xFAF8EF), 0);
    lv_obj_remove_flag(hud, LV_OBJ_FLAG_SCROLLABLE);

    // Score box
    lv_obj_t* score_box = lv_obj_create(hud);
    lv_obj_remove_style_all(score_box);
    lv_obj_set_size(score_box, 90, 44);
    lv_obj_set_pos(score_box, 10, 8);
    lv_obj_set_style_bg_opa(score_box, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(score_box, lv_color_hex(0xBBADA0), 0);
    lv_obj_set_style_radius(score_box, 6, 0);
    lv_obj_remove_flag(score_box, LV_OBJ_FLAG_SCROLLABLE);

    g.lbl_score = lv_label_create(score_box);
    lv_label_set_text(g.lbl_score, "SCORE");
    lv_obj_set_style_text_color(g.lbl_score, lv_color_hex(0xEEE4DA), 0);
    lv_obj_set_style_text_font(g.lbl_score, &lv_font_montserrat_14, 0);
    lv_obj_align(g.lbl_score, LV_ALIGN_TOP_MID, 0, 2);

    g.lbl_score_val = lv_label_create(score_box);
    lv_label_set_text(g.lbl_score_val, "0");
    lv_obj_set_style_text_color(g.lbl_score_val, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(g.lbl_score_val, &lv_font_montserrat_14, 0);
    lv_obj_align(g.lbl_score_val, LV_ALIGN_BOTTOM_MID, 0, -2);

    // Best box
    lv_obj_t* best_box = lv_obj_create(hud);
    lv_obj_remove_style_all(best_box);
    lv_obj_set_size(best_box, 90, 44);
    lv_obj_set_pos(best_box, 110, 8);
    lv_obj_set_style_bg_opa(best_box, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(best_box, lv_color_hex(0xBBADA0), 0);
    lv_obj_set_style_radius(best_box, 6, 0);
    lv_obj_remove_flag(best_box, LV_OBJ_FLAG_SCROLLABLE);

    g.lbl_best = lv_label_create(best_box);
    lv_label_set_text(g.lbl_best, "BEST");
    lv_obj_set_style_text_color(g.lbl_best, lv_color_hex(0xEEE4DA), 0);
    lv_obj_set_style_text_font(g.lbl_best, &lv_font_montserrat_14, 0);
    lv_obj_align(g.lbl_best, LV_ALIGN_TOP_MID, 0, 2);

    g.lbl_best_val = lv_label_create(best_box);
    lv_label_set_text(g.lbl_best_val, "0");
    lv_obj_set_style_text_color(g.lbl_best_val, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_font(g.lbl_best_val, &lv_font_montserrat_14, 0);
    lv_obj_align(g.lbl_best_val, LV_ALIGN_BOTTOM_MID, 0, -2);

    // New Game button
    lv_obj_t* btn_new = lv_btn_create(hud);
    lv_obj_set_size(btn_new, 90, 34);
    lv_obj_align(btn_new, LV_ALIGN_RIGHT_MID, -10, 0);
    lv_obj_set_style_bg_color(btn_new, lv_color_hex(0x8F7A66), 0);
    lv_obj_set_style_radius(btn_new, 6, 0);
    lv_obj_add_event_cb(btn_new, new_game_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t* lbl_new = lv_label_create(btn_new);
    lv_label_set_text(lbl_new, "NEW");
    lv_obj_set_style_text_font(lbl_new, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl_new, lv_color_hex(0xF9F6F2), 0);
    lv_obj_center(lbl_new);

    // ── Grid background ──
    g.grid_bg = lv_obj_create(g.game_screen);
    lv_obj_remove_style_all(g.grid_bg);
    lv_obj_set_size(g.grid_bg, SCREEN_W, SCREEN_W);
    lv_obj_set_pos(g.grid_bg, 0, GRID_Y);
    lv_obj_set_style_bg_opa(g.grid_bg, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(g.grid_bg, lv_color_hex(0xBBADA0), 0);
    lv_obj_set_style_radius(g.grid_bg, 8, 0);
    lv_obj_remove_flag(g.grid_bg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g.grid_bg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g.grid_bg, game_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g.grid_bg, game_touch_cb, LV_EVENT_RELEASED, NULL);

    // ── Tiles ──
    for (int r = 0; r < GRID_SIZE; r++) {
        for (int c = 0; c < GRID_SIZE; c++) {
            int x = GRID_PAD + c * (TILE_SIZE + TILE_GAP);
            int y = GRID_PAD + r * (TILE_SIZE + TILE_GAP);

            lv_obj_t* tile = lv_obj_create(g.grid_bg);
            lv_obj_remove_style_all(tile);
            lv_obj_set_size(tile, TILE_SIZE, TILE_SIZE);
            lv_obj_set_pos(tile, x, y);
            lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(tile, lv_color_hex(0xCDC1B4), 0);
            lv_obj_set_style_radius(tile, 6, 0);
            lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(tile, LV_OBJ_FLAG_EVENT_BUBBLE);

            lv_obj_t* label = lv_label_create(tile);
            lv_label_set_text(label, "");
            lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
            lv_obj_center(label);

            g.tiles[r][c] = tile;
            g.tile_labels[r][c] = label;
        }
    }

    // ── Overlay (win / game over) ──
    g.overlay = lv_obj_create(g.grid_bg);
    lv_obj_remove_style_all(g.overlay);
    lv_obj_set_size(g.overlay, SCREEN_W - 40, 180);
    lv_obj_align(g.overlay, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_opa(g.overlay, LV_OPA_80, 0);
    lv_obj_set_style_bg_color(g.overlay, lv_color_hex(0xFAF8EF), 0);
    lv_obj_set_style_radius(g.overlay, 12, 0);
    lv_obj_remove_flag(g.overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g.overlay, LV_OBJ_FLAG_HIDDEN);

    g.overlay_label = lv_label_create(g.overlay);
    lv_label_set_text(g.overlay_label, "");
    lv_obj_set_style_text_color(g.overlay_label, lv_color_hex(0x776E65), 0);
    lv_obj_set_style_text_font(g.overlay_label, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(g.overlay_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g.overlay_label, LV_ALIGN_TOP_MID, 0, 30);

    g.overlay_btn = lv_btn_create(g.overlay);
    lv_obj_set_size(g.overlay_btn, 140, 44);
    lv_obj_align(g.overlay_btn, LV_ALIGN_BOTTOM_MID, 0, -25);
    lv_obj_set_style_bg_color(g.overlay_btn, lv_color_hex(0x8F7A66), 0);
    lv_obj_set_style_radius(g.overlay_btn, 8, 0);
    lv_obj_add_event_cb(g.overlay_btn, overlay_btn_cb, LV_EVENT_CLICKED, NULL);

    g.overlay_btn_label = lv_label_create(g.overlay_btn);
    lv_label_set_text(g.overlay_btn_label, "");
    lv_obj_set_style_text_font(g.overlay_btn_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(g.overlay_btn_label, lv_color_hex(0xF9F6F2), 0);
    lv_obj_center(g.overlay_btn_label);
}

// ─── Entry point ─────────────────────────────────────────────────────

void game_2048_start(void) {
    ESP_LOGI(TAG, "Starting 2048");
    memset(&g, 0, sizeof(g));

    create_menu_screen();
    create_help_screen();
    create_game_screen();

    lv_screen_load(g.menu_screen);
    g.state = GameState::MENU;
}
