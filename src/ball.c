#include "bounce.h"
#include <stdlib.h>
#include <string.h>

static const uint8_t TRI_TILE_DATA[12][12] = {
    {0,0,0,0,0,0,0,0,0,0,0,1},
    {0,0,0,0,0,0,0,0,0,0,1,1},
    {0,0,0,0,0,0,0,0,0,1,1,1},
    {0,0,0,0,0,0,0,0,1,1,1,1},
    {0,0,0,0,0,0,0,1,1,1,1,1},
    {0,0,0,0,0,0,1,1,1,1,1,1},
    {0,0,0,0,0,1,1,1,1,1,1,1},
    {0,0,0,0,1,1,1,1,1,1,1,1},
    {0,0,0,1,1,1,1,1,1,1,1,1},
    {0,0,1,1,1,1,1,1,1,1,1,1},
    {0,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1}
};

static const uint8_t SMALL_BALL_DATA[12][12] = {
    {0,0,0,0,1,1,1,1,0,0,0,0},
    {0,0,1,1,1,1,1,1,1,1,0,0},
    {0,1,1,1,1,1,1,1,1,1,1,0},
    {0,1,1,1,1,1,1,1,1,1,1,0},
    {1,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1},
    {0,1,1,1,1,1,1,1,1,1,1,0},
    {0,1,1,1,1,1,1,1,1,1,1,0},
    {0,0,1,1,1,1,1,1,1,1,0,0},
    {0,0,0,0,1,1,1,1,0,0,0,0}
};

static const uint8_t LARGE_BALL_DATA[16][16] = {
    {0,0,0,0,0,1,1,1,1,1,1,0,0,0,0,0},
    {0,0,0,1,1,1,1,1,1,1,1,1,1,0,0,0},
    {0,0,1,1,1,1,1,1,1,1,1,1,1,1,0,0},
    {0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0},
    {0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    {1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1},
    {0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0},
    {0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0},
    {0,0,1,1,1,1,1,1,1,1,1,1,1,1,0,0},
    {0,0,0,1,1,1,1,1,1,1,1,1,1,0,0,0},
    {0,0,0,0,0,1,1,1,1,1,1,0,0,0,0,0}
};

static bool test_tile(int row, int col, bool can_move);
static bool square_collide(int row, int col);
static bool triangle_collide(int row, int col, int id);
static bool thin_collide(int row, int col, int id);
static bool edge_collide(int row, int col, int id);
static void redirect_ball(int id);
static void enlarge_ball(void);
static void shrink_ball(void);
static void pop_ball(void);
static void add_ring(void);

/* Buffer coordinates are almost always 0..255; dividing there is a table read. */
static uint8_t div12_tab[256];

/* The tables above as one bit per pixel, bit n = column n, so a collision
 * test is one AND per row instead of a loop over pixels. */
static uint16_t small_ball_rows[12];
static uint16_t large_ball_rows[16];
/* Triangle rows by flip: bit 0 mirrors x, bit 1 mirrors y. */
static uint16_t tri_rows[4][12];
static const uint16_t square_rows[12] = {
    0xFFF, 0xFFF, 0xFFF, 0xFFF, 0xFFF, 0xFFF,
    0xFFF, 0xFFF, 0xFFF, 0xFFF, 0xFFF, 0xFFF
};

static void build_masks(void)
{
    int x, y, f;

    for (y = 0; y < 16; y++) {
        uint16_t m = 0;
        for (x = 0; x < 16; x++) {
            if (LARGE_BALL_DATA[y][x]) {
                m |= (uint16_t)(1u << x);
            }
        }
        large_ball_rows[y] = m;
    }
    for (y = 0; y < 12; y++) {
        uint16_t m = 0;
        for (x = 0; x < 12; x++) {
            if (SMALL_BALL_DATA[y][x]) {
                m |= (uint16_t)(1u << x);
            }
        }
        small_ball_rows[y] = m;
    }
    for (f = 0; f < 4; f++) {
        for (y = 0; y < 12; y++) {
            uint16_t m = 0;
            int ty = (f & 2) ? 11 - y : y;
            for (x = 0; x < 12; x++) {
                int tx = (f & 1) ? 11 - x : x;
                if (TRI_TILE_DATA[ty][tx]) {
                    m |= (uint16_t)(1u << x);
                }
            }
            tri_rows[f][y] = m;
        }
    }
}

void ball_init(int x, int y, int size)
{
    Ball *b = &g.ball;

    if (div12_tab[sizeof(div12_tab) - 1] == 0) {
        unsigned i;
        for (i = 0; i < sizeof(div12_tab); i++) {
            div12_tab[i] = (uint8_t)(i / 12u);
        }
        build_masks();
    }
    memset(b, 0, sizeof(*b));
    b->xPos = x;
    b->yPos = y;
    b->mBallSize = size;
    b->mHalfBallSize = (size == 12) ? 6 : 8;
}

void ball_set_respawn(int tx, int ty)
{
    g.ball.respawnX = tx;
    g.ball.respawnY = ty;
    g.ball.respawnSize = g.ball.mBallSize;
}

static int div12(int v)
{
    if ((unsigned)v < sizeof(div12_tab)) {
        return div12_tab[v];
    }
    return v / 12;
}

bool collision_detection(int x, int y)
{
    Ball *b = &g.ball;
    int yoff = (y < 0) ? 12 : 0;
    int x0 = div12(x - b->mHalfBallSize);
    int y0 = div12((y - yoff) - b->mHalfBallSize);
    int x1 = div12((x - 1) + b->mHalfBallSize) + 1;
    int y1 = div12(((y - yoff) - 1) + b->mHalfBallSize) + 1;
    int div_col = g.divisorLine / TILE_SIZE;
    bool ok = true;
    int tx, ty;

    b->globalBallX = x - b->mHalfBallSize;
    b->globalBallY = y - b->mHalfBallSize;
    if (b->xPos < g.divisorLine) {
        b->globalBallX += g.tileX * 12;
        b->globalBallY += g.tileY * 12;
    } else {
        b->globalBallX += ((g.divTileX - BUFFER_TILE_WIDTH) * TILE_SIZE) - g.divisorLine;
        b->globalBallY += g.divTileY * 12;
    }

    for (tx = x0; tx < x1; tx++) {
        for (ty = y0; ty < y1; ty++) {
            if (tx * TILE_SIZE > BUFFER_WIDTH) {
                ok = test_tile(g.tileY + ty, (g.tileX + tx) - BUFFER_TILE_WIDTH, ok);
            } else if (b->xPos < g.divisorLine) {
                ok = test_tile(g.tileY + ty, g.tileX + tx, ok);
            } else {
                ok = test_tile(g.divTileY + ty,
                    ((g.divTileX - BUFFER_TILE_WIDTH) - div_col) + tx, ok);
            }
        }
    }
    return ok;
}

static void enlarge_ball(void)
{
    Ball *b = &g.ball;
    int step = 2;
    bool found = false;

    b->mBallSize = 16;
    b->mHalfBallSize = 8;
    while (!found) {
        found = true;
        if (collision_detection(b->xPos, b->yPos - step)) {
            b->yPos -= step;
        } else if (collision_detection(b->xPos - step, b->yPos - step)) {
            b->xPos -= step;
            b->yPos -= step;
        } else if (collision_detection(b->xPos + step, b->yPos - step)) {
            b->xPos += step;
            b->yPos -= step;
        } else if (collision_detection(b->xPos, b->yPos + step)) {
            b->yPos += step;
        } else if (collision_detection(b->xPos - step, b->yPos + step)) {
            b->xPos -= step;
            b->yPos += step;
        } else if (collision_detection(b->xPos + step, b->yPos + step)) {
            b->xPos += step;
            b->yPos += step;
        } else {
            found = false;
            step++;
        }
    }
}

static void shrink_ball(void)
{
    Ball *b = &g.ball;
    b->mBallSize = 12;
    b->mHalfBallSize = 6;
    if (collision_detection(b->xPos, b->yPos + 2)) {
        b->yPos += 2;
    } else if (collision_detection(b->xPos, b->yPos - 2)) {
        b->yPos -= 2;
    }
}

static void pop_ball(void)
{
    if (g.mInvincible) {
        return;
    }
    g.ball.popCntr = POPPED_FRAMES;
    g.ball.ballState = BALL_STATE_POPPED;
    g.ball.xOffset = 0;
    g.numLives--;
    g.ball.speedBonusCntr = 0;
    g.ball.gravBonusCntr = 0;
    g.ball.jumpBonusCntr = 0;
    g.mPaintUIFlag = true;
}

static void add_ring(void)
{
    add_score(RING_POINTS);
    g.numRings++;
}

static void redirect_ball(int id)
{
    int old_x = g.ball.xSpeed;
    switch (id) {
        case 30:
        case 32:
            g.ball.xSpeed = -(g.ball.ySpeed >> 1);
            g.ball.ySpeed = -(old_x >> 1);
            break;
        case 31:
        case 33:
            g.ball.xSpeed = g.ball.ySpeed >> 1;
            g.ball.ySpeed = old_x >> 1;
            break;
        case 34:
        case 36:
            g.ball.xSpeed = -g.ball.ySpeed;
            g.ball.ySpeed = -old_x;
            break;
        case 35:
        case 37:
            g.ball.xSpeed = g.ball.ySpeed;
            g.ball.ySpeed = old_x;
            break;
        default:
            break;
    }
}

/* rel_x/rel_y: ball corner minus tile corner. Only right shifts are
 * needed, so the masks never outgrow 16 bits. */
static bool ball_hits_rows(int rel_x, int rel_y, const uint16_t *tile_rows)
{
    int size = g.ball.mBallSize;
    const uint16_t *ball_rows = (size == 16) ? large_ball_rows : small_ball_rows;
    int y, y0, y1;

    if (rel_x >= 12 || rel_x <= -size || rel_y >= 12 || rel_y <= -size) {
        return false;
    }
    y0 = (rel_y > 0) ? rel_y : 0;
    y1 = rel_y + size;
    if (y1 > 12) {
        y1 = 12;
    }
    for (y = y0; y < y1; y++) {
        unsigned ball = ball_rows[y - rel_y];
        unsigned tile = tile_rows[y];
        if (rel_x >= 0) {
            tile >>= rel_x;
        } else {
            ball >>= -rel_x;
        }
        if (ball & tile) {
            return true;
        }
    }
    return false;
}

static bool square_collide(int row, int col)
{
    return ball_hits_rows(g.ball.globalBallX - col * 12,
        g.ball.globalBallY - row * 12, square_rows);
}

static bool triangle_collide(int row, int col, int id)
{
    int flip;

    switch (id) {
        case 30:
        case 34:
            flip = 3;
            break;
        case 31:
        case 35:
            flip = 2;
            break;
        case 33:
        case 37:
            flip = 1;
            break;
        default:
            flip = 0;
            break;
    }
    if (ball_hits_rows(g.ball.globalBallX - col * 12,
            g.ball.globalBallY - row * 12, tri_rows[flip])) {
        if (!g.ball.mGroundedFlag) {
            redirect_ball(id);
        }
        return true;
    }
    return false;
}

static bool thin_collide(int row, int col, int id)
{
    int x0 = col * 12, y0 = row * 12;
    int x1 = x0 + 12, y1 = y0 + 12;
    Ball *b = &g.ball;

    switch (id) {
        case 3: case 5: case 9: case 13: case 14:
        case 17: case 18: case 21: case 22: case 43: case 45:
            x0 += 4;
            x1 -= 4;
            break;
        case 4: case 6: case 15: case 16: case 19: case 20:
        case 23: case 24: case 44: case 46:
            y0 += 4;
            y1 -= 4;
            break;
        default:
            break;
    }
    return rect_collide(b->globalBallX, b->globalBallY,
        b->globalBallX + b->mBallSize, b->globalBallY + b->mBallSize,
        x0, y0, x1, y1);
}

static bool edge_collide(int row, int col, int id)
{
    int x0 = col * 12, y0 = row * 12;
    int x1 = x0 + 12, y1 = y0 + 12;
    Ball *b = &g.ball;

    switch (id) {
        case 13:
        case 17:
            return rect_collide(b->globalBallX, b->globalBallY,
                b->globalBallX + b->mBallSize, b->globalBallY + b->mBallSize,
                x0 + 6, y0, x1 - 6, y1 - 11);
        case 14: case 18: case 22: case 26:
            return rect_collide(b->globalBallX, b->globalBallY,
                b->globalBallX + b->mBallSize, b->globalBallY + b->mBallSize,
                x0 + 6, y0 + 11, x1 - 6, y1);
        case 15: case 19: case 23: case 27:
            return rect_collide(b->globalBallX, b->globalBallY,
                b->globalBallX + b->mBallSize, b->globalBallY + b->mBallSize,
                x0, y0 + 6, x1 - 11, y1 - 6);
        case 16: case 20: case 24: case 28:
            return rect_collide(b->globalBallX, b->globalBallY,
                b->globalBallX + b->mBallSize, b->globalBallY + b->mBallSize,
                x0 + 11, y0 + 6, x1, y1 - 6);
        case 21:
        case 25:
            return rect_collide(b->globalBallX, b->globalBallY,
                b->globalBallX + b->mBallSize, b->globalBallY + b->mBallSize,
                x0 + 6, y0 - 1, x1 - 6, y0);
        default:
            return false;
    }
}

static bool test_tile(int row, int col, bool can_move)
{
    int water, id, spike;
    uint16_t cell;

    if (row >= g.mTileMapHeight || row < 0 || col >= g.mTileMapWidth || col < 0) {
        return false;
    }
    if (g.ball.ballState == BALL_STATE_POPPED) {
        return false;
    }

    cell = TILE_AT(row, col);
    water = cell & ID_WATER_FLAG;
    id = cell & ID_WATER_MASK & TILE_DIRTY_MASK;

    switch (id) {
        case 1:
            if (square_collide(row, col)) {
                can_move = false;
            } else {
                g.ball.mCDRampFlag = true;
            }
            break;
        case 2:
            if (square_collide(row, col)) {
                g.ball.mCDRubberFlag = true;
                can_move = false;
            } else {
                g.ball.mCDRampFlag = true;
            }
            break;
        case 3: case 4: case 5: case 6:
            if (thin_collide(row, col, id)) {
                can_move = false;
                pop_ball();
            }
            break;
        case 7:
            add_score(GEM_POINTS);
            TILE_AT(g.ball.respawnY, g.ball.respawnX) = TILE_DIRTY;
            ball_set_respawn(col, row);
            TILE_AT(row, col) = 136;
            break;
        case 9:
            if (thin_collide(row, col, id)) {
                if (g.mOpenFlag) {
                    g.mLeaveGame = true;
                } else {
                    can_move = false;
                }
            }
            break;
        case 10:
            spike = find_spike_index(col, row);
            if (spike != -1) {
                int sx = g.mMOTopLeft[spike][0] * 12 + g.mMOOffset[spike][0];
                int sy = g.mMOTopLeft[spike][1] * 12 + g.mMOOffset[spike][1];
                if (rect_collide(g.ball.globalBallX, g.ball.globalBallY,
                        g.ball.globalBallX + g.ball.mBallSize,
                        g.ball.globalBallY + g.ball.mBallSize,
                        sx, sy, sx + 24, sy + 24)) {
                    can_move = false;
                    pop_ball();
                }
            }
            break;
        case 13:
            if (thin_collide(row, col, id)) {
                if (g.ball.mBallSize == 16) {
                    can_move = false;
                } else {
                    if (edge_collide(row, col, id)) {
                        can_move = false;
                    }
                    add_ring();
                    TILE_AT(row, col) = (uint8_t)(145 | water);
                    TILE_AT(row + 1, col) = (uint8_t)(146 | water);
                }
            }
            break;
        case 14:
            if (thin_collide(row, col, id)) {
                if (g.ball.mBallSize == 16) {
                    can_move = false;
                } else {
                    add_ring();
                    TILE_AT(row, col) = (uint8_t)(146 | water);
                    TILE_AT(row - 1, col) = (uint8_t)(145 | water);
                }
            }
            break;
        case 15:
            if (thin_collide(row, col, id)) {
                if (g.ball.mBallSize == 16) {
                    can_move = false;
                } else {
                    if (edge_collide(row, col, id)) {
                        can_move = false;
                    }
                    add_ring();
                    TILE_AT(row, col) = (uint8_t)(147 | water);
                    TILE_AT(row, col + 1) = (uint8_t)(148 | water);
                }
            }
            break;
        case 16:
            if (thin_collide(row, col, id)) {
                if (g.ball.mBallSize == 16) {
                    can_move = false;
                } else {
                    if (edge_collide(row, col, id)) {
                        can_move = false;
                    }
                    add_ring();
                    TILE_AT(row, col) = (uint8_t)(148 | water);
                    TILE_AT(row, col - 1) = (uint8_t)(147 | water);
                }
            }
            break;
        case 17: case 19: case 20:
            if (thin_collide(row, col, id) && (g.ball.mBallSize == 16 || edge_collide(row, col, id))) {
                can_move = false;
            }
            break;
        case 18:
            if (thin_collide(row, col, id) && g.ball.mBallSize == 16) {
                can_move = false;
            }
            break;
        case 21:
            if (thin_collide(row, col, id)) {
                if (edge_collide(row, col, id)) {
                    can_move = false;
                }
                add_ring();
                TILE_AT(row, col) = (uint8_t)(153 | water);
                TILE_AT(row + 1, col) = (uint8_t)(154 | water);
            }
            break;
        case 22:
            if (thin_collide(row, col, id)) {
                add_ring();
                TILE_AT(row, col) = (uint8_t)(154 | water);
                TILE_AT(row - 1, col) = (uint8_t)(153 | water);
            }
            break;
        case 23:
            if (thin_collide(row, col, id)) {
                if (edge_collide(row, col, id)) {
                    can_move = false;
                } else {
                    add_ring();
                    TILE_AT(row, col) = (uint8_t)(155 | water);
                    TILE_AT(row, col + 1) = (uint8_t)(156 | water);
                }
            }
            break;
        case 24:
            if (thin_collide(row, col, id)) {
                if (edge_collide(row, col, id)) {
                    can_move = false;
                }
                add_ring();
                TILE_AT(row, col) = (uint8_t)(156 | water);
                TILE_AT(row, col - 1) = (uint8_t)(155 | water);
            }
            break;
        case 25: case 27: case 28:
            if (edge_collide(row, col, id)) {
                can_move = false;
            }
            break;
        case 29:
            add_score(LIFE_POINTS);
            if (g.numLives < 5) {
                g.numLives++;
                g.mPaintUIFlag = true;
            }
            TILE_AT(row, col) = TILE_DIRTY;
            break;
        case 30: case 31: case 32: case 33:
            if (triangle_collide(row, col, id)) {
                can_move = false;
                g.ball.mCDRampFlag = true;
            }
            break;
        case 34: case 35: case 36: case 37:
            if (triangle_collide(row, col, id)) {
                g.ball.mCDRubberFlag = true;
                can_move = false;
                g.ball.mCDRampFlag = true;
            }
            break;
        case 38:
            g.ball.speedBonusCntr = BONUS_DURATION;
            can_move = false;
            break;
        case 39: case 40: case 41: case 42:
            can_move = false;
            if (g.ball.mBallSize == 16) {
                shrink_ball();
            }
            break;
        case 43: case 44: case 45: case 46:
            if (thin_collide(row, col, id)) {
                can_move = false;
                if (g.ball.mBallSize == 12) {
                    enlarge_ball();
                }
            }
            break;
        case 47: case 48: case 49: case 50:
            g.ball.gravBonusCntr = BONUS_DURATION;
            can_move = false;
            break;
        case 51: case 52: case 53: case 54:
            g.ball.jumpBonusCntr = BONUS_DURATION;
            can_move = false;
            break;
        default:
            break;
    }
    return can_move;
}

void ball_update(void)
{
    Ball *b = &g.ball;
    int prev_x = b->xPos;
    int grav_term = 0, grav_step = 0, max_h;
    bool reverse = false;
    int tile_x, tile_y, i, steps;

    if (b->ballState == BALL_STATE_POPPED) {
        b->xOffset = 0;
        b->popCntr--;
        if (b->popCntr == 0) {
            b->ballState = BALL_STATE_DEAD;
        }
        return;
    }

    tile_x = b->xPos / 12;
    tile_y = b->yPos / 12;
    if (b->xPos >= BUFFER_WIDTH) {
        tile_x = (g.tileX + tile_x) - BUFFER_TILE_WIDTH;
        tile_y = g.tileY + tile_y;
    } else if (b->xPos < g.divisorLine) {
        tile_x = g.tileX + tile_x;
        tile_y = g.tileY + tile_y;
    } else {
        tile_x = (g.divTileX - BUFFER_TILE_WIDTH - g.divisorLine / TILE_SIZE) + tile_x;
        tile_y = g.divTileY + tile_y;
    }

    if (tile_y >= 0 && tile_y < g.mTileMapHeight && tile_x >= 0 && tile_x < g.mTileMapWidth
        && (TILE_AT(tile_y, tile_x) & ID_WATER_FLAG)) {
        if (b->mBallSize == 16) {
            grav_term = -30;
            grav_step = -2;
            if (b->mGroundedFlag) {
                b->ySpeed = -10;
            }
        } else {
            grav_term = 42;
            grav_step = 6;
        }
    } else if (b->mBallSize == 16) {
        grav_term = 38;
        grav_step = 3;
    } else {
        grav_term = 80;
        grav_step = 4;
    }

    if (b->gravBonusCntr != 0) {
        reverse = true;
        grav_term = -grav_term;
        grav_step = -grav_step;
        b->gravBonusCntr--;
        if (b->gravBonusCntr == 0) {
            reverse = false;
            b->mGroundedFlag = false;
            grav_term = -grav_term;
            grav_step = -grav_step;
        }
    }

    if (b->jumpBonusCntr != 0) {
        if (-1 * abs(b->jumpOffset) > -80) {
            b->jumpOffset = reverse ? 80 : -80;
        }
        b->jumpBonusCntr--;
    }

    b->slideCntr++;
    if (b->slideCntr == 3) {
        b->slideCntr = 0;
    }
    if (b->ySpeed < -150) {
        b->ySpeed = -150;
    } else if (b->ySpeed > 150) {
        b->ySpeed = 150;
    }
    if (b->xSpeed < -150) {
        b->xSpeed = -150;
    } else if (b->xSpeed > 150) {
        b->xSpeed = 150;
    }

    steps = abs(b->ySpeed) / 10;
    for (i = 0; i < steps; i++) {
        int dir = 0;
        if (b->ySpeed != 0) {
            dir = (b->ySpeed >= 0) ? 1 : -1;
        }
        if (collision_detection(b->xPos, b->yPos + dir)) {
            b->yPos += dir;
            b->mGroundedFlag = false;
            if (grav_term == -30) {
                int ny = g.tileY + b->yPos / 12;
                if (ny >= 0 && ny < g.mTileMapHeight && tile_x >= 0 && tile_x < g.mTileMapWidth
                    && (TILE_AT(ny, tile_x) & ID_WATER_FLAG) == 0) {
                    b->ySpeed >>= 1;
                    if (b->ySpeed <= 10 && b->ySpeed >= -10) {
                        b->ySpeed = 0;
                    }
                }
            }
            continue;
        }
        if (b->mCDRampFlag && b->xSpeed < 10 && b->slideCntr == 0) {
            if (collision_detection(b->xPos + 1, b->yPos + dir)) {
                b->xPos += 1;
                b->yPos += dir;
                b->mCDRampFlag = false;
            } else if (collision_detection(b->xPos - 1, b->yPos + dir)) {
                b->xPos -= 1;
                b->yPos += dir;
                b->mCDRampFlag = false;
            }
        }
        if (dir > 0 || (reverse && dir < 0)) {
            b->ySpeed = (b->ySpeed * -1) / 2;
            b->mGroundedFlag = true;
            if (b->mCDRubberFlag && (b->direction & MOVE_UP)) {
                b->mCDRubberFlag = false;
                b->jumpOffset += reverse ? 10 : -10;
            } else if (b->jumpBonusCntr == 0) {
                b->jumpOffset = 0;
            }
            if (b->ySpeed < 10 && b->ySpeed > -10) {
                b->ySpeed = reverse ? -10 : 10;
            }
            break;
        }
        if (dir < 0 || (reverse && dir > 0)) {
            if (reverse) {
                b->ySpeed = -20;
            } else {
                b->ySpeed = -b->ySpeed >> 1;
            }
        }
    }

    if (reverse) {
        if (grav_step == -2 && b->ySpeed < grav_term) {
            b->ySpeed += grav_step;
            if (b->ySpeed > grav_term) {
                b->ySpeed = grav_term;
            }
        } else if (!b->mGroundedFlag && b->ySpeed > grav_term) {
            b->ySpeed += grav_step;
            if (b->ySpeed < grav_term) {
                b->ySpeed = grav_term;
            }
        }
    } else if (grav_step == -2 && b->ySpeed > grav_term) {
        b->ySpeed += grav_step;
        if (b->ySpeed < grav_term) {
            b->ySpeed = grav_term;
        }
    } else if (!b->mGroundedFlag && b->ySpeed < grav_term) {
        b->ySpeed += grav_step;
        if (b->ySpeed > grav_term) {
            b->ySpeed = grav_term;
        }
    }

    if (b->speedBonusCntr != 0) {
        max_h = 100;
        b->speedBonusCntr--;
    } else {
        max_h = 50;
    }
    if ((b->direction & MOVE_RIGHT) && b->xSpeed < max_h) {
        b->xSpeed += 6;
    } else if ((b->direction & MOVE_LEFT) && b->xSpeed > -max_h) {
        b->xSpeed -= 6;
    } else if (b->xSpeed > 0) {
        b->xSpeed -= 4;
    } else if (b->xSpeed < 0) {
        b->xSpeed += 4;
    }

    if (b->mBallSize == 16 && b->jumpBonusCntr == 0) {
        b->jumpOffset += reverse ? 5 : -5;
    }
    if (b->mGroundedFlag && (b->direction & MOVE_UP)) {
        b->ySpeed = reverse ? (67 + b->jumpOffset) : (-67 + b->jumpOffset);
        b->mGroundedFlag = false;
    }

    steps = abs(b->xSpeed) / 10;
    for (i = 0; i < steps; i++) {
        int dir = 0;
        if (b->xSpeed != 0) {
            dir = (b->xSpeed >= 0) ? 1 : -1;
        }
        if (collision_detection(b->xPos + dir, b->yPos)) {
            b->xPos += dir;
        } else if (b->mCDRampFlag) {
            int diag = reverse ? 1 : -1;
            b->mCDRampFlag = false;
            if (collision_detection(b->xPos + dir, b->yPos + diag)) {
                b->xPos += dir;
                b->yPos += diag;
            } else if (collision_detection(b->xPos + dir, b->yPos - diag)) {
                b->xPos += dir;
                b->yPos -= diag;
            } else {
                b->xSpeed = -(b->xSpeed >> 1);
            }
        }
    }

    b->xOffset = b->xPos - prev_x;
    if (b->xPos > BUFFER_WIDTH + b->mBallSize) {
        b->xPos -= BUFFER_WIDTH;
        if (g.scrollOffset - 10 > BUFFER_WIDTH + b->mBallSize) {
            g.scrollOffset -= BUFFER_WIDTH;
        }
    }
    if (b->xPos - b->mBallSize < 0) {
        b->xPos += BUFFER_WIDTH;
        if (g.scrollOffset - b->mBallSize < 10) {
            g.scrollOffset += BUFFER_WIDTH;
        }
    }
}
