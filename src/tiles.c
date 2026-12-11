#include "bounce.h"
#include "gfx/gfx.h"
#include <fileioc.h>
#include <compression.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "tile_images.inc"

void blit_view_2x(void);

#define MAX_HOOP_OVERLAYS 32
#define SPRITE_CACHE_BYTES 14000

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
static uint8_t view_sprite_data[2 + VIEW_WIDTH * VIEW_HEIGHT];
gfx_sprite_t *view_sprite;
static uint8_t sprite_cache[SPRITE_CACHE_BYTES];
static uint16_t sprite_cache_used;
static gfx_sprite_t *spr_spike;
static gfx_sprite_t *spr_ball[3];
static gfx_sprite_t *spr50[4], *spr51[4], *spr52[4], *spr54[4];
static uint8_t letterbox_frames;
static int vclip_x0, vclip_y0, vclip_x1, vclip_y1;

static void add_hoop(gfx_sprite_t *img, int bufx, int bufy)
{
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
    return bufx + view_shift - g.leftDrawEdge;
}

int buf_to_lcd_x(int bufx)
{
    return OFFSET_X + buf_to_view_x(bufx) * SCALE;
}

bool buf_x_visible(int bufx, int width)
{
    int x = bufx + view_shift;
    return x + width > g.leftDrawEdge && x < g.leftDrawEdge + VIEW_WIDTH;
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
    vclip_y0 = 0;
    vclip_x1 = VIEW_WIDTH;
    vclip_y1 = VIEW_HEIGHT;
}

static void set_vclip(int x0, int y0, int x1, int y1)
{
    if (x0 < 0) {
        x0 = 0;
    }
    if (y0 < 0) {
        y0 = 0;
    }
    if (x1 > VIEW_WIDTH) {
        x1 = VIEW_WIDTH;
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
    dst = view_sprite->data + y * VIEW_WIDTH + x;
    for (row = 0; row < h; row++) {
        memset(dst, color, (size_t)w);
        dst += VIEW_WIDTH;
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
    dst = view_sprite->data + y * VIEW_WIDTH + x;
    if (!trans) {
        for (row = 0; row < h; row++) {
            memcpy(dst, src, (size_t)w);
            src += pitch;
            dst += VIEW_WIDTH;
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
            dst += VIEW_WIDTH;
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
    if (!trans && img->width == 12 && img->height == 12
        && x >= vclip_x0 && y >= vclip_y0
        && x + 12 <= vclip_x1 && y + 12 <= vclip_y1) {
        dst = view_sprite->data + y * VIEW_WIDTH + x;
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
            dst += VIEW_WIDTH;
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

static void draw_tile(int map_col, int map_row, int bufx, int bufy)
{
    uint16_t cell;
    int id;
    bool water;
    uint8_t bg;
    int spike, local_x, local_y, ox, oy, clip_x, clip_y, exit_ox, exit_oy;

    if (map_row < 0 || map_col < 0 || map_row >= g.mTileMapHeight || map_col >= g.mTileMapWidth) {
        return;
    }

    cell = TILE_AT(map_row, map_col);
    if (cell & TILE_DIRTY) {
        TILE_AT(map_row, map_col) = (uint16_t)(cell & TILE_DIRTY_MASK);
        cell = TILE_AT(map_row, map_col);
    }
    water = (cell & ID_WATER_FLAG) != 0;
    id = cell & ID_WATER_MASK & TILE_DIRTY_MASK;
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
            spike = find_spike_index(map_col, map_row);
            if (spike != -1) {
                local_x = (map_col - g.mMOTopLeft[spike][0]) * 12;
                local_y = (map_row - g.mMOTopLeft[spike][1]) * 12;
                ox = g.mMOOffset[spike][0] - local_x;
                oy = g.mMOOffset[spike][1] - local_y;
                if ((ox > -36 && ox < 12) || (oy > -36 && oy < 12)) {
                    clip_x = buf_to_view_x(bufx);
                    clip_y = bufy;
                    set_vclip(clip_x, clip_y, clip_x + TILE_SIZE, clip_y + TILE_SIZE);
                    view_blit(spr_spike, buf_to_view_x(bufx + ox), bufy + oy, true);
                    clip_view();
                }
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

void tiles_init(void)
{
    int i;

    scratch24 = (gfx_sprite_t *)scratch24_data;
    scratch24->width = 12;
    scratch24->height = 12;
    scratch24b = (gfx_sprite_t *)scratch24b_data;
    scratch24b->width = 12;
    scratch24b->height = 12;
    view_sprite = (gfx_sprite_t *)view_sprite_data;
    view_sprite->width = VIEW_WIDTH;
    view_sprite->height = VIEW_HEIGHT;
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

    if (world_x < 64) {
        g.scrollFlag = false;
        g.scrollOffset = 64;
        g.rightDrawEdge = 128;
        g.leftDrawEdge = 0;
        g.tileX = 0;
    } else if (world_x > (g.mTileMapWidth * 12) - 64) {
        g.scrollFlag = false;
        g.scrollOffset = 92;
        g.rightDrawEdge = BUFFER_WIDTH;
        g.leftDrawEdge = 28;
        g.tileX = g.mTileMapWidth - 13;
    } else {
        g.scrollFlag = true;
        g.scrollOffset = 0;
        g.rightDrawEdge = 143;
        g.leftDrawEdge = 15;
        g.tileX = col - 6;
    }
    g.divisorLine = BUFFER_WIDTH;
    g.tileY = (row / 7) * 7;
    g.divTileX = g.tileX + 13;
    g.divTileY = g.tileY;
    ball_init(world_x - (g.tileX * 12), (world_y - (g.tileY * 12)) - 1, size);
    g.ball.xSpeed = xspeed;
    g.ball.ySpeed = yspeed;
}

void create_new_level(void)
{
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
    int i = g.ball.xPos / 12;
    int i2 = (g.ball.xPos - (i * 12)) - 6;

    if (g.ball.yPos < 0) {
        g.tileY -= 7;
        g.divTileY -= 7;
        g.ball.yPos += 84;
    } else if (g.ball.yPos > 96) {
        g.tileY += 7;
        g.divTileY += 7;
        g.ball.yPos -= 84;
    }

    if (!g.scrollFlag && g.tileX - (13 - (g.divisorLine / 12)) == 0) {
        if (g.divisorLine < g.ball.xPos) {
            g.ball.xPos -= g.divisorLine;
        } else {
            g.ball.xPos = (g.ball.xPos - g.divisorLine) + BUFFER_WIDTH;
        }
        g.tileX = 0;
        g.leftDrawEdge = 0;
        g.rightDrawEdge = 128;
        g.scrollOffset = 64;
    } else if (!g.scrollFlag) {
        g.tileX = g.mTileMapWidth - 13;
        g.leftDrawEdge = 28;
        g.rightDrawEdge = BUFFER_WIDTH;
        if (g.ball.xPos > g.divisorLine) {
            g.ball.xPos = BUFFER_WIDTH - ((g.divisorLine + BUFFER_WIDTH) - g.ball.xPos);
        } else {
            g.ball.xPos = BUFFER_WIDTH - (g.divisorLine - g.ball.xPos);
        }
        g.scrollOffset = 92;
    } else {
        if (g.ball.xPos > g.divisorLine) {
            g.tileX = ((g.tileX - 13) + i) - 6;
        } else {
            g.tileX = (g.tileX + i) - 6;
        }
        if (g.tileX < 0) {
            i2 += g.tileX * 12;
            g.tileX = 0;
        } else if (g.tileX > (g.mTileMapWidth - 13) - 1) {
            i2 += (((g.tileX - g.mTileMapWidth) - 13) - 1) * 12;
            g.tileX = (g.mTileMapWidth - 13) - 1;
        }
        g.leftDrawEdge = 14 + i2;
        g.rightDrawEdge = 142 + i2;
        g.ball.xPos = 78 + i2;
    }
    g.divTileX = g.tileX + 13;
    g.divisorLine = BUFFER_WIDTH;
}

void update_moving_spikes(void)
{
    int i, t, r, c;
    int old_x, old_y, max_x, max_y, x0, x1, y0, y1;

    for (i = 0; i < g.mNumMoveObj; i++) {
        old_x = g.mMOOffset[i][0];
        old_y = g.mMOOffset[i][1];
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
        x0 = old_x;
        x1 = g.mMOOffset[i][0];
        y0 = old_y;
        y1 = g.mMOOffset[i][1];
        if (x1 < x0) {
            t = x1;
            x1 = x0;
            x0 = t;
        }
        if (y1 < y0) {
            t = y1;
            y1 = y0;
            y0 = t;
        }
        for (c = x0 / 12; c < ((x1 + 23) / 12) + 1; c++) {
            for (r = y0 / 12; r < ((y1 + 23) / 12) + 1; r++) {
                int mr = g.mMOTopLeft[i][1] + r;
                int mc = g.mMOTopLeft[i][0] + c;
                if (mr >= 0 && mc >= 0 && mr < g.mTileMapHeight && mc < g.mTileMapWidth) {
                    TILE_AT(mr, mc) |= TILE_DIRTY;
                }
            }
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
        if (g.tileX - (13 - (g.divisorLine / 12)) <= 0 && x >= g.scrollOffset && x < g.scrollOffset + 10) {
            g.scrollFlag = true;
            xoff = x - g.scrollOffset;
        }
        if (g.tileX + (g.divisorLine / 12) >= g.mTileMapWidth && x <= g.scrollOffset && x > g.scrollOffset - 10) {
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
    if (g.rightDrawEdge > g.divisorLine && g.rightDrawEdge <= g.divisorLine + 12) {
        if (g.tileX + (g.divisorLine / 12) >= g.mTileMapWidth) {
            g.leftDrawEdge -= xoff;
            g.rightDrawEdge -= xoff;
            if (g.rightDrawEdge < 0) {
                g.rightDrawEdge += BUFFER_WIDTH;
            }
            if (g.scrollFlag) {
                g.scrollFlag = false;
                g.scrollOffset = g.rightDrawEdge - 64;
                if (g.scrollOffset < min_off) {
                    g.scrollOffset += BUFFER_WIDTH;
                }
            }
        } else {
            if (g.divisorLine >= 156) {
                g.divisorLine = 0;
                g.tileX += 13;
            }
            if (g.rightDrawEdge >= 156) {
                g.rightDrawEdge -= BUFFER_WIDTH;
            }
            g.divisorLine += 12;
            g.divTileX++;
        }
    } else if (g.rightDrawEdge > 156) {
        g.rightDrawEdge -= BUFFER_WIDTH;
    }
    if (g.leftDrawEdge >= 156) {
        g.leftDrawEdge -= BUFFER_WIDTH;
    }
    if (g.leftDrawEdge < 0) {
        g.leftDrawEdge += BUFFER_WIDTH;
    }
    if (g.leftDrawEdge < g.divisorLine && g.leftDrawEdge >= g.divisorLine - 12) {
        if (g.tileX - (13 - (g.divisorLine / 12)) <= 0) {
            g.leftDrawEdge -= xoff;
            g.rightDrawEdge -= xoff;
            if (g.leftDrawEdge >= 156) {
                g.leftDrawEdge -= BUFFER_WIDTH;
            }
            if (g.scrollFlag) {
                g.scrollFlag = false;
                g.scrollOffset = (g.leftDrawEdge + 64) % BUFFER_WIDTH;
                if (g.scrollOffset < min_off) {
                    g.scrollOffset += BUFFER_WIDTH;
                }
            }
            return;
        }
        g.divisorLine -= 12;
        g.divTileX--;
        if (g.divisorLine <= 0) {
            g.divisorLine = BUFFER_WIDTH;
            g.tileX -= 13;
        }
    }
}

static void map_buffer_column(int col, int *map_col, int *map_row_base)
{
    int i = g.tileX;
    int n;
    for (n = 0; n <= col; n++) {
        if (n * 12 >= g.divisorLine && i >= g.tileX) {
            i = g.divTileX - 13;
        }
        if (n == col) {
            *map_col = i;
            *map_row_base = (n * 12 >= g.divisorLine) ? g.divTileY : g.tileY;
            return;
        }
        i++;
    }
}

static void draw_world(void)
{
    int col, row, map_col, map_row_base, i;
    gfx_sprite_t *ball_img;
    int half;

    hoop_count = 0;
    for (col = 0; col < BUFFER_TILE_WIDTH; col++) {
        map_buffer_column(col, &map_col, &map_row_base);
        for (row = 0; row < BUFFER_TILE_HEIGHT; row++) {
            draw_tile(map_col, map_row_base + row, col * 12, row * 12);
        }
    }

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
        if (g.ball.xPos > 144) {
            blit_sprite(ball_img, g.ball.xPos - BUFFER_WIDTH - 6, g.ball.yPos - 6, true);
        }
    } else if (g.ball.xPos > BUFFER_WIDTH - g.ball.mBallSize) {
        blit_sprite(ball_img, g.ball.xPos - BUFFER_WIDTH - half, g.ball.yPos - half, true);
    }

    for (i = 0; i < hoop_count; i++) {
        blit_sprite(hoop_list[i].img, hoop_list[i].bufx, hoop_list[i].bufy, true);
    }
}

static bool menu_bg_valid;

static void render_view(void)
{
    clip_view();
    memset(view_sprite->data, PAL_BG, VIEW_WIDTH * VIEW_HEIGHT);

    view_shift = 0;
    draw_world();
    if (g.leftDrawEdge + VIEW_WIDTH > BUFFER_WIDTH) {
        view_shift = BUFFER_WIDTH;
        draw_world();
        view_shift = 0;
    }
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
    blit_view_2x();
}

void draw_playfield(void)
{
    render_view();

    blit_view_2x();

    if (letterbox_frames) {
        gfx_SetColor(PAL_BLACK);
        gfx_FillRectangle_NoClip(0, 0, OFFSET_X, GFX_LCD_HEIGHT);
        gfx_FillRectangle_NoClip(OFFSET_X + LCD_GAME_W, 0,
            GFX_LCD_WIDTH - (OFFSET_X + LCD_GAME_W), GFX_LCD_HEIGHT);
        letterbox_frames--;
    }
}
