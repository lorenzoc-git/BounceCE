#include "bounce.h"
#include "gfx/gfx.h"
#include <fileioc.h>
#include <compression.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "tile_images.inc"

void blit_view_2x(const uint8_t *src, unsigned left, uint8_t rows, uint8_t *dst);

#define MAX_HOOP_OVERLAYS 32
#define SPRITE_CACHE_BYTES 14000
#define MAX_OVERLAY_CELLS (BUFFER_TILE_WIDTH * BUFFER_TILE_HEIGHT)

#if TIMING_TEST
/* Source rows under the timing strip, which main.c only redraws now and then. */
#define VIEW_TOP 14
#else
#define VIEW_TOP 0
#endif

typedef struct {
    gfx_sprite_t *img;
    int bufx, bufy;
} hoop_blit_t;

Game g;
gfx_sprite_t *scratch24;
static uint8_t scratch24_data[2 + 16 * 16];
static uint8_t scratch24b_data[2 + 16 * 16];
static gfx_sprite_t *scratch24b;
static hoop_blit_t hoop_list[MAX_HOOP_OVERLAYS];
static uint8_t hoop_count;
static int view_shift;
/* Static tiles of the whole 17-column ring buffer, at buffer x. The camera
 * only changes which 160 columns are blitted, so scrolling moves no pixels.
 * A column is repainted only when its map cells change. */
static uint8_t view_ring[BUFFER_WIDTH * VIEW_HEIGHT];
static unsigned view_left;
static uint8_t cache_cells[BUFFER_TILE_WIDTH][BUFFER_TILE_HEIGHT];
static bool cache_valid;
static int col_map[BUFFER_TILE_WIDTH];
static int col_row[BUFFER_TILE_WIDTH];
/* Door, spike, and hoop cells found by the last static update. */
static uint8_t overlay_cells[MAX_OVERLAY_CELLS];
static uint8_t overlay_count;
static uint8_t *draw_base;
static int draw_pitch = BUFFER_WIDTH;
static int draw_clip_w = BUFFER_WIDTH;
static int draw_clip_top;
static int draw_scale = 1;
static int cam_left;
/* 1: static tiles into the view cache. 2: door, spikes, hoops, and the ball. */
static int paint_mode;
static uint8_t sprite_cache[SPRITE_CACHE_BYTES];
static uint16_t sprite_cache_used;
static gfx_sprite_t *spr_spike;
static gfx_sprite_t *spr_ball[3];
static gfx_sprite_t *spr50[4], *spr51[4], *spr52[4], *spr54[4];
static uint8_t letterbox_frames;
static int vclip_x0, vclip_y0, vclip_x1, vclip_y1;

static void blit_sprite(gfx_sprite_t *img, int bufx, int bufy, bool trans);

static void add_hoop(gfx_sprite_t *img, int bufx, int bufy)
{
    /* The static cache keeps both halves of a hoop. Only the front is
     * queued, so it can be painted again over the ball. */
    if (paint_mode == 1) {
        blit_sprite(img, bufx, bufy, true);
        return;
    }
    if (hoop_count >= MAX_HOOP_OVERLAYS) {
        return;
    }
    hoop_list[hoop_count].img = img;
    hoop_list[hoop_count].bufx = bufx;
    hoop_list[hoop_count].bufy = bufy;
    hoop_count++;
}

bool rect_collide(int x1, int y1, int x2, int y2, int rx1, int ry1, int rx2, int ry2)
{
    return x1 <= rx2 && y1 <= ry2 && rx1 <= x2 && ry1 <= y2;
}

static int buf_to_view_x(int bufx)
{
    return bufx + view_shift - cam_left;
}

int buf_to_lcd_x(int bufx)
{
    return OFFSET_X + buf_to_view_x(bufx) * SCALE;
}

bool buf_x_visible(int bufx, int width)
{
    int x = bufx + view_shift;
    return x + width > cam_left && x < cam_left + draw_clip_w;
}

static gfx_sprite_t *cache_sprite(gfx_sprite_t *src)
{
    uint16_t size;
    gfx_sprite_t *dst;

    if (!src) {
        return src;
    }
    size = (uint16_t)(2 + (uint16_t)src->width * (uint16_t)src->height);
    if ((unsigned int)sprite_cache_used + size > SPRITE_CACHE_BYTES) {
        return src;
    }
    dst = (gfx_sprite_t *)&sprite_cache[sprite_cache_used];
    memcpy(dst, src, size);
    sprite_cache_used += size;
    return dst;
}

static void clip_view(void)
{
    vclip_x0 = 0;
    vclip_y0 = draw_clip_top;
    vclip_x1 = draw_clip_w;
    vclip_y1 = VIEW_HEIGHT;
}

static void set_vclip(int x0, int y0, int x1, int y1)
{
    if (x0 < 0) {
        x0 = 0;
    }
    if (y0 < draw_clip_top) {
        y0 = draw_clip_top;
    }
    if (x1 > draw_clip_w) {
        x1 = draw_clip_w;
    }
    if (y1 > VIEW_HEIGHT) {
        y1 = VIEW_HEIGHT;
    }
    vclip_x0 = x0;
    vclip_y0 = y0;
    vclip_x1 = x1;
    vclip_y1 = y1;
}

static void view_fill(int x, int y, int w, int h, uint8_t color)
{
    int row;
    uint8_t *dst;

    if (x < vclip_x0) {
        w -= vclip_x0 - x;
        x = vclip_x0;
    }
    if (y < vclip_y0) {
        h -= vclip_y0 - y;
        y = vclip_y0;
    }
    if (x + w > vclip_x1) {
        w = vclip_x1 - x;
    }
    if (y + h > vclip_y1) {
        h = vclip_y1 - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }
    if (draw_scale == 2) {
        int sw = w * 2;
        dst = draw_base + (y * 2) * draw_pitch + (x * 2);
        for (row = 0; row < h; row++) {
            memset(dst, color, (size_t)sw);
            dst += draw_pitch;
            memset(dst, color, (size_t)sw);
            dst += draw_pitch;
        }
        return;
    }
    dst = draw_base + y * draw_pitch + x;
    for (row = 0; row < h; row++) {
        memset(dst, color, (size_t)w);
        dst += draw_pitch;
    }
}

static void view_blit(const gfx_sprite_t *img, int x, int y, bool trans)
{
    int w, h, src_x, src_y, row, col, pitch;
    const uint8_t *src;
    uint8_t *dst;

    if (!img) {
        return;
    }
    w = img->width;
    h = img->height;
    src_x = 0;
    src_y = 0;
    if (x < vclip_x0) {
        src_x = vclip_x0 - x;
        w -= src_x;
        x = vclip_x0;
    }
    if (y < vclip_y0) {
        src_y = vclip_y0 - y;
        h -= src_y;
        y = vclip_y0;
    }
    if (x + w > vclip_x1) {
        w = vclip_x1 - x;
    }
    if (y + h > vclip_y1) {
        h = vclip_y1 - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }
    pitch = img->width;
    src = img->data + src_y * pitch + src_x;
    if (draw_scale == 2) {
        size_t sw = (size_t)w * 2;
        uint8_t n = (uint8_t)w;
        int step = draw_pitch * 2;
        dst = draw_base + (y * 2) * draw_pitch + (x * 2);
        for (row = 0; row < h; row++) {
            const uint8_t *s = src;
            uint8_t *d = dst;
            uint8_t k = n;
            if (!trans) {
                do {
                    uint8_t p = *s++;
                    d[0] = p;
                    d[1] = p;
                    d += 2;
                } while (--k);
            } else {
                do {
                    uint8_t p = *s++;
                    if (p) {
                        d[0] = p;
                        d[1] = p;
                    }
                    d += 2;
                } while (--k);
            }
            memcpy(dst + draw_pitch, dst, sw);
            src += pitch;
            dst += step;
        }
        return;
    }
    dst = draw_base + y * draw_pitch + x;
    if (!trans) {
        for (row = 0; row < h; row++) {
            memcpy(dst, src, (size_t)w);
            src += pitch;
            dst += draw_pitch;
        }
    } else {
        for (row = 0; row < h; row++) {
            for (col = 0; col < w; col++) {
                uint8_t p = src[col];
                if (p) {
                    dst[col] = p;
                }
            }
            src += pitch;
            dst += draw_pitch;
        }
    }
}

static void blit_sprite(gfx_sprite_t *img, int bufx, int bufy, bool trans)
{
    int x, y;
    uint8_t r;
    uint8_t *dst;
    const uint8_t *src;

    if (!img || !buf_x_visible(bufx, img->width)) {
        return;
    }
    x = buf_to_view_x(bufx);
    y = bufy;
    if (draw_scale == 1 && !trans && img->width == 12 && img->height == 12
        && x >= vclip_x0 && y >= vclip_y0
        && x + 12 <= vclip_x1 && y + 12 <= vclip_y1) {
        dst = draw_base + y * draw_pitch + x;
        src = img->data;
        for (r = 0; r < 12; r++) {
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = src[3];
            dst[4] = src[4];
            dst[5] = src[5];
            dst[6] = src[6];
            dst[7] = src[7];
            dst[8] = src[8];
            dst[9] = src[9];
            dst[10] = src[10];
            dst[11] = src[11];
            src += 12;
            dst += draw_pitch;
        }
        return;
    }
    view_blit(img, x, y, trans);
}

static void fill_tile(int bufx, int bufy, uint8_t color)
{
    if (color == PAL_BG || !buf_x_visible(bufx, TILE_SIZE)) {
        return;
    }
    view_fill(buf_to_view_x(bufx), bufy, TILE_SIZE, TILE_SIZE, color);
}

static gfx_sprite_t *rot_dest(gfx_sprite_t *src)
{
    scratch24->width = src->width;
    scratch24->height = src->height;
    return scratch24;
}

static gfx_sprite_t *rot270(gfx_sprite_t *src)
{
    /* Nokia ROTATE_270 == 90° clockwise */
    return gfx_RotateSpriteC(src, rot_dest(src));
}

static gfx_sprite_t *rot180(gfx_sprite_t *src)
{
    return gfx_RotateSpriteHalf(src, rot_dest(src));
}

static gfx_sprite_t *rot90(gfx_sprite_t *src)
{
    /* Nokia ROTATE_90 == 90° counter-clockwise */
    return gfx_RotateSpriteCC(src, rot_dest(src));
}

static gfx_sprite_t *apply_tile_xf(gfx_sprite_t *src, uint8_t xf)
{
    scratch24->width = src->width;
    scratch24->height = src->height;
    scratch24b->width = src->width;
    scratch24b->height = src->height;
    switch (xf) {
        case 1:
            return gfx_RotateSpriteCC(src, scratch24);
        case 2:
            return gfx_RotateSpriteHalf(src, scratch24);
        case 3:
            return gfx_RotateSpriteC(src, scratch24);
        case 4:
            return gfx_FlipSpriteY(src, scratch24);
        case 5:
            return gfx_FlipSpriteX(src, scratch24);
        case 6:
            gfx_FlipSpriteY(src, scratch24);
            return gfx_RotateSpriteCC(scratch24, scratch24b);
        case 7:
            gfx_FlipSpriteX(src, scratch24);
            return gfx_RotateSpriteCC(scratch24, scratch24b);
        default:
            return src;
    }
}

static void bake_rots(gfx_sprite_t **out, gfx_sprite_t *base)
{
    out[0] = base;
    out[1] = cache_sprite(rot90(base));
    out[2] = cache_sprite(rot180(base));
    out[3] = cache_sprite(rot270(base));
}

/* Spike cells show the part of a moving spike that overlaps them. */
static void draw_spike_part(int spike, int map_col, int map_row, int bufx, int bufy)
{
    int ox = g.mMOOffset[spike][0] - (map_col - g.mMOTopLeft[spike][0]) * 12;
    int oy = g.mMOOffset[spike][1] - (map_row - g.mMOTopLeft[spike][1]) * 12;
    int clip_x;

    if (ox <= -24 || ox >= 12 || oy <= -24 || oy >= 12) {
        return;
    }
    clip_x = buf_to_view_x(bufx);
    set_vclip(clip_x, bufy, clip_x + TILE_SIZE, bufy + TILE_SIZE);
    view_blit(spr_spike, clip_x + ox, bufy + oy, true);
    clip_view();
}

/* cell is the map value with TILE_DIRTY already cleared. */
static void draw_cell(uint16_t cell, int map_col, int map_row, int bufx, int bufy)
{
    int id;
    bool water;
    uint8_t bg;
    int spike, clip_x, clip_y, exit_ox, exit_oy;

    water = (cell & ID_WATER_FLAG) != 0;
    id = cell & ID_WATER_MASK;
    /* Overlays are the door, moving spikes, and hoops. Everything else is cached. */
    if (paint_mode == 2 && id != 9 && id != 10 && (id < 13 || id > 28)) {
        return;
    }
    bg = water ? PAL_WATER : PAL_BG;

    switch (id) {
        case 0:
            if (water) {
                fill_tile(bufx, bufy, PAL_WATER);
            }
            break;
        case 1:
            blit_sprite(tile_images[0], bufx, bufy, false);
            break;
        case 2:
            blit_sprite(tile_images[1], bufx, bufy, false);
            break;
        case 3:
            blit_sprite(tile_images[water ? 6 : 2], bufx, bufy, false);
            break;
        case 4:
            blit_sprite(tile_images[water ? 9 : 5], bufx, bufy, false);
            break;
        case 5:
            blit_sprite(tile_images[water ? 7 : 3], bufx, bufy, false);
            break;
        case 6:
            blit_sprite(tile_images[water ? 8 : 4], bufx, bufy, false);
            break;
        case 7:
            blit_sprite(tile_images[10], bufx, bufy, false);
            break;
        case 8:
            blit_sprite(tile_images[11], bufx, bufy, false);
            break;
        case 9:
            fill_tile(bufx, bufy, bg);
            if (paint_mode == 1 || !buf_x_visible(bufx, TILE_SIZE)) {
                break;
            }
            exit_ox = (map_col - g.mTopLeftExitTileCol) * TILE_SIZE;
            exit_oy = (map_row - g.mTopLeftExitTileRow) * TILE_SIZE;
            clip_x = buf_to_view_x(bufx);
            clip_y = bufy;
            set_vclip(clip_x, clip_y, clip_x + TILE_SIZE, clip_y + TILE_SIZE);
            view_blit(tile_images[12], buf_to_view_x(bufx - exit_ox),
                bufy - exit_oy - g.mImageOffset, false);
            clip_view();
            g.mExitPos = (bufx - exit_ox) + 12 - 1;
            break;
        case 10:
            fill_tile(bufx, bufy, PAL_BG);
            if (paint_mode == 1 || !buf_x_visible(bufx, TILE_SIZE)) {
                break;
            }
            spike = find_spike_index(map_col, map_row);
            if (spike != -1) {
                draw_spike_part(spike, map_col, map_row, bufx, bufy);
            }
            break;
        case 13:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[35], bufx, bufy, true);
            add_hoop(tile_images[33], bufx, bufy);
            break;
        case 14:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[36], bufx, bufy, true);
            add_hoop(tile_images[34], bufx, bufy);
            break;
        case 15:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[17], bufx, bufy, true);
            add_hoop(tile_images[18], bufx, bufy);
            break;
        case 16:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[19], bufx, bufy, true);
            add_hoop(tile_images[20], bufx, bufy);
            break;
        case 17:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[43], bufx, bufy, true);
            add_hoop(tile_images[41], bufx, bufy);
            break;
        case 18:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[44], bufx, bufy, true);
            add_hoop(tile_images[42], bufx, bufy);
            break;
        case 19:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[25], bufx, bufy, true);
            add_hoop(tile_images[26], bufx, bufy);
            break;
        case 20:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[27], bufx, bufy, true);
            add_hoop(tile_images[28], bufx, bufy);
            break;
        case 21:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[31], bufx, bufy, true);
            add_hoop(tile_images[29], bufx, bufy);
            break;
        case 22:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[32], bufx, bufy, true);
            add_hoop(tile_images[30], bufx, bufy);
            break;
        case 23:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[13], bufx, bufy, true);
            add_hoop(tile_images[14], bufx, bufy);
            break;
        case 24:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[15], bufx, bufy, true);
            add_hoop(tile_images[16], bufx, bufy);
            break;
        case 25:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[39], bufx, bufy, true);
            add_hoop(tile_images[37], bufx, bufy);
            break;
        case 26:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[40], bufx, bufy, true);
            add_hoop(tile_images[38], bufx, bufy);
            break;
        case 27:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[21], bufx, bufy, true);
            add_hoop(tile_images[22], bufx, bufy);
            break;
        case 28:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[23], bufx, bufy, true);
            add_hoop(tile_images[24], bufx, bufy);
            break;
        case 29:
            blit_sprite(tile_images[45], bufx, bufy, false);
            break;
        case 30:
            blit_sprite(tile_images[water ? 61 : 57], bufx, bufy, false);
            break;
        case 31:
            blit_sprite(tile_images[water ? 60 : 56], bufx, bufy, false);
            break;
        case 32:
            blit_sprite(tile_images[water ? 59 : 55], bufx, bufy, false);
            break;
        case 33:
            blit_sprite(tile_images[water ? 62 : 58], bufx, bufy, false);
            break;
        case 34:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[65], bufx, bufy, true);
            break;
        case 35:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[64], bufx, bufy, true);
            break;
        case 36:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[63], bufx, bufy, true);
            break;
        case 37:
            fill_tile(bufx, bufy, bg);
            blit_sprite(tile_images[66], bufx, bufy, true);
            break;
        case 38:
            blit_sprite(tile_images[53], bufx, bufy, false);
            break;
        case 39:
            fill_tile(bufx, bufy, bg);
            blit_sprite(spr50[0], bufx, bufy, true);
            break;
        case 40:
            fill_tile(bufx, bufy, bg);
            blit_sprite(spr50[3], bufx, bufy, true);
            break;
        case 41:
            fill_tile(bufx, bufy, bg);
            blit_sprite(spr50[2], bufx, bufy, true);
            break;
        case 42:
            fill_tile(bufx, bufy, bg);
            blit_sprite(spr50[1], bufx, bufy, true);
            break;
        case 43:
            fill_tile(bufx, bufy, bg);
            blit_sprite(spr51[0], bufx, bufy, true);
            break;
        case 44:
            fill_tile(bufx, bufy, bg);
            blit_sprite(spr51[3], bufx, bufy, true);
            break;
        case 45:
            fill_tile(bufx, bufy, bg);
            blit_sprite(spr51[2], bufx, bufy, true);
            break;
        case 46:
            fill_tile(bufx, bufy, bg);
            blit_sprite(spr51[1], bufx, bufy, true);
            break;
        case 47:
            blit_sprite(spr52[0], bufx, bufy, false);
            break;
        case 48:
            blit_sprite(spr52[3], bufx, bufy, false);
            break;
        case 49:
            blit_sprite(spr52[2], bufx, bufy, false);
            break;
        case 50:
            blit_sprite(spr52[1], bufx, bufy, false);
            break;
        case 51:
            blit_sprite(spr54[0], bufx, bufy, false);
            break;
        case 52:
            blit_sprite(spr54[3], bufx, bufy, false);
            break;
        case 53:
            blit_sprite(spr54[2], bufx, bufy, false);
            break;
        case 54:
            blit_sprite(spr54[1], bufx, bufy, false);
            break;
        default:
            fill_tile(bufx, bufy, bg);
            break;
    }
}

static void draw_tile(int map_col, int map_row, int bufx, int bufy)
{
    uint16_t cell;

    if (map_row < 0 || map_col < 0 || map_row >= g.mTileMapHeight || map_col >= g.mTileMapWidth) {
        return;
    }
    cell = TILE_AT(map_row, map_col);
    if (cell & TILE_DIRTY) {
        cell &= TILE_DIRTY_MASK;
        TILE_AT(map_row, map_col) = cell;
    }
    draw_cell(cell, map_col, map_row, bufx, bufy);
}

void tiles_init(void)
{
    int i;

    scratch24 = (gfx_sprite_t *)scratch24_data;
    scratch24->width = 12;
    scratch24->height = 12;
    scratch24b = (gfx_sprite_t *)scratch24b_data;
    scratch24b->width = 12;
    scratch24b->height = 12;
    draw_base = view_ring;
    load_tile_images();
    sprite_cache_used = 0;
    for (i = 0; i < MAX_TILE_IMAGES; i++) {
        if (tile_xf[i] == 0) {
            tile_images[i] = cache_sprite(tile_images[i]);
        }
    }
    for (i = 0; i < MAX_TILE_IMAGES; i++) {
        if (tile_xf[i] != 0) {
            tile_images[i] = cache_sprite(apply_tile_xf(tile_images[tile_base[i]], tile_xf[i]));
        }
    }
    spr_spike = cache_sprite(spike_24);
    spr_ball[0] = tile_images[47];
    spr_ball[1] = tile_images[48];
    spr_ball[2] = tile_images[49];
    bake_rots(spr50, tile_images[50]);
    bake_rots(spr51, tile_images[51]);
    bake_rots(spr52, tile_images[52]);
    bake_rots(spr54, tile_images[54]);
    clip_view();
}

void playfield_entered(void)
{
    letterbox_frames = 2;
    g.mPaintUIFlag = true;
}

bool load_level(int level_num)
{
    uint8_t handle;
    uint8_t hdr[6];
    uint16_t offset;
    uint8_t meta[9];
    uint8_t *raw;
    int i, w, h, nmo, ntiles;

    g.mLoadLevelFlag = false;
    g.mLevelNum = level_num;

    handle = ti_Open(LEVELS_APPVAR, "r");
    if (!handle) {
        return false;
    }
    if (ti_Read(hdr, 6, 1, handle) != 1
        || hdr[0] != 'B' || hdr[1] != 'N' || hdr[2] != 'C' || hdr[3] != 'L'
        || hdr[4] != 2 || hdr[5] < (uint8_t)level_num) {
        ti_Close(handle);
        return false;
    }
    ti_Seek(6 + (level_num - 1) * 2, SEEK_SET, handle);
    if (ti_Read(&offset, 2, 1, handle) != 1) {
        ti_Close(handle);
        return false;
    }
    ti_Seek(offset, SEEK_SET, handle);
    if (ti_Read(meta, 9, 1, handle) != 1) {
        ti_Close(handle);
        return false;
    }

    g.mStartCol = meta[0];
    g.mStartRow = meta[1];
    g.mStartBallSize = meta[2];
    g.mExitPosX = meta[3];
    g.mExitPosY = meta[4];
    g.mTopLeftExitTileCol = meta[3];
    g.mTopLeftExitTileRow = meta[4];
    g.mImageOffset = 0;
    g.mOpenFlag = false;
    g.mExitPos = -1;
    g.mTotalNumRings = meta[5];
    w = meta[6];
    h = meta[7];
    nmo = meta[8];
    if (w < 1 || h < 1 || w > MAX_MAP_W || h > MAX_MAP_H || nmo > MAX_MOVERS) {
        ti_Close(handle);
        return false;
    }

    ntiles = w * h;
    free(g.tileMap);
    g.tileMap = malloc((size_t)ntiles * sizeof(uint16_t));
    if (!g.tileMap) {
        g.mTileMapWidth = 0;
        g.mTileMapHeight = 0;
        ti_Close(handle);
        return false;
    }
    g.mTileMapWidth = w;
    g.mTileMapHeight = h;

    raw = (uint8_t *)g.tileMap;
    {
        uint16_t csize;
        uint8_t *comp;

        if (ti_Read(&csize, 2, 1, handle) != 1 || csize == 0) {
            free(g.tileMap);
            g.tileMap = NULL;
            g.mTileMapWidth = 0;
            g.mTileMapHeight = 0;
            ti_Close(handle);
            return false;
        }
        if (csize <= (uint16_t)ntiles) {
            comp = raw + ntiles;
        } else {
            comp = (uint8_t *)malloc(csize);
            if (!comp) {
                free(g.tileMap);
                g.tileMap = NULL;
                g.mTileMapWidth = 0;
                g.mTileMapHeight = 0;
                ti_Close(handle);
                return false;
            }
        }
        if (ti_Read(comp, (size_t)csize, 1, handle) != 1) {
            if (csize > (uint16_t)ntiles) {
                free(comp);
            }
            free(g.tileMap);
            g.tileMap = NULL;
            g.mTileMapWidth = 0;
            g.mTileMapHeight = 0;
            ti_Close(handle);
            return false;
        }
        zx7_Decompress(raw, comp);
        if (csize > (uint16_t)ntiles) {
            free(comp);
        }
    }
    for (i = ntiles - 1; i >= 0; i--) {
        g.tileMap[i] = raw[i];
    }

    g.mNumMoveObj = nmo;
    for (i = 0; i < nmo; i++) {
        uint8_t mv[8];
        if (ti_Read(mv, 8, 1, handle) != 1) {
            ti_Close(handle);
            return false;
        }
        g.mMOTopLeft[i][0] = mv[0];
        g.mMOTopLeft[i][1] = mv[1];
        g.mMOBotRight[i][0] = mv[2];
        g.mMOBotRight[i][1] = mv[3];
        g.mMODirection[i][0] = (int8_t)mv[4];
        g.mMODirection[i][1] = (int8_t)mv[5];
        g.mMOOffset[i][0] = mv[6];
        g.mMOOffset[i][1] = mv[7];
    }
    ti_Close(handle);
    return true;
}

void create_buffer_focused(int world_x, int world_y, int size, int xspeed, int yspeed)
{
    int col = world_x / 12;
    int row = world_y / 12;

    if (world_x < HALF_VIEW) {
        g.scrollFlag = false;
        g.scrollOffset = HALF_VIEW;
        g.rightDrawEdge = VIEW_WIDTH;
        g.leftDrawEdge = 0;
        g.tileX = 0;
    } else if (world_x > (g.mTileMapWidth * TILE_SIZE) - HALF_VIEW) {
        g.scrollFlag = false;
        g.scrollOffset = BUFFER_WIDTH - HALF_VIEW;
        g.rightDrawEdge = BUFFER_WIDTH;
        g.leftDrawEdge = BUFFER_WIDTH - VIEW_WIDTH;
        g.tileX = g.mTileMapWidth - BUFFER_TILE_WIDTH;
    } else {
        g.scrollFlag = true;
        g.scrollOffset = 0;
        g.rightDrawEdge = RIGHT_START + 1;
        g.leftDrawEdge = LEFT_START + 1;
        g.tileX = col - HALF_BUFFER_TILES;
    }
    g.divisorLine = BUFFER_WIDTH;
    g.tileY = (row / 7) * 7;
    g.divTileX = g.tileX + BUFFER_TILE_WIDTH;
    g.divTileY = g.tileY;
    ball_init(world_x - (g.tileX * 12), (world_y - (g.tileY * 12)) - 1, size);
    g.ball.xSpeed = xspeed;
    g.ball.ySpeed = yspeed;
}

void create_new_level(void)
{
    cache_valid = false;
    if (!load_level(g.mLevelNum)) {
        g.mTileMapWidth = 0;
        g.mTileMapHeight = 0;
        return;
    }
    g.numRings = 0;
    g.mLevelDisCntr = LEVEL_DISPLAY_TIME;
    g.mPaintUIFlag = true;
    g.mLeaveGame = false;
    g.mOpenExitFlag = false;
    create_buffer_focused((g.mStartCol * 12) + (g.mStartBallSize >> 1),
        (g.mStartRow * 12) + (g.mStartBallSize >> 1),
        g.mStartBallSize, 0, 0);
    ball_set_respawn(g.mStartCol, g.mStartRow);
}

void screen_flip(void)
{
    int i = g.ball.xPos / TILE_SIZE;
    int i2 = (g.ball.xPos - (i * TILE_SIZE)) - (TILE_SIZE / 2);

    if (g.ball.yPos < 0) {
        g.tileY -= 7;
        g.divTileY -= 7;
        g.ball.yPos += 84;
    } else if (g.ball.yPos > 96) {
        g.tileY += 7;
        g.divTileY += 7;
        g.ball.yPos -= 84;
    }

    if (!g.scrollFlag && g.tileX - (BUFFER_TILE_WIDTH - (g.divisorLine / TILE_SIZE)) == 0) {
        if (g.divisorLine < g.ball.xPos) {
            g.ball.xPos -= g.divisorLine;
        } else {
            g.ball.xPos = (g.ball.xPos - g.divisorLine) + BUFFER_WIDTH;
        }
        g.tileX = 0;
        g.leftDrawEdge = 0;
        g.rightDrawEdge = VIEW_WIDTH;
        g.scrollOffset = HALF_VIEW;
    } else if (!g.scrollFlag) {
        g.tileX = g.mTileMapWidth - BUFFER_TILE_WIDTH;
        g.leftDrawEdge = BUFFER_WIDTH - VIEW_WIDTH;
        g.rightDrawEdge = BUFFER_WIDTH;
        if (g.ball.xPos > g.divisorLine) {
            g.ball.xPos = BUFFER_WIDTH - ((g.divisorLine + BUFFER_WIDTH) - g.ball.xPos);
        } else {
            g.ball.xPos = BUFFER_WIDTH - (g.divisorLine - g.ball.xPos);
        }
        g.scrollOffset = BUFFER_WIDTH - HALF_VIEW;
    } else {
        if (g.ball.xPos > g.divisorLine) {
            g.tileX = ((g.tileX - BUFFER_TILE_WIDTH) + i) - HALF_BUFFER_TILES;
        } else {
            g.tileX = (g.tileX + i) - HALF_BUFFER_TILES;
        }
        if (g.tileX < 0) {
            i2 += g.tileX * TILE_SIZE;
            g.tileX = 0;
        } else if (g.tileX > (g.mTileMapWidth - BUFFER_TILE_WIDTH) - 1) {
            i2 += (((g.tileX - g.mTileMapWidth) - BUFFER_TILE_WIDTH) - 1) * TILE_SIZE;
            g.tileX = (g.mTileMapWidth - BUFFER_TILE_WIDTH) - 1;
        }
        g.leftDrawEdge = LEFT_START + i2;
        g.rightDrawEdge = RIGHT_START + i2;
        g.ball.xPos = HALF_BUFFER + i2;
    }
    g.divTileX = g.tileX + BUFFER_TILE_WIDTH;
    g.divisorLine = BUFFER_WIDTH;
}

void update_moving_spikes(void)
{
    int i, max_x, max_y;

    for (i = 0; i < g.mNumMoveObj; i++) {
        g.mMOOffset[i][0] = (int16_t)(g.mMOOffset[i][0] + g.mMODirection[i][0]);
        max_x = ((g.mMOBotRight[i][0] - g.mMOTopLeft[i][0]) - 2) * 12;
        max_y = ((g.mMOBotRight[i][1] - g.mMOTopLeft[i][1]) - 2) * 12;
        if (g.mMOOffset[i][0] < 0) {
            g.mMOOffset[i][0] = 0;
        } else if (g.mMOOffset[i][0] > max_x) {
            g.mMOOffset[i][0] = (int16_t)max_x;
        }
        if (g.mMOOffset[i][0] == 0 || g.mMOOffset[i][0] == max_x) {
            g.mMODirection[i][0] = (int16_t)(-g.mMODirection[i][0]);
        }
        g.mMOOffset[i][1] = (int16_t)(g.mMOOffset[i][1] + g.mMODirection[i][1]);
        if (g.mMOOffset[i][1] < 0) {
            g.mMOOffset[i][1] = 0;
        } else if (g.mMOOffset[i][1] > max_y) {
            g.mMOOffset[i][1] = (int16_t)max_y;
        }
        if (g.mMOOffset[i][1] == 0 || g.mMOOffset[i][1] == max_y) {
            g.mMODirection[i][1] = (int16_t)(-g.mMODirection[i][1]);
        }
    }
}

int find_spike_index(int col, int row)
{
    int i;
    for (i = 0; i < g.mNumMoveObj; i++) {
        if (g.mMOTopLeft[i][0] <= col && g.mMOBotRight[i][0] > col
            && g.mMOTopLeft[i][1] <= row && g.mMOBotRight[i][1] > row) {
            return i;
        }
    }
    return -1;
}

void open_exit(void)
{
    g.mImageOffset += 4;
    if (g.mImageOffset >= 24) {
        g.mImageOffset = 24;
        g.mOpenFlag = true;
    }
}

void test_scroll(int x, int xoff)
{
    if (!g.scrollFlag) {
        if (g.tileX - (BUFFER_TILE_WIDTH - (g.divisorLine / TILE_SIZE)) <= 0 && x >= g.scrollOffset && x < g.scrollOffset + 10) {
            g.scrollFlag = true;
            xoff = x - g.scrollOffset;
        }
        if (g.tileX + (g.divisorLine / TILE_SIZE) >= g.mTileMapWidth && x <= g.scrollOffset && x > g.scrollOffset - 10) {
            g.scrollFlag = true;
            xoff = x - g.scrollOffset;
        }
    }
    if (g.scrollFlag) {
        g.leftDrawEdge += xoff;
        g.rightDrawEdge += xoff;
    }
}

void scroll_buffer(int x, int xoff, int min_off)
{
    (void)x;
    if (g.rightDrawEdge < 0) {
        g.rightDrawEdge += BUFFER_WIDTH;
    }
    if (g.rightDrawEdge > g.divisorLine && g.rightDrawEdge <= g.divisorLine + TILE_SIZE) {
        if (g.tileX + (g.divisorLine / TILE_SIZE) >= g.mTileMapWidth) {
            g.leftDrawEdge -= xoff;
            g.rightDrawEdge -= xoff;
            if (g.rightDrawEdge < 0) {
                g.rightDrawEdge += BUFFER_WIDTH;
            }
            if (g.scrollFlag) {
                g.scrollFlag = false;
                g.scrollOffset = g.rightDrawEdge - HALF_VIEW;
                if (g.scrollOffset < min_off) {
                    g.scrollOffset += BUFFER_WIDTH;
                }
            }
        } else {
            if (g.divisorLine >= BUFFER_WIDTH) {
                g.divisorLine = 0;
                g.tileX += BUFFER_TILE_WIDTH;
            }
            if (g.rightDrawEdge >= BUFFER_WIDTH) {
                g.rightDrawEdge -= BUFFER_WIDTH;
            }
            g.divisorLine += TILE_SIZE;
            g.divTileX++;
        }
    } else if (g.rightDrawEdge > BUFFER_WIDTH) {
        g.rightDrawEdge -= BUFFER_WIDTH;
    }
    if (g.leftDrawEdge >= BUFFER_WIDTH) {
        g.leftDrawEdge -= BUFFER_WIDTH;
    }
    if (g.leftDrawEdge < 0) {
        g.leftDrawEdge += BUFFER_WIDTH;
    }
    if (g.leftDrawEdge < g.divisorLine && g.leftDrawEdge >= g.divisorLine - TILE_SIZE) {
        if (g.tileX - (BUFFER_TILE_WIDTH - (g.divisorLine / TILE_SIZE)) <= 0) {
            g.leftDrawEdge -= xoff;
            g.rightDrawEdge -= xoff;
            if (g.leftDrawEdge >= BUFFER_WIDTH) {
                g.leftDrawEdge -= BUFFER_WIDTH;
            }
            if (g.scrollFlag) {
                g.scrollFlag = false;
                g.scrollOffset = (g.leftDrawEdge + HALF_VIEW) % BUFFER_WIDTH;
                if (g.scrollOffset < min_off) {
                    g.scrollOffset += BUFFER_WIDTH;
                }
            }
            return;
        }
        g.divisorLine -= TILE_SIZE;
        g.divTileX--;
        if (g.divisorLine <= 0) {
            g.divisorLine = BUFFER_WIDTH;
            g.tileX -= BUFFER_TILE_WIDTH;
        }
    }
}

/* Map column and first map row of every ring-buffer column. */
static void map_columns(void)
{
    int i = g.tileX;
    int n;

    for (n = 0; n < BUFFER_TILE_WIDTH; n++) {
        bool past = n * TILE_SIZE >= g.divisorLine;
        if (past && i >= g.tileX) {
            i = g.divTileX - BUFFER_TILE_WIDTH;
        }
        col_map[n] = i;
        col_row[n] = past ? g.divTileY : g.tileY;
        i++;
    }
}

static void draw_ball_sprite(void)
{
    gfx_sprite_t *ball_img;
    int half;

    half = (g.ball.ballState == BALL_STATE_POPPED) ? 6 : g.ball.mHalfBallSize;
    if (g.ball.ballState == BALL_STATE_POPPED) {
        ball_img = spr_ball[1];
    } else if (g.ball.mBallSize == 16) {
        ball_img = spr_ball[2];
    } else {
        ball_img = spr_ball[0];
    }
    blit_sprite(ball_img, g.ball.xPos - half, g.ball.yPos - half, true);
    if (g.ball.ballState == BALL_STATE_POPPED) {
        if (g.ball.xPos > BUFFER_WIDTH - NORMAL_SIZE) {
            blit_sprite(ball_img, g.ball.xPos - BUFFER_WIDTH - 6, g.ball.yPos - 6, true);
        }
    } else if (g.ball.xPos > BUFFER_WIDTH - g.ball.mBallSize) {
        blit_sprite(ball_img, g.ball.xPos - BUFFER_WIDTH - half, g.ball.yPos - half, true);
    }
}

static void draw_world(void)
{
    int col, row, i;

    map_columns();
    hoop_count = 0;
    for (col = 0; col < BUFFER_TILE_WIDTH; col++) {
        for (row = 0; row < BUFFER_TILE_HEIGHT; row++) {
            draw_tile(col_map[col], col_row[col] + row, col * 12, row * 12);
        }
    }

    if (paint_mode == 1) {
        return;
    }

    draw_ball_sprite();
    for (i = 0; i < hoop_count; i++) {
        blit_sprite(hoop_list[i].img, hoop_list[i].bufx, hoop_list[i].bufy, true);
    }
}

static bool menu_bg_valid;

static void use_view(void)
{
    draw_base = view_ring;
    draw_pitch = BUFFER_WIDTH;
    draw_clip_w = BUFFER_WIDTH;
    draw_clip_top = 0;
    draw_scale = 1;
    cam_left = 0;
    view_shift = 0;
    clip_view();
}

/* Tiles drawn with a solid 12x12 sprite cover every pixel of their cell. */
static bool is_opaque_id(uint8_t id)
{
    return (id >= 1 && id <= 8) || (id >= 29 && id <= 33) || id == 38 || (id >= 47 && id <= 54);
}

/* Paints from cache_cells, which update_static_view has just filled. */
static void paint_column(int col)
{
    uint8_t y, row;
    int bufx = col * TILE_SIZE;
    int mc = col_map[col];
    int mr = col_row[col];
    const uint8_t *cells = cache_cells[col];
    uint8_t *p = view_ring + bufx;

    for (row = 0; row < BUFFER_TILE_HEIGHT; row++) {
        uint8_t v = cells[row];

        if (is_opaque_id(v & ID_WATER_MASK)) {
            p += TILE_SIZE * BUFFER_WIDTH;
        } else {
            for (y = 0; y < TILE_SIZE; y++) {
                memset(p, PAL_BG, TILE_SIZE);
                p += BUFFER_WIDTH;
            }
        }
        if (v) {
            draw_cell(v, mc, mr + row, bufx, row * TILE_SIZE);
        }
    }
}

/* Moving spikes are drawn per spike, not per cell of their track. */
static bool is_overlay_id(uint8_t id)
{
    return id == 9 || (id >= 13 && id <= 28);
}

static void update_static_view(void)
{
    int col, w;
    uint8_t row;

    if (!g.tileMap || g.mTileMapWidth <= 0) {
        memset(view_ring, PAL_BG, sizeof(view_ring));
        cache_valid = false;
        overlay_count = 0;
        return;
    }

    use_view();
    paint_mode = 1;
    map_columns();
    w = g.mTileMapWidth;
    overlay_count = 0;
    for (col = 0; col < BUFFER_TILE_WIDTH; col++) {
        uint8_t *cached = cache_cells[col];
        int mc = col_map[col];
        int mr = col_row[col];
        bool changed = !cache_valid;
        bool col_in = mc >= 0 && mc < w;
        const uint16_t *cell = col_in ? &g.tileMap[mr * w + mc] : NULL;

        for (row = 0; row < BUFFER_TILE_HEIGHT; row++, mr++) {
            uint8_t v = 0;
            if (col_in && mr >= 0 && mr < g.mTileMapHeight) {
                v = (uint8_t)(*cell & TILE_DIRTY_MASK);
                if (is_overlay_id(v & ID_WATER_MASK)) {
                    overlay_cells[overlay_count++] = (uint8_t)(col * BUFFER_TILE_HEIGHT + row);
                }
            }
            if (cached[row] != v) {
                cached[row] = v;
                changed = true;
            }
            cell += w;
        }
        if (changed) {
            paint_column(col);
        }
    }
    cache_valid = true;
    paint_mode = 2;
}

static void paint_dynamic_view(void)
{
    use_view();
    paint_mode = 2;
    draw_world();
}

static void blit_view(void)
{
    blit_view_2x(view_ring + VIEW_TOP * BUFFER_WIDTH, view_left,
        VIEW_HEIGHT - VIEW_TOP, &gfx_vbuffer[VIEW_TOP * SCALE][OFFSET_X]);
}

static void set_view_left(void)
{
    int left = g.leftDrawEdge % BUFFER_WIDTH;

    if (left < 0) {
        left += BUFFER_WIDTH;
    }
    view_left = (unsigned)left;
}

static void render_view(void)
{
    update_static_view();
    set_view_left();
    if (!g.tileMap || g.mTileMapWidth <= 0) {
        return;
    }
    /* Menu picture includes the ball. Gameplay must rebuild a clean cache. */
    paint_dynamic_view();
    cache_valid = false;
}

void preload_menu_background(void)
{
    g.mLevelNum = 1;
    g.numLives = 3;
    g.mScore = 0;
    g.bonusCntrValue = 0;
    create_new_level();
    g.mLevelDisCntr = 0;
    g.mPaintUIFlag = false;
    render_view();
    /* The frame lives in the existing playfield view. Drop the map. */
    free(g.tileMap);
    g.tileMap = NULL;
    g.mTileMapWidth = 0;
    g.mTileMapHeight = 0;
    g.mNumMoveObj = 0;
    menu_bg_valid = true;
}

void invalidate_menu_background(void)
{
    menu_bg_valid = false;
}

void blit_menu_background(void)
{
    if (!menu_bg_valid) {
        preload_menu_background();
    }
    blit_view();
}

static gfx_sprite_t *hoop_front(int id)
{
    switch (id) {
        case 13: return tile_images[33];
        case 14: return tile_images[34];
        case 15: return tile_images[18];
        case 16: return tile_images[20];
        case 17: return tile_images[41];
        case 18: return tile_images[42];
        case 19: return tile_images[26];
        case 20: return tile_images[28];
        case 21: return tile_images[29];
        case 22: return tile_images[30];
        case 23: return tile_images[14];
        case 24: return tile_images[16];
        case 25: return tile_images[37];
        case 26: return tile_images[38];
        case 27: return tile_images[22];
        case 28: return tile_images[24];
        default: return NULL;
    }
}

static void use_lcd(void)
{
    draw_base = &gfx_vbuffer[0][0];
    draw_pitch = GFX_LCD_WIDTH;
    draw_clip_w = VIEW_WIDTH;
    draw_clip_top = VIEW_TOP;
    draw_scale = 2;
    cam_left = g.leftDrawEdge;
    clip_view();
}

static bool view_tile_hits(int bufx, int bufy, int bx, int by, int bw, int bh)
{
    int vx = buf_to_view_x(bufx);
    int bvx = buf_to_view_x(bx);

    return vx < bvx + bw && vx + TILE_SIZE > bvx
        && bufy < by + bh && bufy + TILE_SIZE > by;
}

/* Each spike covers at most 3x3 cells; only those are visited. */
static void paint_moving_spikes(void)
{
    int i, n, mr, sx, sy, c0, c1, r0, r1;

    for (i = 0; i < g.mNumMoveObj; i++) {
        sx = g.mMOTopLeft[i][0] * TILE_SIZE + g.mMOOffset[i][0];
        sy = g.mMOTopLeft[i][1] * TILE_SIZE + g.mMOOffset[i][1];
        c0 = sx / TILE_SIZE;
        c1 = (sx + 23) / TILE_SIZE;
        r0 = sy / TILE_SIZE;
        r1 = (sy + 23) / TILE_SIZE;
        for (n = 0; n < BUFFER_TILE_WIDTH; n++) {
            int mc = col_map[n];
            int bufx = n * TILE_SIZE;

            if (mc < c0 || mc > c1 || mc >= g.mTileMapWidth || !buf_x_visible(bufx, TILE_SIZE)) {
                continue;
            }
            for (mr = r0; mr <= r1; mr++) {
                int row = mr - col_row[n];

                if (row < 0 || row >= BUFFER_TILE_HEIGHT || mr >= g.mTileMapHeight
                    || (TILE_AT(mr, mc) & ID_WATER_MASK & TILE_DIRTY_MASK) != 10
                    || find_spike_index(mc, mr) != i) {
                    continue;
                }
                draw_spike_part(i, mc, mr, bufx, row * TILE_SIZE);
            }
        }
    }
}

/* Door, spikes, the ball, and hoop fronts the ball is under. The rest of
 * the picture was already doubled from the static cache. */
static void paint_lcd_overlays(void)
{
    int pass, i;
    int half, bx, by, bw, ball_wrap;

    half = (g.ball.ballState == BALL_STATE_POPPED) ? 6 : g.ball.mHalfBallSize;
    bx = g.ball.xPos - half;
    by = g.ball.yPos - half;
    bw = half * 2;
    ball_wrap = (g.ball.ballState == BALL_STATE_POPPED)
        ? (g.ball.xPos > BUFFER_WIDTH - NORMAL_SIZE)
        : (g.ball.xPos > BUFFER_WIDTH - g.ball.mBallSize);

    use_lcd();
    paint_mode = 2;
    for (pass = 0; pass < 2; pass++) {
        view_shift = (pass == 0) ? 0 : BUFFER_WIDTH;
        if (pass == 1 && g.leftDrawEdge + VIEW_WIDTH <= BUFFER_WIDTH) {
            break;
        }
        hoop_count = 0;
        for (i = 0; i < overlay_count; i++) {
            uint8_t cell = overlay_cells[i];
            int col = cell / BUFFER_TILE_HEIGHT;
            int row = cell % BUFFER_TILE_HEIGHT;
            int bufx = col * TILE_SIZE;
            int bufy = row * TILE_SIZE;
            int mc = col_map[col];
            int mr = col_row[col] + row;
            int id;
            gfx_sprite_t *front;

            if (!buf_x_visible(bufx, TILE_SIZE)) {
                continue;
            }
            id = TILE_AT(mr, mc) & ID_WATER_MASK & TILE_DIRTY_MASK;
            if (id == 9) {
                draw_tile(mc, mr, bufx, bufy);
                continue;
            }
            if (!view_tile_hits(bufx, bufy, bx, by, bw, bw)
                && !(ball_wrap && view_tile_hits(bufx, bufy, bx - BUFFER_WIDTH, by, bw, bw))) {
                continue;
            }
            front = hoop_front(id);
            if (front) {
                add_hoop(front, bufx, bufy);
            }
        }
        paint_moving_spikes();
        draw_ball_sprite();
        for (i = 0; i < hoop_count; i++) {
            blit_sprite(hoop_list[i].img, hoop_list[i].bufx, hoop_list[i].bufy, true);
        }
    }
    view_shift = 0;
    use_view();
}

void draw_playfield(void)
{
    update_static_view();
    set_view_left();
    TIMING_MARK(TP_STATIC);
    gfx_Wait();
    TIMING_MARK(TP_WAIT);
    blit_view();
    TIMING_MARK(TP_BLIT);
    if (g.tileMap && g.mTileMapWidth > 0) {
        paint_lcd_overlays();
    }
    TIMING_MARK(TP_OVERLAY);

    if (letterbox_frames && OFFSET_X > 0) {
        gfx_SetColor(PAL_BLACK);
        gfx_FillRectangle_NoClip(0, 0, OFFSET_X, GFX_LCD_HEIGHT);
        gfx_FillRectangle_NoClip(OFFSET_X + LCD_GAME_W, 0,
            GFX_LCD_WIDTH - (OFFSET_X + LCD_GAME_W), GFX_LCD_HEIGHT);
        letterbox_frames--;
    }
}
