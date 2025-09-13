#ifndef D00DEC_H
#define D00DEC_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* Minimal D00 decoder/playback API for CP/M */
bool d00_load(const char *path);
void d00_unload(void);
void d00_rewind(uint8_t subsong); /* 0 by default */
uint8_t d00_get_speed_hz(void);     /* header speed (Hz), default 50 */
bool d00_update_tick(void);         /* advance one tick; return false on song end */

#endif /* D00DEC_H */

