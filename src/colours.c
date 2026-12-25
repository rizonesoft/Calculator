#include "colours.h"

static const Colors dark = {
    .dialogtop = 0x0dffffff,
    .flyout = 0xf72b323c,
    .flyout_opaque = 0xff2b323c,
    .frame = 0x804a545f,
    .accent = 0xff6be4fb,
    .orange = 0xffffa95c,
    .num = 0x14ffffff,
    .sub = 0x0bffffff,
    .hot = 0x1cffffff,
    .rule = 0x17ffffff,
    .shadow = 0x22000000,
    .background = {{0, 0xff1f2936}, {55 * IM_ONE / 100, 0xff1b232f}, {IM_ONE, 0xff1a2434}},
    .sheet_shadow = {{0, 0x00000000}, {IM_ONE / 3, 0x08000000}, {2 * IM_ONE / 3, 0x1a000000}, {IM_ONE, 0x2b000000}}};
static const Colors light = {
    .dialogtop = 0xffffffff,
    .flyout = 0xfaf9fbfd,
    .flyout_opaque = 0xfff9fbfd,
    .frame = 0x4d1c3a5c,
    .accent = 0xff006a86,
    .orange = 0xffb64d00,
    .num = 0xe6ffffff,
    .sub = 0x8cffffff,
    .hot = 0x66ffffff,
    .outline = 0x0d0b2540,
    .rule = 0x170b2540,
    .shadow = 0x1f0b2540,
    .background = {{0, 0xffeef4fa}, {55 * IM_ONE / 100, 0xffeaf0f7}, {IM_ONE, 0xffe6eef8}},
    .sheet_shadow = {{0, 0x00000000}, {IM_ONE / 3, 0x08000000}, {2 * IM_ONE / 3, 0x1a000000}, {IM_ONE, 0x2b000000}}};

Colors calculator_colours(im_palette *p, ThemeChoice choice) {
    if (p->theme == IM_CONTRAST) {
        uint32_t bg = p->slot[IM_SLOT_COLOR_WINDOW], mark = p->slot[IM_SLOT_COLOR_HIGHLIGHT];
        return (Colors){.ink = p->slot[IM_SLOT_COLOR_WINDOW_TEXT],
                        .dim = p->slot[IM_SLOT_COLOR_WINDOW_TEXT],
                        .disabled = p->slot[IM_SLOT_COLOR_GRAY_TEXT],
                        .button_text = p->slot[IM_SLOT_COLOR_BUTTON_TEXT],
                        .num = p->slot[IM_SLOT_COLOR_BUTTON_FACE],
                        .sub = p->slot[IM_SLOT_COLOR_BUTTON_FACE],
                        .accent = mark,
                        .orange = mark,
                        .rule = p->slot[IM_SLOT_COLOR_WINDOW_TEXT],
                        .hot = mark,
                        .focus = mark,
                        .dialogtop = bg,
                        .flyout = bg,
                        .flyout_opaque = bg,
                        .frame = p->slot[IM_SLOT_COLOR_WINDOW_TEXT],
                        .action_text = p->slot[IM_SLOT_COLOR_HIGHLIGHT_TEXT],
                        .background = {{0, bg}, {55 * IM_ONE / 100, bg}, {IM_ONE, bg}},
                        .action = {{0, mark}, {IM_ONE, mark}}};
    }
    if (choice != FOLLOW_SYSTEM) p->theme = choice == FORCE_LIGHT ? IM_LIGHT : IM_DARK;
    Colors c = p->theme == IM_LIGHT ? light : dark;
    c.ink = c.button_text = im_brush_over(p, IM_BRUSH_TextFillColorPrimary, 0, 0, IM_ONE);
    c.dim = im_brush_over(p, IM_BRUSH_TextFillColorSecondary, 0, 0, IM_ONE);
    c.disabled = im_brush_over(p, IM_BRUSH_TextFillColorDisabled, 0, 0, IM_ONE);
    c.grid_hot = p->theme == IM_LIGHT ? 0xffffffff : c.hot;
    c.pressed = 0x24000000;
    c.focus = p->slot[IM_SLOT_ACCENT];
    c.action[0] = (im_gradient_stop){0, 0xffffb267};
    c.action[1] = (im_gradient_stop){IM_ONE, 0xffff9a3d};
    c.action_text = 0xff231504;
    return c;
}

void calculator_sheet_shadow(const Colors *c, int pct, im_gradient_stop out[4]) {
    for (int i = 0; i < 4; i++) {
        uint32_t argb = c->sheet_shadow[i].argb;
        uint32_t a = (((argb >> 24) * (uint32_t)pct) + 50u) / 100u;
        if (a > 255u) a = 255u;
        out[i] = (im_gradient_stop){c->sheet_shadow[i].offset, (a << 24) | (argb & 0x00ffffffu)};
    }
}
