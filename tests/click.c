#ifdef NDEBUG
#error Enable assertions
#endif
#include "click.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static Click c;
static Panel p;

static void reset(PulseRate rate)
{
    p=(Panel){0};
    assert(click_init(&c,&p,rate));
    assert(!c.running && c.muted && c.bpm100==12000);
}
static void input(PulseKind kind,int id,int v)
{
    PulseEvent e={0,0,kind,id,v};
    click_input(&c,&p,&e,c.frame*1000*c.rate.denominator/c.rate.numerator);
}
static void press(int i)
{
    input(PULSE_BUTTON,12+i,1);
    input(PULSE_BUTTON,12+i,0);
}

// Independent absolute positions, including 32-bit timer wrap checkpoints.
static void long_run(PulseRate rate, int delta, unsigned varied)
{
    reset(rate);
    input(PULSE_ENCODER,1,delta);
    press(2);
    press(0);
    uint64_t bpm=12000+10*delta;
    assert(c.bpm100==bpm);
    uint64_t divisor=bpm*rate.denominator;
    uint64_t length=(200ULL*rate.numerator+rate.denominator-1)/rate.denominator;
    uint32_t sizes[]={0,1,63,377,17,128,511};
    int32_t mono[512];
    uint8_t marks[512];
    PulseClock clock={0};
    uint64_t pos=0, beats=0, blocks=0;
    unsigned wraps=0;
    while(pos<length) {
        uint32_t n=varied?sizes[blocks++%7]:64;
        if(n>length-pos) n=(uint32_t)(length-pos);
        click_render(&c,mono,marks,n);
        for(unsigned i=0;i<n;i++) {
            uint64_t next=(beats*6000*rate.numerator+divisor-1)/divisor;
            assert(marks[i]==(pos+i==next ? beats%4+1 : 0));
            assert(mono[i]>=-8388608 && mono[i]<=8388607);
            if(marks[i]) {
                assert(mono[i]!=0);
                beats++;
            }
        }
        pos+=n;
        uint64_t tick=pos*rate.tick_hz*rate.denominator/rate.numerator;
        if((uint32_t)tick<clock.previous) wraps++;
        assert(pulse_poll(&clock,(uint32_t)tick) && clock.elapsed==tick);
        assert(c.frame==pos);
    }
    assert(wraps==16 && beats==(delta?412:400));
}

static void controls(PulseRate rate)
{
    reset(rate);
    input(PULSE_BUTTON,12,1);
    input(PULSE_BUTTON,15,1);
    input(PULSE_BUTTON,12,0);
    input(PULSE_BUTTON,15,0);
    assert(!c.running && p.gesture==RESERVED);
    press(0);
    int32_t buf[1024];
    uint8_t mark[1024];
    click_render(&c,buf,mark,128);
    assert(mark[0]==1);
    for(int i=0;i<128;i++) assert(!buf[i]);
    press(2);
    click_render(&c,buf,mark,64);
    assert(c.gain==64*64 && buf[63]!=0);
    press(2);
    click_render(&c,buf,mark,1);
    assert(c.gain>0 && c.gain<64*64 && buf[0]!=0);
    click_render(&c,buf,mark,64);
    assert(c.gain==0 && !buf[63]);
    press(2);
    press(3);
    click_render(&c,buf,mark,100);
    assert(mark[0]==1 && c.running && !c.muted);
    press(0);
    click_render(&c,buf,mark,1024);
    for(int i=64;i<1024;i++) assert(!buf[i] && !mark[i]);
    press(0);
    click_render(&c,buf,mark,1);
    assert(mark[0]==1 && buf[0]);
    press(1);
    click_render(&c,NULL,NULL,(rate.numerator*2+rate.denominator*2)/(5*rate.denominator));
    press(1);
    assert(abs((int)c.bpm100-15000)<=1);
    uint64_t phase=c.phase;
    input(PULSE_ENCODER,1,1);
    assert(c.phase==phase);
    input(PULSE_ENCODER,2,-64);
    input(PULSE_ENCODER,3,63);
    assert(!c.accent && c.level==127);
    uint32_t tempo=c.bpm100;
    input(PULSE_ADC,0,980);
    input(PULSE_MIDI_BYTE,0,0xfc);
    assert(c.running && c.bpm100==tempo && c.level==127 && p.knob[4]==980);
}
int main(void)
{
    PulseRate rates[]={{44100,1,360000000},{750000,17,360000000}};
    for(unsigned j=0;j<2;j++) {
        controls(rates[j]);
        for(unsigned v=0;v<2;v++) {
            long_run(rates[j],0,v);
            long_run(rates[j],35,v);
        }
    }
    puts("PASS click controls, 8 x 200 s, 120 / 123.5 BPM, 16 timer wraps per run");
}
