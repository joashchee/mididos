// The Yamaha OPL3 (ymfm), for ports 388h and the Sound Blaster's 220h. fm_write and fm_status on the machine's thread, fm_add on the sound thread.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Fm Fm;
Fm *fm_new(void);
void fm_free(Fm *f);
void fm_write(Fm *f, int port, uint8_t v, uint64_t now_us);     // port 0..3
uint8_t fm_status(Fm *f, uint64_t now_us);
void fm_add(Fm *f, int16_t *stereo, int frames, int rate, uint64_t now_us);
#ifdef __cplusplus
}
#endif
