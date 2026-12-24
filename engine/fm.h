// The Yamaha OPL3 (ymfm), for ports 388h and the Sound Blaster's 220h. Safe from two threads.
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
void fm_add(Fm *f, int16_t *stereo, int frames, int rate);
#ifdef __cplusplus
}
#endif
