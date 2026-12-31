#ifndef PULSE_FOLLOW_H
#define PULSE_FOLLOW_H
#include "pulse.h"

/* Single-owner offline MIDI lane. Only the designated source can enter.
   The return port is never routed back to input. Times use source ticks. */
enum { FOLLOW_STOPPED, FOLLOW_ARMED, FOLLOW_RUNNING, FOLLOW_LOST };
enum { FOLLOW_CAPACITY=64 };
typedef struct {
    uint64_t tick;
    uint32_t order;
    uint8_t byte;
} TimedByte;
typedef struct {
    TimedByte fifo[FOLLOW_CAPACITY];
    uint32_t head, used, peak, dropped, echoes, duplicates;
    uint32_t state, position, bpm100, hz;
    uint64_t timeout, anchor, last, interval;
    int connected, seen, transport, forward, failed;
} Follower;

int follow_init(Follower *f, uint32_t hz, uint64_t timeout, int forward);
/* Poll before each event and at end of silence. Returns 1 exactly once per loss. */
int follow_expire(Follower *f, uint64_t now);
void follow_link(Follower *f, int connected);
void follow_align(Follower *f, uint64_t tick);
/* Return local beat 1..4 on a received quarter boundary, otherwise zero. */
unsigned follow_byte(Follower *f, TimedByte msg, int echo);
int follow_pop(Follower *f, TimedByte *msg);
#endif
