// What a program sends to the MPU-401 or the Sound Blaster's MIDI port, played by the synthesizer (synth/) and mixed in.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct Player Player;
Player *player_new(int rate, const char *bank, int voices);             // bank: a SoundFont's path, read in the background; NULL: the synthesizer's own instruments. voices: at most; 0: as many as it has
void player_free(Player *p);
void player_byte(Player *p, uint8_t b, uint64_t now_us);    // the machine's thread
void player_add(Player *p, int16_t *stereo, int frames, uint64_t now_us);     // the sound thread, 512 frames at most
