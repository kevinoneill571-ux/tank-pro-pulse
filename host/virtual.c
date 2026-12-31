// Two offline passes. The virtual cable never waits for the audio or panel renderer.
#include "click.h"
#include "follow.h"

enum { LINK_DOWN=4, LINK_UP, POLL, EXPIRED };
typedef struct {
    uint64_t tick, frame;
    uint32_t order, kind, value, state, position, bpm100, beat, muted, level, accent, id;
} Decision;
typedef struct {
    uint64_t tick, sent;
    uint32_t order, byte;
} Delivery;
typedef struct {
    Follower follow;
    Panel panel;
    uint32_t muted;
    Decision *log;
    Delivery *wire;
    size_t decisions, deliveries;
} Virtual;

static void drain(Virtual *v, uint64_t now)
{
    TimedByte b;
    while (follow_pop(&v->follow,&b))
        v->wire[v->deliveries++]=(Delivery){b.tick,now,b.order,b.byte};
}

static void local(Virtual *v, const PulseEvent *e)
{
    Panel *p=&v->panel;
    unsigned single=p->down & ~p->joined;
    panel_input(p,e,e->tick*1000/v->follow.hz);
    if (e->kind!=PULSE_BUTTON || e->value || e->id<FOOT_A || e->id>FOOT_D ||
        !(single & (1u<<e->id)) || p->gesture!=TAP) return;
    if (e->id==FOOT_A+2) v->muted=!v->muted;
    if (e->id==FOOT_A) v->muted=1;
    if (e->id==FOOT_D) follow_align(&v->follow,e->tick);
}

static int record(Virtual *v, PulseRate rate, PulseEvent e, unsigned beat)
{
    Follower *f=&v->follow;
    Decision *d=&v->log[v->decisions++];
    *d=(Decision){e.tick,0,e.order,e.kind,(uint32_t)e.value,f->state,f->position,
                  f->bpm100,beat,v->muted,v->panel.knob[3],v->panel.knob[2],e.id};
    return pulse_sample(rate,e.tick,&d->frame);
}

// Caller supplies room for 2*count decisions and count deliveries. A stall
// withholds virtual output service until the specified tick, never audio time.
int virtual_route(PulseRate rate, const PulseEvent *events, uint32_t count,
                  uint64_t timeout, uint64_t stall_until, int forward,
                  Decision *log, Delivery *wire, uint32_t stats[7])
{
    Virtual v={.muted=1,.log=log,.wire=wire};
    Follower *f=&v.follow;
    if (!follow_init(f,rate.tick_hz,timeout,forward)) return 0;
    v.panel.knob[2]=v.panel.knob[3]=64;
    for (uint32_t i=0;i<count;i++) {
        PulseEvent e=events[i];
        if (i && (events[i-1].tick>e.tick ||
                  (events[i-1].tick==e.tick && events[i-1].order>=e.order))) return 0;
        if (e.tick>=stall_until && f->used) drain(&v,stall_until);
        if (follow_expire(f,e.tick)) {
            PulseEvent expiry={.tick=f->anchor+timeout,.kind=EXPIRED};
            if (!record(&v,rate,expiry,0)) return 0;
        }
        unsigned beat=0;
        if (e.kind==PULSE_MIDI_BYTE) {
            if (e.value<0 || e.value>255) return 0;
            beat=follow_byte(f,(TimedByte){e.tick,e.order,(uint8_t)e.value},e.id!=0);
            if (e.tick>=stall_until) drain(&v,e.tick);
        } else if ((unsigned)e.kind==LINK_DOWN || (unsigned)e.kind==LINK_UP) {
            follow_link(f,(unsigned)e.kind==LINK_UP);
        } else if ((unsigned)e.kind!=POLL) local(&v,&e);
        if (!record(&v,rate,e,beat)) return 0;
    }
    stats[0]=(uint32_t)v.decisions;
    stats[1]=(uint32_t)v.deliveries;
    stats[2]=f->peak;
    stats[3]=f->dropped;
    stats[4]=f->duplicates;
    stats[5]=f->echoes;
    stats[6]=f->failed;
    return f->used==0;
}

int virtual_audio(PulseRate rate, const Decision *log, uint32_t count, uint32_t length,
                  const uint32_t *blocks, uint32_t n, int32_t *mono, uint8_t *marks)
{
    Panel p={0};
    Click c;
    if (!click_init(&c,&p,rate) || !n) return 0;
    unsigned i=0;
    while (i<n && !blocks[i]) i++;
    if (i==n) return 0;
    c.external=1;
    uint32_t next=0;
    for (i=0;c.frame<length;i++) {
        uint64_t end=c.frame+blocks[i%n];
        if (end>length) end=length;
        while (next<count && log[next].frame<end) {
            const Decision *d=&log[next++];
            if (d->frame<c.frame) return 0;
            click_render(&c,mono+c.frame,marks+c.frame,(uint32_t)(d->frame-c.frame));
            c.muted=d->muted;
            c.level=d->level;
            c.accent=d->accent;
            // After Stop, continue the fade until the next actual strike.
            // A Continue between beats must not re-open the interrupted voice.
            if (d->state!=FOLLOW_RUNNING) c.running=0;
            else if (d->beat) c.running=1;
            if (!c.running) c.phase=0;
            if (d->beat) {
                c.phase=c.period;
                c.beat=d->beat-1;
            }
        }
        click_render(&c,mono+c.frame,marks+c.frame,(uint32_t)(end-c.frame));
    }
    return next==count;
}
