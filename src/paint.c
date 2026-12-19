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

typedef enum { KEY_LABEL, HEADING, ROW_ACTION, READOUT } LabelRole;

static void label(Paint *p, PadRect box, const char *text, int weight, int size, uint32_t color,
                  LabelRole role, bool fit) {
    if (!*text) return;
    bool end = role == READOUT;
    im_text_style style = calculator_style(p->app, weight, end);
    style.color = color;
    /* Right-aligned readouts use tabular digits. Keep control labels proportional. */
    static const im_opentype_feature tabular = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    if (end) {
        style.features = &tabular;
        style.feature_count = 1;
    }
    if (fit) style.letter_spacing = -p->surface.scale;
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
    int x = left + (end ? spare : role == HEADING ? 0 : spare / 2);
    if (fit && spare < 0 && p->app->scroll_start) x = left;
    int y = box.y * IM_ONE + (box.h * IM_ONE - layout.height) / 2;
    if ((role == HEADING || role == ROW_ACTION) && layout.line_count) {
        /* Centre the row line box using whole pixel ascent and descent as in the page. */
        int baseline = layout.lines[0].baseline;
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (layout.height - baseline + IM_ONE / 2) / IM_ONE;
        y = (box.y + (box.h + ascent - descent) / 2) * IM_ONE - baseline;
    }
    if (!im_text_layout_draw(&viewport, p->alloc, &layout, &style, x, y)) p->app->failed = true;
    if (clipped && viewport.layers) im_layer_pop_clip(viewport.layers);
    im_text_layout_destroy(&layout);
}

static void first_row(Paint *p) {
    Calculator *a = p->app;
    for (int i = 0; i < a->row.count; ++i) {
        RowItem *item = &a->row.items[i];
        item->ink = item->text && item->control == PAGE_ACTION ? p->colors.accent : p->colors.ink;
        PadRect r = row_bounds(item, p->dpi);
        if (item->control != NO_CONTROL) {
            im_button_state state = a->down == item->control    ? IM_PRESSED
                                    : a->hover == item->control ? IM_HOVER
                                                                : IM_REST;
            im_draw_button(&p->surface, bounds(r), IM_BUTTON_SUBTLE, state);
            if (a->focus == item->control) {
                int offset = px(p, 3);
                PadRect ring = {r.x - offset, r.y - offset, r.w + 2 * offset, r.h + 2 * offset};
                im_stroke_argb(&p->surface, bounds(ring), corners(px(p, item->radius + 3)), px(p, 2) * IM_ONE,
                               p->colors.focus);
            }
        }
        if (item->icon) {
            im_surface pixels = p->surface;
            pixels.scale = IM_ONE;
            if (!im_icon_draw_grid(&pixels, p->alloc, item->icon, IM_ICON_REGULAR, IM_ICON_GRID_20, bounds(r),
                                   item->ink, p->colors.accent, false))
                a->failed = true;
        }
        if (item->text)
            label(p, r, item->text, item->weight, item->size, item->ink,
                  item->control == NO_CONTROL ? HEADING : ROW_ACTION, false);
    }
}

static im_fixed pad_coord(int64_t units) { return (im_fixed)(units * IM_ONE / PAD_UNIT); }

static void backspace(Paint *p, int index, uint32_t color, uint32_t fill) {
    Calculator *a = p->app;
    PadBox b;
    int extra = px(p, a->row.extra);
    if (!pad_box(PAD_STD, index, a->width, a->height - extra, p->dpi, &b)) {
        a->key_failed = true;
        return;
    }
    RowItem *key = &a->backspace[0], *glyph = &a->backspace[1];
    *key = (RowItem){.name = "Backspace", .control = index, .radius = 6,
                     .x = pad_coord(b.x), .y = pad_coord(b.y) + extra * IM_ONE,
                     .width = pad_coord(b.w), .height = pad_coord(b.h), .ink = color, .fill = fill};
    im_fixed side = (im_fixed)((int64_t)20 * IM_ONE * p->dpi / 96);
    *glyph = (RowItem){.name = "symbol", .control = NO_CONTROL, .icon = IM_ICON_CALCULATOR_BACKSPACE,
                       .x = key->x + (key->width - side) / 2, .y = key->y + (key->height - side) / 2,
                       .width = side, .height = side, .ink = color};
    PadRect icon = row_bounds(glyph, 96);
    im_surface pixels = p->surface;
    pixels.scale = IM_ONE;
    a->key_failed = !im_icon_draw_grid(&pixels, a->key_alloc, glyph->icon, IM_ICON_REGULAR,
                                       IM_ICON_GRID_20, bounds(icon), color, p->colors.accent, false);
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
    if (i == RESULT)
        label(p, r, a->shown, 600, 43, c.ink, READOUT, true);
    else if (k) {
        int size = i < 5 ? 12 : number ? 21 : equals ? 25 : op ? 23 : 16;
        bool selected = contrast ? enabled && (a->hover == i || pressed) : equals;
        uint32_t color = !enabled          ? c.disabled
                         : selected        ? c.action_text
                         : op && !contrast ? c.accent
                                           : c.button_text;
        if (k->action == STD_KEY_BACKSPACE)
            backspace(p, i, color, a->hover == i ? c.grid_hot : c.sub);
        else
            label(p, r, k->label, number || equals || i < 5 ? 600 : 400, size, color, KEY_LABEL, false);
    }
    if (shrink) {
        im_fill_argb(&p->surface, rect, radius, c.pressed);
        p->surface.transform = NULL;
    }
    if (i == a->focus) {
        if (k && i >= 5) {
            im_fixed offset = px(p, 3) * IM_ONE;
            rect = (im_rect){rect.left - offset, rect.top - offset, rect.right + offset, rect.bottom + offset};
            radius = corners(px(p, 9));
        }
        uint32_t ring = k && k->action == STD_KEY_BACKSPACE && !contrast ? c.ink : c.focus;
        im_stroke_argb(&p->surface, rect, radius, px(p, 2) * IM_ONE, ring);
    }
}

void calculator_paint(im_window *window, im_canvas *canvas) {
    Calculator *a = window->user;
    int dpi = (int)(canvas->scale * 96 + 0.5f);
    if (dpi <= 0 || dpi > 960 || canvas->width > 32767 || canvas->height > 32767) {
        a->failed = true;
        return;
    }
    im_appearance appearance;
    if (im_host_appearance(&a->host, &appearance) != IM_HOST_OK) im_appearance_defaults(&appearance);
    int width = (canvas->width * 96 + dpi / 2) / dpi;
    if (a->row.width != width || a->row.text_scale != appearance.text_scale_percent ||
        a->row.category != a->category || a->dpi != dpi) {
        FirstRow row;
        if (!calculator_row(a, a->page, width, appearance.text_scale_percent, &row)) {
            a->failed = true;
            return;
        }
        a->row = row;
    }
    const PageSpec *spec = &pages[a->page];
    int min_height = spec->height + a->row.extra;
    if (window->state && (window->min_width != a->row.min_width || window->min_height != min_height) &&
        !a->set_minimum(window, a->row.min_width, min_height)) {
        a->failed = true;
        return;
    }
    a->width = canvas->width;
    a->height = canvas->height;
    a->dpi = dpi;
    im_window_theme_mode mode = a->theme == FORCE_LIGHT  ? IM_WINDOW_THEME_LIGHT
                                : a->theme == FORCE_DARK ? IM_WINDOW_THEME_DARK
                                                         : IM_WINDOW_THEME_AUTO;
    if (window->theme_mode != mode && !im_window_set_theme_mode(window, mode)) {
        a->failed = true;
        return;
    }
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
    bool retry = !a->key_failed;
    a->key_failed = false;
    first_row(&p);
    if (a->page == STANDARD_PAGE) {
        label(&p, (PadRect){px(&p, 9), px(&p, 77 + a->row.extra), a->width - 2 * px(&p, 9), px(&p, 27)},
              a->notice ? a->notice : a->expression, 400, 15, c.dim, READOUT, false);
        im_fill_argb(
            &p.surface,
            bounds((PadRect){px(&p, 9), px(&p, 156 + a->row.extra), a->width - 2 * px(&p, 9), px(&p, 1)}),
            corners(0), c.rule);
        for (int i = 0; i <= RESULT; i++)
            control(&p, i);
    } else if (a->page == SCIENTIFIC_PAGE || a->page == PROGRAMMER_PAGE) {
        const char *text = a->page == PROGRAMMER_PAGE                          ? a->prog.display
                           : a->sci.finished || a->sci.error || !a->sci.length ? a->sci.display
                                                                               : a->sci.text;
        label(&p, (PadRect){px(&p, 9), px(&p, 96 + a->row.extra), a->width - 2 * px(&p, 9), px(&p, 58)}, text,
              600, 43, c.ink, READOUT, true);
    }
    if (a->key_failed && retry && window->state) im_window_invalidate(window, 0, 0, a->width, a->height);
    if (window->backdrop_active) calculator_present(&p.surface);
}
