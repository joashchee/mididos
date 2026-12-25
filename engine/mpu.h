// The MPU-401 at 330h: UART mode, and the "intelligent" mode older sequencers use, in which it keeps the time: it asks for each track's next
// event, plays it when it is due, and gives what is played on a keyboard with the time it came. Written from Roland's documented interface.
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct Mpu Mpu;
typedef struct { void (*out)(void *user, uint8_t b); void (*irq)(void *user, int level); void *user; } MpuWires;
Mpu *mpu_new(MpuWires w);
void mpu_free(Mpu *m);
uint8_t mpu_read(Mpu *m, int port, uint64_t now_us);            // 0: data, 1: status
void mpu_write(Mpu *m, int port, uint8_t v, uint64_t now_us);
void mpu_in(Mpu *m, const uint8_t *bytes, int count, uint64_t now_us);   // from a keyboard
void mpu_poll(Mpu *m, uint64_t now_us);
