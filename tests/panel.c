#include "panel.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define KEY(t,k,v) {t,__LINE__,PULSE_BUTTON,k,v}
static const PulseEvent events[]={
    KEY(0,2,1),
    KEY(599,2,0),
    KEY(600,16,1),
    {1200,0,PULSE_MIDI_BYTE,0,248},
    KEY(1201,16,0),
    KEY(1300,12,1),
    KEY(1301,15,1),
    KEY(2400,12,0),
    KEY(2401,15,0),
    KEY(2500,0,1),
    KEY(2500,1,1),
    KEY(3600,1,0),
    KEY(3601,0,0),
    KEY(3700,13,1),
    KEY(3710,14,1),
    KEY(3720,14,0),
    KEY(3730,13,0),
    {3800,0,PULSE_ENCODER,0,100},
    {3801,0,PULSE_ENCODER,0,-9},
    {3802,0,PULSE_ENCODER,1,200},
    {3803,0,PULSE_ENCODER,2,63},
    {3804,0,PULSE_ENCODER,3,-1},
    {3805,0,PULSE_ADC,0,1023}
};
#define N (sizeof events/sizeof *events)
static PanelFrame expected[N], current;
static Panel p;
static size_t pos;
static int pass;
static void receive(void *ctx,const PulseEvent *e,uint64_t sample,uint32_t offset)
{
    (void)ctx; (void)sample; (void)offset;
    assert(pos<N && e==events+pos);
    panel_input(&p,e,e->tick);
    panel_render(&p,&current);
    if(!pass) expected[pos]=current;
    else assert(!memcmp(&expected[pos],&current,sizeof current));
    if(pos==1) assert(p.gesture==TAP);
    if(pos==3 || pos==4) assert(p.gesture==HOLD);
    if((pos>=6 && pos<=8)||(pos>=10 && pos<=12)) assert(p.gesture==RESERVED);
    if(pos==14) assert(p.gesture==COMBO);
    if(pos==10) assert(current.buttons==3);
    if(pos==6) for(int j=0;j<12;j++) assert(current.rgb[j]==(j<3||j>=9?0x42ffcd:0));
    pos++;
}
int main(void)
{
    uint32_t sizes[]={0,1,63,377,17,128,511};
    for(pass=0;pass<8;pass++) {
        PulseReplay r;
        PulseRate rate=pass<4?(PulseRate){44100,1,1000}:(PulseRate){750000,17,1000};
        p=(Panel){0}; pos=0;
        assert(pulse_init(&r,rate,events,N));
        for(unsigned b=0;pos<N;b++) {
            assert(b<5000);
            assert(pulse_block(&r,pass%4<2?64:sizes[b%7],receive,NULL));
        }
        assert(!p.down && !p.held && !p.joined && !current.buttons);
        assert(p.knob[0]==91 && p.knob[1]==127 && p.knob[2]==63 && !p.knob[3] && p.knob[4]==1023);
    }
    for(unsigned i=0;i<KEY_COUNT;i++) {
        PulseEvent e=KEY(0,i,1);
        panel_input(&p,&e,0);
        panel_render(&p,&current);
        if(i<12) assert(current.buttons==(1u<<i));
        if(i>=12 && i<16) assert(current.rgb[3*(i-12)]);
        panel_advance(&p,599); assert(p.gesture==DOWN);
        panel_advance(&p,600); assert(p.gesture==HOLD);
        e.value=0; panel_input(&p,&e,601);
    }
    puts("PASS 17 switches, 5 rotaries, gestures, 23 framebuffer + LED snapshots x 8 runs");
}
