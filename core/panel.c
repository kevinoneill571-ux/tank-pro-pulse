#include "panel.h"

const char *const panel_names[] = {
    "HOME","SAVE","WAH","FX1","FX2","DS","AMP","CAB","EQ","MOD","DLY","REV",
    "A","B","C","D","PARA","PARA","KNOB 1","KNOB 2","KNOB 3","MASTER"
};
static const char *const actions[] = {"READY","DOWN","TAP","HOLD","COMBO","RESERVED","TURN"};

static int reserved(uint32_t mask)
{
    uint32_t feet = (1u << FOOT_A) | (1u << FOOT_D);
    return (mask & 3) == 3 || (mask & feet) == feet;
}

void panel_advance(Panel *p, uint64_t ms)
{
    for (unsigned i=0; i<KEY_COUNT; i++) {
        uint32_t bit = 1u << i;
        if ((p->down & bit) && !((p->joined | p->held) & bit) &&
            ms >= p->since[i] && ms-p->since[i] >= 600) {
            p->held |= bit;
            p->gesture = HOLD;
            p->focus = i;
        }
    }
}

void panel_input(Panel *p, const PulseEvent *e, uint64_t ms)
{
    panel_advance(p, ms);
    unsigned i = e->id;
    if (e->kind == PULSE_BUTTON && i < KEY_COUNT) {
        uint32_t bit = 1u << i;
        if (e->value == 1 && !(p->down & bit)) {
            p->since[i] = ms;
            p->down |= bit;
            p->focus = i;
            p->gesture = DOWN;
            if (p->down != bit) {
                p->joined |= p->down;
                p->gesture = reserved(p->down) ? RESERVED : COMBO;
                if (p->gesture == RESERVED) p->focus = (p->down & 3)==3 ? HOME_KEY : FOOT_A;
            }
        } else if (!e->value && (p->down & bit)) {
            if (!(p->joined & bit)) {
                p->gesture = p->held & bit ? HOLD : TAP;
                p->focus = i;
            }
            p->down &= ~bit;
            p->held &= ~bit;
            p->joined &= ~bit;
        }
        return;
    }
    int64_t v;
    if (e->kind == PULSE_ENCODER && i < 4) {
        v = (int64_t)p->knob[i] + e->value;
        if (v > 127) v = 127;
    } else if (e->kind == PULSE_ADC && !i) {
        i = 4;
        v = e->value > 1023 ? 1023 : e->value;
    } else return;
    p->knob[i] = v < 0 ? 0 : (int)v;
    if (!reserved(p->down)) {
        p->focus = KEY_COUNT+i;
        p->gesture = TURN;
    }
}

// Five columns, low bit at top. Only the diagnostic screen alphabet is needed.
static const uint8_t font[][5] = {
 {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
 {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
 {54,73,73,73,54},{6,73,73,41,30},
 {126,9,9,9,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
 {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
 {0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
 {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
 {62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},
 {63,64,64,64,63},{31,32,64,32,31},{127,32,24,32,127},{99,20,8,20,99},
 {7,8,112,8,7},{97,81,73,69,67}
};
static void box(PanelFrame *f,int x,int y,int w,int h,uint16_t color)
{
    for (int j=y;j<y+h;j++)
        for (int i=x;i<x+w;i++) f->pixels[j][i]=color;
}
static void label(PanelFrame *f,int x,int y,int scale,const char *s,uint16_t c)
{
    for (;*s;s++,x+=6*scale) {
        if (*s==' ') continue;
        unsigned index = *s<='9' ? *s-'0' : *s-'A'+10;
        for (int i=0;i<5;i++)
            for (int j=0;j<7;j++)
                if (font[index][i] & (1<<j)) box(f,x+i*scale,y+j*scale,scale,scale,c);
    }
}
void panel_render(const Panel *p, PanelFrame *f)
{
    uint16_t mint=0x47f8, dim=0x94f5, amber=0xfd88;
    box(f,0,0,320,240,0x0863);
    label(f,14,12,2,"PULSE",mint);
    label(f,220,12,2,"OFFLINE",dim);
    box(f,14,36,292,1,0x322a);
    label(f,14,51,3,actions[p->gesture],p->gesture==RESERVED?amber:mint);
    if (p->gesture==RESERVED)
        label(f,14,86,5,p->focus==HOME_KEY?"HOME SAVE":"A   D",0xffff);
    else label(f,14,86,5,p->gesture==READY?"PANEL":panel_names[p->focus],0xffff);
    for(int i=0;i<5;i++) {
        int x=14+60*i, v=p->knob[i];
        char digits[5]={'0'+v/1000,'0'+v/100%10,'0'+v/10%10,'0'+v%10,0};
        label(f,x,147,1,panel_names[KEY_COUNT+i],dim);
        label(f,x,164,2,digits+(i!=4),0xffff);
        box(f,x,190,50,6,0x322a);
        box(f,x,190,50*v/(i==4?1023:127),6,mint);
    }
    f->buttons=p->down & 4095;
    for(int i=0;i<4;i++) {
        uint32_t c=p->down & (1u<<(FOOT_A+i)) ? 0x42ffcd : 0;
        for(int j=0;j<3;j++) f->rgb[i*3+j]=c;
        box(f,14+i*75,215,65,9,c?mint:0x322a);
    }
}
