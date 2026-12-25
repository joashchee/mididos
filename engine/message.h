// Whole MIDI messages out of the bytes a DOS program sends: running status written out, real-time bytes at once, SysEx in one piece.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    uint8_t part[65536]; int have, want; uint8_t running;       // want: a channel or common message's length; have: 0, none begun
    bool exclusive, lost;
} Messages;
typedef void MessageOut(void *user, const uint8_t *bytes, int count);
void messages_byte(Messages *m, uint8_t b, MessageOut *out, void *user);
