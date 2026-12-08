#include <graphx.h>
#include <keypadc.h>
#include <fileioc.h>
#include <sys/timers.h>
#include <ti/getcsc.h>
#include <ti/screen.h>
#include "bounce.h"
#include "gfx/gfx.h"

/*
 * Spike travel is proportional to the physics period. Latest measure is
 * 1.16 s at 1089 clocks; original is 1.23 s, so 1089 * 1.23 / 1.16 = 1155
 * clocks (35.25 ms). Catch-up keeps that wall-clock rate when a frame is late.
 */
#define TICK_32K 1155u
#define MAX_CATCHUP 4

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

    timer_Disable(2);
    timer_Set(2, 0);
    timer_Enable(2, TIMER_32K, TIMER_NOINT, TIMER_UP);

    game_init();

    /* First tick is immediate, then every 35.25 ms of real time. */
    next_tick = timer_Get(2) - TICK_32K;

    while (1) {
        now = timer_Get(2);
        while ((uint32_t)(now - next_tick) < TICK_32K) {
            now = timer_Get(2);
        }

        steps = 0;
        while ((uint32_t)(now - next_tick) >= TICK_32K && steps < MAX_CATCHUP) {
            if (!game_step()) {
                goto done;
            }
            next_tick += TICK_32K;
            steps++;
            now = timer_Get(2);
        }
        if ((uint32_t)(now - next_tick) > TICK_32K * 8) {
            next_tick = now;
        }

        game_draw();
        gfx_SwapDraw();

        if (kb_IsDown(kb_KeyDel) && kb_IsDown(kb_KeyClear)) {
            break;
        }
    }

done:
    timer_Disable(2);
    gfx_End();
    return 0;
}
