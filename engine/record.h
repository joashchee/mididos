// The Sound Blaster's recording: the DSP's input commands, in front of tiny386's card, which has none. What is heard comes from the host.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct Record Record;
typedef struct {
    void *dma, *hdma;                               // tiny386's controllers; the card is on channels 1 and 5
    void (*irq)(void *user);                        // record_waiting has a new bit
    void (*wanted)(void *user, bool on);            // a program begins to record, or has not for five seconds
    void *user;
} RecordWires;
Record *record_new(RecordWires w);                  // after the card itself: it takes the two channels over and hands on what is not its own
void record_free(Record *r);
void record_give(Record *r, const int16_t *mono, int frames, int rate);        // any one thread
// The machine's thread:
bool record_byte(Record *r, uint8_t v, int arguments, uint64_t now_us);        // written to the DSP; arguments: how many follow if it is a command. True: it was ours
void record_reset(Record *r);
int  record_answer(Record *r, bool take);           // a direct sample that waits to be read; -1: none
int  record_waiting(const Record *r);               // interrupts not yet acknowledged: 1 for 8 bits, 2 for 16
void record_acknowledge(Record *r, int which);
void record_poll(Record *r, uint64_t now_us);
