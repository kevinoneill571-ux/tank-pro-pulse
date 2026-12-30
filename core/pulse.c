#include "pulse.h"

int pulse_poll(PulseClock *clock, uint32_t raw)
{
    if (!clock) return 0;
    uint32_t delta = raw - clock->previous;
    if (delta > INT32_MAX || clock->elapsed > UINT64_MAX - delta) return 0;
    clock->elapsed += delta;
    clock->previous = raw;
    return 1;
}

int pulse_sample(PulseRate rate, uint64_t tick, uint64_t *sample)
{
    uint64_t divisor = (uint64_t)rate.tick_hz * rate.denominator;
    uint32_t scale = rate.numerator;
    if (!sample || !scale || !divisor) return 0;
    /* Split whole units before multiplication. Bound the fractional product. */
    if (divisor - 1 > UINT64_MAX / scale) return 0;
    uint64_t fraction = (tick % divisor) * scale;
    uint64_t tail = fraction / divisor + (fraction % divisor != 0);
    uint64_t whole = tick / divisor;
    if (whole > (UINT64_MAX - tail) / scale) return 0;
    *sample = whole * scale + tail;
    return 1;
}

int pulse_init(PulseReplay *r, PulseRate rate, const PulseEvent *events, size_t n)
{
    uint64_t sample;
    if (!r || (n && !events) || !pulse_sample(rate, 0, &sample)) return 0;
    for (size_t i = 0; i < n; ++i) {
        const PulseEvent *e = &events[i];
        if (i && (e->tick < events[i-1].tick ||
                  (e->tick == events[i-1].tick && e->order <= events[i-1].order)))
            return 0;
        if (!pulse_sample(rate, e->tick, &sample)) return 0;
        switch (e->kind) {
        case PULSE_MIDI_BYTE: if (e->value < 0 || e->value > 255) return 0; break;
        case PULSE_BUTTON: if (e->value != 0 && e->value != 1) return 0; break;
        case PULSE_ADC: if (e->value < 0 || e->value > 1023) return 0; break;
        case PULSE_ENCODER: break;
        default: return 0;
        }
    }
    r->rate = rate;
    r->events = events;
    r->count = n;
    r->next = 0;
    r->frame = 0;
    return 1;
}

int pulse_block(PulseReplay *r, uint32_t frames, PulseSink sink, void *context)
{
    if (!r || !sink || r->frame > UINT64_MAX - frames) return 0;
    uint64_t end = r->frame + frames;
    while (r->next < r->count) {
        const PulseEvent *e = &r->events[r->next];
        uint64_t sample;
        if (!pulse_sample(r->rate, e->tick, &sample) || sample < r->frame) return 0;
        if (sample >= end) break;
        sink(context, e, sample, (uint32_t)(sample - r->frame));
        ++r->next;
    }
    r->frame = end;
    return 1;
}
