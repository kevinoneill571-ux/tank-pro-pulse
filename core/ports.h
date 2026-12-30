#ifndef PULSE_PORTS_H
#define PULSE_PORTS_H
#include "pulse.h"
/* Optional adapter contracts. NULL means unavailable. No device discovery.
   Time and controls arrive via PulseClock and PulseEvent. Buffers borrowed
   for one call. Presentation and persistence belong outside render work. */
typedef struct {
    void *context;
    int (*audio)(void *, uint64_t frame, const int32_t (*input)[2],
                 int32_t (*output)[2], uint32_t frames); /* signed 24 in 32 */
    int (*midi)(void *, uint64_t deadline_tick, uint8_t byte);
    void (*panel)(void *, const uint16_t *rgb565, uint32_t led_mask);
    int (*load)(void *, uint32_t key, void *bytes, size_t size);
    int (*save)(void *, uint32_t key, const void *bytes, size_t size);
} PulsePorts;
#endif
