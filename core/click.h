#ifndef PULSE_CLICK_H
#define PULSE_CLICK_H
#include "panel.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    PulseRate rate;
    uint64_t phase, period, frame, tap;
    uint32_t bpm100, beat, age, duration, oscillator, pitch, gain, strength;
    int running, muted, tapped, accent, level, external;
    int32_t previous, tail;
} Click;

/* Call once with a zeroed panel. Boot stopped and muted. */
int click_init(Click *c, Panel *p, PulseRate rate);
/* Apply before rendering the addressed frame. Event timestamps for panel holds
   are milliseconds. Tap timing and musical phase use rendered frames only. */
void click_input(Click *c, Panel *p, const PulseEvent *e, uint64_t ms);
/* Optional separate signed 24-bit click and numbered beat markers (1..4).
   Markers continue through mute. Null buffers advance the preview silently. */
void click_render(Click *c, int32_t *mono, uint8_t *markers, uint32_t frames);

#ifdef __cplusplus
}
#endif
#endif
