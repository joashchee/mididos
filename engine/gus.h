// Gravis UltraSound: 32 voices from 1 MB of its own memory, ports 240h and 340h. Safe from two threads.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct Gus Gus;
Gus *gus_new(void *dma, void *hdma, int channel, void (*irq)(void *user, int level), void *user);
void gus_free(Gus *g);
int gus_read(Gus *g, int port, uint64_t now_us);            // port 240h..24Fh, 340h..347h
void gus_write(Gus *g, int port, int v, uint64_t now_us);
void gus_write16(Gus *g, int port, int v, uint64_t now_us);
int gus_read16(Gus *g, int port, uint64_t now_us);
void gus_add(Gus *g, int16_t *stereo, int frames, uint64_t now_us);     // at 44100 Hz
void gus_poll(Gus *g, uint64_t now_us);                                 // timers and voice interrupts, from the machine's thread
