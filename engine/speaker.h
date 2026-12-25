// The PC's speaker: the timer's third counter and two bits of port 61h, each change at its own moment. The machine's thread writes, the sound thread adds.
#pragma once
#include <stdint.h>
typedef struct Speaker Speaker;
Speaker *speaker_new(int rate);
void speaker_free(Speaker *s);
void speaker_timer(Speaker *s, int port, uint8_t v, uint64_t now_us);     // ports 42h and 43h
void speaker_port(Speaker *s, uint8_t v, uint64_t now_us);                // 61h
void speaker_add(Speaker *s, int16_t *stereo, int frames, uint64_t now_us);
