#include "../engine/text.h"
#include "button.h"
#include "gradient.h"
#include "icon.h"
#include "identity.h"
#include "standard.h"
#include "ui/text.h"

#include "surface.h"
#include "transform.h"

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

static void label(Paint *p, PadRect box, const char *text, int weight, int size, uint32_t color, bool end,
                  bool fit) {
    if (!*text) return;
    im_text_style style = {.font = calculator_face(p->app, weight, 0), .color = color, .kerning = true};
    size_t bytes = txt_len(text);
    int minimum = fit ? 12 : size;
    int inset = end ? px(p, fit ? 7 : 9) : 0;
    int space = box.w - inset;
    im_text_layout layout;
    for (int i = size; i >= minimum; i--) {
        style.font_size = px(p, i) * IM_ONE;
        if (!im_text_layout_build(&layout, p->alloc, text, bytes, &style)) {
            p->app->failed = true;
            return;
        }
        /* Keep the SDK baseline and kerning for the label. Math marks have their own face and advance. */
        im_fixed shift = 0;
        for (uint32_t g = 0; g < layout.glyph_count; g++) {
            im_text_glyph *item = &layout.glyphs[g];
            item->x += shift;
            if (item->glyph_id) continue;
            uint32_t cp;
            im_utf8_decode(text + item->byte_offset, bytes - item->byte_offset, &cp);
            const im_font *math = calculator_face(p->app, weight, cp);
            im_glyph_metrics metrics;
            uint16_t id = im_font_glyph_index(math, cp);
            if (!id || !im_font_glyph_metrics(math, id, &metrics)) {
                im_text_layout_destroy(&layout);
                p->app->failed = true;
                return;
            }
            shift += im_font_scale_units(math, metrics.advance_width, style.font_size) - item->advance;
        }
        layout.width += shift;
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
    bool clipped = end && box.x >= 0 && space > 0 && box.x + space <= viewport.width;
    if (clipped && viewport.layers) {
        if (!im_layer_push_clip_irect(viewport.layers, box.x, 0, box.x + space, viewport.height)) {
            im_text_layout_destroy(&layout);
            p->app->failed = true;
            return;
        }
    } else if (clipped) {
        viewport.pixels += box.x;
        viewport.width = space;
        left = 0;
    }
    int spare = space * IM_ONE - layout.width;
    int x = left + (end ? spare : spare / 2);
    if (fit && spare < 0 && p->app->scroll_start) x = left;
    int y = box.y * IM_ONE + (box.h * IM_ONE - layout.height) / 2;
    for (uint32_t g = 0; g < layout.glyph_count; g++) {
        const im_text_glyph *item = &layout.glyphs[g];
        const im_font *font = style.font;
        uint16_t id = item->glyph_id;
        if (!id) {
            uint32_t cp;
            im_utf8_decode(text + item->byte_offset, bytes - item->byte_offset, &cp);
            font = calculator_face(p->app, weight, cp);
            id = im_font_glyph_index(font, cp);
        }
        int64_t gx = (int64_t)x + item->x;
        if (gx < INT32_MIN || gx > INT32_MAX) continue;
        if (!im_font_draw_glyph(&viewport, p->alloc, font, id, (im_fixed)gx, y + item->y, style.font_size,
                                color))
            p->app->failed = true;
    }
    if (clipped && viewport.layers) im_layer_pop_clip(viewport.layers);
    im_text_layout_destroy(&layout);
}

static void symbol(Paint *p, PadRect box, im_icon_id icon) {
    int side = px(p, 20);
    PadRect r = {box.x + (box.w - side) / 2, box.y + (box.h - side) / 2, side, side};
    /* Unlike the shape API, im_icon_draw applies the surface scale to its bounds.
     * The hit rectangle above is already in device pixels. */
    im_surface pixels = p->surface;
    pixels.scale = IM_ONE;
    if (!im_icon_draw(&pixels, p->alloc, icon, IM_ICON_REGULAR, bounds(r), p->colors.ink, p->colors.accent,
                      false))
        p->app->failed = true;
}

static void identity(Paint *p, bool dim) {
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
            if (dim) color = (color & (UINT32_MAX >> 8)) | ((color >> 25) << 24);
            if (color >> 24)
                im_fill_argb(&p->surface, bounds((PadRect){px(p, 12) + x, px(p, 9) + y, 1, 1}), corners(0),
                             color);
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
    const PadKey *k = pad_key(PAD_STD, i);
    bool shrink = pressed && k && i >= 5 && !contrast;
    im_rect rect = bounds(r);
    im_transform transform;
    if (shrink) {
        im_fixed factor = 97 * IM_ONE / 100;
        transform = im_transform_scale_at(factor, factor, rect.left + (rect.right - rect.left) / 2,
                                          rect.top + (rect.bottom - rect.top) / 2);
        p->surface.transform = &transform;
    }
    im_radii radius = corners(px(p, 6));
    bool equals = k && k->action == STD_KEY_EQUALS;
    bool number = k && k->action <= STD_KEY_NEGATE;
    bool op = k && k->action >= STD_KEY_ADD && k->action <= STD_KEY_DIVIDE;
    if (contrast && i != RESULT) {
        im_draw_button(&p->surface, rect, IM_BUTTON,
                       !enabled        ? IM_DISABLED
                       : pressed       ? IM_PRESSED
                       : a->hover == i ? IM_HOVER
                                       : IM_REST);
    } else if (k && i >= 5) {
        PadRect shadow = r;
        shadow.y += px(p, 1);
        im_stroke_edges_argb(&p->surface, bounds(shadow), radius, 0, 0, 0, IM_ONE, c.shadow);
        if (equals) {
            im_linear_gradient gradient = {.end_y = IM_ONE, .stops = c.action, .stop_count = 2};
            im_gradient_fill_rect_linear(&p->surface, rect, radius, &gradient);
        } else
            im_fill_argb(&p->surface, rect, radius,
                         a->hover == i && enabled ? c.grid_hot
                         : number                 ? c.num
                                                  : c.sub);
        if (a->light) {
            im_fixed edge = p->surface.scale;
            im_rect outer = {rect.left - edge, rect.top - edge, rect.right + edge, rect.bottom + edge};
            im_stroke_argb(&p->surface, outer, corners(px(p, 7)), edge, c.outline);
        } else
            im_stroke_edges_argb(&p->surface, rect, radius, 0, IM_ONE, 0, 0, c.rule);
    }
    if (!contrast && enabled && a->hover == i && (!k || i < 5))
        im_fill_argb(&p->surface, rect, radius,
                     im_brush_over(&p->surface.palette, IM_BRUSH_SubtleFillColorSecondary, 0, 0, IM_ONE));
    if (i == THEME)
        symbol(p, r, a->light ? IM_ICON_QUIET_HOURS : IM_ICON_BRIGHTNESS);
    else if (i == HISTORY)
        symbol(p, r, IM_ICON_HISTORY);
    else if (i == MODE) {
        label(p, (PadRect){r.x, r.y, px(p, 82), r.h}, "Standard", 600, 18, c.ink, false, false);
        symbol(p, (PadRect){r.x + px(p, 78), r.y, px(p, 20), r.h}, IM_ICON_CHEVRON_DOWN_SMALL);
    } else if (i == RESULT)
        label(p, r, a->shown, 600, 43, c.ink, true, true);
    else if (k) {
        const char *name = k->action == STD_KEY_BACKSPACE ? "Backspace" : k->label;
        int size = k->action == STD_KEY_BACKSPACE || i < 5 ? 12 : number ? 21 : equals ? 25 : op ? 23 : 16;
        bool selected = contrast ? enabled && (a->hover == i || pressed) : equals;
        uint32_t color = !enabled          ? c.disabled
                         : selected        ? c.action_text
                         : op && !contrast ? c.accent
                                           : c.button_text;
        label(p, r, name, number || equals || i < 5 ? 600 : 400, size, color, false, false);
    }
    if (shrink) {
        im_fill_argb(&p->surface, rect, radius, c.pressed);
        p->surface.transform = NULL;
    }
    if (i == a->focus) im_stroke_argb(&p->surface, rect, radius, px(p, 2) * IM_ONE, c.focus);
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
    im_appearance appearance;
    if (im_host_appearance(&a->host, &appearance) != IM_HOST_OK) im_appearance_defaults(&appearance);
    im_palette palette = appearance.palette;
    Colors c = calculator_colours(&palette, a->theme);
    if (palette.theme != IM_CONTRAST) a->light = palette.theme == IM_LIGHT;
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
    im_layer_ctx layer;
    calculator_surface(&p.surface, &layer, p.alloc, &c, window->backdrop_active,
                       appearance.transparency_enabled, window->active);
    if (!window->painted) im_window_set_icon_rgba(window, identity_64, 64, 64);
    bool dim = !window->active && palette.theme != IM_CONTRAST;
    identity(&p, dim);
    uint32_t title = dim ? im_brush_over(&palette, IM_BRUSH_TextFillColorTertiary, 0, 0, IM_ONE) : c.ink;
    label(&p, (PadRect){px(&p, 34), 0, px(&p, 62), px(&p, 36)}, "Calculator", 400, 12, title, false, false);
    if (std_has_memory(&a->calc))
        label(&p, (PadRect){px(&p, 100), 0, px(&p, 24), px(&p, 36)}, "M", 700, 12, c.accent, false, false);
    label(&p, (PadRect){px(&p, 9), px(&p, 77), a->width - 2 * px(&p, 9), px(&p, 27)},
          a->notice ? a->notice : a->expression, 400, 15, c.dim, true, false);
    im_fill_argb(&p.surface, bounds((PadRect){px(&p, 9), px(&p, 156), a->width - 2 * px(&p, 9), px(&p, 1)}),
                 corners(0), c.rule);
    for (int i = 0; i <= HISTORY; i++)
        control(&p, i);
    if (window->backdrop_active) calculator_present(&p.surface);
}
