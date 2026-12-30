#ifdef NDEBUG
#error Assertions are required for this test harness
#endif
#include "ports.h"
#include <cassert>
#include <cstdio>
#include <vector>

struct Record {
    PulseEvent event;
    uint64_t sample;
    uint32_t offset;
    size_t block;
};
struct Trace {
    std::vector<Record> rows;
    size_t block = 0;
};
static void capture(void *ctx, const PulseEvent *event, uint64_t sample, uint32_t offset)
{
    auto &trace = *static_cast<Trace *>(ctx);
    trace.rows.push_back({*event, sample, offset, trace.block});
}

// Synthetic input v1. No random source, all output ports absent.
static std::vector<PulseEvent> fixture()
{
    std::vector<PulseEvent> events;
    PulseClock clock{UINT32_MAX - 10, 0};
    auto add = [&](uint64_t tick, PulseKind kind, int value, uint16_t id = 0) {
        uint32_t raw = static_cast<uint32_t>(tick + UINT32_MAX - 10);
        assert(pulse_poll(&clock, raw) && clock.elapsed == tick);
        events.push_back({clock.elapsed, static_cast<uint32_t>(events.size()), kind, id, value});
    };
    add(0, PULSE_MIDI_BYTE, 0xfa);
    add(0, PULSE_BUTTON, 1, 3);
    add(1, PULSE_ENCODER, -2, 1);
    add(10, PULSE_ADC, 1023);
    add(11, PULSE_BUTTON, 0, 3);
    // Around frame 64 for 750000/17 Hz and frame 441 for 44100 Hz.
    for (int t : {522239, 522240, 522241, 3599999, 3600000, 3600001})
        add(t, PULSE_MIDI_BYTE, 0xf8);
    for (uint64_t i = 1; i <= 9600; ++i)
        add(i * 7500000, PULSE_MIDI_BYTE, 0xf8);
    add(72000000000ULL, PULSE_MIDI_BYTE, 0xfc);
    return events;
}

static Trace run(PulseRate rate, const std::vector<PulseEvent> &input,
                 const std::vector<uint32_t> &blocks)
{
    PulseReplay replay{};
    assert(pulse_init(&replay, rate, input.data(), input.size()));
    Trace trace;
    while (replay.next < replay.count) {
        assert(trace.block < 1000000);
        auto frames = blocks[trace.block % blocks.size()];
        assert(pulse_block(&replay, frames, capture, &trace));
        ++trace.block;
    }
    return trace;
}

static void verify(PulseRate rate, const std::vector<PulseEvent> &input,
                   const std::vector<uint32_t> &blocks)
{
    auto a = run(rate, input, blocks);
    auto b = run(rate, input, blocks);
    assert(a.rows.size() == input.size() && b.rows.size() == input.size());
    size_t block = 0;
    uint64_t start = 0;
    for (size_t i = 0; i < input.size(); ++i) {
        auto e = input[i];
        // Host-only independent wide multiply and ceiling division.
        __uint128_t divisor = (__uint128_t)rate.tick_hz * rate.denominator;
        uint64_t frame = ((__uint128_t)e.tick * rate.numerator + divisor - 1) / divisor;
        while (start + blocks[block % blocks.size()] <= frame) {
            start += blocks[block % blocks.size()];
            ++block;
        }
        for (auto *row : {&a.rows[i], &b.rows[i]}) {
            auto got = row->event;
            assert(got.tick == e.tick && got.order == e.order && got.kind == e.kind);
            assert(got.value == e.value && got.id == e.id);
            assert(row->sample == frame && row->block == block && row->offset == frame - start);
        }
    }
    assert(a.block == block + 1 && b.block == a.block);
    std::printf("PASS %u/%u Hz, %zu events x2, %zu blocks, final frame %llu\n",
                rate.numerator, rate.denominator, input.size(), a.block,
                (unsigned long long)a.rows.back().sample);
}

int main()
{
    auto events = fixture();
    for (PulseRate rate : {PulseRate{44100,1,360000000}, PulseRate{750000,17,360000000}}) {
        verify(rate, events, {64});
        verify(rate, events, {0,1,63,0,377,17,128,511});
    }
}
