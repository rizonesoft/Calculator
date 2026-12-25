#include "standard.h"
#include "../engine/text.h"
#include <impossible/clipboard.h>
#include <impossible/win_host.h>

enum { RAW_CAP = DISPLAY_DIGITS * 2 + 33, TEXT_CAP = RAW_CAP * 22 };

static bool take(const char **p, const char *end, const char *token) {
    size_t len = txt_len(token);
    if (!len || len > (size_t)(end - *p) || memcmp(*p, token, len)) return false;
    *p += len;
    return true;
}

/* Pick a ratio delimiter distinct from the user's decimal and grouping marks. */
static const char *ratio_mark(const im_number_format *f) {
    const char *marks[] = {"/", "⁄", "∕"};
    for (size_t i = 0; i < 2; i++)
        if (!txt_eq(f->decimal_sep, marks[i]) && !txt_eq(f->grouping_sep, marks[i])) return marks[i];
    return marks[2];
}

/* Validate grouping from the left, then require the last group to have the primary width. */
static int regional(const im_number_format *f, const char *p, size_t len, Num *out) {
    char raw[RAW_CAP];
    const char *end = p + len;
    size_t used = 0, run = 0;
    bool grouped = false, whole = true;
    while (p < end) {
        if (used == sizeof raw) return CALC_OVERFLOW;
        int d = 0;
        while (d < 10 && !take(&p, end, f->digits[d])) d++;
        if (d < 10 || (*p >= '0' && *p <= '9')) {
            raw[used++] = d < 10 ? (char)('0' + d) : *p++;
            run++;
            continue;
        }
        if ((!used || raw[used-1] == 'e' || raw[used-1] == 'E') &&
            (take(&p, end, f->negative_sign) || take(&p, end, "−"))) {
            raw[used++] = '-';
            continue;
        }
        if (whole && !txt_eq(f->decimal_sep, f->grouping_sep) && take(&p, end, f->grouping_sep)) {
            if (!run || !f->primary_group || (grouped ? run != f->secondary_group :
                f->secondary_group && run > f->secondary_group)) return CALC_SYNTAX;
            run = 0;
            grouped = true;
            continue;
        }
        if (whole && grouped && run != f->primary_group) return CALC_SYNTAX;
        if (take(&p, end, f->decimal_sep)) raw[used++] = '.';
        else if (take(&p, end, ratio_mark(f))) raw[used++] = '/';
        else if (*p == '+' || *p == '-') {
            raw[used++] = *p++;
            continue;
        } else if (*p == 'e' || *p == 'E' || *p == '/') raw[used++] = *p++;
        else return CALC_SYNTAX;
        whole = false;
    }
    if (whole && grouped && run != f->primary_group) return CALC_SYNTAX;
    return display_read_exchange(raw, used, out);
}

static int format_raw_regional(const im_number_format *f, const char *raw, char **text) {
    size_t cap = txt_len(raw) * sizeof f->decimal_sep + 1;
    *text = calc_alloc(cap);
    if (!*text) return CALC_MEMORY;
    size_t used = 0;
    for (const char *p = raw; *p; p++) {
        const char *part = *p == '-' ? f->negative_sign : *p == '.' ? f->decimal_sep :
                           *p == '/' ? ratio_mark(f) : f->digits[*p - '0'];
        size_t len = txt_len(part);
        memcpy(*text + used, part, len);
        used += len;
    }
    (*text)[used] = 0;
    return CALC_OK;
}

static int copy_text(Calculator *a, char **text) {
    char raw[RAW_CAP];
    if (a->page == PROGRAMMER_PAGE) {
        if (a->prog.error) return a->prog.error;
        *text = calc_alloc(96);
        if (!*text) return CALC_MEMORY;
        programmer_format_copy(&a->prog, a->prog.base, *text, 96);
        return CALC_OK;
    }
    if (a->page == SCIENTIFIC_PAGE) {
        if (!a->sci.finished) {
            size_t cap = a->sci.length * 22 + 1;
            *text = calc_alloc(cap);
            if (!*text) return CALC_MEMORY;
            scientific_format_expr(&a->format, a->sci.text, a->sci.length, *text, cap, NULL);
            return CALC_OK;
        }
        int err = display_exchange(&a->sci.ans, raw, sizeof raw);
        if (err) return err;
        return format_raw_regional(&a->format, raw, text);
    }
    Standard *s = &a->calc;
    if (s->entering) txt_set(raw, sizeof raw, s->entry);
    else {
        int err = display_exchange(&s->cur, raw, sizeof raw);
        if (err) return err;
    }
    return format_raw_regional(&a->format, raw, text);
}

static bool has_control(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c == 127) return true;
    }
    return false;
}

static const char *copy_error_message(im_clipboard_error err) {
    return err == IM_CLIPBOARD_ERR_LOST ? "Clipboard cleared; copy failed. Try again."
                                        : "Copy failed. Try again.";
}

void calculator_copy_text(im_window *window, const char *text) {
    if (!window || !window->user || !text) return;
    Calculator *a = window->user;
    size_t len = txt_len(text);
    im_host_result result;
    for (int i = 0; i < 3; i++) {
        result = im_host_clipboard_set_utf8(&a->host, text, len);
        if (result != IM_HOST_FAILED || a->clipboard_error() != IM_CLIPBOARD_ERR_BUSY) break;
    }
    if (result == IM_HOST_OK) calculator_message(window, COPIED, "Copied");
    else calculator_message(window, COPY_FAILED, copy_error_message(a->clipboard_error()));
}

void calculator_copy_value(im_window *window, const Num *value) {
    if (!window || !window->user || !value) return;
    Calculator *a = window->user;
    char raw[RAW_CAP];
    char *text = NULL;
    int err = display_exchange(value, raw, sizeof raw);
    if (!err) err = format_raw_regional(&a->format, raw, &text);
    if (err) {
        calc_free(text);
        calculator_notify(window, calc_error_text(err));
        return;
    }
    size_t len = txt_len(text);
    im_host_result result;
    /* Each Windows call waits up to 500 ms. Never replay a failed publication. */
    for (int i = 0; i < 3; i++) {
        result = im_host_clipboard_set_utf8(&a->host, text, len);
        if (result != IM_HOST_FAILED || a->clipboard_error() != IM_CLIPBOARD_ERR_BUSY) break;
    }
    calc_free(text);
    if (result == IM_HOST_OK) calculator_message(window, COPIED, "Copied");
    else calculator_message(window, COPY_FAILED, copy_error_message(a->clipboard_error()));
}

static int normalize_sci_expr(const im_number_format *f, const char *src, size_t len, char *out, size_t cap,
                              size_t *out_len) {
    const char *p = src, *end = src + len;
    bool comma_dec = f && txt_eq(f->decimal_sep, ",");
    size_t used = 0;
    while (p < end) {
        if (used + 4 >= cap) return CALC_OVERFLOW;
        int d = 0;
        while (f && d < 10 && !take(&p, end, f->digits[d])) d++;
        if (f && d < 10) {
            out[used++] = (char)('0' + d);
            continue;
        }
        if (comma_dec) {
            if (*p == ',') {
                out[used++] = '.';
                p++;
                continue;
            }
            if (*p == ';') {
                out[used++] = ',';
                p++;
                continue;
            }
        } else if (f && f->decimal_sep[0] && !txt_eq(f->decimal_sep, ".") && take(&p, end, f->decimal_sep)) {
            out[used++] = '.';
            continue;
        }
        out[used++] = *p++;
    }
    out[used] = 0;
    *out_len = used;
    return CALC_OK;
}

void calculator_clipboard(im_window *window, bool paste) {
    Calculator *a = window->user;
    bool sci = a->page == SCIENTIFIC_PAGE;
    bool prog = a->page == PROGRAMMER_PAGE;
    bool can_copy = sci ? (a->sci.finished ? !a->sci.error : a->sci.length > 0)
                  : prog ? !a->prog.error
                  : calculator_enabled(a, RESULT);
    if ((!expr_page(a) && !prog) || (!paste && !can_copy)) return;
    char *text = paste ? calc_alloc(TEXT_CAP) : NULL;
    int err = paste ? (text ? CALC_OK : CALC_MEMORY) : copy_text(a, &text);
    if (err) {
        calc_free(text);
        calculator_notify(window, calc_error_text(err));
        return;
    }
    size_t len = paste ? 0 : txt_len(text);
    im_host_result result;
    /* Each Windows call waits up to 500 ms. Never replay a failed publication. */
    for (int i = 0; i < 3; i++) {
        result = paste ? im_host_clipboard_get_utf8(&a->host, text, TEXT_CAP, &len)
                       : im_host_clipboard_set_utf8(&a->host, text, len);
        if (result != IM_HOST_FAILED || a->clipboard_error() != IM_CLIPBOARD_ERR_BUSY) break;
    }
    if (result != IM_HOST_OK || !paste) {
        calc_free(text);
        if (paste) calculator_notify(window, "Paste unavailable");
        else if (result == IM_HOST_OK) calculator_message(window, COPIED, "Copied");
        else calculator_message(window, COPY_FAILED, copy_error_message(a->clipboard_error()));
        return;
    }
    if (prog) {
        uint64_t word = 0;
        if (len >= TEXT_CAP) err = CALC_OVERFLOW;
        else err = programmer_parse_paste(&a->format, a->prog.base, a->prog.bits, a->prog.is_signed, text, len, &word);
        calc_free(text);
        if (err) {
            calculator_notify(window, calc_error_text(err));
            return;
        }
        prog_paste(&a->prog, word);
        if (a->prog_ui.expr_kind == PROG_EXPR_BINARY || a->prog_ui.expr_kind == PROG_EXPR_NOT) {
            a->prog_ui.expr_kind = PROG_EXPR_NONE;
            a->prog_ui.expr_has_right = false;
        }
        a->notice = NULL;
        programmer_present(a);
        return;
    }
    Num value = {0};
    bool sci_ctrl = sci && (!len || has_control(text, len));
    if (len >= TEXT_CAP) err = CALC_OVERFLOW;
    else if (sci_ctrl) err = CALC_SYNTAX;
    else {
        err = regional(&a->format, text, len, &value);
        if (err == CALC_SYNTAX) err = display_read_exchange(text, len, &value);
    }
    if (sci) {
        SciUndo saved_undo = a->sci_undo;
        bool had_undo = saved_undo.valid;
        a->sci_undo = (SciUndo){0};
        if (!scientific_save_undo(a)) {
            if (had_undo) a->sci_undo = saved_undo;
            calc_free(text);
            num_free(&value);
            calculator_notify(window, calc_error_text(CALC_MEMORY));
            return;
        }
        if (!err) err = sci_recall_at(&a->sci, &value);
        else if (!sci_ctrl && (err == CALC_SYNTAX || err == CALC_DIV_ZERO)) {
            char norm[SCI_MAX_EXPRESSION + 16];
            size_t norm_len = 0;
            err = normalize_sci_expr(&a->format, text, len, norm, sizeof norm, &norm_len);
            if (!err) err = sci_paste_expression(&a->sci, norm, norm_len);
        }
        calc_free(text);
        num_free(&value);
        if (err) {
            scientific_free_undo(a);
            if (had_undo) a->sci_undo = saved_undo;
            calculator_notify(window, calc_error_text(err));
            return;
        }
        if (had_undo) {
            num_free(&saved_undo.ans);
            num_free(&saved_undo.prev_ans);
        }
        a->notice = NULL;
        scientific_present(a);
        return;
    }
    calc_free(text);
    if (!err) err = std_paste(&a->calc, &value);
    num_free(&value);
    if (err) {
        calculator_notify(window, calc_error_text(err));
        return;
    }
    a->places = 0;
    a->notice = NULL;
    calculator_present_value(a);
}

static bool execute(im_menu *menu, im_menu_action action, size_t index, IM_CONTEXT void *ctx) {
    (void)menu;
    if (index || action != IM_MENU_EXECUTE) return false;
    calculator_clipboard(ctx, false);
    return true;
}

void result_menu_cancel(Calculator *a) {
    ResultMenu *m = a->result_menu;
    if (!m) return;
    im_menu_flyout_close(&m->menu);
    im_menu_context_init(&m->context, &m->menu, (im_rect){0});
}

static im_fixed logical(int px, int dpi) {
    int64_t v = (int64_t)px * 96 * IM_ONE / dpi;
    return v > INT32_MAX ? INT32_MAX : (im_fixed)v;
}

static bool prepare(im_window *w) {
    Calculator *a = w->user;
    PadRect box;
    if (!calculator_bounds(a, RESULT, &box)) return false;
    if (!a->result_menu) {
        ResultMenu *m = calc_alloc(sizeof *m);
        if (!m) return false;
        a->result_menu = m;
        im_popup_manager_init(&m->manager, a->key_alloc, 1024 * 1024, NULL, IM_PEER_NONE);
        im_popup_mgr_set_host(&m->manager, &a->host);
        m->copy = (im_menu_item){.kind=IM_MENU_COMMAND, .label="Copy", .hint="Ctrl+C", .icon=IM_ICON_NONE};
        m->menu.manager = &m->manager;
        m->menu.source = &m->copy;
        m->menu.count = 1;
        m->menu.fallback = execute;
        im_menu_context_init(&m->context, &m->menu, (im_rect){0});
    }
    ResultMenu *m = a->result_menu;
    im_appearance appearance;
    if (im_host_appearance(&a->host, &appearance) != IM_HOST_OK) im_appearance_defaults(&appearance);
    im_palette light_p = appearance.palette, dark_p = appearance.palette;
    uint32_t fallback_light = calculator_colours(&light_p, FORCE_LIGHT).flyout_opaque;
    uint32_t fallback_dark = calculator_colours(&dark_p, FORCE_DARK).flyout_opaque;
    calculator_colours(&appearance.palette, a->theme);
    int dpi = a->dpi;
    m->menu.ctx = w;
    m->copy.disabled = a->page == SCIENTIFIC_PAGE
                           ? (a->sci.finished ? a->sci.error != CALC_OK : !a->sci.length)
                           : a->page == PROGRAMMER_PAGE ? a->prog.error != CALC_OK
                           : !calculator_enabled(a, RESULT);
    m->menu.work = (im_rect){0, 0, logical(a->width, dpi), logical(a->height, dpi)};
    m->menu.options = (im_menu_options){.font=&a->regular, .alloc=a->key_alloc, .palette=appearance.palette,
        .max_width=m->menu.work.right, .max_height=m->menu.work.bottom, .text_scale=a->row.text_scale,
        .fallback_light=fallback_light, .fallback_dark=fallback_dark, .reduced_motion=true};
    im_fixed left = logical(box.x, dpi), right = logical(box.x + box.w, dpi);
    im_menu_layout layout;
    im_menu_row row;
    if (im_menu_measure(&m->menu.options, &m->copy, 1, &layout, &row) && right - layout.width > left)
        left = right - layout.width;
    m->context.keyboard_anchor = (im_rect){left, logical(box.y, dpi),
        right, logical(box.y + box.h, dpi) + 4 * IM_ONE};
    return true;
}

bool result_menu_input(im_window *w, const im_event *e, bool over_result) {
    Calculator *a = w->user;
    if (!expr_page(a) && a->page != PROGRAMMER_PAGE) return false;
    if (e->kind == IM_WINDOW_FOCUS_LOST || e->kind == IM_DPI_CHANGED || e->kind == IM_THEME_CHANGED ||
        e->kind == IM_NUMBER_FORMAT_CHANGED || (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active)) {
        result_menu_cancel(a);
        return false;
    }
    im_input_event input;
    if (!im_win_event_to_menu_input(e, &input)) return false;
    input.timestamp_ms = im_host_now_ms(&a->host);
    ResultMenu *m = a->result_menu;
    im_fixed scale = (im_fixed)((int64_t)a->dpi * IM_ONE / 96);
    if (m && m->menu.depth) {
        if (e->kind == IM_KEY_DOWN && e->key == 'C' && e->mods == IM_MOD_CTRL && !e->key_repeat) {
            im_menu_flyout_close(&m->menu);
            calculator_clipboard(w, false);
        } else if (input.device != IM_DEVICE_MOUSE &&
            im_gesture_contact_consumed(&m->context.gestures, input.pointer_id))
            im_menu_context_input(&m->context, &input, scale);
        else im_menu_flyout_input(&m->menu, &input, scale);
        return true;
    }
    if (m && (e->kind == IM_KEY_DOWN || e->kind == IM_TEXT_INPUT || e->kind == IM_TOUCH_CANCEL ||
              e->kind == IM_POINTER_CANCEL || e->kind == IM_POINTER_LEAVE)) {
        result_menu_cancel(a);
        if (a->down == RESULT && !(e->kind == IM_KEY_DOWN && e->key == 27)) a->down = NO_CONTROL;
    }
    bool key = im_menu_context_key(&input);
    if (key && a->focus != RESULT) return false;
    if (input.device == IM_DEVICE_PEN) {
        if (e->kind == IM_TOUCH_DOWN && (e->pointer_valid_mask & IM_POINTER_HAS_PEN_FLAGS) &&
            (e->pen_flags & IM_PEN_FLAG_BARREL)) input.kind = IM_INPUT_SECONDARY_DOWN;
        if (e->kind == IM_TOUCH_UP && m && m->context.secondary) input.kind = IM_INPUT_SECONDARY_UP;
    }
    bool secondary = input.kind == IM_INPUT_SECONDARY_DOWN || input.kind == IM_INPUT_SECONDARY_UP;
    if (key || (over_result && (secondary || e->kind == IM_TOUCH_DOWN))) {
        if (!prepare(w)) return key || secondary;
        m = a->result_menu;
    }
    if (!m) return false;
    if (secondary && !over_result) {
        m->context.secondary = false;
        return false;
    }
    if (!key && !secondary && !(e->kind == IM_TOUCH_DOWN && over_result) &&
        e->kind != IM_TOUCH_MOVE && e->kind != IM_TOUCH_UP && e->kind != IM_TOUCH_CANCEL) return false;
    im_menu_context_input(&m->context, &input, scale);
    if (m->menu.depth) {
        if (key) m->menu.levels[0]->menu.keyboard = true;
        a->down = NO_CONTROL;
        a->hover = NO_CONTROL;
        memset(a->held, 0, sizeof a->held);
        a->skip_text = false;
    }
    return key || secondary || m->menu.depth;
}
