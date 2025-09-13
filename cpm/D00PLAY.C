/* D00PLAY.C - Minimal D00 player for RC2014 CP/M (Z80)
 * Usage: D00PLAY <FILE.D00>
 *
 * Timing: uses a 20ms busy-wait tick (~50Hz). For other header speeds, we
 * approximate by running 1 or 2 decode ticks per 20ms slice using a simple
 * accumulator so average ticks/sec ~= header speed.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "OPLDRV.H"
#include "D00DEC.H"

int main(int argc, char **argv)
{
    const char *path = 0;
    if (argc >= 2) {
        path = argv[1];
    } else {
        puts("Usage: D00PLAY <FILE.D00>");
        return 1;
    }

    if (!d00_load(path)) {
        puts("Error: cannot load D00 file.");
        return 2;
    }

    d00_rewind(0);

    /* Timing planner */
    uint8_t speed_hz = d00_get_speed_hz();
    if (!speed_hz) speed_hz = 50;

    /* Per 20ms slice, run roughly speed_hz/50 ticks; use accumulator for remainder */
    uint8_t base = speed_hz / 50;         /* whole ticks per 20ms */
    uint8_t rem  = speed_hz % 50;         /* fractional part */
    uint8_t acc  = 0;

    bool alive = true;
    while (alive) {
        uint8_t ticks = base;
        acc += rem;
        if (acc >= 50) { ticks++; acc -= 50; }
        if (ticks == 0) ticks = 1; /* ensure progress even for small speeds */

        while (ticks--) {
            if (!d00_update_tick()) { alive = false; break; }
        }

        tick_delay_20ms();
    }

    opl_silence();
    d00_unload();
    return 0;
}

