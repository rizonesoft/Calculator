#include "../engine/text.h"
#include "standard.h"
#include "ui/text.h"

void scientific_key_info(const PadKey *k, bool *is_number, bool *is_op, bool *is_equals, bool *is_backspace,
                         const char **name_out) {
    bool num = false, op = false, eq = false, bs = false;
    const char *name = k ? k->label : "";
    if (k && k->action == SCI_EQUAL) {
        eq = true;
    } else if (k && k->action == SCI_ERASE) {
        bs = true;
        name = "Backspace";
    } else if (k && k->action == SCI_CLEAR) {
        name = "Clear";
    } else if (k && k->action == SCI_TEXT && k->token) {
        const char *l = k->label;
        if (txt_len(l) == 1 && ((l[0] >= '0' && l[0] <= '9') || l[0] == '.')) num = true;
        else if (txt_eq(l, "±")) {
            num = true;
            name = "Change sign";
        } else if (txt_eq(l, "+") || txt_eq(l, "−") || txt_eq(l, "×") || txt_eq(l, "÷")) op = true;
    }
    if (is_number) *is_number = num;
    if (is_op) *is_op = op;
    if (is_equals) *is_equals = eq;
    if (is_backspace) *is_backspace = bs;
    if (name_out) *name_out = name;
}

bool scientific_enabled(const Calculator *a, int control) {
    if (control == RESULT) return !a->sci.finished || !a->sci.error;
    if (control >= 0 && control < 5)
        return control < 2 ? memory_enabled(a->sci.memory, (MemoryKey)control) : !a->sci.error;
    return control >= 5 && control < pad_count(PAD_SCI);
}

bool scientific_repeats(const Calculator *a, int control) {
    const PadKey *k = pad_key(PAD_SCI, control);
    if (!k || a->page != SCIENTIFIC_PAGE) return false;
    if (k->action == SCI_ERASE) return true;
    return k->action == SCI_TEXT && k->label && txt_len(k->label) == 1 && k->label[0] >= '0' &&
           k->label[0] <= '9';
}

static int sci_px(const Calculator *a, int value) {
    return (int)((value * (int64_t)a->dpi + 48) / 96);
}

static bool sci_fit_layout(Calculator *a, const char *text, int space_px, im_text_style *style_out,
                           im_text_layout *layout_out) {
    *style_out = calculator_style(a, 600, true);
    static const im_opentype_feature tabular = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    style_out->features = &tabular;
    style_out->feature_count = 1;
    if (a->sci.finished && !a->sci.error)
        style_out->letter_spacing = -(im_fixed)((int64_t)a->dpi * IM_ONE / 96);
    else if (!a->sci.finished)
        style_out->letter_spacing = (im_fixed)((int64_t)a->dpi * IM_ONE / 96);
    int fit_space = space_px < 1 ? 1 : space_px;
    size_t bytes = txt_len(text);
    int high = 43, low = 15;
    for (int i = 43;; i = low + (high - low + 1) / 2) {
        style_out->font_size = sci_px(a, i) * IM_ONE;
        if (!im_text_layout_build(layout_out, im_host_allocator(&a->host), text, bytes, style_out)) return false;
        if (layout_out->width <= fit_space * IM_ONE) {
            if (i == high) break;
            low = i;
        } else {
            if (i == 15) break;
            high = i - 1;
        }
        im_text_layout_destroy(layout_out);
    }
    return true;
}

static im_fixed prefix_width(Calculator *a, const char *text, size_t len, const im_text_style *style) {
    if (!len) return 0;
    im_text_layout l;
    if (!im_text_layout_build(&l, im_host_allocator(&a->host), text, len, style)) return 0;
    im_fixed w = l.width;
    im_text_layout_destroy(&l);
    return w;
}

static size_t prev_utf8(const char *s, size_t pos) {
    if (!pos) return 0;
    pos--;
    while (pos > 0 && ((unsigned char)s[pos] & 0xC0) == 0x80) pos--;
    return pos;
}

static size_t next_utf8(const char *s, size_t len, size_t pos) {
    if (pos >= len) return len;
    pos++;
    while (pos < len && ((unsigned char)s[pos] & 0xC0) == 0x80) pos++;
    return pos;
}

static bool glyph_for_cp(const im_text_style *style, uint32_t cp, const im_font **font_out,
                         im_glyph_metrics *gm_out) {
    if (style->font) {
        uint16_t gid = im_font_glyph_index(style->font, cp);
        if (gid && im_font_glyph_metrics(style->font, gid, gm_out)) {
            *font_out = style->font;
            return true;
        }
    }
    if (style->fallback) {
        for (uint32_t i = 0; i < style->fallback->count; i++) {
            const im_font *f = style->fallback->entries[i].font;
            if (!f) continue;
            uint16_t gid = im_font_glyph_index(f, cp);
            if (gid && im_font_glyph_metrics(f, gid, gm_out)) {
                *font_out = f;
                return true;
            }
        }
    }
    return false;
}

static void caret_gap_info(const im_text_style *style, const char *text, size_t len, size_t caret,
                           im_fixed bar, int dpi, im_fixed *extra_out, im_fixed *opt_out) {
    if (!caret || caret >= len) {
        *extra_out = 0;
        *opt_out = 0;
        return;
    }
    size_t prev = prev_utf8(text, caret);
    uint32_t prev_cp = 0, next_cp = 0;
    if (!im_utf8_decode(text + prev, caret - prev, &prev_cp) ||
        !im_utf8_decode(text + caret, len - caret, &next_cp)) {
        *extra_out = 0;
        *opt_out = 0;
        return;
    }
    const im_font *pf = NULL, *nf = NULL;
    im_glyph_metrics pgm = {0}, ngm = {0};
    if (!glyph_for_cp(style, prev_cp, &pf, &pgm) || !glyph_for_cp(style, next_cp, &nf, &ngm)) {
        *extra_out = 0;
        *opt_out = 0;
        return;
    }
    im_fixed prev_rsb = im_font_scale_units(pf, (int32_t)pgm.advance_width - pgm.x_max, style->font_size);
    im_fixed next_lsb = im_font_scale_units(nf, ngm.x_min, style->font_size);
    im_fixed natural_gap = prev_rsb + style->letter_spacing + next_lsb;
    im_fixed min_gap = bar + (im_fixed)(((int64_t)5 * dpi * IM_ONE + 48) / 96);
    im_fixed extra = natural_gap < min_gap ? (((min_gap - natural_gap + IM_ONE - 1) / IM_ONE) * IM_ONE) : 0;
    *extra_out = extra;
    *opt_out = (next_lsb - prev_rsb + style->letter_spacing + extra) / 2;
}

void scientific_fit_scroll(Calculator *a) {
    if (a->page != SCIENTIFIC_PAGE || a->sci.finished || !a->sci.length) {
        if (a->page == SCIENTIFIC_PAGE && a->sci.finished) a->scroll = 0;
        return;
    }
    PadRect r;
    if (!calculator_bounds(a, RESULT, &r)) return;
    int inset = sci_px(a, 7);
    int space = r.w - 2 * inset;
    if (space <= 0) return;
    im_text_style style;
    im_text_layout full;
    if (!sci_fit_layout(a, a->sci.text, space, &style, &full)) return;
    im_fixed extra = 0, opt = 0;
    caret_gap_info(&style, a->sci.text, a->sci.length, a->sci.caret, sci_px(a, 2) * IM_ONE, a->dpi, &extra, &opt);
    im_fixed total_w = full.width + extra;
    im_text_layout_destroy(&full);
    im_fixed spare = space * IM_ONE - total_w;
    if (spare >= 0) {
        a->overflow = 0;
        a->scroll = 0;
        return;
    }
    im_fixed extent = -spare;
    a->overflow = extent;
    im_fixed caret_w = prefix_width(a, a->sci.text, a->sci.caret, &style);
    im_fixed pad = sci_px(a, 6) * IM_ONE;
    im_fixed left_x = spare + a->scroll + caret_w;
    if (left_x < pad) {
        a->scroll += pad - left_x;
    } else if (left_x > space * IM_ONE - pad) {
        a->scroll -= left_x - (space * IM_ONE - pad);
    }
    if (a->scroll < 0) a->scroll = 0;
    if (a->scroll > extent) a->scroll = extent;
}

void scientific_present(Calculator *a) {
    if (a->sci.finished) {
        txt_set(a->expression, sizeof a->expression, a->sci.text);
        txt_cat(a->expression, sizeof a->expression, " =");
        calculator_format_value(&a->format, &a->sci.ans, 0, a->shown, sizeof a->shown);
        a->scroll = 0;
        a->overflow = 0;
    } else {
        if (a->sci.error == CALC_SYNTAX)
            txt_set(a->expression, sizeof a->expression, "Invalid input");
        else if (a->sci.error)
            txt_set(a->expression, sizeof a->expression, calc_error_text(a->sci.error));
        else
            a->expression[0] = 0;
        if (a->sci.length)
            txt_set(a->shown, sizeof a->shown, a->sci.text);
        else
            txt_set(a->shown, sizeof a->shown, "0");
    }
    a->unfinished = false;
    a->revision++;
    scientific_fit_scroll(a);
}

void scientific_press(im_window *window, int control) {
    Calculator *a = window->user;
    const PadKey *k = pad_key(PAD_SCI, control);
    if (!k) return;
    const HistoryEntry *prev_hist = history_get(&a->history, 0);
    int prev_mem = a->sci.memory ? a->sci.memory->count : 0;
    uint64_t prev_mem_gen = a->sci.memory ? a->sci.memory->gen : 0;
    if (k->action == SCI_MEMORY) {
        int err = sci_memory(&a->sci, (MemoryKey)control, 0);
        if (err != CALC_OK) {
            if (err != CALC_INVALID) calculator_notify(window, calc_error_text(err));
            return;
        }
    } else {
        bool ok = pad_scientific(&a->sci, control);
        if (!ok) {
            if (k->action == SCI_EQUAL)
                calculator_notify(window, calc_error_text(CALC_MEMORY));
            return;
        }
    }
    if (history_get(&a->history, 0) != prev_hist ||
        (a->sci.memory && (a->sci.memory->count != prev_mem || a->sci.memory->gen != prev_mem_gen))) {
        calculator_bump_list(a);
        side_pane_on_list_mutation(window);
    }
    a->notice = NULL;
    scientific_present(a);
}

bool scientific_text(im_window *window, uint32_t cp, uint32_t mods) {
    Calculator *a = window->user;
    const HistoryEntry *prev_hist = history_get(&a->history, 0);
    uint64_t prev_mem_gen = a->sci.memory ? a->sci.memory->gen : 0;
    uint32_t pad_mods = (mods & IM_MOD_SHIFT ? PAD_SHIFT_MOD : 0) |
                        (mods & IM_MOD_CTRL ? PAD_CTRL_MOD : 0) |
                        (mods & IM_MOD_ALT ? PAD_ALT_MOD : 0);
    if (!pad_scientific_text(&a->sci, cp, pad_mods)) return false;
    if (history_get(&a->history, 0) != prev_hist ||
        (a->sci.memory && a->sci.memory->gen != prev_mem_gen)) {
        calculator_bump_list(a);
        side_pane_on_list_mutation(window);
    }
    a->focus = NO_CONTROL;
    a->notice = NULL;
    scientific_present(a);
    return true;
}

bool scientific_nav_key(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    if (e->kind != IM_KEY_DOWN || e->mods || a->sci.finished) return false;
    if (a->focus != RESULT && a->focus != NO_CONTROL) return false;
    if (e->key == 37) {
        sci_move_caret(&a->sci, -1);
        a->revision++;
        scientific_fit_scroll(a);
        return true;
    }
    if (e->key == 39) {
        sci_move_caret(&a->sci, 1);
        a->revision++;
        scientific_fit_scroll(a);
        return true;
    }
    if (e->key == 36) {
        sci_move_caret(&a->sci, -2);
        a->revision++;
        scientific_fit_scroll(a);
        return true;
    }
    if (e->key == 35) {
        sci_move_caret(&a->sci, 2);
        a->revision++;
        scientific_fit_scroll(a);
        return true;
    }
    return false;
}

bool scientific_key(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    if (e->kind != IM_KEY_DOWN) return false;
    uint32_t pad_mods = (e->mods & IM_MOD_SHIFT ? PAD_SHIFT_MOD : 0) |
                        (e->mods & IM_MOD_CTRL ? PAD_CTRL_MOD : 0) |
                        (e->mods & IM_MOD_ALT ? PAD_ALT_MOD : 0);
    int control = pad_input(PAD_SCI, false, (uint32_t)e->key, pad_mods);
    if (control < 0) return false;
    a->focus = NO_CONTROL;
    if (scientific_enabled(a, control)) scientific_press(window, control);
    return true;
}

bool scientific_click_result(im_window *window, int x_px) {
    Calculator *a = window->user;
    if (a->sci.finished) {
        calculator_clipboard(window, false);
        return true;
    }
    a->focus = RESULT;
    if (!a->sci.length) {
        sci_set_caret(&a->sci, 0);
        return true;
    }
    PadRect r;
    if (!calculator_bounds(a, RESULT, &r)) return false;
    int inset = sci_px(a, 7);
    int space = r.w - 2 * inset;
    im_text_style style;
    im_text_layout full;
    if (!sci_fit_layout(a, a->sci.text, space, &style, &full)) return false;
    im_fixed extra = 0, opt = 0;
    caret_gap_info(&style, a->sci.text, a->sci.length, a->sci.caret, sci_px(a, 2) * IM_ONE, a->dpi, &extra, &opt);
    im_fixed total_w = full.width + extra;
    im_fixed spare = space * IM_ONE - total_w;
    im_fixed offset = spare < 0 ? (a->scroll > -spare ? -spare : a->scroll) : 0;
    im_fixed base_x = (r.x + inset) * IM_ONE + spare + offset;
    if (spare >= 0) base_x -= style.letter_spacing;
    im_text_layout_destroy(&full);

    im_fixed target_w = (im_fixed)x_px * IM_ONE - base_x;
    size_t best = 0;
    im_fixed best_dist = target_w < 0 ? -target_w : target_w;
    size_t pos = 0;
    while (pos < a->sci.length) {
        do {
            pos++;
        } while (pos < a->sci.length && ((unsigned char)a->sci.text[pos] & 0xC0) == 0x80);
        im_fixed w = prefix_width(a, a->sci.text, pos, &style);
        if (pos > a->sci.caret) w += extra;
        im_fixed d = target_w > w ? target_w - w : w - target_w;
        if (d < best_dist) {
            best_dist = d;
            best = pos;
        }
    }
    sci_set_caret(&a->sci, best);
    a->revision++;
    scientific_fit_scroll(a);
    return true;
}

void scientific_paint_expression(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc,
                                 int dpi, PadRect r, bool contrast) {
    int inset = sci_px(a, 7);
    int space = r.w - 2 * inset;
    if (space <= 0) return;
    const char *text = a->sci.length ? a->sci.text : "0";
    im_text_style style;
    im_text_layout full;
    if (!sci_fit_layout(a, text, space, &style, &full)) {
        a->failed = true;
        return;
    }
    size_t caret = a->sci.length ? a->sci.caret : 1;
    im_fixed bar = sci_px(a, 2) * IM_ONE;
    im_fixed extra = 0, opt = 0;
    if (a->sci.length) caret_gap_info(&style, a->sci.text, a->sci.length, caret, bar, dpi, &extra, &opt);
    im_fixed total_w = full.width + extra;
    im_fixed spare = space * IM_ONE - total_w;
    im_fixed extent = spare < 0 ? -spare : 0;
    a->overflow = extent > a->expression_overflow ? extent : a->expression_overflow;
    if (a->scroll > a->overflow) a->scroll = a->overflow;
    im_fixed offset = extent ? (a->scroll > extent ? extent : a->scroll) : 0;

    RowItem *item = &a->body[a->body_count++];
    *item = (RowItem){.name = a->shown, .text = a->shown, .control = RESULT,
                      .x = r.x * IM_ONE, .y = r.y * IM_ONE, .width = r.w * IM_ONE,
                      .height = r.h * IM_ONE, .size = style.font_size / IM_ONE, .weight = 600,
                      .radius = 4, .ink = c->ink};

    im_surface viewport = *surface;
    int clip_x = r.x + inset;
    im_fixed min_x = clip_x * IM_ONE;
    im_fixed base_x = clip_x * IM_ONE + spare + offset;
    bool clipped = clip_x >= 0 && clip_x + space <= viewport.width;
    if (clipped && viewport.layers) {
        if (!im_layer_push_clip_irect(viewport.layers, clip_x, 0, clip_x + space, viewport.height)) {
            im_text_layout_destroy(&full);
            a->failed = true;
            return;
        }
    } else if (clipped) {
        viewport.pixels += clip_x;
        viewport.width = space;
        min_x = 0;
        base_x = spare + offset;
    }
    im_fixed max_x = min_x + space * IM_ONE;
    if (spare >= 0) base_x -= style.letter_spacing;

    im_fixed baseline = full.line_count ? full.lines[0].baseline : (full.height * 3) / 4;
    im_fixed text_y = r.y * IM_ONE + (r.h * IM_ONE - full.height) / 2;
    if (full.line_count) {
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (full.height - baseline + IM_ONE / 2) / IM_ONE;
        int line = r.y + (r.h + ascent - descent) / 2;
        text_y = line * IM_ONE - baseline;
    }
    im_fixed line_h = full.height;

    if (a->sci.has_error_pos && a->sci.length) {
        size_t err_start = a->sci.error_pos <= a->sci.length ? a->sci.error_pos : a->sci.length;
        size_t err_end = next_utf8(a->sci.text, a->sci.length, err_start);
        if (err_start < a->sci.length && a->sci.text[err_start] == ')' && err_start > 0) {
            err_end = err_start;
            err_start = prev_utf8(a->sci.text, err_start);
        }
        im_fixed ex0 = base_x + prefix_width(a, a->sci.text, err_start, &style) +
                       (err_start > caret ? extra : 0) - sci_px(a, 2) * IM_ONE;
        im_fixed ex1 = base_x + prefix_width(a, a->sci.text, err_end, &style) +
                       (err_end > caret ? extra : 0) + sci_px(a, 2) * IM_ONE;
        im_fixed min_w = sci_px(a, 18) * IM_ONE;
        if (ex1 - ex0 < min_w) {
            im_fixed extra = (min_w - (ex1 - ex0)) / 2;
            ex0 -= extra;
            ex1 += extra;
        }
        uint32_t err_col = contrast ? c->focus
                                    : im_brush_over(&surface->palette, IM_BRUSH_SystemFillColorCritical, 0, 0, IM_ONE);
        if (!contrast) {
            uint32_t alpha = a->light ? 34u : 52u;
            uint32_t tint = (err_col & ~((uint32_t)255u << 24)) | (alpha << 24);
            im_fixed top_y = text_y + sci_px(a, 2) * IM_ONE;
            im_fixed bot_y = text_y + line_h - sci_px(a, 2) * IM_ONE;
            if (top_y < (r.y + sci_px(a, 2)) * IM_ONE) top_y = (r.y + sci_px(a, 2)) * IM_ONE;
            if (bot_y > (r.y + r.h - sci_px(a, 5)) * IM_ONE) bot_y = (r.y + r.h - sci_px(a, 5)) * IM_ONE;
            im_fixed rad = sci_px(a, 4) * IM_ONE;
            im_fill_argb(&viewport, (im_rect){ex0, top_y, ex1, bot_y}, (im_radii){rad, rad, rad, rad}, tint);
        }
        im_fixed bar_h = sci_px(a, 3) * IM_ONE;
        im_fixed ey = (r.y + r.h - sci_px(a, 4)) * IM_ONE;
        im_fill_argb(&viewport, (im_rect){ex0, ey, ex1, ey + bar_h}, (im_radii){0}, err_col);
    }

    style.color = c->ink;
    im_fixed cw = a->sci.length ? prefix_width(a, a->sci.text, caret, &style) : full.width;
    if (extra > 0 && a->sci.length && caret > 0 && caret < a->sci.length) {
        im_text_layout left_l = {0}, right_l = {0};
        if (!im_text_layout_build(&left_l, alloc, text, caret, &style)) {
            a->failed = true;
        } else if (!im_text_layout_build(&right_l, alloc, text + caret, a->sci.length - caret, &style)) {
            im_text_layout_destroy(&left_l);
            a->failed = true;
        } else {
            cw = left_l.width;
            if (!im_text_layout_draw(&viewport, alloc, &left_l, &style, base_x, text_y)) a->failed = true;
            if (!im_text_layout_draw(&viewport, alloc, &right_l, &style,
                                     base_x + left_l.width + style.letter_spacing + extra, text_y))
                a->failed = true;
            im_text_layout_destroy(&left_l);
            im_text_layout_destroy(&right_l);
        }
    } else if (!im_text_layout_draw(&viewport, alloc, &full, &style, base_x, text_y)) {
        a->failed = true;
    }

    im_fixed raw_cx = base_x + cw + opt - bar / 2;
    im_fixed cx = ((raw_cx + IM_ONE / 2) / IM_ONE) * IM_ONE;
    if (cx < min_x) cx = min_x;
    if (cx > max_x - bar) cx = max_x - bar;
    im_fixed top_off = (im_fixed)((int64_t)style.font_size * 78 / 100);
    im_fixed bot_off = (im_fixed)((int64_t)style.font_size * 18 / 100);
    im_fixed cy = ((text_y + baseline - top_off + IM_ONE / 2) / IM_ONE) * IM_ONE;
    im_fixed cb = ((text_y + baseline + bot_off + IM_ONE / 2) / IM_ONE) * IM_ONE;
    if (cy < (r.y + sci_px(a, 4)) * IM_ONE) cy = (r.y + sci_px(a, 4)) * IM_ONE;
    if (cb > (r.y + r.h - sci_px(a, 6)) * IM_ONE) cb = (r.y + r.h - sci_px(a, 6)) * IM_ONE;
    uint32_t caret_col = contrast ? c->ink : c->accent;
    im_fill_argb(&viewport, (im_rect){cx, cy, cx + bar, cb}, (im_radii){0}, caret_col);

    if (clipped && viewport.layers) im_layer_pop_clip(viewport.layers);
    im_text_layout_destroy(&full);
}
