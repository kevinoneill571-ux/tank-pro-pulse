// Host-only adapter. All buffers are borrowed for one synchronous replay.
#include "click.h"
#include "ports.h"
#include <stdlib.h>

typedef void (*Monitor)(const PulseEvent *, uint64_t, const PanelFrame *);
typedef struct {
    Panel panel;
    PanelFrame screen;
    uint32_t hz;
    Monitor monitor;
    Click click;
    int32_t *mono;
    uint8_t *marks;
} Session;

static void advance(Session *s, uint64_t frame)
{
    if (!s->mono) return;
    uint64_t from=s->click.frame;
    click_render(&s->click,s->mono+from,s->marks+from,(uint32_t)(frame-from));
}

static void observe(void *opaque, const PulseEvent *event, uint64_t frame, uint32_t offset)
{
    (void)offset;
    Session *s = opaque;
    advance(s,frame);
    uint64_t ms=event->tick*1000/s->hz;
    if (s->mono) click_input(&s->click,&s->panel,event,ms);
    else panel_input(&s->panel,event,ms);
    panel_render(&s->panel, &s->screen);
    s->monitor(event, frame, &s->screen);
}

static int copy_audio(void *ctx, uint64_t start, const int32_t (*in)[2],
                      int32_t (*out)[2], uint32_t frames)
{
    (void)ctx;
    (void)start;
    for (uint32_t i=0; i<frames; i++) {
        out[i][0] = in[i][0];
        out[i][1] = in[i][1];
    }
    return 1;
}

int bench_run(PulseRate rate, const PulseEvent *events, size_t count,
              const uint32_t *blocks, size_t nblocks, uint32_t length,
              const int32_t (*in)[2], int32_t (*out)[2], Monitor monitor,
              int32_t *mono, uint8_t *marks)
{
    PulseReplay r;
    if (!pulse_init(&r,rate,events,count) || !nblocks || !monitor || !in || !out) return 0;
    size_t i=0;
    while (i<nblocks && !blocks[i]) i++;
    if (i==nblocks) return 0;
    Session *s=calloc(1,sizeof *s);
    if (!s) return 0;
    if (mono && (!marks || !click_init(&s->click,&s->panel,rate))) {
        free(s);
        return 0;
    }
    s->mono=mono;
    s->marks=marks;
    s->hz=rate.tick_hz;
    s->monitor=monitor;
    PulsePorts ports={.audio=copy_audio};
    for (i=0; r.frame<length; i++) {
        uint32_t start=(uint32_t)r.frame, size=blocks[i%nblocks];
        if (size>length-start) size=length-start;
        if (!pulse_block(&r,size,observe,s) ||
            !ports.audio(NULL,start,in+start,out+start,size)) {
            free(s);
            return 0;
        }
        advance(s,r.frame);
    }
    free(s);
    return r.next==count;
}
