#include "follow.h"

int follow_init(Follower *f, uint32_t hz, uint64_t timeout, int forward)
{
    if (!f || !hz || !timeout || timeout>UINT64_MAX/4) return 0;
    *f=(Follower){.hz=hz,.timeout=timeout,.forward=forward,.connected=1};
    return 1;
}

static void lost(Follower *f)
{
    f->state=FOLLOW_LOST;
    f->seen=0;
    f->interval=0;
    f->bpm100=0;
}

int follow_expire(Follower *f, uint64_t now)
{
    if ((f->state==FOLLOW_RUNNING || f->state==FOLLOW_ARMED) &&
        now>=f->anchor && now-f->anchor>=f->timeout) {
        lost(f);
        return 1;
    }
    return 0;
}

void follow_link(Follower *f, int connected)
{
    f->connected=connected;
    if (!connected) {
        lost(f);
        f->dropped+=f->used;
        f->used=0;
    }
}

void follow_align(Follower *f, uint64_t tick)
{
    // A clock-only source can be aligned locally. An explicit Stop owns transport.
    if (f->connected && !f->failed && (!f->transport || f->state==FOLLOW_LOST)) {
        f->position=0;
        f->anchor=tick;
        f->state=FOLLOW_ARMED;
    }
}

int follow_pop(Follower *f, TimedByte *msg)
{
    if (!f->used) return 0;
    *msg=f->fifo[f->head];
    f->head=(f->head+1)%FOLLOW_CAPACITY;
    f->used--;
    return 1;
}

static void measure(Follower *f, uint64_t tick)
{
    if (f->seen && tick-f->last < f->timeout) {
        uint64_t dt=tick-f->last;
        // Smooth the displayed period only. Never regenerate a missing pulse.
        f->interval=f->interval ? (3*f->interval+dt+2)/4 : dt;
        uint64_t tempo=(250ULL*f->hz+f->interval/2)/f->interval;
        f->bpm100=tempo>UINT32_MAX ? UINT32_MAX : (uint32_t)tempo;
    } else {
        f->interval=0;
        f->bpm100=0;
    }
    f->last=tick;
    f->seen=1;
}

unsigned follow_byte(Follower *f, TimedByte msg, int echo)
{
    if (echo) { f->echoes++; return 0; }
    if (!f->connected || f->failed) { f->dropped++; return 0; }
    if (msg.byte==0xf8 && f->seen && msg.tick==f->last) {
        f->duplicates++;
        return 0;
    }
    if (f->forward) {
        if (f->used==FOLLOW_CAPACITY) {
            // A partial message stream is unsafe. Discard pending bytes and
            // latch the fault until a new session explicitly reinitializes it.
            f->dropped+=f->used+1;
            f->used=0;
            f->failed=1;
            lost(f);
            return 0;
        }
        f->fifo[(f->head+f->used)%FOLLOW_CAPACITY]=msg;
        if (++f->used>f->peak) f->peak=f->used;
    }
    switch (msg.byte) {
    case 0xfa:
    case 0xfb:
        if (msg.byte==0xfa) f->position=0;
        f->transport=1;
        f->state=FOLLOW_ARMED;
        f->anchor=msg.tick;
        break;
    case 0xfc:
        f->transport=1;
        f->state=FOLLOW_STOPPED;
        break;
    case 0xf8:
        measure(f,msg.tick);
        if (f->state==FOLLOW_ARMED || f->state==FOLLOW_RUNNING) {
            f->state=FOLLOW_RUNNING;
            f->anchor=msg.tick;
            unsigned pulse=f->position;
            f->position=(pulse+1)%96;
            if (pulse%24==0) return 1+pulse/24;
        }
        break;
    }
    return 0;
}
