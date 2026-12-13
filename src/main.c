#include <graphx.h>
#include <keypadc.h>
#include <fileioc.h>
#include <sys/timers.h>
#include <ti/getcsc.h>
#include <ti/screen.h>
#include <stdint.h>
#include "bounce.h"
#include "gfx/gfx.h"

/*
 * GameTimer.schedule(task, 0, 30) in the J2ME sources: one update per 30 ms,
 * 33.33 Hz. The 32768 Hz timer cannot hit 30 ms exactly; 983 counts is
 * 29.999 ms. Every tick owed is stepped before the next frame is drawn, so
 * game speed does not depend on frame rate.
 *
 * MAX_CATCHUP bounds the steps per drawn frame so the screen keeps updating;
 * the remainder carries over. Time is only discarded when a single step
 * stalls (level load), on entering or leaving play, or when play falls more
 * than MAX_BEHIND ticks behind.
 */
#define TICK_32K 983u
#define MAX_CATCHUP 10
#define MAX_BEHIND 33u
#define STALL_32K (TICK_32K * 2u)

#if TIMING_TEST
static uint32_t timing_lap_t;
static uint32_t timing_frame_t;
static uint32_t timing_ticks;
static uint16_t timing_drops;
static unsigned timing_lap_ms_x10;
static unsigned timing_phase[TP_COUNT];
static unsigned timing_shown[TP_COUNT];
static uint32_t timing_mark_t;

void timing_mark(uint8_t phase)
{
    uint32_t now = timer_Get(2);

    timing_phase[phase] += (unsigned)(now - timing_mark_t);
    timing_mark_t = now;
}

/* The strip shows the previous frame's phases, so its own cost is included. */
static void timing_begin_frame(void)
{
    uint8_t i;

    for (i = 0; i < TP_COUNT; i++) {
        timing_shown[i] = timing_phase[i];
        timing_phase[i] = 0;
    }
    timing_mark_t = timer_Get(2);
}

static void timing_on_step(void)
{
    uint32_t now = timer_Get(2);

    if (timing_ticks == 0) {
        timing_lap_t = now;
    }
    timing_ticks++;
    /* 100 intervals. 983 counts is 29.999 ms, so a true lap reads 2999.9. */
    if (timing_ticks > 1 && ((timing_ticks - 1) % 100u) == 0) {
        uint32_t counts = now - timing_lap_t;
        timing_lap_ms_x10 = (unsigned)((counts * 10000u + 16384u) / 32768u);
        timing_lap_t = now;
    }
}

/* A lap that spans discarded time would not measure the tick rate. */
static void timing_restart_lap(void)
{
    timing_ticks = 0;
}

static char *put_u(char *p, unsigned n)
{
    char tmp[8];
    int i = 0;

    if (n == 0) {
        *p++ = '0';
        return p;
    }
    while (n && i < 8) {
        tmp[i++] = (char)('0' + (n % 10u));
        n /= 10u;
    }
    while (i > 0) {
        *p++ = tmp[--i];
    }
    return p;
}

static char *put_dec1(char *p, unsigned x10)
{
    p = put_u(p, x10 / 10u);
    *p++ = '.';
    *p++ = (char)('0' + (x10 % 10u));
    return p;
}

/*
 * During play the playfield blit leaves the strip rows alone, so the strip is
 * redrawn on two frames in eight (once into each buffer) instead of costing
 * ~11 ms of text every frame. Menus clear the screen and redraw it each frame.
 */
static void timing_draw(uint8_t steps, bool every_frame)
{
    static uint8_t frame_no;
    char buf[48];
    char *p = buf;
    uint32_t now = timer_Get(2);
    uint32_t delta = 0;
    unsigned ms_x10 = 0;
    unsigned hz_x10 = 0;
    unsigned fps_x10 = 0;
    unsigned bar;
    uint8_t nsteps = steps ? steps : 1;

    if (timing_frame_t != 0) {
        delta = now - timing_frame_t;
        if (delta == 0) {
            delta = 1;
        }
    }
    timing_frame_t = now;
    if (!every_frame && (++frame_no & 7) >= 2) {
        return;
    }

    if (delta != 0) {
        /* This frame only. ms/Hz are per physics step; fps is pictures per second. */
        ms_x10 = (unsigned)((delta * 10000u + 16384u * nsteps) / (32768u * nsteps));
        hz_x10 = (unsigned)(((uint32_t)nsteps * 327680u + delta / 2u) / delta);
        fps_x10 = (unsigned)((327680u + delta / 2u) / delta);
        if (fps_x10 > 999) {
            fps_x10 = 999;
        }
    }

    gfx_SetColor(PAL_BLACK);
    gfx_FillRectangle_NoClip(0, 0, GFX_LCD_WIDTH, 28);
    gfx_SetTextScale(1, 1);
    gfx_SetTextTransparentColor(PAL_TRANS);
    gfx_SetTextBGColor(PAL_BLACK);
    gfx_SetTextFGColor((steps > 1 || timing_drops || (delta != 0 && (ms_x10 < 295 || ms_x10 > 305)))
        ? PAL_BONUS : PAL_TEXT);

    if (delta == 0) {
        gfx_PrintStringXY("--.-ms --.-Hz --.-fps", 4, 1);
    } else {
        p = put_dec1(p, ms_x10);
        *p++ = 'm';
        *p++ = 's';
        *p++ = ' ';
        p = put_dec1(p, hz_x10);
        *p++ = 'H';
        *p++ = 'z';
        *p++ = ' ';
        p = put_dec1(p, fps_x10);
        *p++ = 'f';
        *p++ = 'p';
        *p++ = 's';
        *p++ = ' ';
        *p++ = 'L';
        if (timing_lap_ms_x10 == 0) {
            *p++ = '-';
            *p++ = '-';
            *p++ = '-';
            *p++ = '-';
        } else {
            p = put_dec1(p, timing_lap_ms_x10);
        }
        *p++ = ' ';
        *p++ = 's';
        p = put_u(p, steps);
        if (timing_drops) {
            *p++ = ' ';
            *p++ = 'd';
            p = put_u(p, timing_drops);
        }
        *p = 0;
        gfx_PrintStringXY(buf, 4, 1);
    }

    /* Step, static cache, LCD wait, 2x blit, overlays, HUD, this strip: ms in the last frame. */
    {
        static const char labels[TP_COUNT] = { 'S', 'C', 'W', 'B', 'O', 'H', 'T' };
        uint8_t i;

        p = buf;
        for (i = 0; i < TP_COUNT; i++) {
            if (i) {
                *p++ = ' ';
            }
            *p++ = labels[i];
            p = put_dec1(p, (timing_shown[i] * 625u + 1024u) >> 11);
        }
        *p = 0;
        gfx_SetTextFGColor(PAL_TEXT);
        gfx_PrintStringXY(buf, 4, 11);
    }

    /* Fills across the screen once per 100 ticks (3.00 s) and jumps if a frame stepped twice. */
    bar = (unsigned)((timing_ticks % 100u) * 16u / 5u);
    gfx_SetColor(PAL_UI);
    gfx_FillRectangle_NoClip(0, 22, GFX_LCD_WIDTH, 4);
    gfx_SetColor(PAL_TEXT);
    if (bar > 0) {
        gfx_FillRectangle_NoClip(0, 22, (uint24_t)bar, 4);
    }
}
#endif

static int missing_appvar(const char *msg)
{
    os_ClrHome();
    os_PutStrFull(msg);
    while (!os_GetCSC()) {
    }
    return 1;
}

int main(void)
{
    uint8_t levels;
    uint32_t next_tick;
    uint32_t now;
    uint8_t steps;
    bool resync, was_playing;
    uint8_t kb_mode;

    if (BNCEGFX_init() == 0) {
        return missing_appvar("Missing BNCEGFX");
    }
    levels = ti_Open(LEVELS_APPVAR, "r");
    if (!levels) {
        return missing_appvar("Missing BNCELVL");
    }
    ti_Close(levels);

    gfx_Begin();
    gfx_SetPalette(global_palette, sizeof_global_palette, 0);
    gfx_SetTransparentColor(PAL_TRANS);
    gfx_SetDrawBuffer();
    gfx_FillScreen(PAL_BLACK);
    gfx_SwapDraw();
    gfx_FillScreen(PAL_BLACK);

    timer_Disable(2);
    timer_Set(2, 0);
    timer_Enable(2, TIMER_32K, TIMER_NOINT, TIMER_UP);

    game_init();
    /* The keypad rescans by itself, so reading keys never waits on a scan. */
    kb_mode = kb_GetMode();
    kb_SetMode(MODE_3_CONTINUOUS);

    /* First tick is immediate, then every 30 ms of real time. */
    next_tick = timer_Get(2) - TICK_32K;

    while (1) {
        now = timer_Get(2);
        while ((uint32_t)(now - next_tick) < TICK_32K) {
            game_poll_keys();
            /* Menus: act on a tap as soon as it is seen, don't wait out the tick. */
            if (!game_is_playing() && game_ui_input_pending()) {
                break;
            }
            now = timer_Get(2);
        }
        game_poll_keys();
#if TIMING_TEST
        timing_begin_frame();
#endif

        steps = 0;
        resync = false;
        was_playing = game_is_playing();
        while ((uint32_t)(now - next_tick) >= TICK_32K && steps < MAX_CATCHUP) {
            uint32_t step_start = now;

            game_poll_keys();
            if (!game_step()) {
                goto done;
            }
#if TIMING_TEST
            timing_on_step();
#endif
            next_tick += TICK_32K;
            steps++;
            now = timer_Get(2);
            if ((uint32_t)(now - step_start) > STALL_32K || game_is_playing() != was_playing) {
                resync = true;
                break;
            }
        }
        /* Early menu wake: one input step even if the tick is not due yet. */
        if (steps == 0 && !game_is_playing() && game_ui_input_pending()) {
            if (!game_step()) {
                goto done;
            }
            steps = 1;
            now = timer_Get(2);
        }
        if (resync) {
            /* The stalled time was never game time; don't fast-forward through it. */
#if TIMING_TEST
            timing_restart_lap();
#endif
            next_tick = now;
        } else if (!game_is_playing()) {
            /* Menus only poll keys, so they never build a backlog. */
            next_tick = now;
        } else if ((uint32_t)(now - next_tick) > TICK_32K * MAX_BEHIND) {
#if TIMING_TEST
            timing_drops++;
            timing_restart_lap();
#endif
            next_tick = now;
        }
        TIMING_MARK(TP_STEP);

        game_draw();
        TIMING_MARK(TP_HUD);
#if TIMING_TEST
        timing_draw(steps, !game_is_playing());
        TIMING_MARK(TP_STRIP);
#endif
        gfx_SwapDraw();
        game_poll_keys();

        if (kb_IsDown(kb_KeyDel) && kb_IsDown(kb_KeyClear)) {
            break;
        }
    }

done:
    kb_SetMode(kb_mode);
    timer_Disable(2);
    gfx_End();
    return 0;
}
