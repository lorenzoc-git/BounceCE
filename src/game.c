#include "bounce.h"
#include "gfx/gfx.h"
#include <keypadc.h>
#include <fileioc.h>
#include <string.h>
#include <stdio.h>

#define SAVE_NAME "BounceSV"
#define SAVE_MAGIC 0xB1

typedef struct {
    uint8_t magic;
    uint8_t best_level;
    int32_t best_score;
    int8_t saved_valid;
    int8_t saved_lives;
    uint8_t saved_rings;
    uint8_t saved_level;
    uint8_t saved_size;
    int32_t saved_score;
} save_t;

static int state = ST_DISCLAIMER;
static const char disclaimer[] =
    "This software is an unofficial, non commercial fan port and is not affiliated with Nokia. "
    "All rights to the original Bounce game, trademarks, and assets belong exclusively to Nokia.";
static int menu_index;
static int menu_count;
static int instr_page;
static bool has_continue;
static uint8_t best_level = 1;
static int32_t best_score;
static bool new_best;
static int32_t last_score;
static bool app_running = true;
static uint8_t prev_keys[8];
static uint8_t edge_keys[8];
/* Held keys stay masked after a press is handled until they are released,
 * so keypad bounce cannot fire the same menu/cheat action twice. */
static uint8_t held_mask[8];
static uint8_t cheat_q[8];
static uint8_t cheat_qn;
static save_t save;

static void build_menu(void);

/* Sample the keypad often; brief taps between game ticks still count. */
void game_poll_keys(void)
{
    uint8_t i;
    uint8_t rising[8];

    for (i = 1; i <= 7; i++) {
        uint8_t cur = (uint8_t)kb_Data[i];
        uint8_t unmasked;

        held_mask[i] &= cur;
        unmasked = (uint8_t)(cur & ~held_mask[i]);
        /* Any sample while down latches until handled — not only rising edges —
         * so a tap that begins during a long blit still counts if we see it once. */
        edge_keys[i] |= unmasked;
        rising[i] = (uint8_t)(unmasked & ~prev_keys[i]);
        prev_keys[i] = cur;
    }
    /* Queue 7/8/9 on rising edges so a repeated digit (the final 99) is kept. */
    if ((rising[3] & (uint8_t)(kb_Key7 & 0xFF)) && cheat_qn < (uint8_t)sizeof(cheat_q)) {
        cheat_q[cheat_qn++] = 7;
    }
    if ((rising[4] & (uint8_t)(kb_Key8 & 0xFF)) && cheat_qn < (uint8_t)sizeof(cheat_q)) {
        cheat_q[cheat_qn++] = 8;
    }
    if ((rising[5] & (uint8_t)(kb_Key9 & 0xFF)) && cheat_qn < (uint8_t)sizeof(cheat_q)) {
        cheat_q[cheat_qn++] = 9;
    }
}

bool game_ui_input_pending(void)
{
    uint8_t i;

    if (cheat_qn) {
        return true;
    }
    for (i = 1; i <= 7; i++) {
        if (edge_keys[i]) {
            return true;
        }
    }
    return false;
}

static bool just_pressed(kb_lkey_t key)
{
    uint8_t group = key >> 8;
    uint8_t bit = key & 0xFF;
    return (edge_keys[group] & bit) != 0;
}

static void clear_key_edges(void)
{
    uint8_t i;

    for (i = 1; i <= 7; i++) {
        edge_keys[i] = 0;
        /* Ignore still-down keys until release; drop any bounce edge. */
        held_mask[i] = prev_keys[i];
    }
    cheat_qn = 0;
}

static void format_pct_u(char *dst, const char *fmt, int value)
{
    const char *p = fmt;
    char *o = dst;
    while (*p) {
        if (p[0] == '%' && p[1] == 'U') {
            o += sprintf(o, "%d", value);
            p += 2;
        } else {
            *o++ = *p++;
        }
    }
    *o = 0;
}

static void print_centered(const char *s, int y)
{
    int w = gfx_GetStringWidth(s);
    gfx_PrintStringXY(s, (GFX_LCD_WIDTH - w) / 2, y);
}

static void print_outlined(const char *s, int x, int y, int scale, uint8_t fg)
{
    int dx, dy;

    gfx_SetTextScale(scale, scale);
    /* Black is the normal transparent text color, so it would not be drawn. */
    gfx_SetTextTransparentColor(PAL_TRANS);
    gfx_SetTextBGColor(PAL_TRANS);
    gfx_SetTextFGColor(PAL_BLACK);
    for (dy = -scale; dy <= scale; dy += scale) {
        for (dx = -scale; dx <= scale; dx += scale) {
            if (dx || dy) {
                gfx_PrintStringXY(s, x + dx, y + dy);
            }
        }
    }
    gfx_SetTextFGColor(fg);
    gfx_PrintStringXY(s, x, y);
    gfx_SetTextTransparentColor(PAL_BLACK);
    gfx_SetTextBGColor(PAL_BLACK);
    gfx_SetTextScale(1, 1);
}

static void print_centered_outline(const char *s, int y, int scale)
{
    int w;

    gfx_SetTextScale(scale, scale);
    w = gfx_GetStringWidth(s);
    gfx_SetTextScale(1, 1);
    print_outlined(s, (GFX_LCD_WIDTH - w) / 2, y, scale, PAL_TEXT);
}

/* "Level 11" at 2x, plus the outline. Drawn once, then blitted. */
#define LEVEL_BANNER_W 136
#define LEVEL_BANNER_H 20
static uint8_t level_banner_px[2 + LEVEL_BANNER_W * LEVEL_BANNER_H];
static int level_banner_level = -1;
static int level_banner_x;
static int level_banner_y;

static void draw_level_banner(void)
{
    char text[16];
    gfx_sprite_t *spr = (gfx_sprite_t *)level_banner_px;
    const int scale = 2;
    int tw, w, h, x, y;

    if (level_banner_level == g.mLevelNum) {
        gfx_TransparentSprite_NoClip(spr, level_banner_x, level_banner_y);
        return;
    }

    format_pct_u(text, g_strings[STR_LEVEL], g.mLevelNum);
    gfx_SetTextScale(scale, scale);
    tw = (int)gfx_GetStringWidth(text);
    gfx_SetTextScale(1, 1);
    w = tw + scale * 2;
    h = 8 * scale + scale * 2;
    x = OFFSET_X + (LCD_GAME_W - tw) / 2 - scale;
    y = OFFSET_Y + (LCD_GAME_H - 8 * scale) / 2 - scale;
    if (w > LEVEL_BANNER_W || h > LEVEL_BANNER_H || x < 0 || y < 0) {
        print_outlined(text, x + scale, y + scale, scale, PAL_TEXT);
        return;
    }

    gfx_SetColor(PAL_TRANS);
    gfx_FillRectangle_NoClip((uint24_t)x, (uint8_t)y, (uint24_t)w, (uint8_t)h);
    print_outlined(text, x + scale, y + scale, scale, PAL_TEXT);
    spr->width = (uint8_t)w;
    spr->height = (uint8_t)h;
    gfx_GetSprite(spr, x, y);
    level_banner_x = x;
    level_banner_y = y;
    level_banner_level = g.mLevelNum;
}

static bool pixel_is_sky(uint8_t index)
{
    uint16_t c = ((const uint16_t *)global_palette)[index];
    unsigned r = (c >> 10) & 31;
    unsigned g = (c >> 5) & 31;
    unsigned b = c & 31;

    return b >= 24 && g >= 20 && r + 4 <= b && g + 6 >= b;
}

static void draw_gem_marker(int x, int y)
{
    uint8_t buf[2 + tile_10_width * tile_10_height];
    gfx_sprite_t *gem = (gfx_sprite_t *)buf;
    int i, n;

    gem->width = tile_10->width;
    gem->height = tile_10->height;
    n = (int)gem->width * (int)gem->height;
    for (i = 0; i < n; i++) {
        uint8_t p = tile_10->data[i];
        gem->data[i] = pixel_is_sky(p) ? (uint8_t)PAL_TRANS : p;
    }
    gfx_TransparentSprite(gem, x, y);
}

void add_score(int amount)
{
    g.mScore += amount;
}

void check_records(void)
{
    last_score = g.mScore;
    if (g.mLevelNum > best_level) {
        best_level = (uint8_t)g.mLevelNum;
    }
    if (g.mScore > best_score) {
        best_score = g.mScore;
        new_best = true;
    }
    save_progress();
}

void load_progress(void)
{
    uint8_t slot = ti_Open(SAVE_NAME, "r");
    memset(&save, 0, sizeof(save));
    best_level = 1;
    best_score = 0;
    save.saved_valid = GAME_DATA_INVALID;
    if (slot) {
        ti_Read(&save, sizeof(save), 1, slot);
        ti_Close(slot);
        if (save.magic == SAVE_MAGIC) {
            best_level = save.best_level ? save.best_level : 1;
            best_score = save.best_score;
        }
    }
    has_continue = (save.magic == SAVE_MAGIC && save.saved_valid == GAME_DATA_VALID);
}

void save_progress(void)
{
    uint8_t slot = ti_Open(SAVE_NAME, "w");
    if (!slot) {
        return;
    }
    save.magic = SAVE_MAGIC;
    save.best_level = best_level;
    save.best_score = best_score;
    if (state == ST_PLAYING) {
        save.saved_valid = GAME_DATA_VALID;
        save.saved_lives = (int8_t)g.numLives;
        save.saved_rings = (uint8_t)g.numRings;
        save.saved_level = (uint8_t)g.mLevelNum;
        save.saved_size = (uint8_t)g.ball.mBallSize;
        save.saved_score = g.mScore;
    }
    ti_Write(&save, sizeof(save), 1, slot);
    ti_SetArchiveStatus(true, slot);
    ti_Close(slot);
}

void game_reset(int level_num)
{
    g.mLevelNum = level_num;
    g.numRings = 0;
    g.numLives = 3;
    g.mScore = 0;
    g.mLeaveGame = false;
    g.mOpenExitFlag = false;
    g.mCheat = false;
    g.mInvincible = false;
    g.mCheatSeq = 0;
    create_new_level();
}

void game_init(void)
{
    tiles_init();
    load_progress();
    game_poll_keys();
    clear_key_edges();
    state = ST_DISCLAIMER;
    menu_index = 0;
    build_menu();
    preload_menu_background();
}

static void build_menu(void)
{
    has_continue = (save.saved_valid == GAME_DATA_VALID) || (state == ST_PAUSED);
    menu_count = has_continue ? 4 : 3;
    if (menu_index >= menu_count) {
        menu_index = 0;
    }
}

static const char *menu_item(int i)
{
    int n = i;
    if (!has_continue) {
        n++;
    }
    switch (n) {
        case 0: return g_strings[STR_CONTINUE];
        case 1: return g_strings[STR_NEW_GAME];
        case 2: return g_strings[STR_HIGH_SCORES];
        default: return g_strings[STR_INSTRUCTIONS];
    }
}

static void start_playing(int level, bool reset)
{
    invalidate_menu_background();
    if (reset) {
        game_reset(level);
        new_best = false;
    } else if (state != ST_PAUSED && save.saved_valid == GAME_DATA_VALID) {
        game_reset(save.saved_level);
        g.numLives = save.saved_lives;
        g.numRings = save.saved_rings;
        g.mScore = save.saved_score;
    }
    state = ST_PLAYING;
    playfield_entered();
}

static void handle_cheat_key(int digit)
{
    if (digit == 7) {
        if (g.mCheatSeq == 0 || g.mCheatSeq == 2) {
            g.mCheatSeq++;
        } else {
            g.mCheatSeq = 0;
        }
    } else if (digit == 8) {
        if (g.mCheatSeq == 1 || g.mCheatSeq == 3) {
            g.mCheatSeq++;
        } else if (g.mCheatSeq == 5) {
            g.mInvincible = true;
            g.mCheatSeq = 0;
        } else {
            g.mCheatSeq = 0;
        }
    } else if (digit == 9) {
        if (g.mCheatSeq == 4) {
            g.mCheatSeq++;
        } else if (g.mCheatSeq == 5) {
            g.mCheat = true;
            g.mCheatSeq = 0;
        } else {
            g.mCheatSeq = 0;
        }
    }
}

bool game_is_playing(void)
{
    return state == ST_PLAYING;
}

void game_handle_input(void)
{
    game_poll_keys();

    if (state == ST_PLAYING) {
        g.ball.direction = 0;
        if (kb_IsDown(kb_KeyLeft) || kb_IsDown(kb_Key4)) {
            g.ball.direction |= MOVE_LEFT;
        }
        if (kb_IsDown(kb_KeyRight) || kb_IsDown(kb_Key6)) {
            g.ball.direction |= MOVE_RIGHT;
        }
        if (kb_IsDown(kb_KeyUp) || kb_IsDown(kb_Key2) || kb_IsDown(kb_Key2nd)) {
            g.ball.direction |= MOVE_UP;
        }
        if (kb_IsDown(kb_KeyDown)) {
            g.ball.direction |= MOVE_DOWN;
        }
        if (just_pressed(kb_KeyClear) || just_pressed(kb_KeyMode)) {
            save.saved_valid = GAME_DATA_VALID;
            save.saved_lives = (int8_t)g.numLives;
            save.saved_rings = (uint8_t)g.numRings;
            save.saved_level = (uint8_t)g.mLevelNum;
            save.saved_size = (uint8_t)g.ball.mBallSize;
            save.saved_score = g.mScore;
            state = ST_PAUSED;
            menu_index = 0;
            build_menu();
        }
        {
            uint8_t qi;
            for (qi = 0; qi < cheat_qn; qi++) {
                handle_cheat_key(cheat_q[qi]);
            }
        }
        if (g.mCheat && just_pressed(kb_Key1)) {
            g.mLevelNum--;
            if (g.mLevelNum < 1) {
                g.mLevelNum = MAX_LEVEL;
            }
            g.mLoadLevelFlag = true;
        }
        if (g.mCheat && just_pressed(kb_Key3)) {
            g.mLevelNum++;
            if (g.mLevelNum > MAX_LEVEL) {
                g.mLevelNum = 1;
            }
            g.mLoadLevelFlag = true;
        }
        /* Phone #: (-) sits where # does on a numpad. */
        if (g.mCheat && just_pressed(kb_KeyChs)) {
            g.ball.gravBonusCntr = BONUS_DURATION;
        }
        if (g.mCheat && just_pressed(kb_Key5)) {
            g.mLeaveGame = true;
        }
        clear_key_edges();
        return;
    }

    if (state == ST_DISCLAIMER) {
        if (just_pressed(kb_Key2nd) || just_pressed(kb_KeyEnter) || just_pressed(kb_KeyClear)) {
            state = ST_MENU;
            menu_index = 0;
            build_menu();
        }
        clear_key_edges();
        return;
    }

    if (just_pressed(kb_KeyDel) && (state == ST_MENU || state == ST_PAUSED)) {
        save_progress();
        app_running = false;
        clear_key_edges();
        return;
    }

    if (state == ST_MENU || state == ST_PAUSED || state == ST_LEVEL_SELECT) {
        int max = (state == ST_LEVEL_SELECT) ? best_level : menu_count;
        if (just_pressed(kb_KeyUp)) {
            menu_index = (menu_index + max - 1) % max;
        }
        if (just_pressed(kb_KeyDown)) {
            menu_index = (menu_index + 1) % max;
        }
        if (just_pressed(kb_Key2nd) || just_pressed(kb_KeyEnter)) {
            if (state == ST_LEVEL_SELECT) {
                start_playing(menu_index + 1, true);
            } else {
                int choice = menu_index;
                if (!has_continue) {
                    choice++;
                }
                if (choice == 0) {
                    start_playing(g.mLevelNum ? g.mLevelNum : 1, false);
                } else if (choice == 1) {
                    if (best_level > 1) {
                        state = ST_LEVEL_SELECT;
                        menu_index = 0;
                    } else {
                        start_playing(1, true);
                    }
                } else if (choice == 2) {
                    state = ST_HIGH_SCORE;
                } else {
                    state = ST_INSTRUCTIONS;
                    instr_page = 0;
                }
            }
        }
        if (just_pressed(kb_KeyClear) && state == ST_LEVEL_SELECT) {
            state = ST_MENU;
            menu_index = 0;
            build_menu();
        }
    } else if (state == ST_INSTRUCTIONS) {
        if (just_pressed(kb_Key2nd) || just_pressed(kb_KeyEnter) || just_pressed(kb_KeyRight)) {
            instr_page++;
            if (instr_page > 5) {
                state = ST_MENU;
                build_menu();
            }
        }
        if (just_pressed(kb_KeyClear) || just_pressed(kb_KeyLeft)) {
            if (instr_page == 0) {
                state = ST_MENU;
                build_menu();
            } else {
                instr_page--;
            }
        }
    } else if (state == ST_HIGH_SCORE || state == ST_GAME_OVER) {
        if (just_pressed(kb_Key2nd) || just_pressed(kb_KeyEnter) || just_pressed(kb_KeyClear)) {
            if (state == ST_GAME_OVER) {
                save.saved_valid = GAME_DATA_INVALID;
            }
            state = ST_MENU;
            menu_index = 0;
            build_menu();
        }
    } else if (state == ST_LEVEL_COMPLETE) {
        if (just_pressed(kb_Key2nd) || just_pressed(kb_KeyEnter) || just_pressed(kb_KeyClear)) {
            state = ST_PLAYING;
            playfield_entered();
        }
    }

    clear_key_edges();
}

static void playing_step(void)
{
    int left, right;

    if (g.mLoadLevelFlag) {
        create_new_level();
        return;
    }
    if (g.mLevelDisCntr) {
        g.mLevelDisCntr--;
    }
    if (g.ball.yPos < 0 || g.ball.yPos > 96) {
        screen_flip();
    } else {
        ball_update();
        test_scroll(g.ball.xPos, g.ball.xOffset);
    }
    if (g.ball.ballState == BALL_STATE_DEAD) {
        if (g.numLives < 0) {
            check_records();
            state = ST_GAME_OVER;
            return;
        }
        {
            int rx = g.ball.respawnX;
            int ry = g.ball.respawnY;
            int rs = g.ball.respawnSize;
            create_buffer_focused((rx * 12) + (rs >> 1), (ry * 12) + (rs >> 1), rs, 0, 0);
            g.ball.respawnX = rx;
            g.ball.respawnY = ry;
            g.ball.respawnSize = rs;
        }
    }
    if (g.mNumMoveObj) {
        update_moving_spikes();
    }
    if (g.numRings == g.mTotalNumRings) {
        g.mOpenExitFlag = true;
    }
    if (g.mOpenExitFlag && g.mExitPos != -1) {
        left = g.leftDrawEdge;
        right = g.rightDrawEdge;
        if (g.mExitPos <= g.divisorLine) {
            if (g.leftDrawEdge > g.divisorLine) {
                left = g.leftDrawEdge - BUFFER_WIDTH;
            }
            if (g.rightDrawEdge > g.divisorLine) {
                right = g.rightDrawEdge - BUFFER_WIDTH;
            }
        }
        if (g.mExitPos > g.divisorLine) {
            if (g.leftDrawEdge < g.divisorLine) {
                left = g.leftDrawEdge + BUFFER_WIDTH;
            }
            if (g.rightDrawEdge < g.divisorLine) {
                right = g.rightDrawEdge + BUFFER_WIDTH;
            }
        }
        if (g.mExitPos >= left && g.mExitPos <= right) {
            if (g.mOpenFlag) {
                g.mExitPos = -1;
                g.mOpenExitFlag = false;
            } else {
                open_exit();
            }
        }
    }
    g.bonusCntrValue = 0;
    if (g.ball.speedBonusCntr || g.ball.gravBonusCntr || g.ball.jumpBonusCntr) {
        g.bonusCntrValue = g.ball.speedBonusCntr;
        if (g.ball.gravBonusCntr > g.bonusCntrValue) {
            g.bonusCntrValue = g.ball.gravBonusCntr;
        }
        if (g.ball.jumpBonusCntr > g.bonusCntrValue) {
            g.bonusCntrValue = g.ball.jumpBonusCntr;
        }
    }
    scroll_buffer(g.ball.xPos, g.ball.xOffset, 16);
    if (g.mLeaveGame) {
        g.mLeaveGame = false;
        g.mOpenExitFlag = false;
        add_score(EXIT_POINTS);
        check_records();
        g.mLevelNum++;
        if (g.mLevelNum > MAX_LEVEL) {
            state = ST_GAME_OVER;
        } else {
            g.mLoadLevelFlag = true;
            state = ST_LEVEL_COMPLETE;
        }
    }
}

bool game_step(void)
{
    game_handle_input();
    if (!app_running) {
        return false;
    }
    switch (state) {
        case ST_PLAYING:
            playing_step();
            break;
        default:
            break;
    }
    return true;
}

#define HUD_LIFE_Y 193
#define HUD_RING_Y 216
#define HUD_MARGIN 12
#define HUD_SCORE_Y (LCD_GAME_H + 6)
#define HUD_SCORE_RIGHT (OFFSET_X + LCD_GAME_W - HUD_MARGIN)
/* ui_ring is opaque PAL_UI except for these columns. */
#define RING_ART_X 8
#define RING_ART_W 10

/* What the HUD in each LCD buffer shows, so a change repaints only its part. */
typedef struct {
    bool valid;
    int8_t lives;
    int8_t rings;
    int32_t score;
} hud_shown_t;
static hud_shown_t hud_shown[2];

/*
 * HUD score digits at 2x, cut once from print_outlined. Outlines and fills
 * are separate so every outline goes under every fill, as print_outlined
 * draws them; a neighbour's outline must not cover a digit.
 */
#define SCORE_SCALE 2
#define DIGIT_FILL_MAX 16
#define DIGIT_FILL_H (8 * SCORE_SCALE)
#define DIGIT_MAX_W (DIGIT_FILL_MAX + SCORE_SCALE * 2)
#define DIGIT_H (DIGIT_FILL_H + SCORE_SCALE * 2)
static uint8_t digit_outline_px[10][2 + DIGIT_MAX_W * DIGIT_H];
static uint8_t digit_fill_px[10][2 + DIGIT_FILL_MAX * DIGIT_FILL_H];
static uint8_t digit_adv[10];
static bool digits_ready;

/* Draws in the HUD area, so call it before the HUD is painted over. */
static void build_score_digits(void)
{
    char s[2] = { 0, 0 };
    const int x = OFFSET_X;
    const int y = LCD_GAME_H;
    int i, adv;

    for (i = 0; i < 10; i++) {
        gfx_sprite_t *outline = (gfx_sprite_t *)digit_outline_px[i];
        gfx_sprite_t *fill = (gfx_sprite_t *)digit_fill_px[i];

        s[0] = (char)('0' + i);
        gfx_SetTextScale(SCORE_SCALE, SCORE_SCALE);
        adv = (int)gfx_GetStringWidth(s);
        gfx_SetTextScale(1, 1);
        if (adv > DIGIT_FILL_MAX) {
            return;
        }
        digit_adv[i] = (uint8_t)adv;

        gfx_SetColor(PAL_TRANS);
        gfx_FillRectangle_NoClip(x, y, DIGIT_MAX_W, DIGIT_H);
        print_outlined(s, x + SCORE_SCALE, y + SCORE_SCALE, SCORE_SCALE, PAL_TEXT);
        outline->width = (uint8_t)(adv + SCORE_SCALE * 2);
        outline->height = DIGIT_H;
        gfx_GetSprite(outline, x, y);

        gfx_FillRectangle_NoClip(x, y, DIGIT_MAX_W, DIGIT_H);
        gfx_SetTextScale(SCORE_SCALE, SCORE_SCALE);
        gfx_SetTextTransparentColor(PAL_TRANS);
        gfx_SetTextBGColor(PAL_TRANS);
        gfx_SetTextFGColor(PAL_TEXT);
        gfx_PrintStringXY(s, x, y);
        gfx_SetTextTransparentColor(PAL_BLACK);
        gfx_SetTextBGColor(PAL_BLACK);
        gfx_SetTextScale(1, 1);
        fill->width = (uint8_t)adv;
        fill->height = DIGIT_FILL_H;
        gfx_GetSprite(fill, x, y);
    }
    digits_ready = true;
}

static int score_width(const char *s)
{
    int w = 0;

    if (!digits_ready) {
        gfx_SetTextScale(SCORE_SCALE, SCORE_SCALE);
        w = (int)gfx_GetStringWidth(s);
        gfx_SetTextScale(1, 1);
        return w;
    }
    for (; *s >= '0' && *s <= '9'; s++) {
        w += digit_adv[*s - '0'];
    }
    return w;
}

static void draw_score(const char *s, int x, int y)
{
    const char *p;
    int cx;

    if (!digits_ready) {
        print_outlined(s, x, y, SCORE_SCALE, PAL_TEXT);
        return;
    }
    cx = x;
    for (p = s; *p >= '0' && *p <= '9'; p++) {
        int d = *p - '0';
        gfx_TransparentSprite_NoClip((gfx_sprite_t *)digit_outline_px[d],
            cx - SCORE_SCALE, (uint8_t)(y - SCORE_SCALE));
        cx += digit_adv[d];
    }
    cx = x;
    for (p = s; *p >= '0' && *p <= '9'; p++) {
        int d = *p - '0';
        gfx_TransparentSprite_NoClip((gfx_sprite_t *)digit_fill_px[d], cx, (uint8_t)y);
        cx += digit_adv[d];
    }
}

static int hud_lives(void)
{
    return g.numLives < 0 ? 0 : (g.numLives > 5 ? 5 : g.numLives);
}

static int hud_rings(void)
{
    int remaining = g.mTotalNumRings - g.numRings;
    return remaining < 0 ? 0 : (remaining > 10 ? 10 : remaining);
}

/* Clear the right-aligned score region (digits plus outline margin). */
static void fill_score_box(void)
{
    const int box_x = HUD_SCORE_RIGHT - 8 * DIGIT_FILL_MAX - SCORE_SCALE;

    gfx_SetColor(PAL_UI);
    gfx_FillRectangle_NoClip(box_x, HUD_SCORE_Y - SCORE_SCALE,
        OFFSET_X + LCD_GAME_W - box_x, DIGIT_H);
}

static void paint_score(void)
{
    char buf[24];
    int x;

    sprintf(buf, "%08ld", (long)g.mScore);
    x = HUD_SCORE_RIGHT - score_width(buf);
    draw_score(buf, x, HUD_SCORE_Y);
}

static void paint_hud(void)
{
    int i, n;
    const int bar_area_h = GFX_LCD_HEIGHT - LCD_GAME_H;

    static bool digits_tried;

    if (!digits_tried) {
        digits_tried = true;
        build_score_digits();
    }
    gfx_SetColor(PAL_UI);
    gfx_FillRectangle_NoClip(OFFSET_X, LCD_GAME_H, LCD_GAME_W, bar_area_h);

    n = hud_lives();
    for (i = 0; i < n; i++) {
        gfx_TransparentSprite(ui_life, OFFSET_X + HUD_MARGIN + i * 22, HUD_LIFE_Y);
    }
    n = hud_rings();
    for (i = 0; i < n; i++) {
        gfx_TransparentSprite(ui_ring, OFFSET_X + HUD_MARGIN + i * 18, HUD_RING_Y);
    }
    paint_score();
}

static void draw_hud(void)
{
    int bar_h, bar_area_h, lives, rings, i;
    hud_shown_t *shown, *other;
    uint8_t buf;

    bar_area_h = GFX_LCD_HEIGHT - LCD_GAME_H;
    bar_h = 0;
    if (g.bonusCntrValue) {
        bar_h = (g.bonusCntrValue * (bar_area_h - 4)) / BONUS_DURATION;
        if (bar_h < 0) {
            bar_h = 0;
        }
    }

    if (g.mPaintUIFlag) {
        hud_shown[0].valid = false;
        hud_shown[1].valid = false;
        g.mPaintUIFlag = false;
    }

    buf = (&gfx_vbuffer[0][0] == gfx_vram) ? 0 : 1;
    shown = &hud_shown[buf];
    other = &hud_shown[buf ^ 1];
    lives = hud_lives();
    rings = hud_rings();

    if (!shown->valid || shown->lives != lives || shown->rings < rings) {
        paint_hud();
    } else {
        gfx_SetColor(PAL_UI);
        gfx_FillRectangle_NoClip(OFFSET_X + 2, LCD_GAME_H, 6, bar_area_h);
        for (i = rings; i < shown->rings; i++) {
            gfx_FillRectangle_NoClip(OFFSET_X + HUD_MARGIN + i * 18 + RING_ART_X, HUD_RING_Y,
                RING_ART_W, GFX_LCD_HEIGHT - HUD_RING_Y);
        }
        if (shown->score != g.mScore) {
            /* The visible buffer already has this score; copying is far
             * cheaper than drawing the digits again. */
            if (other->valid && other->score == g.mScore) {
                const int box_x = HUD_SCORE_RIGHT - 8 * DIGIT_FILL_MAX - SCORE_SCALE;

                gfx_BlitRectangle(gfx_screen, box_x, HUD_SCORE_Y - SCORE_SCALE,
                    OFFSET_X + LCD_GAME_W - box_x, DIGIT_H);
            } else {
                fill_score_box();
                paint_score();
            }
        }
    }
    shown->valid = true;
    shown->lives = (int8_t)lives;
    shown->rings = (int8_t)rings;
    shown->score = g.mScore;

    if (bar_h > 0) {
        gfx_SetColor(PAL_BONUS);
        gfx_FillRectangle_NoClip(OFFSET_X + 2, GFX_LCD_HEIGHT - 2 - bar_h, 6, bar_h);
    }
}

static int wrap_next_line(const char *s, int max_w, char *out, int out_max)
{
    const char *p = s;
    int n = 0;
    int last_space = -1;

    if (out_max < 2) {
        return 0;
    }
    out[0] = 0;
    if (!*p) {
        return 0;
    }

    while (*p && *p != '\n') {
        if (n + 1 >= out_max) {
            break;
        }
        out[n] = *p;
        out[n + 1] = 0;
        if ((int)gfx_GetStringWidth(out) > max_w) {
            out[n] = 0;
            break;
        }
        if (*p == ' ') {
            last_space = n;
        }
        n++;
        p++;
    }

    if (*p == '\n') {
        p++;
    } else if (*p && last_space > 0) {
        /* Leave the unfinished word for the next line. */
        n = last_space;
        out[n] = 0;
        p = s + last_space + 1;
    } else {
        out[n] = 0;
    }

    while (n > 0 && out[n - 1] == ' ') {
        out[--n] = 0;
    }
    if (p == s && *s) {
        out[0] = *s;
        out[1] = 0;
        return 1;
    }
    return (int)(p - s);
}

static void draw_wrapped(const char *s, int x, int y, int max_w, int max_y)
{
    char line[96];
    int start_y = y;
    const char *p = s;

    while (*p && start_y < max_y) {
        int used = wrap_next_line(p, max_w, line, (int)sizeof(line));
        if (used <= 0) {
            break;
        }
        if (line[0]) {
            print_outlined(line, x, start_y, 1, PAL_TEXT);
            start_y += 12;
        }
        p += used;
        while (*p == ' ') {
            p++;
        }
    }
}

static void draw_blue_panel(int x, int y, int w, int h)
{
    const int border = 2;

    gfx_SetColor(PAL_TEXT);
    gfx_FillRectangle(x - border, y - border, w + border * 2, h + border * 2);
    gfx_SetColor(PAL_UI);
    gfx_FillRectangle(x, y, w, h);
}

static void draw_front_menu(bool level_bg)
{
    int i;
    const int row_h = 18;
    const int box_x = 60;
    const int box_y = 70;
    const int text_x = 96;
    const int text_y0 = 80;

    if (level_bg) {
        blit_menu_background();
        game_poll_keys();
    }

    print_centered_outline(g_strings[STR_GAME_NAME], 28, 2);
    draw_blue_panel(box_x, box_y, 200, menu_count * row_h + 16);
    for (i = 0; i < menu_count; i++) {
        int y = text_y0 + i * row_h;
        if (i == menu_index) {
            draw_gem_marker(box_x + 12, y - 2);
        }
        print_outlined(menu_item(i), text_x, y, 1, PAL_TEXT);
    }
    game_poll_keys();
    gfx_SetTextFGColor(PAL_TEXT);
    gfx_SetTextBGColor(PAL_BLACK);
    if (level_bg) {
        paint_hud();
    } else {
        gfx_SetColor(PAL_UI);
        gfx_FillRectangle_NoClip(OFFSET_X, LCD_GAME_H, LCD_GAME_W,
            GFX_LCD_HEIGHT - LCD_GAME_H);
        print_centered_outline("Del: quit   2nd: select", 212, 1);
    }
}

static void draw_disclaimer(void)
{
    char line[96];
    const char *p = disclaimer;
    int y, used, lines, i;
    const int max_w = 280;
    const int line_h = 14;
    const char *scan;

    gfx_SetTextFGColor(PAL_TEXT);
    gfx_SetTextBGColor(PAL_BLACK);
    lines = 0;
    scan = disclaimer;
    while (*scan) {
        used = wrap_next_line(scan, max_w, line, (int)sizeof(line));
        if (used <= 0) {
            break;
        }
        lines++;
        scan += used;
        while (*scan == ' ') {
            scan++;
        }
    }
    y = (GFX_LCD_HEIGHT - lines * line_h) / 2 - 10;
    if (y < 24) {
        y = 24;
    }
    for (i = 0; i < lines && *p; i++) {
        used = wrap_next_line(p, max_w, line, (int)sizeof(line));
        if (used <= 0) {
            break;
        }
        print_centered(line, y);
        y += line_h;
        p += used;
        while (*p == ' ') {
            p++;
        }
    }
    print_centered("2nd: continue", 220);
}

void game_draw(void)
{
    int i;
    char buf[40];

    game_poll_keys();
    gfx_SetTextFGColor(PAL_TEXT);
    gfx_SetTextBGColor(PAL_BLACK);
    gfx_SetTextTransparentColor(PAL_BLACK);

    if (state != ST_PLAYING && state != ST_HIGH_SCORE && state != ST_INSTRUCTIONS
        && state != ST_PAUSED && state != ST_LEVEL_SELECT && state != ST_MENU
        && state != ST_LEVEL_COMPLETE && state != ST_GAME_OVER) {
        gfx_FillScreen(PAL_BLACK);
    }

    switch (state) {
        case ST_DISCLAIMER:
            draw_disclaimer();
            break;
        case ST_MENU:
            draw_front_menu(true);
            break;
        case ST_PAUSED:
            draw_playfield();
            game_poll_keys();
            draw_front_menu(false);
            break;
        case ST_LEVEL_SELECT: {
            const int n = best_level < 11 ? best_level : 11;
            const int row_h = n > 8 ? 12 : 14;
            const int box_x = 60;
            const int box_w = 200;
            const int box_h = n * row_h + 40;
            const int box_y = (LCD_GAME_H - box_h) / 2;
            const int text_x = 110;
            const int text_y0 = box_y + 32;

            blit_menu_background();
            game_poll_keys();
            draw_blue_panel(box_x, box_y, box_w, box_h);
            print_centered_outline(g_strings[STR_NEW_GAME], box_y + 8, 1);
            for (i = 0; i < n; i++) {
                int y = text_y0 + i * row_h;
                format_pct_u(buf, g_strings[STR_LEVEL], i + 1);
                if (i == menu_index) {
                    draw_gem_marker(box_x + 12, y - 2);
                }
                print_outlined(buf, text_x, y, 1,
                    i == menu_index ? PAL_BONUS : PAL_TEXT);
            }
            paint_hud();
            break;
        }
        case ST_INSTRUCTIONS: {
            const int panel_w = 296;
            const int panel_h = 156;
            const int panel_x = (GFX_LCD_WIDTH - panel_w) / 2;
            const int panel_y = 18;

            blit_menu_background();
            game_poll_keys();
            draw_blue_panel(panel_x, panel_y, panel_w, panel_h);
            print_centered_outline(g_strings[STR_INSTRUCTIONS], panel_y + 8, 1);
            draw_wrapped(g_strings[instr_page], panel_x + 12, panel_y + 28,
                panel_w - 24, panel_y + panel_h - 24);
            print_centered_outline("2nd: next   Clear: back",
                panel_y + panel_h - 18, 1);
            paint_hud();
            break;
        }
        case ST_HIGH_SCORE: {
            const int panel_w = 200;
            const int panel_h = 72;
            const int panel_x = (GFX_LCD_WIDTH - panel_w) / 2;
            const int panel_y = (LCD_GAME_H - panel_h) / 2;

            blit_menu_background();
            game_poll_keys();
            draw_blue_panel(panel_x, panel_y, panel_w, panel_h);
            sprintf(buf, "%s:", g_strings[STR_HIGH_SCORES]);
            print_centered_outline(buf, panel_y + 12, 2);
            sprintf(buf, "%ld", (long)best_score);
            print_centered_outline(buf, panel_y + 44, 2);
            paint_hud();
            break;
        }
        case ST_LEVEL_COMPLETE: {
            const int panel_w = 240;
            const int panel_h = 96;
            const int panel_x = (GFX_LCD_WIDTH - panel_w) / 2;
            const int panel_y = (LCD_GAME_H - panel_h) / 2;

            draw_playfield();
            game_poll_keys();
            paint_hud();
            draw_blue_panel(panel_x, panel_y, panel_w, panel_h);
            format_pct_u(buf, g_strings[STR_LEVEL_COMPLETED], g.mLevelNum - 1);
            print_centered_outline(buf, panel_y + 12, 1);
            sprintf(buf, "%ld", (long)last_score);
            print_centered_outline(buf, panel_y + 40, 1);
            print_centered_outline("2nd: continue", panel_y + panel_h - 22, 1);
            break;
        }
        case ST_GAME_OVER:
            draw_playfield();
            game_poll_keys();
            paint_hud();
            print_centered_outline(g_strings[STR_GAME_OVER], 70, 1);
            if (new_best) {
                print_centered_outline(g_strings[STR_NEW_HIGH_SCORE], 100, 1);
            }
            sprintf(buf, "%ld", (long)last_score);
            print_centered_outline(buf, 130, 1);
            break;
        case ST_PLAYING:
            draw_playfield();
            draw_hud();
            if (g.mLevelDisCntr) {
                draw_level_banner();
            }
            break;
        default:
            break;
    }
    game_poll_keys();
}
