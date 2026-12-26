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

static bool big_exact_eq(const Big *a, const Big *b) {
    if (a->err != b->err || a->n != b->n) return false;
    return a->n == 0 || memcmp(a->limbs, b->limbs, (size_t)a->n * sizeof *a->limbs) == 0;
}

static bool num_exact_eq(const Num *a, const Num *b) {
    if (a->n.m.err != b->n.m.err || a->d.err != b->d.err) return false;
    if (big_is_zero(&a->n.m) && big_is_zero(&b->n.m) && big_exact_eq(&a->d, &b->d)) return true;
    return a->n.neg == b->n.neg && big_exact_eq(&a->n.m, &b->n.m) && big_exact_eq(&a->d, &b->d);
}

static bool sci_diag_equal(const SciDiagDetail *a, const SciDiagDetail *b) {
    return a->kind == b->kind && a->sub == b->sub && a->expected_argc == b->expected_argc &&
           a->has_span == b->has_span &&
           (!a->has_span || (a->span_start == b->span_start && a->span_end == b->span_end &&
                             a->caret_pos == b->caret_pos)) &&
           txt_eq(a->subject, b->subject);
}

static bool scientific_state_equal(const Scientific *s, const SciUndo *snap) {
    if (s->length != snap->length || s->caret != snap->caret || s->angle != snap->angle ||
        s->finished != snap->finished || s->error != snap->error ||
        s->has_error_pos != snap->has_error_pos || (s->has_error_pos && s->error_pos != snap->error_pos) ||
        !sci_diag_equal(&s->error_diag, &snap->error_diag) ||
        s->has_prev_ans != snap->has_prev_ans || (s->has_prev_ans && s->prev_angle != snap->prev_angle))
        return false;
    if (memcmp(s->text, snap->text, s->length + 1) != 0) return false;
    if (!txt_eq(s->display, snap->display)) return false;
    if (!num_exact_eq(&s->ans, &snap->ans)) return false;
    if (s->has_prev_ans && !num_exact_eq(&s->prev_ans, &snap->prev_ans)) return false;
    return true;
}

static void free_undo_entry(SciUndo *u) {
    num_free(&u->ans);
    num_free(&u->prev_ans);
    memset(u, 0, sizeof *u);
}

static void ring_clear(SciUndo *ring, uint8_t *head, uint8_t *count) {
    for (uint8_t i = 0; i < *count; i++) {
        uint8_t idx = (uint8_t)((*head + i) % SCI_UNDO_CAP);
        free_undo_entry(&ring[idx]);
    }
    *head = 0;
    *count = 0;
}

static void ring_push(SciUndo *ring, uint8_t *head, uint8_t *count, SciUndo *snap) {
    uint8_t dst;
    if (*count == SCI_UNDO_CAP) {
        dst = *head;
        free_undo_entry(&ring[dst]);
        *head = (uint8_t)((*head + 1) % SCI_UNDO_CAP);
    } else {
        dst = (uint8_t)((*head + *count) % SCI_UNDO_CAP);
        (*count)++;
    }
    ring[dst] = *snap;
    memset(snap, 0, sizeof *snap);
}

static SciUndo *ring_peek(SciUndo *ring, uint8_t head, uint8_t count) {
    if (!count) return NULL;
    return &ring[(uint8_t)((head + count - 1) % SCI_UNDO_CAP)];
}

static void ring_pop(SciUndo *ring, uint8_t head, uint8_t *count, SciUndo *out) {
    uint8_t idx = (uint8_t)((head + *count - 1) % SCI_UNDO_CAP);
    *out = ring[idx];
    memset(&ring[idx], 0, sizeof ring[idx]);
    (*count)--;
}

static void maybe_free_empty_stack(Calculator *a) {
    if (a && a->sci_undo && !a->sci_undo->undo_count && !a->sci_undo->redo_count) {
        calc_free(a->sci_undo);
        a->sci_undo = NULL;
    }
}

void scientific_free_undo(Calculator *a) {
    if (!a || !a->sci_undo) return;
    ring_clear(a->sci_undo->undo, &a->sci_undo->undo_head, &a->sci_undo->undo_count);
    ring_clear(a->sci_undo->redo, &a->sci_undo->redo_head, &a->sci_undo->redo_count);
    calc_free(a->sci_undo);
    a->sci_undo = NULL;
}

bool scientific_can_undo(const Calculator *a) {
    return a && a->sci_undo && a->sci_undo->undo_count > 0;
}

bool scientific_can_redo(const Calculator *a) {
    return a && a->sci_undo && a->sci_undo->redo_count > 0;
}

const SciUndo *scientific_undo_top(const Calculator *a) {
    if (!a || !a->sci_undo) return NULL;
    return ring_peek(a->sci_undo->undo, a->sci_undo->undo_head, a->sci_undo->undo_count);
}

const SciUndo *scientific_redo_top(const Calculator *a) {
    if (!a || !a->sci_undo) return NULL;
    return ring_peek(a->sci_undo->redo, a->sci_undo->redo_head, a->sci_undo->redo_count);
}

size_t scientific_undo_count(const Calculator *a) {
    return (a && a->sci_undo) ? a->sci_undo->undo_count : 0;
}

size_t scientific_redo_count(const Calculator *a) {
    return (a && a->sci_undo) ? a->sci_undo->redo_count : 0;
}

void scientific_free_snapshot(Calculator *a, SciUndo *snap) {
    if (snap) free_undo_entry(snap);
    maybe_free_empty_stack(a);
}

bool scientific_capture_undo(Calculator *a, SciUndo *out) {
    if (!a || !out) return false;
    memset(out, 0, sizeof *out);
    if (!a->sci_undo) {
        a->sci_undo = calc_alloc(sizeof *a->sci_undo);
        if (!a->sci_undo) return false;
    }
    Num ans_copy = num_copy(&a->sci.ans);
    if (num_err(&ans_copy)) {
        num_free(&ans_copy);
        maybe_free_empty_stack(a);
        return false;
    }
    Num prev_copy = (Num){0};
    if (a->sci.has_prev_ans) {
        prev_copy = num_copy(&a->sci.prev_ans);
        if (num_err(&prev_copy)) {
            num_free(&ans_copy);
            num_free(&prev_copy);
            maybe_free_empty_stack(a);
            return false;
        }
    }
    out->valid = true;
    memcpy(out->text, a->sci.text, a->sci.length + 1);
    out->length = a->sci.length;
    out->caret = a->sci.caret;
    out->error_pos = a->sci.error_pos;
    out->has_error_pos = a->sci.has_error_pos;
    out->error_diag = a->sci.error_diag;
    out->angle = a->sci.angle;
    out->ans = ans_copy;
    out->prev_ans = prev_copy;
    out->has_prev_ans = a->sci.has_prev_ans;
    out->prev_angle = a->sci.prev_angle;
    out->error = a->sci.error;
    out->finished = a->sci.finished;
    txt_set(out->display, sizeof out->display, a->sci.display);
    return true;
}

void scientific_commit_undo(Calculator *a, SciUndo *snap) {
    if (!a || !snap || !snap->valid || !a->sci_undo) {
        scientific_free_snapshot(a, snap);
        return;
    }
    ring_clear(a->sci_undo->redo, &a->sci_undo->redo_head, &a->sci_undo->redo_count);
    ring_push(a->sci_undo->undo, &a->sci_undo->undo_head, &a->sci_undo->undo_count, snap);
}

bool scientific_commit_if_changed(Calculator *a, SciUndo *snap) {
    if (!a || !snap || !snap->valid) {
        scientific_free_snapshot(a, snap);
        return false;
    }
    if (scientific_state_equal(&a->sci, snap)) {
        scientific_free_snapshot(a, snap);
        return false;
    }
    scientific_commit_undo(a, snap);
    return true;
}

static void move_snapshot_to_sci(Scientific *s, SciUndo *u) {
    num_free(&s->ans);
    num_free(&s->prev_ans);
    memcpy(s->text, u->text, u->length + 1);
    s->length = u->length;
    s->caret = u->caret;
    s->error_pos = u->error_pos;
    s->has_error_pos = u->has_error_pos;
    s->error_diag = u->error_diag;
    s->angle = u->angle;
    s->ans = u->ans;
    s->prev_ans = u->prev_ans;
    s->has_prev_ans = u->has_prev_ans;
    s->prev_angle = u->prev_angle;
    s->error = u->error;
    s->finished = u->finished;
    txt_set(s->display, sizeof s->display, u->display);
    memset(u, 0, sizeof *u);
}

void scientific_restore_snapshot_direct(Calculator *a, SciUndo *snap) {
    if (!a || !snap || !snap->valid) {
        scientific_free_snapshot(a, snap);
        return;
    }
    move_snapshot_to_sci(&a->sci, snap);
    maybe_free_empty_stack(a);
}

static bool scientific_apply_stack_step(im_window *window, bool is_redo) {
    Calculator *a = window->user;
    if (a->page != SCIENTIFIC_PAGE || !a->sci_undo) return false;
    SciUndo *src_ring = is_redo ? a->sci_undo->redo : a->sci_undo->undo;
    uint8_t *src_head = is_redo ? &a->sci_undo->redo_head : &a->sci_undo->undo_head;
    uint8_t *src_count = is_redo ? &a->sci_undo->redo_count : &a->sci_undo->undo_count;
    SciUndo *dst_ring = is_redo ? a->sci_undo->undo : a->sci_undo->redo;
    uint8_t *dst_head = is_redo ? &a->sci_undo->undo_head : &a->sci_undo->redo_head;
    uint8_t *dst_count = is_redo ? &a->sci_undo->undo_count : &a->sci_undo->redo_count;
    if (!*src_count) return false;

    SciUndo cur = {0};
    if (!scientific_capture_undo(a, &cur)) {
        calculator_notify(window, calc_error_text(CALC_MEMORY));
        return true;
    }
    SciUndo *peek = ring_peek(src_ring, *src_head, *src_count);
    FirstRow row = a->row;
    bool angle_changed = peek->angle != a->sci.angle;
    if (angle_changed) {
        Angle prev_angle = a->sci.angle;
        a->sci.angle = peek->angle;
        if (!calculator_row(a, a->page, calculator_main_width_dip(a), a->row.text_scale, &row)) {
            a->sci.angle = prev_angle;
            scientific_free_snapshot(a, &cur);
            calculator_notify(window, calc_error_text(CALC_MEMORY));
            return true;
        }
    }
    SciUndo target = {0};
    ring_pop(src_ring, *src_head, src_count, &target);
    ring_push(dst_ring, dst_head, dst_count, &cur);
    move_snapshot_to_sci(&a->sci, &target);
    if (angle_changed) a->row = row;
    a->notice = NULL;
    scientific_present(a);
    return true;
}

bool scientific_restore_undo(im_window *window) {
    return scientific_apply_stack_step(window, false);
}

bool scientific_restore_redo(im_window *window) {
    return scientific_apply_stack_step(window, true);
}

void scientific_format_expr(const im_number_format *fmt, const char *eng, size_t eng_len, char *disp, size_t disp_cap,
                            size_t *eng_to_disp) {
    if (!disp_cap) return;
    bool comma_dec = fmt && txt_eq(fmt->decimal_sep, ",");
    size_t used = 0;
    size_t i = 0;
    while (i < eng_len) {
        size_t next = next_utf8(eng, eng_len, i);
        size_t step = next - i;
        const char *part = eng + i;
        size_t part_len = step;
        char single[2] = {0, 0};
        if (fmt && step == 1) {
            unsigned char c = (unsigned char)eng[i];
            if (c >= '0' && c <= '9') {
                part = fmt->digits[c - '0'];
                part_len = txt_len(part);
            } else if (c == '.' && fmt->decimal_sep[0]) {
                part = fmt->decimal_sep;
                part_len = txt_len(part);
            } else if (c == ',' && comma_dec) {
                single[0] = ';';
                part = single;
                part_len = 1;
            }
        }
        if (eng_to_disp) {
            for (size_t k = i; k < next; k++)
                eng_to_disp[k] = used;
        }
        if (used + part_len >= disp_cap) break;
        memcpy(disp + used, part, part_len);
        used += part_len;
        i = next;
    }
    if (eng_to_disp) {
        for (size_t k = i; k <= eng_len; k++)
            eng_to_disp[k] = used;
    }
    disp[used] = 0;
}

static bool sci_fit_layout(Calculator *a, const char *text, int space_px, im_text_style *style_out,
                           im_text_layout *layout_out) {
    *style_out = calculator_style(a, 600, true);
    style_out->letter_spacing = -(im_fixed)((int64_t)a->dpi * IM_ONE / 96);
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

static size_t map_disp_to_eng(const size_t *eng_to_disp, size_t eng_len, const char *eng, size_t disp_pos) {
    size_t best = 0;
    size_t best_dist = disp_pos;
    size_t pos = 0;
    while (pos <= eng_len) {
        size_t dp = eng_to_disp[pos];
        size_t d = dp > disp_pos ? dp - disp_pos : disp_pos - dp;
        if (d < best_dist) {
            best_dist = d;
            best = pos;
        }
        if (pos == eng_len) break;
        pos = next_utf8(eng, eng_len, pos);
    }
    return best;
}

void scientific_fit_scroll(Calculator *a) {
    if (a->page != SCIENTIFIC_PAGE || a->sci.finished || a->sci.error || !a->sci.length) {
        if (a->page == SCIENTIFIC_PAGE && (a->sci.finished || a->sci.error)) a->scroll = 0;
        return;
    }
    PadRect r;
    if (!calculator_bounds(a, RESULT, &r)) return;
    int inset = sci_px(a, 7);
    int space = r.w - 2 * inset;
    if (space <= 0) return;
    char disp[sizeof a->shown];
    size_t map[SCI_MAX_EXPRESSION + 1];
    scientific_format_expr(&a->format, a->sci.text, a->sci.length, disp, sizeof disp, map);
    size_t disp_len = txt_len(disp);
    size_t d_caret = map[a->sci.caret <= a->sci.length ? a->sci.caret : a->sci.length];
    im_text_style style;
    im_text_layout full;
    if (!sci_fit_layout(a, disp, space, &style, &full)) return;
    im_fixed extra = 0, opt = 0;
    caret_gap_info(&style, disp, disp_len, d_caret, sci_px(a, 2) * IM_ONE, a->dpi, &extra, &opt);
    im_fixed end_pad = d_caret == disp_len ? sci_px(a, 4) * IM_ONE : 0;
    im_fixed total_w = full.width + extra + end_pad;
    im_text_layout_destroy(&full);
    im_fixed spare = space * IM_ONE - total_w;
    if (spare >= 0) {
        a->overflow = 0;
        a->scroll = 0;
        return;
    }
    im_fixed extent = -spare;
    a->overflow = extent;
    im_fixed caret_w = prefix_width(a, disp, d_caret, &style);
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

typedef struct {
    im_host *host;
    uint32_t deadline_ms;
} SciPreviewDeadline;

static bool sci_preview_past_deadline(void *ctx) {
    const SciPreviewDeadline *d = ctx;
    return (int32_t)(im_host_now_ms(d->host) - d->deadline_ms) >= 0;
}

void scientific_to_store(const Calculator *a, Store *s) {
    if (!a || !s) return;
    s->live_preview = a->live_preview;
}

void scientific_from_store(Calculator *a, const Store *s) {
    if (!a || !s) return;
    a->live_preview = s->live_preview;
    if (a->page == SCIENTIFIC_PAGE) scientific_present(a);
}

bool scientific_preview_nav_key(Calculator *a, const im_event *e) {
    if (!a || !e || e->kind != IM_KEY_DOWN || e->mods != (IM_MOD_CTRL | IM_MOD_SHIFT)) return false;
    if (a->page != SCIENTIFIC_PAGE || a->sci.finished) return false;
    if (e->key != 37 && e->key != 39 && e->key != 36 && e->key != 35) return false;
    im_fixed step = sci_px(a, 32) * IM_ONE;
    if (a->sci.error) {
        if (a->overflow <= 0) return false;
        if (e->key == 36) a->scroll = a->overflow;
        else if (e->key == 35) a->scroll = 0;
        else if (e->key == 37)
            a->scroll = a->overflow - a->scroll < step ? a->overflow : a->scroll + step;
        else
            a->scroll = a->scroll < step ? 0 : a->scroll - step;
        a->show_leading = false;
        return true;
    }
    if (a->preview_overflow <= 0) return false;
    if (e->key == 36) a->preview_scroll = a->preview_overflow;
    else if (e->key == 35) a->preview_scroll = 0;
    else if (e->key == 37)
        a->preview_scroll = a->preview_overflow - a->preview_scroll < step ? a->preview_overflow
                                                                           : a->preview_scroll + step;
    else
        a->preview_scroll = a->preview_scroll < step ? 0 : a->preview_scroll - step;
    a->preview_show_leading = false;
    return true;
}

bool scientific_preview_click(Calculator *a, int x_px) {
    if (!a || a->page != SCIENTIFIC_PAGE || a->sci.finished || a->sci.error || a->preview_overflow <= 0) return false;
    int mid = calculator_main_width_px(a) / 2;
    im_fixed step = sci_px(a, 48) * IM_ONE;
    if (x_px < mid)
        a->preview_scroll = a->preview_overflow - a->preview_scroll < step ? a->preview_overflow
                                                                           : a->preview_scroll + step;
    else
        a->preview_scroll = a->preview_scroll < step ? 0 : a->preview_scroll - step;
    a->preview_show_leading = false;
    return true;
}

void scientific_present(Calculator *a) {
    im_number_format fmt = calculator_effective_format(a);
    if (a->sci.finished) {
        scientific_format_expr(&a->format, a->sci.text, a->sci.length, a->expression, sizeof a->expression, NULL);
        txt_cat(a->expression, sizeof a->expression, " =");
        calculator_format_value(&fmt, &a->sci.ans, 0, a->shown, sizeof a->shown);
        if (!a->shown[0] && a->sci.display[0])
            calculator_format_text(&fmt, a->sci.display, a->shown, sizeof a->shown);
        a->scroll = 0;
        a->overflow = 0;
        a->preview_scroll = 0;
        a->preview_overflow = 0;
        a->preview_show_leading = false;
        a->preview_dragging = false;
        a->hint_dragging = false;
    } else if (a->sci.error) {
        scientific_format_expr(&a->format, a->sci.text, a->sci.length, a->expression, sizeof a->expression, NULL);
        sci_diag_format(&a->sci.error_diag, a->sci.error, a->shown, sizeof a->shown);
        a->scroll = 0;
        a->overflow = 0;
        a->show_leading = true;
        a->preview_scroll = 0;
        a->preview_overflow = 0;
        a->preview_show_leading = false;
        a->preview_dragging = false;
        a->hint_dragging = false;
    } else {
        /* Unconditionally clear preview state before evaluating so no stale answer survives. */
        a->expression[0] = 0;
        a->preview_scroll = 0;
        a->preview_overflow = 0;
        a->preview_show_leading = false;
        a->preview_dragging = false;
        a->hint_dragging = false;
        if (a->sci.length)
            scientific_format_expr(&a->format, a->sci.text, a->sci.length, a->shown, sizeof a->shown, NULL);
        else
            txt_set(a->shown, sizeof a->shown, "0");
        /* Always compute the preview behind any active notice so dismissal restores the latest value. */
        if (a->live_preview && a->sci.length) {
            SciPreviewDeadline dl = {&a->host, im_host_now_ms(&a->host) + 80u};
            SciPreviewBudget budget = {
                .max_ops = SCI_PREVIEW_MAX_OPS,
                .max_allocs = SCI_PREVIEW_MAX_ALLOCS,
                .max_steps = SCI_PREVIEW_MAX_STEPS,
                .should_abort = sci_preview_past_deadline,
                .ctx = &dl,
            };
            char raw[NUM_TEXT_MAX];
            a->sci_preview_evals++;
            if (sci_preview(&a->sci, &budget, raw, sizeof raw, NULL) == PREVIEW_OK && raw[0]) {
                char formatted[sizeof a->expression - 2];
                calculator_format_text(&fmt, raw, formatted, sizeof formatted);
                if (formatted[0]) {
                    txt_set(a->expression, sizeof a->expression, "= ");
                    txt_cat(a->expression, sizeof a->expression, formatted);
                    a->preview_show_leading = true;
                }
            }
        }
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
    bool track_undo = (k->action != SCI_MEMORY) ||
                      (control == MEM_RECALL && memory_enabled(a->sci.memory, MEM_RECALL) && !a->sci.error);
    SciUndo snap = {0};
    if (track_undo && !scientific_capture_undo(a, &snap)) {
        calculator_notify(window, calc_error_text(CALC_MEMORY));
        return;
    }
    if (k->action == SCI_MEMORY) {
        int err = sci_memory(&a->sci, (MemoryKey)control, 0);
        if (err != CALC_OK) {
            if (track_undo) scientific_free_snapshot(a, &snap);
            if (err != CALC_INVALID) calculator_notify(window, calc_error_text(err));
            return;
        }
    } else {
        bool ok = pad_scientific(&a->sci, control);
        if (!ok) {
            if (track_undo) scientific_free_snapshot(a, &snap);
            if (k->action == SCI_EQUAL)
                calculator_notify(window, calc_error_text(CALC_MEMORY));
            else if (k->action == SCI_TEXT)
                calculator_notify(window, calc_error_text(CALC_OVERFLOW));
            return;
        }
    }
    if (track_undo) scientific_commit_if_changed(a, &snap);
    if (history_get(&a->history, 0) != prev_hist ||
        (a->sci.memory && (a->sci.memory->count != prev_mem || a->sci.memory->gen != prev_mem_gen))) {
        calculator_bump_list(a);
        side_pane_on_list_mutation(window);
    }
    a->notice = NULL;
    scientific_present(a);
}

static bool match_fmt_token(const char *token, uint32_t cp) {
    uint32_t t = 0;
    size_t len = txt_len(token);
    if (!len || !im_utf8_decode(token, len, &t)) return false;
    return t == cp && next_utf8(token, len, 0) == len;
}

static uint32_t decode_regional_cp(const im_number_format *fmt, uint32_t cp) {
    if (!fmt) return cp;
    for (int d = 0; d < 10; d++) {
        if (match_fmt_token(fmt->digits[d], cp)) return (uint32_t)('0' + d);
    }
    if (txt_eq(fmt->decimal_sep, ",")) {
        if (cp == ',') return '.';
        if (cp == ';') return ',';
    } else if (match_fmt_token(fmt->decimal_sep, cp)) {
        return '.';
    }
    return cp;
}

bool scientific_text(im_window *window, uint32_t cp, uint32_t mods) {
    Calculator *a = window->user;
    const HistoryEntry *prev_hist = history_get(&a->history, 0);
    uint64_t prev_mem_gen = a->sci.memory ? a->sci.memory->gen : 0;
    uint32_t pad_mods = (mods & IM_MOD_SHIFT ? PAD_SHIFT_MOD : 0) |
                        (mods & IM_MOD_CTRL ? PAD_CTRL_MOD : 0) |
                        (mods & IM_MOD_ALT ? PAD_ALT_MOD : 0);
    uint32_t mapped = decode_regional_cp(&a->format, cp);
    if (mapped < 128) {
        bool is_alpha = (mapped >= 'a' && mapped <= 'z') || (mapped >= 'A' && mapped <= 'Z') ||
                        mapped == ',' || mapped == ' ';
        int idx = !is_alpha ? pad_input(PAD_SCI, true, mapped, pad_mods) : -1;
        if (is_alpha || idx >= 0) {
            const PadKey *k = idx >= 0 ? pad_key(PAD_SCI, idx) : NULL;
            if ((is_alpha || (k && k->action == SCI_TEXT)) && !(pad_mods & ~(uint32_t)PAD_SHIFT_MOD)) {
                char buf[2] = {(char)mapped, 0};
                const char *tok = is_alpha ? buf : k->token;
                SciUndo snap = {0};
                if (!scientific_capture_undo(a, &snap)) {
                    calculator_notify(window, calc_error_text(CALC_MEMORY));
                    return true;
                }
                int err = sci_try_insert_at(&a->sci, tok);
                if (err == CALC_OVERFLOW) {
                    scientific_free_snapshot(a, &snap);
                    calculator_notify(window, calc_error_text(CALC_OVERFLOW));
                    return true;
                }
                if (err != CALC_OK) {
                    scientific_free_snapshot(a, &snap);
                    return false;
                }
                scientific_commit_if_changed(a, &snap);
                a->focus = NO_CONTROL;
                a->notice = NULL;
                scientific_present(a);
                return true;
            }
        }
    }
    if (pad_input(PAD_SCI, true, mapped, pad_mods) < 0) return false;
    SciUndo snap = {0};
    if (!scientific_capture_undo(a, &snap)) {
        calculator_notify(window, calc_error_text(CALC_MEMORY));
        return true;
    }
    if (!pad_scientific_text(&a->sci, mapped, pad_mods)) {
        scientific_free_snapshot(a, &snap);
        return false;
    }
    scientific_commit_if_changed(a, &snap);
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
    if (e->kind != IM_KEY_DOWN || e->mods) return false;
    if (a->focus != RESULT && a->focus != NO_CONTROL) return false;
    if (e->key != 37 && e->key != 39 && e->key != 36 && e->key != 35) return false;
    if (a->sci.finished) {
        if (!a->sci.length) return false;
        SciUndo snap = {0};
        if (!scientific_capture_undo(a, &snap)) {
            calculator_notify(window, calc_error_text(CALC_MEMORY));
            return true;
        }
        sci_reopen(&a->sci);
        if (e->key == 37) {
            sci_set_caret(&a->sci, a->sci.length);
            sci_move_caret(&a->sci, -1);
        } else if (e->key == 36) {
            sci_set_caret(&a->sci, 0);
        } else {
            sci_set_caret(&a->sci, a->sci.length);
        }
        scientific_commit_if_changed(a, &snap);
        scientific_present(a);
        return true;
    }
    if (a->sci.error) {
        SciUndo snap = {0};
        if (!scientific_capture_undo(a, &snap)) {
            calculator_notify(window, calc_error_text(CALC_MEMORY));
            return true;
        }
        sci_clear_error(&a->sci);
        if (e->key == 37) sci_move_caret(&a->sci, -1);
        else if (e->key == 39) sci_move_caret(&a->sci, 1);
        else if (e->key == 36) sci_move_caret(&a->sci, -2);
        else if (e->key == 35) sci_move_caret(&a->sci, 2);
        scientific_commit_if_changed(a, &snap);
        scientific_present(a);
        return true;
    }
    if (e->key == 37) sci_move_caret(&a->sci, -1);
    else if (e->key == 39) sci_move_caret(&a->sci, 1);
    else if (e->key == 36) sci_move_caret(&a->sci, -2);
    else if (e->key == 35) sci_move_caret(&a->sci, 2);
    a->revision++;
    scientific_fit_scroll(a);
    return true;
}

bool scientific_key(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    if (e->kind != IM_KEY_DOWN) return false;
    if (e->mods == IM_MOD_CTRL && e->key == 'Z' && (!a->pane.open || !a->pane.has_focus)) {
        a->skip_text = true;
        return scientific_restore_undo(window);
    }
    if ((e->mods == IM_MOD_CTRL && e->key == 'Y') ||
        (e->mods == (IM_MOD_CTRL | IM_MOD_SHIFT) && e->key == 'Z')) {
        a->skip_text = true;
        if (!a->pane.open || !a->pane.has_focus) (void)scientific_restore_redo(window);
        return true;
    }
    uint32_t pad_mods = (e->mods & IM_MOD_SHIFT ? PAD_SHIFT_MOD : 0) |
                        (e->mods & IM_MOD_CTRL ? PAD_CTRL_MOD : 0) |
                        (e->mods & IM_MOD_ALT ? PAD_ALT_MOD : 0);
    int control = pad_input(PAD_SCI, false, (uint32_t)e->key, pad_mods);
    if (control < 0) return false;
    a->focus = NO_CONTROL;
    if (scientific_enabled(a, control)) scientific_press(window, control);
    return true;
}

static size_t hit_caret_in_layout(Calculator *a, const char *disp, size_t disp_len, const im_text_style *style,
                                  im_fixed base_x, im_fixed extra, size_t d_caret, int x_px) {
    im_fixed target_w = (im_fixed)x_px * IM_ONE - base_x;
    if (target_w <= 0 || !disp_len) return 0;
    uint16_t offsets[4096];
    size_t count = 0;
    size_t pos = 0;
    while (count < 4095) {
        offsets[count++] = (uint16_t)pos;
        if (pos >= disp_len) break;
        pos = next_utf8(disp, disp_len, pos);
    }
    if (count < 2) return 0;
    size_t lo = 0, hi = count - 1;
    im_fixed w_lo = 0;
    im_fixed w_hi = prefix_width(a, disp, offsets[hi], style) + (offsets[hi] > d_caret ? extra : 0);
    if (target_w >= w_hi) return offsets[hi];
    while (lo + 1 < hi) {
        size_t mid = lo + (hi - lo) / 2;
        size_t mp = offsets[mid];
        im_fixed w_mid = prefix_width(a, disp, mp, style) + (mp > d_caret ? extra : 0);
        if (w_mid < target_w) {
            lo = mid;
            w_lo = w_mid;
        } else {
            hi = mid;
            w_hi = w_mid;
        }
    }
    return (target_w - w_lo <= w_hi - target_w) ? offsets[lo] : offsets[hi];
}

bool scientific_click_result(im_window *window, int x_px) {
    Calculator *a = window->user;
    if (a->sci.finished) {
        calculator_clipboard(window, false);
        return true;
    }
    if (a->sci.error) {
        SciUndo snap = {0};
        if (!scientific_capture_undo(a, &snap)) {
            calculator_notify(window, calc_error_text(CALC_MEMORY));
            return true;
        }
        sci_clear_error(&a->sci);
        scientific_commit_if_changed(a, &snap);
        a->focus = RESULT;
        scientific_present(a);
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
    char disp[sizeof a->shown];
    size_t map[SCI_MAX_EXPRESSION + 1];
    scientific_format_expr(&a->format, a->sci.text, a->sci.length, disp, sizeof disp, map);
    size_t disp_len = txt_len(disp);
    size_t d_caret = map[a->sci.caret <= a->sci.length ? a->sci.caret : a->sci.length];
    im_text_style style;
    im_text_layout full;
    if (!sci_fit_layout(a, disp, space, &style, &full)) return false;
    im_fixed extra = 0, opt = 0;
    caret_gap_info(&style, disp, disp_len, d_caret, sci_px(a, 2) * IM_ONE, a->dpi, &extra, &opt);
    im_fixed end_pad = d_caret == disp_len ? sci_px(a, 4) * IM_ONE : 0;
    im_fixed total_w = full.width + extra + end_pad;
    im_fixed spare = space * IM_ONE - total_w;
    im_fixed offset = spare < 0 ? (a->scroll > -spare ? -spare : a->scroll) : 0;
    im_fixed base_x = (r.x + inset) * IM_ONE + spare + offset;
    if (spare >= 0) base_x -= style.letter_spacing;
    im_text_layout_destroy(&full);

    size_t best_disp = hit_caret_in_layout(a, disp, disp_len, &style, base_x, extra, d_caret, x_px);
    sci_set_caret(&a->sci, map_disp_to_eng(map, a->sci.length, a->sci.text, best_disp));
    a->revision++;
    scientific_fit_scroll(a);
    return true;
}

typedef struct {
    char disp[sizeof((Calculator *)0)->shown];
    size_t map[SCI_MAX_EXPRESSION + 1];
    size_t disp_len;
    size_t d_start, d_end, d_caret;
    im_fixed w_start, w_end, w_caret;
    im_text_style style;
    int inset, inner_w, clip_x;
    im_fixed bar, pad_hl, gap_l, gap_r;
    im_fixed extra, extra_eof;
    im_fixed spare, offset, base_x;
    bool eof_err;
} SciErrorLayout;

static bool sci_error_layout_compute(Calculator *a, PadRect r, im_allocator alloc, SciErrorLayout *out,
                                     im_text_layout *full_out) {
    memset(out, 0, sizeof *out);
    out->inset = sci_px(a, 7);
    out->inner_w = r.w - 2 * out->inset;
    if (out->inner_w <= 0) return false;
    scientific_format_expr(&a->format, a->sci.text, a->sci.length, out->disp, sizeof out->disp, out->map);
    out->disp_len = txt_len(out->disp);

    out->style = calculator_style(a, 600, true);
    out->style.font_size = sci_px(a, 22) * IM_ONE;
    if (!im_text_layout_build(full_out, alloc, out->disp, out->disp_len, &out->style)) return false;

    size_t err_start = a->sci.error_pos <= a->sci.length ? a->sci.error_pos : a->sci.length;
    size_t err_end = next_utf8(a->sci.text, a->sci.length, err_start);
    if (a->sci.error_diag.has_span && a->sci.error_diag.span_end <= a->sci.length &&
        a->sci.error_diag.span_start <= a->sci.error_diag.span_end) {
        err_start = a->sci.error_diag.span_start;
        err_end = a->sci.error_diag.span_end;
        if (err_start == err_end && err_start < a->sci.length)
            err_end = next_utf8(a->sci.text, a->sci.length, err_start);
    } else if (err_start < a->sci.length && a->sci.text[err_start] == ')' && err_start > 0) {
        err_end = err_start;
        err_start = prev_utf8(a->sci.text, err_start);
    }
    out->d_start = out->map[err_start];
    out->d_end = out->map[err_end];
    out->d_caret = out->map[a->sci.caret <= a->sci.length ? a->sci.caret : a->sci.length];

    out->bar = sci_px(a, 2) * IM_ONE;
    if (out->bar < IM_ONE) out->bar = IM_ONE;
    out->pad_hl = sci_px(a, 1) * IM_ONE;
    out->gap_l = sci_px(a, 1) * IM_ONE;
    out->gap_r = sci_px(a, 2) * IM_ONE;

    if (a->sci.length && out->d_caret > 0 && out->d_caret < out->disp_len) {
        if (out->d_caret == out->d_end)
            out->extra = out->pad_hl + out->gap_l + out->bar + out->gap_r;
        else
            out->extra = out->gap_l + out->bar + out->gap_r;
    }

    out->eof_err = a->sci.has_error_pos && a->sci.length > 0 && out->d_end == out->disp_len;
    out->extra_eof = out->eof_err ? out->pad_hl + out->gap_l + out->bar : 0;

    im_fixed total_w = full_out->width + out->extra + out->extra_eof;
    im_fixed space = out->inner_w * IM_ONE;
    out->spare = space - total_w;
    out->w_start = prefix_width(a, out->disp, out->d_start, &out->style);
    out->w_end = out->d_end == out->d_start ? out->w_start : prefix_width(a, out->disp, out->d_end, &out->style);
    out->w_caret = out->d_caret == out->d_start ? out->w_start
                 : out->d_caret == out->d_end   ? out->w_end
                                                : prefix_width(a, out->disp, out->d_caret, &out->style);

    out->offset = 0;
    if (out->spare < 0) {
        im_fixed err_w = out->w_start + (out->d_start > out->d_caret ? out->extra : 0);
        im_fixed err_end_w = out->w_end + (out->d_end > out->d_caret ? out->extra : 0);
        im_fixed caret_x = out->w_caret +
                           (a->sci.has_error_pos && out->d_caret == out->d_end
                                ? out->pad_hl + out->gap_l
                                : (out->extra > 0 ? out->gap_l : 0));
        im_fixed pad = sci_px(a, 16) * IM_ONE;
        if (pad * 2 >= space) pad = space / 4;
        if (err_end_w - err_w <= space - 2 * pad) {
            im_fixed x0 = out->spare + err_w;
            im_fixed x1 = out->spare + err_end_w;
            if (x0 < pad) out->offset = pad - x0;
            else if (x1 > space - pad) out->offset = space - pad - x1;
        }
        /* Always keep the editable caret visible inside the viewport margin. */
        im_fixed cx_rel = out->spare + out->offset + caret_x;
        if (cx_rel < pad) out->offset = pad - (out->spare + caret_x);
        else if (cx_rel > space - pad - out->bar) out->offset = space - pad - out->bar - (out->spare + caret_x);
        if (out->offset < 0) out->offset = 0;
        if (out->offset > -out->spare) out->offset = -out->spare;
    }
    out->clip_x = r.x + out->inset;
    out->base_x = out->clip_x * IM_ONE + out->spare + out->offset;
    return true;
}

bool scientific_click_expr_row(im_window *window, int x_px) {
    Calculator *a = window->user;
    if (a->page != SCIENTIFIC_PAGE || (!a->sci.finished && !a->sci.error) || !a->sci.length) return false;
    PadRect rb;
    size_t eng_pos = a->sci.caret;
    if (calculator_bounds(a, RESULT, &rb)) {
        int main_w = calculator_main_width_px(a);
        int top = sci_px(a, standard_top(a));
        if (!a->sci.finished && a->sci.error) {
            PadRect sci_expr_rect = {sci_px(a, 9), top, main_w - 2 * sci_px(a, 9), rb.y - top + sci_px(a, 14)};
            SciErrorLayout el;
            im_text_layout full;
            if (sci_error_layout_compute(a, sci_expr_rect, im_host_allocator(&a->host), &el, &full)) {
                size_t best_disp = hit_caret_in_layout(a, el.disp, el.disp_len, &el.style, el.base_x, el.extra,
                                                       el.d_caret, x_px);
                eng_pos = map_disp_to_eng(el.map, a->sci.length, a->sci.text, best_disp);
                im_text_layout_destroy(&full);
            }
        } else {
            PadRect expr_rect = {sci_px(a, 9), top, main_w - 2 * sci_px(a, 9), rb.y - top};
            int inset = sci_px(a, 9);
            int space = expr_rect.w - 2 * inset;
            char disp[sizeof a->shown];
            char disp_eq[sizeof a->expression];
            size_t map[SCI_MAX_EXPRESSION + 1];
            scientific_format_expr(&a->format, a->sci.text, a->sci.length, disp, sizeof disp, map);
            size_t disp_len = txt_len(disp);
            txt_set(disp_eq, sizeof disp_eq, disp);
            txt_cat(disp_eq, sizeof disp_eq, " =");
            static const im_opentype_feature tabular = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
            im_text_style style = calculator_style(a, 400, true);
            style.features = &tabular;
            style.feature_count = 1;
            style.font_size = sci_px(a, 15) * IM_ONE;
            im_text_layout full_eq;
            if (im_text_layout_build(&full_eq, im_host_allocator(&a->host), disp_eq, txt_len(disp_eq), &style)) {
                im_fixed spare = space * IM_ONE - full_eq.width;
                im_fixed extent = spare < 0 ? -spare : 0;
                im_fixed offset = extent ? (a->show_leading || a->scroll > extent ? extent : a->scroll) : 0;
                im_fixed base_x = (expr_rect.x + inset) * IM_ONE + spare + offset;
                im_text_layout_destroy(&full_eq);
                size_t best_disp = hit_caret_in_layout(a, disp, disp_len, &style, base_x, 0, disp_len, x_px);
                eng_pos = map_disp_to_eng(map, a->sci.length, a->sci.text, best_disp);
            }
        }
    }
    bool track_undo = a->sci.finished || a->sci.error;
    SciUndo snap = {0};
    if (track_undo && !scientific_capture_undo(a, &snap)) {
        calculator_notify(window, calc_error_text(CALC_MEMORY));
        return true;
    }
    if (a->sci.finished) sci_reopen(&a->sci);
    else sci_clear_error(&a->sci);
    sci_set_caret(&a->sci, eng_pos);
    if (track_undo) scientific_commit_if_changed(a, &snap);
    a->focus = RESULT;
    a->notice = NULL;
    scientific_present(a);
    return true;
}

void scientific_paint_error_expr(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc,
                                 int dpi, PadRect r, bool contrast) {
    (void)dpi;
    SciErrorLayout el;
    im_text_layout full;
    if (!sci_error_layout_compute(a, r, alloc, &el, &full)) {
        a->failed = true;
        return;
    }
    el.style.color = c->ink;

    RowItem *item = &a->body[a->body_count++];
    *item = (RowItem){.name = a->expression, .text = a->expression, .control = NO_CONTROL,
                      .x = r.x * IM_ONE, .y = r.y * IM_ONE, .width = r.w * IM_ONE,
                      .height = r.h * IM_ONE, .size = 22, .weight = 600, .ink = c->ink};

    im_surface viewport = *surface;
    bool clipped = el.clip_x >= 0 && el.clip_x + el.inner_w <= viewport.width;
    im_fixed min_x = el.clip_x * IM_ONE;
    im_fixed base_x = el.base_x;
    if (clipped && viewport.layers) {
        if (!im_layer_push_clip_irect(viewport.layers, el.clip_x, 0, el.clip_x + el.inner_w, viewport.height)) {
            im_text_layout_destroy(&full);
            a->failed = true;
            return;
        }
    } else if (clipped) {
        viewport.pixels += el.clip_x;
        viewport.width = el.inner_w;
        min_x = 0;
        base_x = el.spare + el.offset;
    }
    im_fixed max_x = min_x + el.inner_w * IM_ONE;

    im_fixed text_y = r.y * IM_ONE + (r.h * IM_ONE - full.height) / 2;
    im_fixed box_h = sci_px(a, 28) * IM_ONE;
    im_fixed box_top = ((text_y + (full.height - box_h) / 2 + IM_ONE / 2) / IM_ONE) * IM_ONE;
    im_fixed box_bot = box_top + box_h;

    im_fixed ex0 = ((base_x + el.w_start + (el.d_start > el.d_caret ? el.extra : 0) - el.pad_hl + IM_ONE / 2) /
                    IM_ONE) *
                   IM_ONE;
    im_fixed ex1 = ((base_x + el.w_end + (el.d_end > el.d_caret ? el.extra : 0) + el.pad_hl + IM_ONE / 2) /
                    IM_ONE) *
                   IM_ONE;
    im_fixed cx;
    if (a->sci.has_error_pos && a->sci.length && el.d_caret == el.d_end) {
        cx = ex1 + el.gap_l;
    } else {
        cx = ((base_x + el.w_caret + (el.extra > 0 ? el.gap_l : -el.bar / 2) + IM_ONE / 2) / IM_ONE) * IM_ONE;
    }
    if (ex0 < min_x) ex0 = min_x;
    if (ex1 > max_x) ex1 = max_x;
    if (cx < min_x) cx = min_x;
    if (cx > max_x - el.bar) cx = max_x - el.bar;

    if (a->sci.has_error_pos && a->sci.length) {
        uint32_t err_col = contrast ? c->focus
                                    : im_brush_over(&surface->palette, IM_BRUSH_SystemFillColorCritical, 0, 0, IM_ONE);
        if (!contrast) {
            uint32_t alpha = a->light ? 34u : 52u;
            uint32_t tint = (err_col & ~((uint32_t)255u << 24)) | (alpha << 24);
            im_fill_argb(&viewport, (im_rect){ex0, box_top, ex1, box_bot}, (im_radii){0}, tint);
        }
        im_fixed bar_h = sci_px(a, 2) * IM_ONE;
        im_fill_argb(&viewport, (im_rect){ex0, box_bot, ex1, box_bot + bar_h}, (im_radii){0}, err_col);
    }

    if (el.extra > 0 && el.d_caret > 0 && el.d_caret < el.disp_len) {
        im_text_layout left_l = {0}, right_l = {0};
        if (!im_text_layout_build(&left_l, alloc, el.disp, el.d_caret, &el.style)) {
            a->failed = true;
        } else if (!im_text_layout_build(&right_l, alloc, el.disp + el.d_caret, el.disp_len - el.d_caret,
                                         &el.style)) {
            im_text_layout_destroy(&left_l);
            a->failed = true;
        } else {
            if (!im_text_layout_draw(&viewport, alloc, &left_l, &el.style, base_x, text_y)) a->failed = true;
            if (!im_text_layout_draw(&viewport, alloc, &right_l, &el.style,
                                     base_x + left_l.width + el.style.letter_spacing + el.extra, text_y))
                a->failed = true;
            im_text_layout_destroy(&left_l);
            im_text_layout_destroy(&right_l);
        }
    } else if (!im_text_layout_draw(&viewport, alloc, &full, &el.style, base_x, text_y)) {
        a->failed = true;
    }
    uint32_t caret_col = contrast ? c->ink : c->accent;
    im_fill_argb(&viewport, (im_rect){cx, box_top, cx + el.bar, box_bot}, (im_radii){0}, caret_col);

    if (clipped && viewport.layers) im_layer_pop_clip(viewport.layers);
    im_text_layout_destroy(&full);
}

void scientific_paint_expression(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc,
                                 int dpi, PadRect r, bool contrast) {
    int inset = sci_px(a, 7);
    int space = r.w - 2 * inset;
    if (space <= 0) return;
    char disp[sizeof a->shown];
    size_t map[SCI_MAX_EXPRESSION + 1];
    const char *text = "0";
    size_t disp_len = 1;
    size_t caret = 1;
    if (a->sci.length) {
        scientific_format_expr(&a->format, a->sci.text, a->sci.length, disp, sizeof disp, map);
        text = disp;
        disp_len = txt_len(disp);
        caret = map[a->sci.caret <= a->sci.length ? a->sci.caret : a->sci.length];
    }
    im_text_style style;
    im_text_layout full;
    if (!sci_fit_layout(a, text, space, &style, &full)) {
        a->failed = true;
        return;
    }
    im_fixed bar = sci_px(a, 2) * IM_ONE;
    im_fixed extra = 0, opt = 0;
    if (a->sci.length) caret_gap_info(&style, text, disp_len, caret, bar, dpi, &extra, &opt);
    im_fixed end_pad = (a->sci.length && caret == disp_len) ? sci_px(a, 4) * IM_ONE : 0;
    im_fixed total_w = full.width + extra + end_pad;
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
    int clip_inset = sci_px(a, 5);
    int clip_x = r.x + clip_inset;
    int clip_w = r.w - 2 * clip_inset;
    im_fixed min_x = clip_x * IM_ONE;
    im_fixed base_x = (r.x + inset) * IM_ONE + spare + offset;
    bool clipped = clip_x >= 0 && clip_w > 0 && clip_x + clip_w <= viewport.width;
    if (clipped && viewport.layers) {
        if (!im_layer_push_clip_irect(viewport.layers, clip_x, 0, clip_x + clip_w, viewport.height)) {
            im_text_layout_destroy(&full);
            a->failed = true;
            return;
        }
    } else if (clipped) {
        viewport.pixels += clip_x;
        viewport.width = clip_w;
        min_x = 0;
        base_x = (inset - clip_inset) * IM_ONE + spare + offset;
    }
    im_fixed max_x = min_x + clip_w * IM_ONE;
    if (spare >= 0) base_x -= style.letter_spacing;

    im_fixed baseline = full.line_count ? full.lines[0].baseline : (full.height * 3) / 4;
    im_fixed text_y = r.y * IM_ONE + (r.h * IM_ONE - full.height) / 2;
    if (full.line_count) {
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (full.height - baseline + IM_ONE / 2) / IM_ONE;
        int line = r.y + (r.h + ascent - descent) / 2;
        text_y = line * IM_ONE - baseline;
    }

    style.color = c->ink;
    im_fixed cw = a->sci.length ? prefix_width(a, text, caret, &style) : full.width;
    if (extra > 0 && a->sci.length && caret > 0 && caret < disp_len) {
        im_text_layout left_l = {0}, right_l = {0};
        if (!im_text_layout_build(&left_l, alloc, text, caret, &style)) {
            a->failed = true;
        } else if (!im_text_layout_build(&right_l, alloc, text + caret, disp_len - caret, &style)) {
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

    im_fixed cx;
    if (a->sci.length && caret == disp_len && spare >= 0) {
        cx = max_x - bar;
    } else {
        im_fixed raw_cx = base_x + cw + opt + end_pad - bar / 2;
        cx = ((raw_cx + IM_ONE / 2) / IM_ONE) * IM_ONE;
    }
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
