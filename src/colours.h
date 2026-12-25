#pragma once
#include "gradient.h"

typedef enum { FOLLOW_SYSTEM, FORCE_LIGHT, FORCE_DARK } ThemeChoice;

typedef struct {
    uint32_t ink, dim, disabled, num, sub, accent, orange, rule, hot, grid_hot, pressed, focus;
    uint32_t dialogtop, flyout, flyout_opaque, frame, outline, shadow, action_text, button_text;
    im_gradient_stop background[3], action[2], sheet_shadow[4];
} Colors;

Colors calculator_colours(im_palette *palette, ThemeChoice choice);
void calculator_sheet_shadow(const Colors *c, int pct, im_gradient_stop out[4]);
