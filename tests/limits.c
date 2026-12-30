#ifdef NDEBUG
#error Assertions are required for this test harness
#endif
#include "ports.h"
#include <assert.h>
#include <stdio.h>

static void count(void *ctx, const PulseEvent *event, uint64_t frame, uint32_t offset)
{
    assert(event->tick == 64 && frame == 64 && offset == 0);
    ++*(int *)ctx;
}

int main(void)
{
    PulseRate unit = {1,1,1};
    uint64_t out;
    assert(pulse_sample(unit, UINT64_MAX, &out) && out == UINT64_MAX);
    assert(!pulse_sample((PulseRate){2,1,1}, UINT64_MAX, &out));
    assert(!pulse_sample((PulseRate){0,1,1}, 1, &out));
    assert(!pulse_sample((PulseRate){1,0,1}, 1, &out));
    assert(!pulse_sample((PulseRate){1,1,0}, 1, &out));
    PulseClock c = {2,0};
    assert(!pulse_poll(&c, 1) && !pulse_poll(&c, 2u + (1u << 31)));
    assert(c.previous == 2 && c.elapsed == 0);
    c.elapsed = UINT64_MAX;
    assert(!pulse_poll(&c, 3));

    PulseReplay r;
    int n = 0;
    assert(pulse_init(&r, unit, NULL, 0));
    assert(pulse_block(&r, 64, count, &n) && n == 0);
    PulseEvent e[] = {{64,1,PULSE_BUTTON,0,1}, {64,1,PULSE_BUTTON,0,0}};
    assert(!pulse_init(&r, unit, e, 2));
    e[1].tick = 63;
    assert(!pulse_init(&r, unit, e, 2));
    e[1].tick = 64;
    e[1].order = 2;
    e[1].value = 2;
    assert(!pulse_init(&r, unit, e, 2));
    e[1].value = 0;
    assert(pulse_init(&r, unit, e, 2));
    assert(pulse_block(&r, 64, count, &n) && n == 0);
    assert(pulse_block(&r, 0, count, &n) && n == 0);
    assert(pulse_block(&r, 1, count, &n) && n == 2);
    assert(pulse_block(&r, 1, count, &n) && n == 2);
    r.frame = UINT64_MAX;
    assert(!pulse_block(&r, 1, count, &n));
    puts("PASS boundaries, invalid inputs and overflow guards");
}
