#include "../engine/text.h"
#include "button.h"
#include "gradient.h"
#include "icon.h"
#include "standard.h"
#include "ui/text.h"

#include "transform.h"

typedef struct {
    im_surface surface;
    im_allocator alloc;
    Calculator *app;
    Area area; /* the part that is drawn now */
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
    bool error = (standard_page(p->app) && (p->app->calc.error || p->app->unfinished)) ||
                 (p->app->page == SCIENTIFIC_PAGE && p->app->sci.error);
    if (fit && !error) style.letter_spacing = -p->surface.scale;
    size_t bytes = txt_len(text);
    int minimum = fit ? 15 : size;
    int inset = end ? px(p, fit ? 7 : 9) : 0;
    int space = box.w - 2 * inset;
    im_text_layout layout;
    /* Try the normal size first. Search the smaller whole sizes by measured advance. */
    int high = size, low = minimum;
    for (int i = size;; i = low + (high - low + 1) / 2) {
        style.font_size = px(p, i) * IM_ONE;
        if (!im_text_layout_build(&layout, p->alloc, text, bytes, &style)) {
            p->app->failed = true;
            return;
        }
        if (layout.width <= space * IM_ONE) {
            if (i == high) break;
            low = i;
        } else {
            if (i == minimum) break;
            high = i - 1;
        }
        im_text_layout_destroy(&layout);
    }
    im_surface viewport = p->surface;
    box.x += inset;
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
    if (end && expr_page(p->app)) {
        Calculator *a = p->app;
        im_fixed extent = spare < 0 ? -spare : 0;
        if (fit) {
            a->overflow = extent > a->expression_overflow ? extent : a->expression_overflow;
            if (a->show_leading || a->scroll > a->overflow) a->scroll = a->overflow;
            a->show_leading = false;
        } else {
            a->expression_overflow = extent;
        }
        if (extent) {
            im_fixed offset = a->show_leading || a->scroll > extent ? extent : a->scroll;
            x += offset;
            /* A track shows which end of the number is hidden, even on an all-zero suffix. */
            int track = space * IM_ONE;
            int thumb = (int)((int64_t)track * track / layout.width);
            int start = (int)((int64_t)(extent - offset) * (track - thumb) / extent);
            int y = (box.y + box.h) * IM_ONE;
            im_rect rail = {box.x * IM_ONE, y - px(p, 2) * IM_ONE, box.x * IM_ONE + track, y};
            im_fill_argb(&p->surface, rail, corners(0), p->colors.rule);
            rail.left += start;
            rail.right = rail.left + thumb;
            im_fill_argb(&p->surface, rail, corners(0), p->colors.accent);
        }
    }
    /* CSS includes the final tracking interval in a right-aligned line. */
    if (fit && spare >= 0) x -= style.letter_spacing;
    if (end && expr_page(p->app)) {
        RowItem *item = &p->app->body[p->app->body_count++];
        *item = (RowItem){.name = text, .text = text, .control = fit ? RESULT : NO_CONTROL,
                          .x = (box.x - inset) * IM_ONE, .y = box.y * IM_ONE, .width = box.w * IM_ONE,
                          .height = box.h * IM_ONE, .size = style.font_size / IM_ONE, .weight = weight,
                          .radius = fit ? 4 : 0, .ink = color};
    }
    int y = box.y * IM_ONE + (box.h * IM_ONE - layout.height) / 2;
    if (layout.line_count) {
        /* Centre the row line box using whole pixel ascent and descent as in the page. */
        int baseline = layout.lines[0].baseline;
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (layout.height - baseline + IM_ONE / 2) / IM_ONE;
        int line = box.y + (box.h + ascent - descent) / 2;
        if (role == KEY_LABEL) {
            /* Grid aligns the line at the centre of the fractional track. A half pixel goes down. The page gives
               digits and equals the height of their font, and the other keys a line of 20 with the odd pixel above. */
            const RowItem *key = &p->app->body[p->app->body_count - 1];
            int tall = weight == 400 ? px(p, 20) : ascent + descent;
            int above = tall - ascent - descent;
            above = (above - (above < 0 && above % 2)) / 2;
            x = key->x + (key->width - layout.width) / 2;
            line = (key->y + (key->height - tall * IM_ONE) / 2 + (above + ascent) * IM_ONE + IM_ONE / 2) / IM_ONE;
        }
        y = line * IM_ONE - baseline;
    }
    if (end && text == p->app->notice && p->app->notice_kind != INFO) {
        int side = px(p, 16);
        PadRect icon = {x / IM_ONE - px(p, 5) - side, box.y + (box.h - side) / 2, side, side};
        im_surface pixels = viewport;
        pixels.scale = IM_ONE;
        im_icon_id id = p->app->notice_kind == COPIED ? IM_ICON_CHECKMARK : IM_ICON_WARNING;
        if (icon.x >= box.x && !im_icon_draw_grid(&pixels, p->alloc, id, IM_ICON_REGULAR, IM_ICON_GRID_16,
                                                   bounds(icon), color, color, false))
            p->app->failed = true;
    }
    if (!im_text_layout_draw(&viewport, p->alloc, &layout, &style, x, y)) p->app->failed = true;
    if (clipped && viewport.layers) im_layer_pop_clip(viewport.layers);
    im_text_layout_destroy(&layout);
}

static void scientific_paint_preview(Paint *p, PadRect box, uint32_t color) {
    Calculator *a = p->app;
    const char *text = a->expression;
    if (!*text) return;
    im_text_style style = calculator_style(a, 400, true);
    style.color = color;
    static const im_opentype_feature tabular = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    style.features = &tabular;
    style.feature_count = 1;
    size_t bytes = txt_len(text);
    int inset = px(p, 9);
    int space = box.w - 2 * inset;
    if (space <= 0) return;
    uint32_t ts = a->row.text_scale ? a->row.text_scale : 100;
    int box_h_dip = (box.h * 96) / p->dpi;
    int max_dip = box_h_dip * 5 / 6;
    if (max_dip < 11) max_dip = 11;
    int target = ts <= 100 ? 15 : (int)((im_scale_text_size(15 * IM_ONE, ts) + IM_ONE / 2) / IM_ONE);
    if (target > max_dip) target = max_dip;
    if (target < 11) target = 11;
    int minimum = 11;
    im_text_layout layout = {0};
    int high = target, low = minimum;
    for (int i = target;; i = low + (high - low + 1) / 2) {
        style.font_size = px(p, i) * IM_ONE;
        if (!im_text_layout_build(&layout, p->alloc, text, bytes, &style)) {
            a->failed = true;
            return;
        }
        if (layout.width <= space * IM_ONE && layout.height <= box.h * IM_ONE) {
            if (i == high) break;
            low = i;
        } else {
            if (i == low) break;
            high = i - 1;
        }
        im_text_layout_destroy(&layout);
    }
    im_surface viewport = p->surface;
    box.x += inset;
    int left = box.x * IM_ONE;
    bool clipped = box.x >= 0 && box.x + space <= viewport.width;
    if (clipped && viewport.layers) {
        if (!im_layer_push_clip_irect(viewport.layers, box.x, 0, box.x + space, viewport.height)) {
            im_text_layout_destroy(&layout);
            a->failed = true;
            return;
        }
    } else if (clipped) {
        viewport.pixels += box.x;
        viewport.width = space;
        left = 0;
    }
    int spare = space * IM_ONE - layout.width;
    im_fixed extent = spare < 0 ? -spare : 0;
    a->preview_overflow = extent;
    int x = left + spare;
    if (extent) {
        if (a->preview_show_leading || a->preview_scroll > extent) a->preview_scroll = extent;
        a->preview_show_leading = false;
        im_fixed offset = a->preview_scroll;
        x += offset;
        int track = space * IM_ONE;
        int thumb = (int)((int64_t)track * track / layout.width);
        int start = (int)((int64_t)(extent - offset) * (track - thumb) / extent);
        int rail_y = (box.y + box.h) * IM_ONE;
        im_rect rail = {box.x * IM_ONE, rail_y - px(p, 2) * IM_ONE, box.x * IM_ONE + track, rail_y};
        im_fill_argb(&p->surface, rail, corners(0), p->colors.rule);
        rail.left += start;
        rail.right = rail.left + thumb;
        im_fill_argb(&p->surface, rail, corners(0), p->colors.accent);
    } else {
        a->preview_scroll = 0;
        a->preview_show_leading = true;
    }
    RowItem *item = &a->body[a->body_count++];
    *item = (RowItem){.name = text, .text = text, .control = NO_CONTROL,
                      .x = (box.x - inset) * IM_ONE, .y = box.y * IM_ONE, .width = box.w * IM_ONE,
                      .height = box.h * IM_ONE, .size = style.font_size / IM_ONE, .weight = 400,
                      .radius = 0, .ink = color};
    int y = box.y * IM_ONE + (box.h * IM_ONE - layout.height) / 2;
    if (layout.line_count) {
        int baseline = layout.lines[0].baseline;
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (layout.height - baseline + IM_ONE / 2) / IM_ONE;
        int line = box.y + (box.h + ascent - descent) / 2;
        y = line * IM_ONE - baseline;
    }
    if (!im_text_layout_draw(&viewport, p->alloc, &layout, &style, x, y)) a->failed = true;
    if (clipped && viewport.layers) im_layer_pop_clip(viewport.layers);
    im_text_layout_destroy(&layout);
}

static void scientific_paint_error_hint(Paint *p, PadRect box, const char *text, uint32_t color) {
    Calculator *a = p->app;
    if (!*text) return;
    im_text_style style = calculator_style(a, 600, true);
    style.color = color;
    static const im_opentype_feature tabular = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    style.features = &tabular;
    style.feature_count = 1;
    size_t bytes = txt_len(text);
    int inset = px(p, 7);
    int space = box.w - 2 * inset;
    if (space <= 0) return;
    uint32_t ts = a->row.text_scale ? a->row.text_scale : 100;
    int box_h_dip = (box.h * 96) / p->dpi;
    int max_dip = box_h_dip * 5 / 6;
    if (max_dip < 11) max_dip = 11;
    int target = ts <= 100 ? 18 : (int)((im_scale_text_size(18 * IM_ONE, ts) + IM_ONE / 2) / IM_ONE);
    if (target > max_dip) target = max_dip;
    if (target < 11) target = 11;
    int minimum = 11;
    im_text_layout layout = {0};
    int high = target, low = minimum;
    for (int i = target;; i = low + (high - low + 1) / 2) {
        style.font_size = px(p, i) * IM_ONE;
        if (!im_text_layout_build(&layout, p->alloc, text, bytes, &style)) {
            a->failed = true;
            return;
        }
        if (layout.width <= space * IM_ONE && layout.height <= box.h * IM_ONE) {
            if (i == high) break;
            low = i;
        } else {
            if (i == low) break;
            high = i - 1;
        }
        im_text_layout_destroy(&layout);
    }
    im_surface viewport = p->surface;
    box.x += inset;
    int left = box.x * IM_ONE;
    bool clipped = box.x >= 0 && box.x + space <= viewport.width;
    if (clipped && viewport.layers) {
        if (!im_layer_push_clip_irect(viewport.layers, box.x, 0, box.x + space, viewport.height)) {
            im_text_layout_destroy(&layout);
            a->failed = true;
            return;
        }
    } else if (clipped) {
        viewport.pixels += box.x;
        viewport.width = space;
        left = 0;
    }
    int spare = space * IM_ONE - layout.width;
    im_fixed extent = spare < 0 ? -spare : 0;
    a->overflow = extent > a->expression_overflow ? extent : a->expression_overflow;
    if (a->show_leading || a->scroll > a->overflow) a->scroll = a->overflow;
    a->show_leading = false;
    int x = left + spare;
    if (extent) {
        im_fixed offset = a->scroll > extent ? extent : a->scroll;
        x += offset;
        int track = space * IM_ONE;
        int thumb = (int)((int64_t)track * track / layout.width);
        int start = (int)((int64_t)(extent - offset) * (track - thumb) / extent);
        int rail_y = (box.y + box.h) * IM_ONE;
        im_rect rail = {box.x * IM_ONE, rail_y - px(p, 2) * IM_ONE, box.x * IM_ONE + track, rail_y};
        im_fill_argb(&p->surface, rail, corners(0), p->colors.rule);
        rail.left += start;
        rail.right = rail.left + thumb;
        im_fill_argb(&p->surface, rail, corners(0), p->colors.accent);
    }
    RowItem *item = &a->body[a->body_count++];
    *item = (RowItem){.name = text, .text = text, .control = RESULT,
                      .x = (box.x - inset) * IM_ONE, .y = box.y * IM_ONE, .width = box.w * IM_ONE,
                      .height = box.h * IM_ONE, .size = style.font_size / IM_ONE, .weight = 600,
                      .radius = 4, .ink = color};
    int y = box.y * IM_ONE + (box.h * IM_ONE - layout.height) / 2;
    if (layout.line_count) {
        int baseline = layout.lines[0].baseline;
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (layout.height - baseline + IM_ONE / 2) / IM_ONE;
        int line = box.y + (box.h + ascent - descent) / 2;
        y = line * IM_ONE - baseline;
    }
    if (!im_text_layout_draw(&viewport, p->alloc, &layout, &style, x, y)) a->failed = true;
    if (clipped && viewport.layers) im_layer_pop_clip(viewport.layers);
    im_text_layout_destroy(&layout);
}

static void paint_pending_line(Paint *p, PadRect box, const char *text, uint32_t color) {
    Calculator *a = p->app;
    if (!text || !*text) return;
    im_text_style style = calculator_style(a, 400, true);
    style.color = color;
    size_t bytes = txt_len(text);
    int inset = px(p, 9);
    int space = box.w - 2 * inset;
    if (space <= 0) return;
    uint32_t ts = a->row.text_scale ? a->row.text_scale : 100;
    int box_h_dip = (box.h * 96) / p->dpi;
    int max_dip = box_h_dip * 5 / 6;
    if (max_dip < 11) max_dip = 11;
    int target = ts <= 100 ? 15 : (int)((im_scale_text_size(15 * IM_ONE, ts) + IM_ONE / 2) / IM_ONE);
    if (target > max_dip) target = max_dip;
    if (target < 11) target = 11;
    int minimum = 11;
    im_text_layout layout = {0};
    int high = target, low = minimum;
    for (int i = target;; i = low + (high - low + 1) / 2) {
        style.font_size = px(p, i) * IM_ONE;
        if (!im_text_layout_build(&layout, p->alloc, text, bytes, &style)) {
            a->failed = true;
            return;
        }
        if (layout.width <= space * IM_ONE && layout.height <= box.h * IM_ONE) {
            if (i == high) break;
            low = i;
        } else {
            if (i == low) break;
            high = i - 1;
        }
        im_text_layout_destroy(&layout);
    }
    im_surface viewport = p->surface;
    box.x += inset;
    int left = box.x * IM_ONE;
    bool clipped = box.x >= 0 && box.x + space <= viewport.width;
    if (clipped && viewport.layers) {
        if (!im_layer_push_clip_irect(viewport.layers, box.x, 0, box.x + space, viewport.height)) {
            im_text_layout_destroy(&layout);
            a->failed = true;
            return;
        }
    } else if (clipped) {
        viewport.pixels += box.x;
        viewport.width = space;
        left = 0;
    }
    int spare = space * IM_ONE - layout.width;
    int x = left + spare;
    RowItem *item = &a->body[a->body_count++];
    *item = (RowItem){.name = text, .text = text, .control = NO_CONTROL,
                      .x = (box.x - inset) * IM_ONE, .y = box.y * IM_ONE, .width = box.w * IM_ONE,
                      .height = box.h * IM_ONE, .size = style.font_size / IM_ONE, .weight = 400,
                      .radius = 0, .ink = color};
    int y = box.y * IM_ONE + (box.h * IM_ONE - layout.height) / 2;
    if (layout.line_count) {
        int baseline = layout.lines[0].baseline;
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (layout.height - baseline + IM_ONE / 2) / IM_ONE;
        int line = box.y + (box.h + ascent - descent) / 2;
        y = line * IM_ONE - baseline;
    }
    if (!im_text_layout_draw(&viewport, p->alloc, &layout, &style, x, y)) a->failed = true;
    if (clipped && viewport.layers) im_layer_pop_clip(viewport.layers);
    im_text_layout_destroy(&layout);
}

static bool asked(const Paint *p, Area b) {
    return b.left < p->area.right && b.right > p->area.left && b.top < p->area.bottom && b.bottom > p->area.top;
}

static void first_row(Paint *p) {
    Calculator *a = p->app;
    for (int i = 0; i < a->row.count; ++i) {
        RowItem *item = &a->row.items[i];
        int owner = item->control != NO_CONTROL ? item->control
                    : (i > 0 && a->row.items[i - 1].control != NO_CONTROL) ? a->row.items[i - 1].control
                    : NO_CONTROL;
        bool disabled = owner != NO_CONTROL && !calculator_enabled(a, owner);
        item->ink = disabled ? p->colors.disabled
                    : item->text && item->control == PAGE_ACTION ? p->colors.accent
                    : (a->pane.open && (item->control == HISTORY || (i > 0 && a->row.items[i - 1].control == HISTORY)))
                          ? p->colors.accent
                          : p->colors.ink;
        PadRect r = row_bounds(item, p->dpi);
        int ring = px(p, 3) + 1;
        if (!asked(p, (Area){r.x - ring, r.y - ring, r.x + r.w + ring, r.y + r.h + ring})) continue;
        if (item->control != NO_CONTROL) {
            im_button_state state = disabled                    ? IM_DISABLED
                                    : a->down == item->control  ? IM_PRESSED
                                    : a->hover == item->control ? IM_HOVER
                                                                : IM_REST;
            im_draw_button(&p->surface, bounds(r), IM_BUTTON_SUBTLE, state);
            if (!disabled && a->focus == item->control && !(a->result_menu && a->result_menu->menu.depth)) {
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

static RowItem *key_item(Paint *p, int index, const PadKey *k, int size, int weight, uint32_t color,
                         const char *name_override, bool is_backspace) {
    Calculator *a = p->app;
    PadBox b;
    int extra = px(p, a->row.extra);
    int height = a->page == SMALL_PAGE ? px(p, pages[SMALL_PAGE].height) : a->height - extra;
    if (!pad_box(active_pad(a), index, calculator_main_width_px(a), height, p->dpi, &b)) return NULL;
    bool sci = a->page == SCIENTIFIC_PAGE;
    const char *text = sci ? (txt_eq(k->label, ".") ? a->format.decimal_sep : k->label)
                       : k->action == STD_KEY_POINT ? a->format.decimal_sep
                       : k->action <= STD_KEY_9     ? a->format.digits[k->action]
                                                    : k->label;
    const char *name = name_override ? name_override
                       : k->action == STD_KEY_C ? "Clear"
                       : k->action == STD_KEY_NEGATE ? "Change sign"
                       : is_backspace ? "Backspace" : text;
    RowItem *key = &a->body[a->body_count++];
    *key = (RowItem){.name = name, .text = is_backspace ? NULL : text,
                     .control = index, .radius = grid_key(a, index) ? 6 : 4, .size = size, .weight = weight,
                     .x = pad_coord(b.x), .y = pad_coord(b.y) + extra * IM_ONE,
                     .width = pad_coord(b.w), .height = pad_coord(b.h), .ink = color};
    return key;
}

static void backspace(Paint *p, const RowItem *key, bool drawn) {
    Calculator *a = p->app;
    uint32_t color = key->ink;
    RowItem *glyph = &a->body[a->body_count++];
    im_fixed side = (im_fixed)((int64_t)20 * IM_ONE * p->dpi / 96);
    *glyph = (RowItem){.name = "symbol", .control = NO_CONTROL, .icon = IM_ICON_CALCULATOR_BACKSPACE,
                       .x = key->x + (key->width - side) / 2, .y = key->y + (key->height - side) / 2,
                       .width = side, .height = side, .ink = color};
    if (!drawn) return;
    PadRect icon = row_bounds(glyph, 96);
    im_surface pixels = p->surface;
    pixels.scale = IM_ONE;
    if (!im_icon_draw_grid(&pixels, a->key_alloc, glyph->icon, IM_ICON_REGULAR, IM_ICON_GRID_20, bounds(icon), color,
                           p->colors.accent, false))
        a->key_failed = true;
}

static void control(Paint *p, int i) {
    Calculator *a = p->app;
    PadRect r;
    if (!calculator_bounds(a, i, &r)) return;
    bool enabled = calculator_enabled(a, i);
    bool pressed = enabled && i == a->down;
    bool contrast = p->surface.palette.theme == IM_CONTRAST;
    Colors c = p->colors;
    bool sci = a->page == SCIENTIFIC_PAGE;
    const PadKey *k = pad_key(active_pad(a), i);
    bool grid = k && grid_key(a, i);
    bool shrink = pressed && grid && !contrast;
    bool equals = false, number = false, op = false, bs = false;
    const char *name_override = NULL;
    if (k && sci) {
        scientific_key_info(k, &number, &op, &equals, &bs, &name_override);
        equals = equals && enabled;
    } else if (k) {
        equals = enabled && k->action == STD_KEY_EQUALS;
        number = k->action <= STD_KEY_NEGATE;
        op = k->action >= STD_KEY_ADD && k->action <= STD_KEY_DIVIDE;
        bs = k->action == STD_KEY_BACKSPACE;
    }
    uint32_t fill = a->hover == i && enabled ? c.grid_hot : number ? c.num : c.sub;
    im_rect rect = bounds(r);
    bool drawn = asked(p, calculator_extent(a, i));
    RowItem *item = NULL;
    int size = !grid ? 12 : number ? 21 : equals ? 25 : op ? 23 : 16;
    if (k) {
        bool selected = contrast ? enabled && (a->hover == i || pressed) : equals;
        uint32_t color = !enabled          ? c.disabled
                         : selected        ? c.action_text
                         : op && !contrast ? c.accent
                                           : c.button_text;
        item = key_item(p, i, k, size, number || equals || !grid ? 600 : 400, color, name_override, bs);
        if (!item) {
            a->failed = true;
            return;
        }
        if (equals) {
            item->fill = c.action[0].argb;
            item->gradient_end = c.action[1].argb;
        } else if (grid)
            item->fill = fill;
        /* The keys are described whole, also where only a part is drawn. */
        if (!drawn) {
            if (bs) backspace(p, item, false);
            return;
        }
    }
    im_transform transform;
    if (shrink) {
        im_fixed factor = 97 * IM_ONE / 100;
        transform = im_transform_scale_at(factor, factor, rect.left + (rect.right - rect.left) / 2,
                                          rect.top + (rect.bottom - rect.top) / 2);
        p->surface.transform = &transform;
    }
    im_radii radius = corners(px(p, grid ? 6 : 4));
    if (contrast && i != RESULT) {
        im_draw_button(&p->surface, rect, IM_BUTTON,
                       !enabled        ? IM_DISABLED
                       : pressed       ? IM_PRESSED
                       : a->hover == i ? IM_HOVER
                                       : IM_REST);
    } else if (grid) {
        PadRect shadow = r;
        shadow.y += px(p, 1);
        im_stroke_edges_argb(&p->surface, bounds(shadow), radius, 0, 0, 0, IM_ONE, c.shadow);
        if (equals) {
            im_linear_gradient gradient = {.end_y = IM_ONE, .stops = c.action, .stop_count = 2};
            im_gradient_fill_rect_linear(&p->surface, rect, radius, &gradient);
        } else
            im_fill_argb(&p->surface, rect, radius, fill);
        if (a->light) {
            im_fixed edge = p->surface.scale;
            im_rect outer = {rect.left - edge, rect.top - edge, rect.right + edge, rect.bottom + edge};
            im_stroke_argb(&p->surface, outer, corners(px(p, 7)), edge, c.outline);
        } else
            im_stroke_edges_argb(&p->surface, rect, radius, 0, IM_ONE, 0, 0, c.rule);
    }
    if (!sci && op && a->calc.after_op && (int)a->calc.pending == k->action - STD_KEY_ADD + STD_OP_ADD)
        im_stroke_argb(&p->surface, rect, radius, p->surface.scale * 3 / 2, c.accent);
    if (!contrast && enabled && a->hover == i && !grid)
        im_fill_argb(&p->surface, rect, radius,
                     im_brush_over(&p->surface.palette, IM_BRUSH_SubtleFillColorSecondary, 0, 0, IM_ONE));
    if (i == RESULT) {
        if (sci && !a->sci.finished && !a->sci.error) {
            scientific_paint_expression(a, &p->surface, &c, p->alloc, p->dpi, r, contrast);
        } else {
            bool sci_err = sci && !a->sci.finished && a->sci.error;
            uint32_t ink = (!enabled || sci_err) && !contrast
                               ? im_brush_over(&p->surface.palette, IM_BRUSH_SystemFillColorCritical, 0, 0, IM_ONE)
                               : c.ink;
            PadRect rr = r;
            if (sci_err) {
                rr.y += px(p, 14);
                rr.h = rr.h > px(p, 14) ? rr.h - px(p, 14) : rr.h;
                scientific_paint_error_hint(p, rr, a->shown, ink);
            } else {
                label(p, rr, a->shown, 600, !enabled ? 26 : a->page == SMALL_PAGE ? 32 : 43, ink, READOUT, true);
            }
        }
    } else if (k) {
        if (bs)
            backspace(p, item, true);
        else
            label(p, r, item->text, item->weight, size, item->ink, KEY_LABEL, false);
    }
    if (shrink) {
        im_fill_argb(&p->surface, rect, radius, c.pressed);
        p->surface.transform = NULL;
    }
    if (i == a->focus && !(a->result_menu && a->result_menu->menu.depth)) {
        if (i == RESULT || grid) {
            im_fixed offset = px(p, 3) * IM_ONE;
            rect = (im_rect){rect.left - offset, rect.top - offset, rect.right + offset, rect.bottom + offset};
            radius = corners(px(p, i == RESULT ? 7 : 9));
        }
        uint32_t ring = bs && !contrast ? c.ink : c.focus;
        if (i == RESULT && !contrast) ring = c.ink;
        im_stroke_argb(&p->surface, rect, radius, px(p, 2) * IM_ONE, ring);
    }
}

/* Draw one part of the window over the kept background. */
static void part(im_window *window, Paint *p, const im_appearance *appearance, Area area) {
    Calculator *a = p->app;
    const Colors *c = &p->colors;
    im_layer_ctx layer;
    p->area = area;
    if (!calculator_surface(&p->surface, &layer, p->alloc, c, &a->background, area, window->backdrop_active,
                            appearance->transparency_enabled, window->active)) {
        a->failed = true;
        return;
    }
    if (area.top < px(p, 32 + a->row.extra) || (window->state && !a->caption_ready)) {
        if (!calculator_caption(window, &p->surface, appearance->accent_title_bars)) {
            if (!a->caption_retry && window->state) {
                a->caption_retry = true;
                if (!im_window_invalidate(window, 0, 0, a->width, a->height)) a->failed = true;
            } else a->failed = true;
        } else a->caption_retry = false;
    }
    first_row(p);
    if (expr_page(a)) {
        PadRect result;
        if (!calculator_bounds(a, RESULT, &result)) return;
        bool readouts = asked(p, calculator_extent(a, RESULT));
        a->body_count = readouts ? 0 : a->readouts;
        if (readouts) {
            const char *clip_ind = clipboard_pending_indicator(a);
            bool is_pending = !a->notice && clip_ind != NULL;
            if (!is_pending) a->expression_overflow = 0;
            if (a->notice && a->notice_kind == COPY_FAILED &&
                txt_eq(a->notice, "Clipboard cleared; copy failed. Try again."))
                a->clip_loss_unpainted = false;
            int top = px(p, standard_top(a));
            uint32_t message = c->dim;
            bool crit = a->notice && a->notice_kind == COPY_FAILED;
            if (crit && p->surface.palette.theme != IM_CONTRAST)
                message = im_brush_over(&p->surface.palette, IM_BRUSH_SystemFillColorCritical, 0, 0, IM_ONE);
            int main_w = calculator_main_width_px(a);
            PadRect expr_rect = {px(p, 9), top, main_w - 2 * px(p, 9), result.y - top};
            if (is_pending) {
                paint_pending_line(p, expr_rect, clip_ind, message);
            } else if (!a->notice && a->page == SCIENTIFIC_PAGE && !a->sci.finished && a->sci.error && a->sci.length) {
                PadRect sci_expr_rect = {px(p, 9), top, main_w - 2 * px(p, 9), result.y - top + px(p, 14)};
                scientific_paint_error_expr(a, &p->surface, c, p->alloc, p->dpi, sci_expr_rect,
                                            p->surface.palette.theme == IM_CONTRAST);
            } else if (!a->notice && a->page == SCIENTIFIC_PAGE && !a->sci.finished && !a->sci.error &&
                       a->expression[0]) {
                scientific_paint_preview(p, expr_rect, message);
            } else
                label(p, expr_rect, a->notice ? a->notice : a->expression, 400, 15, message, READOUT, false);
            control(p, RESULT);
            a->readouts = a->body_count;
        }
        int last = calculator_last_key(a);
        for (int i = 0; i <= last; i++)
            control(p, i);
    } else if (a->page == PROGRAMMER_PAGE) {
        programmer_paint(window, &p->surface, c, p->alloc, p->dpi);
    }
    if (a->pane.open) {
        im_fixed top_dip = a->pane.bounds.top - (a->pane.docked ? 0 : 24 * IM_ONE);
        Area pb = {
            (int)(((int64_t)a->pane.bounds.left * p->dpi) / (96 * IM_ONE)),
            (int)(((int64_t)top_dip * p->dpi) / (96 * IM_ONE)),
            (int)(((int64_t)a->pane.bounds.right * p->dpi + 96 * IM_ONE - 1) / (96 * IM_ONE)),
            (int)(((int64_t)a->pane.bounds.bottom * p->dpi + 96 * IM_ONE - 1) / (96 * IM_ONE))
        };
        if (asked(p, pb))
            side_pane_paint(window, &p->surface, c, p->alloc, p->dpi, appearance->transparency_enabled);
    }
    if (a->result_menu && a->result_menu->menu.depth)
        im_popup_manager_paint(&a->result_menu->manager, &p->surface, a->result_menu->menu.work,
                               im_host_now_ms(&a->host));
    if (a->prog_ui.menu && a->prog_ui.menu->menu.depth)
        im_popup_manager_paint(&a->prog_ui.menu->manager, &p->surface, a->prog_ui.menu->menu.work,
                               im_host_now_ms(&a->host));
    if (a->page == SCIENTIFIC_PAGE && a->sci_tip.tip.is_open &&
        !(a->result_menu && a->result_menu->menu.depth) &&
        !(a->prog_ui.menu && a->prog_ui.menu->menu.depth)) {
        if (p->surface.palette.theme == IM_CONTRAST) {
            im_tooltip_paint(&a->sci_tip.tip, &p->surface, im_host_now_ms(&a->host));
        } else {
            /* WORKAROUND: SDK im_tooltip_paint exposes no background brush override for Calculator's #2b323c/#f9fbfd flyout fill. */
            im_rect tr = a->sci_tip.tip.placed_rect;
            int64_t dpi_f = p->surface.scale > 0 ? p->surface.scale : IM_ONE;
            im_rect pr = {
                (im_fixed)(((int64_t)tr.left * dpi_f) >> 16),
                (im_fixed)(((int64_t)tr.top * dpi_f) >> 16),
                (im_fixed)(((int64_t)tr.right * dpi_f) >> 16),
                (im_fixed)(((int64_t)tr.bottom * dpi_f) >> 16)
            };
            im_radii rr = corners(px(p, 4));
            im_fill_argb(&p->surface, pr, rr, p->colors.flyout_opaque);
            im_stroke_argb(&p->surface, pr, rr, px(p, 1) * IM_ONE,
                           p->colors.frame ? p->colors.frame : p->colors.rule);
            size_t tlen = txt_len(a->sci_tip.text);
            if (tlen > 0) {
                im_fixed pl = 9 * IM_ONE, pt = 6 * IM_ONE, pr_pad = 9 * IM_ONE;
                im_fixed scale_f = (im_fixed)((int64_t)(a->row.text_scale ? a->row.text_scale : 100u) * IM_ONE / 100);
                im_fixed font_dip = (im_fixed)(((int64_t)(12 * IM_ONE) * scale_f) >> 16);
                if (font_dip < IM_ONE) font_dip = IM_ONE;
                im_fixed font_px = (im_fixed)(((int64_t)font_dip * dpi_f) >> 16);
                im_fixed line_h_px = (im_fixed)(((int64_t)(((int64_t)(16 * IM_ONE) * scale_f) >> 16) * dpi_f) >> 16);
                im_fixed inner_left = pr.left + (im_fixed)(((int64_t)pl * dpi_f) >> 16);
                im_fixed inner_right = pr.right - (im_fixed)(((int64_t)pr_pad * dpi_f) >> 16);
                im_fixed inner_top = pr.top + (im_fixed)(((int64_t)pt * dpi_f) >> 16);
                im_fixed inner_w = inner_right - inner_left;
                if (inner_w > 0) {
                    im_font_metrics fm = im_font_get_metrics(&a->regular);
                    im_fixed base_y = inner_top + im_font_scale_units(&a->regular, fm.ascent, font_px);
                    size_t pos = 0;
                    while (pos < tlen && base_y <= pr.bottom) {
                        size_t line_start = pos, line_end = pos;
                        im_fixed line_w_px = 0;
                        while (pos < tlen) {
                            size_t prev_pos = pos;
                            uint32_t cp = 0;
                            unsigned char c = (unsigned char)a->sci_tip.text[pos];
                            if (c < 0x80u) { cp = c; pos++; }
                            else if (im_utf8_decode(a->sci_tip.text + pos, tlen - pos, &cp)) {
                                pos++;
                                while (pos < tlen && ((unsigned char)a->sci_tip.text[pos] & 0xC0u) == 0x80u) pos++;
                            } else { cp = 0xFFFDu; pos++; }
                            if (cp == '\n') { line_end = prev_pos; break; }
                            if (cp == '\r') { line_end = pos; continue; }
                            uint16_t gid = im_font_glyph_index(&a->regular, cp);
                            im_glyph_metrics gm = {0};
                            im_fixed adv_dip = im_font_glyph_metrics(&a->regular, gid, &gm)
                                                   ? im_font_scale_units(&a->regular, gm.advance_width, font_dip)
                                                   : (im_fixed)(((int64_t)font_dip * 7) / 12);
                            im_fixed adv_px = (im_fixed)(((int64_t)adv_dip * dpi_f) >> 16);
                            if (line_w_px > 0 && (int64_t)line_w_px + (int64_t)adv_px > (int64_t)inner_w) {
                                pos = prev_pos;
                                line_end = prev_pos;
                                break;
                            }
                            line_w_px += adv_px;
                            line_end = pos;
                        }
                        im_fixed cur_x = inner_left;
                        size_t dp = line_start;
                        while (dp < line_end) {
                            uint32_t cp = 0;
                            unsigned char c = (unsigned char)a->sci_tip.text[dp];
                            if (c < 0x80u) { cp = c; dp++; }
                            else if (im_utf8_decode(a->sci_tip.text + dp, line_end - dp, &cp)) {
                                dp++;
                                while (dp < line_end && ((unsigned char)a->sci_tip.text[dp] & 0xC0u) == 0x80u) dp++;
                            } else { cp = 0xFFFDu; dp++; }
                            if (cp == '\r' || cp == '\n') continue;
                            uint16_t gid = im_font_glyph_index(&a->regular, cp);
                            im_glyph_metrics gm = {0};
                            im_fixed adv_dip = im_font_glyph_metrics(&a->regular, gid, &gm)
                                                   ? im_font_scale_units(&a->regular, gm.advance_width, font_dip)
                                                   : (im_fixed)(((int64_t)font_dip * 7) / 12);
                            im_fixed adv_px = (im_fixed)(((int64_t)adv_dip * dpi_f) >> 16);
                            (void)im_font_draw_glyph(&p->surface, p->alloc, &a->regular, gid, cur_x, base_y,
                                                     font_px, p->colors.ink);
                            cur_x += adv_px;
                        }
                        base_y += line_h_px;
                    }
                }
            }
        }
    }
    calculator_present(&p->surface, area, window->backdrop_active);
}

/* Several inputs before one picture ask for the same place more than once. A part inside another needs no drawing. */
static bool covered(const im_canvas *canvas, int i) {
    const im_dirty_rect *in = &canvas->dirty_rects[i];
    for (int j = 0; j < canvas->dirty_count; j++) {
        const im_dirty_rect *d = &canvas->dirty_rects[j];
        bool within = d->left <= in->left && d->top <= in->top && d->right >= in->right && d->bottom >= in->bottom;
        bool equal = d->left == in->left && d->top == in->top && d->right == in->right && d->bottom == in->bottom;
        if (j != i && within && (!equal || j < i)) return true;
    }
    return false;
}

void calculator_paint(im_window *window, im_canvas *canvas) {
    Calculator *a = window->user;
    int dpi = (int)(canvas->scale * 96 + 0.5f);
    if (dpi <= 0 || dpi > 960 || canvas->width > 32767 || canvas->height > 32767) {
        a->failed = true;
        return;
    }
    if (a->width != canvas->width || a->height != canvas->height || dpi != a->dpi) {
        result_menu_cancel(a);
        programmer_menu_cancel(a);
    }
    im_appearance appearance;
    if (im_host_appearance(&a->host, &appearance) != IM_HOST_OK) im_appearance_defaults(&appearance);
    int prev_dpi = a->dpi;
    a->width = canvas->width;
    a->height = canvas->height;
    a->dpi = dpi;
    if (a->row.text_scale != appearance.text_scale_percent || a->row.category != a->category || prev_dpi != dpi) {
        FirstRow row;
        if (!calculator_row(a, a->page, calculator_main_width_dip(a), appearance.text_scale_percent, &row)) {
            a->failed = true;
            return;
        }
        a->row = row;
    }
    side_pane_sync_layout(window);
    int main_width = calculator_main_width_dip(a);
    if (a->row.width != main_width) {
        FirstRow row;
        if (!calculator_row(a, a->page, main_width, appearance.text_scale_percent, &row)) {
            a->failed = true;
            return;
        }
        a->row = row;
    }
    const PageSpec *spec = &pages[a->page];
    int min_height = spec->height + a->row.extra + (a->page == PROGRAMMER_PAGE ? programmer_extra_height(a) : 0);
    if (window->state && (window->min_width != a->row.min_width || window->min_height != min_height) &&
        !a->set_minimum(window, a->row.min_width, min_height)) {
        a->failed = true;
        return;
    }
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
                           .glyphs = a->glyphs_ready ? &a->glyphs : NULL,
                           .scale = (im_fixed)((int64_t)dpi * IM_ONE / 96)}};
    bool retry = !a->key_failed;
    a->key_failed = false;
    a->frame_colors = c;
    Area all = {0, 0, a->width, a->height};
    if (canvas->full_redraw || !canvas->dirty_rects) {
        part(window, &p, &appearance, all);
    } else {
        for (int i = 0; i < canvas->dirty_count; i++) {
            const im_dirty_rect *d = &canvas->dirty_rects[i];
            Area area = {d->left > 0 ? d->left : 0, d->top > 0 ? d->top : 0,
                         d->right < all.right ? d->right : all.right, d->bottom < all.bottom ? d->bottom : all.bottom};
            if (area.left >= area.right || area.top >= area.bottom || covered(canvas, i)) continue;
            part(window, &p, &appearance, area);
            /* A translucent part may not lie in an opaque window, nor the other way round. */
            if (a->background.mixed && window->state) im_window_invalidate(window, 0, 0, a->width, a->height);
        }
    }
    if (a->key_failed && retry && window->state) im_window_invalidate(window, 0, 0, a->width, a->height);
}
