#include "click.h"

enum { MIN_BPM=3000, MAX_BPM=30000, FADE=64 };

static void tempo(Click *c, Panel *p, int64_t bpm)
{
    c->bpm100 = bpm < MIN_BPM ? MIN_BPM : bpm > MAX_BPM ? MAX_BPM : (uint32_t)bpm;
    p->knob[1] = (c->bpm100-MIN_BPM)*127/(MAX_BPM-MIN_BPM);
}

int click_init(Click *c, Panel *p, PulseRate rate)
{
    uint64_t d=rate.denominator;
    if (!d || rate.numerator < 8000*d || rate.numerator > 192000*d) return 0;
    *c=(Click){.rate=rate, .period=6000ULL*rate.numerator, .muted=1,
               .accent=64, .level=64, .duration=(uint32_t)(rate.numerator*12ULL/(1000*d))};
    c->age=c->duration;
    tempo(c,p,12000);
    p->knob[2]=c->accent;
    p->knob[3]=c->level;
    return 1;
}

static void align_bar(Click *c)
{
    c->phase=c->period;
    c->beat=0;
}

static void tap_tempo(Click *c, Panel *p)
{
    uint64_t delta=c->frame-c->tap;
    if (c->tapped && delta && delta <= 2ULL*c->rate.numerator/c->rate.denominator) {
        uint64_t divisor=delta*c->rate.denominator;
        uint64_t bpm=(c->period+divisor/2)/divisor;
        if (bpm>=MIN_BPM && bpm<=MAX_BPM) tempo(c,p,bpm);
    }
    c->tap=c->frame;
    c->tapped=1;
}

void click_input(Click *c, Panel *p, const PulseEvent *e, uint64_t ms)
{
    uint32_t single=p->down & ~p->joined;
    panel_input(p,e,ms);
    if (e->kind==PULSE_ENCODER) {
        if (e->id==1) tempo(c,p,c->bpm100+10LL*e->value);
        if (e->id==2) c->accent=p->knob[2];
        if (e->id==3) c->level=p->knob[3];
    }
    if (e->kind!=PULSE_BUTTON || e->value || e->id<FOOT_A || e->id>FOOT_D ||
        !(single & (1u<<e->id)) || p->gesture!=TAP) return;
    switch (e->id) {
    case FOOT_A:
        c->running=!c->running;
        if (c->running) align_bar(c);
        break;
    case FOOT_A+1: tap_tempo(c,p); break;
    case FOOT_A+2: c->muted=!c->muted; break;
    case FOOT_D: if (c->running) align_bar(c); break;
    }
}

static void strike(Click *c)
{
    c->beat=c->beat%4+1;
    c->age=0;
    c->tail=c->previous;
    c->strength=128+(c->beat==1 ? c->accent : 0);
    c->oscillator=0;
    uint32_t hz=c->beat==1 ? 1760 : 1100;
    c->pitch=(uint32_t)((65536ULL*hz*c->rate.denominator)/c->rate.numerator);
}

static int32_t voice(Click *c)
{
    if (c->age>=c->duration) return 0;
    unsigned age=++c->age;
    c->oscillator=(c->oscillator+c->pitch)&65535;
    int32_t triangle=16384-(int32_t)(c->oscillator>32768 ?
                                     65536-c->oscillator : c->oscillator);
    int64_t sample=(int64_t)triangle*c->strength*(c->duration-age)/c->duration;
    if (age<32) sample=sample*age/32;
    sample=sample*c->gain/(127*FADE);
    // Blend a retrigger with the last sample rather than cutting a live transient.
    if (age<FADE && c->tail)
        sample=(sample*age+(int64_t)c->tail*(FADE-age))/FADE;
    return (int32_t)sample;
}

void click_render(Click *c, int32_t *mono, uint8_t *markers, uint32_t frames)
{
    uint32_t target=c->running && !c->muted ? c->level*FADE : 0;
    for (uint32_t i=0;i<frames;i++) {
        uint8_t mark=0;
        if (c->running) {
            // One beat = 6000 * rate numerator. Retain every excess phase unit.
            if (c->phase>=c->period) {
                c->phase-=c->period;
                strike(c);
                mark=(uint8_t)c->beat;
            }
            if (!c->external) c->phase+=(uint64_t)c->bpm100*c->rate.denominator;
        }
        if (c->gain<target) c->gain+=target-c->gain>127 ? 127 : target-c->gain;
        if (c->gain>target) c->gain-=c->gain-target>127 ? 127 : c->gain-target;
        c->previous=voice(c);
        if (mono) mono[i]=c->previous;
        if (markers) markers[i]=mark;
        c->frame++;
    }
}
