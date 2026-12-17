#include "standard.h"
#include "identity.h"
#include "icon.h"
#include "gradient.h"
#include "button.h"
#include "ui/text.h"
#include "../engine/text.h"

typedef struct {
    uint32_t bg, ink, dim, num, sub, accent, rule;
} Colors;
static const Colors dark = {0xff1e2936, 0xffedf6ff, 0xffb3c5d6, 0xff384757, 0xff293746, 0xff6be4fb, 0x18ffffff};
static const Colors light = {0xffedf2f6, 0xff182839, 0xff54667a, 0xffffffff, 0xffe0e8ef, 0xff007896, 0x1911253e};

typedef struct {
    im_surface surface;
    im_allocator alloc;
    Calculator *app;
    Colors colors;
    int dpi;
} Paint;

static int px(const Paint *p, int dip) { return (dip * p->dpi + 48) / 96; }
static im_rect bounds(PadRect b) {
    return (im_rect){b.x * IM_ONE, b.y * IM_ONE, (b.x + b.w) * IM_ONE, (b.y + b.h) * IM_ONE};
}
static im_radii corners(int radius) {
    im_fixed v = radius * IM_ONE;
    return (im_radii){v, v, v, v};
}

static void label(Paint *p, PadRect box, const char *text, const im_font *face, int size, uint32_t color, bool end,
                  bool fit) {
    if (!*text) return;
    im_text_style style = {.font = face, .color = color, .kerning = true};
    int minimum = fit ? 12 : size;
    int inset = end ? px(p, fit ? 7 : 9) : 0;
    int space = box.w - inset;
    im_text_layout layout;
    for (int i = size; i >= minimum; i--) {
        style.font_size = px(p, i) * IM_ONE;
        if (!im_text_layout_build(&layout, p->alloc, text, txt_len(text), &style)) {
            p->app->failed = true;
            return;
        }
        if (fit && layout.glyph_count > 1) {
            im_fixed tracking = p->surface.scale;
            for (uint32_t g = 1; g < layout.glyph_count; g++)
                layout.glyphs[g].x -= (im_fixed)g * tracking;
            layout.width -= (im_fixed)(layout.glyph_count - 1) * tracking;
        }
        if (layout.width <= space * IM_ONE || i == minimum) break;
        im_text_layout_destroy(&layout);
    }
    im_surface viewport = p->surface;
    int left = box.x * IM_ONE;
    if (end && box.x >= 0 && space > 0 && box.x + space <= viewport.width) {
        viewport.pixels += box.x;
        viewport.width = space;
        left = 0;
    }
    int spare = space * IM_ONE - layout.width;
    int x = left + (end ? spare : spare / 2);
    if (fit && spare < 0 && p->app->scroll_start) x = left;
    int y = box.y * IM_ONE + (box.h * IM_ONE - layout.height) / 2;
    if (!im_text_layout_draw(&viewport, p->alloc, &layout, &style, x, y)) p->app->failed = true;
    im_text_layout_destroy(&layout);
}

static void symbol(Paint *p, PadRect box, im_icon_id icon) {
    int side = px(p, 20);
    PadRect r = {box.x + (box.w - side) / 2, box.y + (box.h - side) / 2, side, side};
    /* Unlike the shape API, im_icon_draw applies the surface scale to its bounds.
     * The hit rectangle above is already in device pixels. */
    im_surface pixels = p->surface;
    pixels.scale = IM_ONE;
    if (!im_icon_draw(&pixels, p->alloc, icon, IM_ICON_REGULAR, bounds(r), p->colors.ink, p->colors.accent, false))
        p->app->failed = true;
}

static void identity(Paint *p) {
    int n = px(p, 18);
    const uint32_t *art = n == 18   ? identity_18
                          : n == 23 ? identity_23
                          : n == 27 ? identity_27
                          : n == 36 ? identity_36
                          : n == 54 ? identity_54
                                    : identity_64;
    int source = art == identity_64 ? 64 : n;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            uint32_t color = art[(y * source / n) * source + x * source / n];
            if (color >> 24)
                im_fill_argb(&p->surface, bounds((PadRect){px(p, 12) + x, px(p, 9) + y, 1, 1}), corners(0), color);
        }
}

static void control(Paint *p, int i) {
    Calculator *a = p->app;
    PadRect r;
    if (!calculator_bounds(a, i, &r)) return;
    bool enabled = calculator_enabled(a, i);
    bool pressed = enabled && i == a->down;
    bool contrast = p->surface.palette.theme == IM_CONTRAST;
    Colors c = p->colors;
    if (pressed) r.y += px(p, 1);
    im_rect rect = bounds(r);
    im_radii radius = corners(px(p, 7));
    const PadKey *k = pad_key(PAD_STD, i);
    bool equals = k && k->action == STD_KEY_EQUALS;
    bool number = k && k->action <= STD_KEY_NEGATE;
    bool op = k && k->action >= STD_KEY_ADD && k->action <= STD_KEY_DIVIDE;
    if (contrast) {
        im_draw_button(&p->surface, rect, equals ? IM_BUTTON_ACCENT : IM_BUTTON,
                       !enabled        ? IM_DISABLED
                       : pressed       ? IM_PRESSED
                       : a->hover == i ? IM_HOVER
                                       : IM_REST);
    } else if (k && i >= 5) {
        PadRect shadow = r;
        shadow.y += px(p, 1);
        im_fill_argb(&p->surface, bounds(shadow), radius, 0x22000000);
        if (equals) {
            static const im_gradient_stop stops[] = {{0, 0xffffac5c}, {IM_ONE, 0xffff9135}};
            im_linear_gradient gradient = {.end_y = IM_ONE, .stops = stops, .stop_count = 2};
            im_gradient_fill_rect_linear(&p->surface, rect, radius, &gradient);
        } else
            im_fill_argb(&p->surface, rect, radius, number ? c.num : c.sub);
        im_stroke_edges_argb(&p->surface, rect, radius, 0, IM_ONE, 0, 0, c.rule);
    }
    if (!contrast && enabled && a->hover == i) im_fill_argb(&p->surface, rect, radius, c.rule);
    if (i == THEME)
        symbol(p, r, a->light ? IM_ICON_QUIET_HOURS : IM_ICON_BRIGHTNESS);
    else if (i == HISTORY)
        symbol(p, r, IM_ICON_HISTORY);
    else if (i == MODE) {
        label(p, (PadRect){r.x, r.y, px(p, 82), r.h}, "Standard", &a->bold, 17, c.ink, false, false);
        symbol(p, (PadRect){r.x + px(p, 78), r.y, px(p, 20), r.h}, IM_ICON_CHEVRON_DOWN_SMALL);
    } else if (i == RESULT)
        label(p, r, a->shown, &a->semibold, 43, c.ink, true, true);
    else if (k) {
        const char *name = k->action == STD_KEY_BACKSPACE ? "Backspace" : k->label;
        int size = k->action == STD_KEY_BACKSPACE ? 12 : i < 5 ? 12 : number ? 21 : op || equals ? 24 : 17;
        uint32_t color = op ? c.accent : equals && !contrast ? 0xff202937 : c.ink;
        if (!enabled)
            color = contrast ? p->surface.palette.slot[IM_SLOT_COLOR_GRAY_TEXT] : (color & 0xffffff) | 0x73000000;
        const im_font *face = equals ? &a->equals : number ? &a->semibold : size == 12 ? &a->bold : &a->regular;
        label(p, r, name, face, size, color, false, false);
    }
    if (pressed && !contrast) im_fill_argb(&p->surface, rect, radius, 0x1f000000);
    if (i == a->focus) im_stroke_argb(&p->surface, rect, radius, px(p, 2) * IM_ONE, c.accent);
}

void calculator_paint(im_window *window, im_canvas *canvas) {
    Calculator *a = window->user;
    int dpi = (int)(canvas->scale * 96 + 0.5f);
    if (dpi <= 0 || dpi > 960 || canvas->width > 32767 || canvas->height > 32767) {
        a->failed = true;
        return;
    }
    a->width = canvas->width;
    a->height = canvas->height;
    a->dpi = dpi;
    im_appearance appearance = {0};
    im_host_appearance(&a->host, &appearance);
    im_palette palette = appearance.palette;
    Colors c = a->light ? light : dark;
    if (palette.theme == IM_CONTRAST) {
        c.bg = palette.slot[IM_SLOT_COLOR_WINDOW];
        c.ink = c.dim = palette.slot[IM_SLOT_COLOR_WINDOW_TEXT];
        c.accent = c.rule = palette.slot[IM_SLOT_COLOR_HIGHLIGHT];
    } else
        palette.theme = a->light ? IM_LIGHT : IM_DARK;
    Paint p = {.app = a,
               .colors = c,
               .dpi = dpi,
               .alloc = im_host_allocator(&a->host),
               .surface = {.width = a->width,
                           .height = a->height,
                           .pixels = canvas->pixels,
                           .stride = a->width,
                           .palette = palette,
                           .scale = (im_fixed)((int64_t)dpi * IM_ONE / 96)}};
    im_rect full = bounds((PadRect){0, 0, a->width, a->height});
    im_fill_argb(&p.surface, full, corners(0), c.bg);
    if (!window->painted) im_window_set_icon_rgba(window, identity_64, 64, 64);
    identity(&p);
    label(&p, (PadRect){px(&p, 34), 0, px(&p, 62), px(&p, 36)}, "Calculator", &a->regular, 12, c.ink, false,
          false);
    if (std_has_memory(&a->calc))
        label(&p, (PadRect){px(&p, 100), 0, px(&p, 24), px(&p, 36)}, "M", &a->bold, 12, c.accent, false, false);
    label(&p, (PadRect){px(&p, 9), px(&p, 77), a->width - 2 * px(&p, 9), px(&p, 27)},
          a->notice ? a->notice : a->expression, &a->regular, 16, c.dim, true, false);
    im_fill_argb(&p.surface, bounds((PadRect){px(&p, 9), px(&p, 156), a->width - 2 * px(&p, 9), px(&p, 1)}),
                 corners(0), c.rule);
    for (int i = 0; i <= HISTORY; i++)
        control(&p, i);
}
