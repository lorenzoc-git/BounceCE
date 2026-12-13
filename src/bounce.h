#ifndef BOUNCE_H
#define BOUNCE_H

#include <stdbool.h>
#include <stdint.h>
#include <graphx.h>
#include "level_meta.h"

#define MAX_LEVEL               11
#define MAX_TILE_IMAGES         67
#define STR_COUNT               21

#define MOVE_UP                 8
#define MOVE_DOWN               4
#define MOVE_RIGHT              2
#define MOVE_LEFT               1

#define NORMAL_SIZE             12
#define HALF_NORMAL_SIZE        6
#define ENLARGED_SIZE           16
#define HALF_ENLARGED_SIZE      8

#define BALL_STATE_NORMAL       0
#define BALL_STATE_DEAD         1
#define BALL_STATE_POPPED       2
#define POPPED_FRAMES           5
#define BONUS_DURATION          300

#define TILE_SIZE               12
#define SPIKE_SIZE              24
#define THIN_TILE_SIZE          4
/* 17 columns keeps the original ring-buffer margins around a 160-wide view. */
#define BUFFER_TILE_WIDTH       17
#define BUFFER_TILE_HEIGHT      8
#define BUFFER_WIDTH            (BUFFER_TILE_WIDTH * TILE_SIZE)
#define BUFFER_HEIGHT           96
#define HALF_BUFFER_TILES       (BUFFER_TILE_WIDTH / 2)
#define HALF_BUFFER             (HALF_BUFFER_TILES * TILE_SIZE + TILE_SIZE / 2)
#define VIEW_WIDTH              160
#define VIEW_HEIGHT             96
#define HALF_VIEW               (VIEW_WIDTH / 2)
#define HUD_HEIGHT              32

#define SCALE                   2
#define OFFSET_X                0
#define OFFSET_Y                0
#define LEFT_START              (HALF_BUFFER - HALF_VIEW)
#define RIGHT_START             (HALF_BUFFER + HALF_VIEW)
#define LCD_GAME_W              (VIEW_WIDTH * SCALE)
#define LCD_GAME_H              (VIEW_HEIGHT * SCALE)

#define TILE_DIRTY              128
#define TILE_DIRTY_MASK         0xFF7F
#define ID_WATER_FLAG           64
#define ID_WATER_MASK           (~64)

#define JUMP_STRENGTH           (-67)
#define JUMP_STRENGTH_INC       (-10)
#define JUMP_BONUS_STRENGTH     (-80)
#define MAX_TOTAL_SPEED         150
#define MAX_HORZ_SPEED          50
#define MAX_HORZ_BONUS_SPEED    100
#define HORZ_ACCELL             6
#define FRICTION_DECELL         4
#define RING_POINTS             500
#define GEM_POINTS              200
#define LIFE_POINTS             1000
#define EXIT_POINTS             5000
#define LEVEL_DISPLAY_TIME      120
#define GAME_DATA_VALID         ((int8_t)-6)
#define GAME_DATA_INVALID       ((int8_t)-16)

#define PAL_TRANS               0
#define PAL_BG                  1
#define PAL_WATER               2
#define PAL_UI                  3
#define PAL_BONUS               4
#define PAL_TEXT                5
#define PAL_BLACK               6

/* On-screen timing. Set to 0 for a normal build. */
#define TIMING_TEST 0

#if TIMING_TEST
/* Per-frame phase times on the timing strip, in order of the frame. */
enum {
    TP_STEP,
    TP_STATIC,
    TP_WAIT,
    TP_BLIT,
    TP_OVERLAY,
    TP_HUD,
    TP_STRIP,
    TP_COUNT
};
void timing_mark(uint8_t phase);
#define TIMING_MARK(p) timing_mark(p)
#else
#define TIMING_MARK(p) ((void)0)
#endif

#define TILE_AT(r, c)           (g.tileMap[(r) * g.mTileMapWidth + (c)])
#define GFX_APPVAR              "BNCEGFX"
#define LEVELS_APPVAR           "BNCELVL"

#define STR_INSTR_1             0
#define STR_BACK                6
#define STR_CONGRATS            7
#define STR_CONTINUE            8
#define STR_EXIT                9
#define STR_GAME_NAME           10
#define STR_GAME_OVER           11
#define STR_HIGH_SCORES         12
#define STR_INSTRUCTIONS        13
#define STR_LEVEL               14
#define STR_LEVEL_COMPLETED     15
#define STR_NEW_GAME            16
#define STR_NEW_HIGH_SCORE      17
#define STR_OK                  19
#define STR_PAUSE               20

enum {
    ST_DISCLAIMER,
    ST_MENU,
    ST_LEVEL_SELECT,
    ST_INSTRUCTIONS,
    ST_HIGH_SCORE,
    ST_PLAYING,
    ST_PAUSED,
    ST_LEVEL_COMPLETE,
    ST_GAME_OVER
};

typedef struct {
    int xPos, yPos;
    int mBallSize, mHalfBallSize;
    int respawnX, respawnY, respawnSize;
    int globalBallX, globalBallY;
    int xSpeed, ySpeed, xOffset, jumpOffset;
    bool mGroundedFlag;
    bool mCDRubberFlag;
    bool mCDRampFlag;
    int popCntr;
    int speedBonusCntr;
    int gravBonusCntr;
    int jumpBonusCntr;
    int slideCntr;
    int ballState;
    int direction;
} Ball;

typedef struct {
    int tileX, tileY;
    int divTileX, divTileY;
    int scrollOffset;
    int divisorLine;
    int leftDrawEdge, rightDrawEdge;
    bool scrollFlag;

    int mLevelNum;
    int mStartCol, mStartRow, mStartBallSize;
    int mExitPosX, mExitPosY;
    int mExitPos;
    int mTopLeftExitTileCol, mTopLeftExitTileRow;
    int mImageOffset;
    bool mOpenFlag;
    bool mOpenExitFlag;
    bool mLoadLevelFlag;
    bool mLeaveGame;
    bool mPaintUIFlag;

    /* Tile id | ID_WATER_FLAG | TILE_DIRTY, so every value fits a byte. */
    uint8_t *tileMap;
    int mTileMapWidth, mTileMapHeight;
    int mTotalNumRings;
    int mNumMoveObj;
    int16_t mMOTopLeft[MAX_MOVERS][2];
    int16_t mMOBotRight[MAX_MOVERS][2];
    int16_t mMODirection[MAX_MOVERS][2];
    int16_t mMOOffset[MAX_MOVERS][2];

    int numRings;
    int numLives;
    int32_t mScore;
    int bonusCntrValue;
    int mLevelDisCntr;
    bool mInvincible;
    bool mCheat;
    int mCheatSeq;

    Ball ball;
} Game;

extern Game g;
extern const char *const g_strings[STR_COUNT];
extern gfx_sprite_t *scratch24;

void ball_init(int x, int y, int size);
void ball_update(void);
void ball_set_respawn(int tx, int ty);
bool collision_detection(int x, int y);

void tiles_init(void);
void playfield_entered(void);
bool load_level(int level_num);
void create_buffer_focused(int world_x, int world_y, int size, int xspeed, int yspeed);
void create_new_level(void);
void screen_flip(void);
void test_scroll(int x, int xoff);
void scroll_buffer(int x, int xoff, int min_off);
void update_moving_spikes(void);
int find_spike_index(int col, int row);
void open_exit(void);
void draw_playfield(void);
void preload_menu_background(void);
void blit_menu_background(void);
void invalidate_menu_background(void);
bool rect_collide(int x1, int y1, int x2, int y2, int rx1, int ry1, int rx2, int ry2);
int buf_to_lcd_x(int bufx);
bool buf_x_visible(int bufx, int width);

void game_init(void);
void game_reset(int level_num);
bool game_step(void);
void game_draw(void);
void game_handle_input(void);
void game_poll_keys(void);
bool game_ui_input_pending(void);
bool game_is_playing(void);
void save_progress(void);
void load_progress(void);
void add_score(int amount);
void check_records(void);

#endif
