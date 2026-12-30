#ifndef PULSE_PANEL_H
#define PULSE_PANEL_H
#include "pulse.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { HOME_KEY=0, SAVE_KEY=1, FOOT_A=12, FOOT_D=15, PARA_KEY=16, KEY_COUNT=17 };
typedef enum { READY, DOWN, TAP, HOLD, COMBO, RESERVED, TURN } Gesture;
typedef struct {
    uint64_t since[KEY_COUNT];
    uint32_t down, joined, held;
    int knob[5]; /* PARA, 1..3, master */
    Gesture gesture;
    unsigned focus;
} Panel;
typedef struct {
    uint16_t pixels[240][320];
    uint16_t buttons;
    uint32_t rgb[12];
} PanelFrame;
extern const char *const panel_names[22];
void panel_advance(Panel *, uint64_t ms);
/* Nondecreasing milliseconds. Translate replay ticks before dispatch. */
void panel_input(Panel *, const PulseEvent *, uint64_t ms);
void panel_render(const Panel *, PanelFrame *);
#ifdef __cplusplus
}
#endif
#endif
