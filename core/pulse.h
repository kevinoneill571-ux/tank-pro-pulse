#ifndef PULSE_H
#define PULSE_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { uint32_t numerator, denominator, tick_hz; } PulseRate;
typedef enum { PULSE_MIDI_BYTE, PULSE_BUTTON, PULSE_ENCODER, PULSE_ADC } PulseKind;
typedef struct {
    uint64_t tick; /* elapsed since scenario start */
    uint32_t order;
    PulseKind kind;
    uint16_t id;
    int32_t value;
} PulseEvent;

typedef struct { uint32_t previous; uint64_t elapsed; } PulseClock;
/* Initialize previous to raw origin and elapsed to zero. Poll within half a wrap. */
int pulse_poll(PulseClock *clock, uint32_t raw);
int pulse_sample(PulseRate rate, uint64_t tick, uint64_t *sample);

typedef struct {
    const PulseEvent *events; /* immutable, borrowed through last block */
    size_t count, next;
    PulseRate rate;
    uint64_t frame;
} PulseReplay;

typedef void (*PulseSink)(void *context, const PulseEvent *event,
                          uint64_t frame, uint32_t offset);
/* Inputs must be strictly ordered by (tick,order). Returns 1 on success. */
int pulse_init(PulseReplay *r, PulseRate rate, const PulseEvent *events, size_t n);
/* Synchronous, non-reentrant. Deliver [frame,frame+frames) exactly once. */
int pulse_block(PulseReplay *r, uint32_t frames, PulseSink sink, void *context);

#ifdef __cplusplus
}
#endif
#endif
