#include "standard.h"
#include "../engine/text.h"
#include "engine.h"
#include <impossible/clipboard.h>
#include <impossible/win_host.h>

static int scale(const Calculator *app, int value) { return (int)((value * (int64_t)app->dpi + 48) / 96); }

int calculator_main_width_px(const Calculator *app) {
    if (app->pane.open && app->pane.docked) {
        int w = app->width - scale(app, 240);
        return w > 0 ? w : 1;
    }
    return app->width;
}

int calculator_main_width_dip(const Calculator *app) {
    int dip = (app->width * 96 + app->dpi / 2) / app->dpi;
    if (app->pane.open && app->pane.docked) dip -= 240;
    return dip > 0 ? dip : 1;
}

static bool preview_hit_active(const Calculator *app) {
    if (clipboard_pending_indicator(app)) return false;
    return app->page == SCIENTIFIC_PAGE && !app->sci.finished && !app->sci.error && app->preview_overflow > 0;
}

bool calculator_bounds(const Calculator *app, int control, PadRect *r) {
    int extra = scale(app, app->row.extra);
    int x = scale(app, 9);
    int width = calculator_main_width_px(app);
    if (control == EXPR_ROW) {
        if (clipboard_pending_indicator(app)) return false;
        if (preview_hit_active(app)) {
            int top = scale(app, standard_top(app));
            *r = (PadRect){0, top, width, scale(app, 32)};
            return r->h > 0;
        }
        if (app->page != SCIENTIFIC_PAGE || (!app->sci.finished && !app->sci.error) || !app->sci.length)
            return false;
        PadRect rb;
        if (!calculator_bounds(app, RESULT, &rb)) return false;
        int top = scale(app, standard_top(app));
        *r = (PadRect){0, top, width, rb.y - top};
        return r->h > 0;
    }
    if (control >= MODE && control <= HISTORY) {
        for (int i = 0; i < app->row.count; ++i) {
            const RowItem *item = &app->row.items[i];
            if (item->control == control) {
                *r = row_bounds(item, app->dpi);
                return true;
            }
        }
        return false;
    }
    if (app->page == PROGRAMMER_PAGE) return programmer_bounds(app, control, r);
    if (!expr_page(app)) return false;
    if (app->page == SMALL_PAGE) {
        if (control != RESULT)
            return pad_rect(PAD_SMALL, control, width, scale(app, pages[SMALL_PAGE].height), app->dpi, r);
        *r = (PadRect){x, scale(app, 56), width - 2 * x, scale(app, 100) - scale(app, 56)};
        return true;
    }
    switch (control) {
    case RESULT:
        *r = (PadRect){x, extra + scale(app, 96), width - 2 * x, scale(app, 154) - scale(app, 96)};
        break;
    default:
        if (!pad_rect(active_pad(app), control, width, app->height - extra, app->dpi, r)) return false;
        r->y += extra;
    }
    return true;
}

/* A control's box, its shadow and the focus ring around it. */
static Area ringed(const Calculator *a, int control) {
    PadRect r;
    if (!calculator_bounds(a, control, &r)) return (Area){0};
    int ring = scale(a, 3) + 1;
    return (Area){r.x - ring, r.y - ring, r.x + r.w + ring, r.y + r.h + ring};
}

/* All that a control can draw. */
Area calculator_extent(const Calculator *a, int control) {
    if (control == RESULT) {
        PadRect r;
        if (!calculator_bounds(a, RESULT, &r)) return (Area){0};
        /* The expression above scrolls with the result. Tall scripts pass their line, so leave room. */
        int spare = scale(a, 8);
        /* The small window has no room above it, and its keys begin right below. */
        if (a->page == SMALL_PAGE) {
            int ring = scale(a, 3) + 1;
            return (Area){r.x - ring, scale(a, standard_top(a)), r.x + r.w + ring, r.y + r.h + ring};
        }
        return (Area){0, scale(a, standard_top(a)) - spare, calculator_main_width_px(a), r.y + r.h + spare};
    }
    return ringed(a, control);
}

static bool key_enabled(const Calculator *app, StdKey key) {
    if (key == STD_KEY_MC) return std_has_memory(&app->calc);
    if (key == STD_KEY_MR) return !app->calc.error && std_has_memory(&app->calc);
    return !app->calc.error || key <= STD_KEY_POINT || key == STD_KEY_BACKSPACE || key == STD_KEY_CE ||
           key == STD_KEY_C;
}

bool calculator_enabled(const Calculator *app, int control) {
    PadRect box;
    if (control == EXPR_ROW)
        return !clipboard_pending_indicator(app) && app->page == SCIENTIFIC_PAGE &&
               (((app->sci.finished || app->sci.error) && app->sci.length > 0) || preview_hit_active(app));
    if (control == SCI_UNDO) return scientific_undo_enabled(app);
    if (control == SCI_REDO) return scientific_redo_enabled(app);
    if (control >= MODE && control <= HISTORY) return calculator_bounds(app, control, &box);
    if (app->page == PROGRAMMER_PAGE) return programmer_enabled(app, control);
    if (app->page == SCIENTIFIC_PAGE) return scientific_enabled(app, control);
    if (!standard_page(app)) return false;
    if (control == RESULT) return !app->calc.error && !app->unfinished;

    const PadKey *key = pad_key(standard_pad(app), control);
    return key && key_enabled(app, (StdKey)key->action);
}

/* Where a control takes a press: its box, and in the title bar of the small window the whole 32 points of the bar. */
bool calculator_target(const Calculator *app, int control, PadRect *r) {
    if (!calculator_bounds(app, control, r)) return false;
    if (app->page == SMALL_PAGE && control == PAGE_ACTION) {
        r->y = 0;
        r->h = scale(app, 32);
    } else if (control == RESULT && preview_hit_active(app)) {
        /* Keep EXPR_ROW's 32 DIP editing target non-overlapping with RESULT. */
        int split_y = scale(app, standard_top(app) + 32);
        int bottom = r->y + r->h;
        if (split_y > r->y && split_y < bottom) {
            r->y = split_y;
            r->h = bottom - split_y;
        }
    }
    return true;
}

static int hit(Calculator *app, int x, int y) {
    if (app->page == PROGRAMMER_PAGE) return programmer_hit(app, x, y);
    for (int i = 0; i <= HISTORY; i++) {
        PadRect r;
        if (calculator_target(app, i, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    PadRect er;
    if (calculator_enabled(app, EXPR_ROW) && calculator_bounds(app, EXPR_ROW, &er) &&
        x >= er.x && x < er.x + er.w && y >= er.y && y < er.y + er.h)
        return EXPR_ROW;
    return NO_CONTROL;
}

static bool digit(char c) { return c >= '0' && c <= '9'; }

static bool boundary(const im_number_format *f, size_t remaining) {
    if (!f->primary_group || remaining < f->primary_group) return false;
    remaining -= f->primary_group;
    return !remaining || (f->secondary_group && remaining % f->secondary_group == 0);
}

/* Only group integer runs. Fraction and exponent digits still use the same host snapshot. */
void calculator_format_text(const im_number_format *f, const char *p, char *out, size_t cap) {
    const char *integer_end = p;
    bool fraction = false;
    size_t used = 0;
    *out = 0;
    while (*p) {
        char c = *p++;
        char literal[] = {c, 0};
        const char *text = literal;
        if (digit(c)) {
            if (!fraction && p > integer_end) {
                integer_end = p;
                while (digit(*integer_end)) integer_end++;
            }
            text = f->digits[c - '0'];
        } else {
            if (c == '-') text = "−";
            if (c == '.') text = f->decimal_sep;
            fraction = c == '.' || c == 'e' || c == 'E' ||
                       (fraction && (c == '-' || c == '+'));
        }
        txt_set(out + used, cap - used, text);
        used += txt_len(out + used);
        if (p < integer_end && boundary(f, (size_t)(integer_end - p))) {
            txt_set(out + used, cap - used, f->grouping_sep);
            used += txt_len(out + used);
        }
    }
}

void calculator_format_value(const im_number_format *f, const Num *value, int places, char *out, size_t cap) {
    if (!cap) return;
    out[0] = 0;
    if (!value) return;
    char raw[NUM_TEXT_MAX + STD_ENTRY_DIGITS + 1];
    if (num_to_text(value, raw, sizeof raw) != CALC_OK) return;
    if (places > 0) {
        size_t i = raw[0] == '-';
        while (raw[i] >= '0' && raw[i] <= '9') i++;
        if (raw[i] == '.' || !raw[i]) {
            if (!raw[i]) txt_cat_char(raw, sizeof raw, '.');
            while (txt_len(raw) - i - 1 < (size_t)places && txt_len(raw) + 1 < sizeof raw)
                txt_cat_char(raw, sizeof raw, '0');
        }
    }
    calculator_format_text(f, raw, out, cap);
}

void calculator_present_value(Calculator *app) {
    Standard *s = &app->calc;
    app->revision++;
    app->unfinished = false;
    app->scroll = app->overflow = app->expression_overflow = 0;
    app->show_leading = !s->entering && !s->error;
    char raw[NUM_TEXT_MAX + STD_ENTRY_DIGITS + 1];
    txt_set(raw, sizeof raw, s->display);
    if (!s->entering && !s->error && app->places) {
        size_t i = raw[0] == '-';
        while (raw[i] >= '0' && raw[i] <= '9')
            i++;
        if (raw[i] == '.' || !raw[i]) {
            if (!raw[i]) txt_cat_char(raw, sizeof raw, '.');
            while (txt_len(raw) - i - 1 < (size_t)app->places)
                txt_cat_char(raw, sizeof raw, '0');
        }
    }
    im_number_format fmt = calculator_effective_format(app);
    if (s->error)
        txt_set(app->shown, sizeof app->shown, s->display);
    else
        calculator_format_text(&fmt, raw, app->shown, sizeof app->shown);
    calculator_format_text(&fmt, s->expression, app->expression, sizeof app->expression);
}

im_number_format calculator_effective_format(const Calculator *a) {
    im_number_format fmt = a->format;
    if (!a->grouping) fmt.primary_group = fmt.secondary_group = 0;
    return fmt;
}

void calculator_system_numbers(Calculator *a) {
    clipboard_cancel(a);
    im_host_number_format(&a->host, &a->format);
    calculator_number_fonts(a);
    a->revision++;
    if (a->unfinished) {
        im_number_format fmt = calculator_effective_format(a);
        calculator_format_text(&fmt, a->calc.expression, a->expression, sizeof a->expression);
    } else if (a->page == PROGRAMMER_PAGE)
        programmer_present(a);
    else if (a->page == SCIENTIFIC_PAGE)
        scientific_present(a);
    else
        calculator_present_value(a);
}

static bool matches(const char *text, uint32_t cp) {
    uint32_t first;
    size_t len = txt_len(text);
    return len && im_utf8_decode(text, len, &first) == len && first == cp;
}

static uint32_t number_input(const im_number_format *f, uint32_t cp) {
    for (unsigned i = 0; i < 10; i++)
        if (matches(f->digits[i], cp)) return '0' + i;
    uint32_t decimal;
    if (im_utf8_decode(f->decimal_sep, txt_len(f->decimal_sep), &decimal) && decimal == cp) return '.';
    if (cp == 0x2212 || matches(f->negative_sign, cp)) return '-';
    return cp;
}

void calculator_notify(im_window *window, const char *text) {
    calculator_message(window, INFO, text);
}

bool calculator_loss_notice_active(const Calculator *app, uint32_t now) {
    return app && app->notice && app->notice_kind == COPY_LOST &&
           (app->clip_loss_unpainted || (int32_t)(now - app->notice_until) < 0);
}

void calculator_clear_notice(Calculator *app) {
    if (!app) return;
    uint32_t now = im_host_now_ms(&app->host);
    if (calculator_loss_notice_active(app, now)) return;
    app->notice = NULL;
    app->clip_loss_unpainted = false;
}

void calculator_message(im_window *window, NoticeKind kind, const char *text) {
    Calculator *app = window->user;
    uint32_t now = im_host_now_ms(&app->host);
    bool incoming_loss = kind == COPY_LOST;
    bool active_loss = calculator_loss_notice_active(app, now);
    if (active_loss && !incoming_loss) {
        if (text) im_host_announce(&app->host, text);
        return;
    }
    app->notice_kind = kind;
    app->notice = text;
    app->notice_gen++;
    app->clip_loss_unpainted = incoming_loss;
    uint32_t delay = ((kind == INFO || kind == COPIED) && clipboard_pending(app)) ? 500
                   : (kind == COPIED ||
                      (kind == INFO && text && (txt_eq(text, "Copy cancelled") || txt_eq(text, "Paste cancelled"))))
                         ? 900
                         : 1200;
    app->notice_until = now + delay;
    if (text) im_host_announce(&app->host, text);
}

static void press(im_window *window, StdKey key);

static void activate(im_window *window, int control) {
    Calculator *app = window->user;
    if (!calculator_enabled(app, control)) return;
    if (control >= MODE && control <= HISTORY) {
        if (control == PAGE_ACTION && app->page == SCIENTIFIC_PAGE) {
            SciUndo snap = {0};
            if (!scientific_capture_undo(app, &snap, "angle change")) {
                calculator_notify(window, calc_error_text(CALC_MEMORY));
                return;
            }
            Angle old = app->sci.angle;
            sci_set_angle(&app->sci, old == ANGLE_DEG ? ANGLE_RAD : ANGLE_DEG);
            FirstRow row;
            if (!calculator_row(app, app->page, app->row.width, app->row.text_scale, &row)) {
                scientific_restore_snapshot_direct(app, &snap);
                return;
            }
            app->row = row;
            scientific_commit_if_changed(app, &snap);
            scientific_present(app);
            calculator_reconcile_sci_focus(app);
            result_menu_refresh(window);
            scientific_tooltip_refresh(app);
        } else if (control == SCI_UNDO && app->page == SCIENTIFIC_PAGE) {
            (void)scientific_restore_undo(window);
        } else if (control == SCI_REDO && app->page == SCIENTIFIC_PAGE) {
            (void)scientific_restore_redo(window);
        } else if (control == HISTORY) {
            side_pane_toggle(window);
        } else if (control == PAGE_ACTION && standard_page(app)) {
            bool focused = app->focus == PAGE_ACTION;
            if (!calculator_small(window, app->page == STANDARD_PAGE))
                calculator_notify(window, app->page == STANDARD_PAGE ? "Keep on top failed" : "Full view failed");
            if (focused) app->focus = PAGE_ACTION;
        } else if (app->page == STANDARD_PAGE) {
            calculator_notify(window, control == MODE ? "Navigation unavailable" : "History unavailable");
        }
        app->command = control;
        return;
    }
    if (control == RESULT) {
        if (app->page == SCIENTIFIC_PAGE && !app->sci.finished) return;
        calculator_clipboard(window, false);
        return;
    }
    if (app->page == PROGRAMMER_PAGE) {
        programmer_activate(window, control);
        return;
    }
    if (app->page == SCIENTIFIC_PAGE) {
        scientific_press(window, control);
        return;
    }
    press(window, (StdKey)pad_key(standard_pad(app), control)->action);
}

static void press(im_window *window, StdKey key) {
    Calculator *app = window->user;
    Standard *s = &app->calc;
    int places = app->places;
    if ((key == STD_KEY_MS || key == STD_KEY_MPLUS || key == STD_KEY_MMINUS) && s->entering) {
        const char *p = s->entry;
        while (*p && *p != '.') p++;
        places = *p ? (int)txt_len(p + 1) : 0;
    } else if (key == STD_KEY_EQUALS && s->entering && s->pending == STD_OP_MULTIPLY) {
        const char *p = s->entry;
        while (*p && *p != '.')
            p++;
        if (*p) places = (int)txt_len(p + 1);
    } else if (key != STD_KEY_EQUALS && key != STD_KEY_MC && key != STD_KEY_MS && key != STD_KEY_MPLUS &&
               key != STD_KEY_MMINUS)
        places = 0;
    const HistoryEntry *prev_hist = history_get(&app->history, 0);
    int prev_mem = s->memory->count;
    int err = std_key(s, key);
    if (err == CALC_UNFINISHED) {
        app->unfinished = true;
        app->revision++;
        app->notice = NULL;
        txt_set(app->shown, sizeof app->shown, calc_error_text(err));
        return;
    }
    if (err && (err == CALC_MEMORY || !s->error)) {
        calculator_notify(window, calc_error_text(err));
        return;
    }
    if (!s->error) {
        uint8_t p = (uint8_t)(places > NUM_SHOWN_DIGITS ? NUM_SHOWN_DIGITS : places);
        if (key == STD_KEY_EQUALS && p && history_get(&app->history, 0) != prev_hist)
            history_set_places(&app->history, 0, p);
        if (key == STD_KEY_MS)
            memory_set_places(s->memory, 0, p);
        if ((key == STD_KEY_MPLUS || key == STD_KEY_MMINUS) && s->memory->count > 0 &&
            (!prev_mem || p > memory_places(s->memory, 0)))
            memory_set_places(s->memory, 0, p);
    }
    if (history_get(&app->history, 0) != prev_hist || key == STD_KEY_MC || key == STD_KEY_MS ||
        key == STD_KEY_MPLUS || key == STD_KEY_MMINUS) {
        calculator_bump_list(app);
        side_pane_on_list_mutation(window);
    }
    app->notice = NULL;
    app->places = places;
    app->scroll = 0;
    calculator_present_value(app);
}

static void cancel(Calculator *app) {
    app->down = NO_CONTROL;
    app->pointer = 0;
    app->repeated = false;
    app->repeat_at = 0;
    app->preview_dragging = false;
    app->hint_dragging = false;
}

void calculator_cancel(Calculator *a) {
    result_menu_cancel(a);
    programmer_menu_cancel(a);
    scientific_tooltip_dismiss(a);
    if (!a->switching_small) clipboard_cancel(a);
    cancel(a);
    a->hover = NO_CONTROL;
    memset(a->held, 0, sizeof a->held);
    a->skip_text = false;
}

static bool move_key(Calculator *a, int arrow) {
    bool small = a->page == SMALL_PAGE;
    bool sci = a->page == SCIENTIFIC_PAGE;
    int first = small || a->focus < 5 ? 0 : 5;
    int columns = small ? 4 : first == 0 ? 5 : sci ? 6 : 4;
    int rows = small ? 5 : first == 0 ? 1 : sci ? 7 : 6;
    int row = (a->focus - first) / columns, col = (a->focus - first) % columns;
    int dx = (arrow == 39) - (arrow == 37), dy = (arrow == 40) - (arrow == 38);
    for (int i = 0; i < (dx ? columns : rows); ++i) {
        col = (col + dx + columns) % columns;
        row = (row + dy + rows) % rows;
        int next = first + row * columns + col;
        if (calculator_enabled(a, next)) {
            a->focus = next;
            return true;
        }
    }
    return false;
}

static bool traverse(Calculator *a, bool back, bool row_only) {
    if (a->page == PROGRAMMER_PAGE && !row_only) return programmer_traverse(a, back);
    int order[HISTORY + 2] = {MODE, PAGE_ACTION, SCI_UNDO, SCI_REDO, HISTORY, RESULT};
    int keys = expr_page(a) ? pad_count(active_pad(a)) : 0;
    for (int i = 0; i < keys; i++)
        order[i + 6] = i;
    int count = row_only ? 5 : 6 + keys;
    int at = back ? 0 : count - 1;
    for (int i = 0; i < count; i++)
        if (order[i] == a->focus) at = i;
    for (int i = 0; i < count; i++) {
        at = (at + (back ? count - 1 : 1)) % count;
        if (calculator_enabled(a, order[at])) {
            a->focus = order[at];
            return true;
        }
    }
    return false;
}

void calculator_reconcile_sci_focus(Calculator *a) {
    if (a->page != SCIENTIFIC_PAGE) return;
    if ((a->focus == SCI_UNDO || a->focus == SCI_REDO) && !calculator_enabled(a, a->focus)) {
        int other = a->focus == SCI_UNDO ? SCI_REDO : SCI_UNDO;
        if (calculator_enabled(a, other)) a->focus = other;
        else if (!traverse(a, false, true)) a->focus = HISTORY;
    }
}

static bool blocked_text(const Calculator *a, uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') cp -= 'a' - 'A';
    if (cp >= '0' && cp <= '9' && a->blocked[96 + cp - '0']) return true;
    return cp < 128 && a->blocked[cp];
}

static bool request_repeat(im_window *w, uint32_t delay) {
    return !w->state || im_window_request_frame(w, delay);
}

static bool repeats(const Calculator *a, int control) {
    if (a->page == PROGRAMMER_PAGE) return programmer_repeats(a, control);
    if (a->page == SCIENTIFIC_PAGE) return scientific_repeats(a, control);
    const PadKey *k = pad_key(standard_pad(a), control);
    return k && (k->action <= STD_KEY_9 || k->action == STD_KEY_BACKSPACE);
}

/* The SDK owns one frame timer. A hold, a notice, and a pending clipboard retry can all be pending. */
void calculator_schedule_next(im_window *w) {
    Calculator *a = w->user;
    uint32_t now = im_host_now_ms(&a->host), delay_ms, pmenu_delay, pane_delay, clip_delay, tip_delay;
    bool menu = a->result_menu && im_gesture_next_deadline_ms(&a->result_menu->context.gestures, now, &delay_ms);
    bool pmenu = programmer_menu_next_deadline_ms(a, now, &pmenu_delay);
    bool pane = side_pane_next_deadline_ms(w, now, &pane_delay);
    bool clip = clipboard_next_deadline_ms(a, now, &clip_delay);
    bool tip = scientific_tooltip_next_deadline_ms(a, now, &tip_delay);
    if (!menu && !pmenu && !pane && !clip && !tip && !a->notice && !repeats(a, a->down)) {
        if (w->state && w->frame_timer_active) im_window_cancel_frame(w);
        return;
    }
    int32_t wait = a->notice ? (int32_t)(a->notice_until - now) : INT32_MAX;
    if (menu && (int32_t)delay_ms < wait) wait = (int32_t)delay_ms;
    if (pmenu && (int32_t)pmenu_delay < wait) wait = (int32_t)pmenu_delay;
    if (pane && (int32_t)pane_delay < wait) wait = (int32_t)pane_delay;
    if (clip && (int32_t)clip_delay < wait) wait = (int32_t)clip_delay;
    if (tip && (int32_t)tip_delay < wait) wait = (int32_t)tip_delay;
    int32_t hold = (int32_t)(a->repeat_at - now);
    if (repeats(a, a->down) && hold < wait) wait = hold;
    uint32_t delay = wait > 0 ? (uint32_t)wait : 1;
    if (!a->schedule(w, delay) && !a->schedule(w, delay)) {
        cancel(a);
        if (clipboard_pending(a)) clipboard_on_schedule_failed(w);
        else if (a->notice && a->notice == a->clip_notice_keep) a->clip_notice_keep = NULL;
        else a->notice = NULL;
    }
}

static void stop_repeat(Calculator *a) {
    if (repeats(a, a->down)) cancel(a);
    if (a->held[8]) a->blocked[8] = true;
}

/* What a person can see of the window. An input draws only the controls whose look it changed. */
typedef struct {
    uint8_t control[HISTORY + 1];
    Page page;
    Angle angle;
    unsigned revision;
    im_fixed scroll;
    const char *notice;
    const char *clip_indicator;
    NoticeKind kind;
    uint32_t notice_gen;
    bool menu, pmenu, leading, live_preview, preview_show_leading;
    im_fixed preview_scroll, preview_overflow;
    bool pane_open, pane_docked, pane_focus, pane_disabled, pane_arith_disabled;
    bool prog_bits_view, prog_signed, prog_shift_arith, prog_rotate_carry, grouping;
    int prog_base, prog_bits, prog_hover, prog_down, prog_focus;
    uint8_t pmenu_state;
    im_rect pmenu_box;
    PaneTab pane_tab;
    PanePart pane_hover, pane_down, pane_focus_part;
    int pane_hover_idx, pane_down_idx, pane_focus_idx, pane_actions_idx;
    im_fixed pane_scroll_y;
    uint64_t list_gen;
    size_t menu_hover, menu_pressed, menu_focus;
    bool menu_captured, menu_keyboard;
    im_rect box;   /* and the place of that menu */
    uint8_t menu_count, menu_disabled;
    char menu_undo[64], menu_redo[64];
    bool tip_open;
    int tip_target;
    im_rect tip_rect;
    char tip_text[128];
} Look;

static Look look(const Calculator *a) {
    Look seen = {.page = a->page, .angle = a->sci.angle, .revision = a->revision, .scroll = a->scroll, .notice = a->notice,
                 .clip_indicator = clipboard_pending_indicator(a),
                 .kind = a->notice_kind, .notice_gen = a->notice_gen, .leading = a->show_leading,
                 .live_preview = a->live_preview, .preview_show_leading = a->preview_show_leading,
                 .preview_scroll = a->preview_scroll, .preview_overflow = a->preview_overflow,
                 .menu = a->result_menu && a->result_menu->menu.depth,
                 .pmenu = programmer_menu_box(a, NULL),
                 .prog_bits_view = a->prog_ui.bits_view, .prog_signed = a->prog.is_signed,
                 .prog_shift_arith = a->prog_ui.shift_arithmetic, .prog_rotate_carry = a->prog_ui.rotate_carry,
                 .grouping = a->grouping,
                 .prog_base = a->prog.base, .prog_bits = a->prog.bits,
                 .prog_hover = a->hover, .prog_down = a->down, .prog_focus = a->focus,
                 .pmenu_state = programmer_menu_state(a),
                 .pane_open = a->pane.open, .pane_docked = a->pane.docked, .pane_focus = a->pane.has_focus,
                 .pane_disabled = a->history.disabled,
                 .pane_arith_disabled = side_pane_memory_arith_disabled(a),
                 .pane_tab = a->pane.tab,
                 .pane_hover = a->pane.hover_part, .pane_down = a->pane.down_part,
                 .pane_focus_part = a->pane.focus_part, .pane_hover_idx = a->pane.hover_index,
                 .pane_down_idx = a->pane.down_index, .pane_focus_idx = a->pane.focus_index,
                 .pane_actions_idx = a->pane.actions_index,
                 .pane_scroll_y = a->pane.scroll.scroller.axis[IM_SCROLLER_Y].offset,
                 .list_gen = a->list_gen};
    for (int i = 0; i <= HISTORY; i++) {
        const PadKey *k = a->page == SCIENTIFIC_PAGE ? NULL : pad_key(standard_pad(a), i);
        bool chosen = k && a->calc.after_op && (int)a->calc.pending == k->action - STD_KEY_ADD + STD_OP_ADD;
        seen.control[i] = (uint8_t)(calculator_enabled(a, i) | (a->hover == i) << 1 | (a->down == i) << 2 |
                                    (a->focus == i) << 3 | chosen << 4);
    }
    if (seen.menu) {
        const im_menu_level *level = a->result_menu->menu.levels[0];
        const im_menu *m = &level->menu;
        seen.menu_hover = m->hover;
        seen.menu_pressed = m->pressed;
        seen.menu_focus = m->focus;
        seen.menu_captured = (m->captured || m->pressed_key);
        seen.menu_keyboard = m->keyboard;
        seen.box = level->bounds;
        seen.menu_count = (uint8_t)a->result_menu->item_count;
        for (size_t i = 0; i < a->result_menu->item_count && i < 4; i++)
            if (a->result_menu->items[i].disabled) seen.menu_disabled |= (uint8_t)(1u << i);
        txt_set(seen.menu_undo, sizeof seen.menu_undo, a->result_menu->undo_label);
        txt_set(seen.menu_redo, sizeof seen.menu_redo, a->result_menu->redo_label);
    }
    if (a->page == SCIENTIFIC_PAGE && a->sci_tip.tip.is_open) {
        seen.tip_open = true;
        seen.tip_target = a->sci_tip.target;
        seen.tip_rect = a->sci_tip.tip.placed_rect;
        txt_set(seen.tip_text, sizeof seen.tip_text, a->sci_tip.text);
    }
    if (seen.pmenu) programmer_menu_box(a, &seen.pmenu_box);
    return seen;
}

/* The box of the open menu. Its shadow stays as it is while it is open. */
static bool ask_menu(im_window *w, im_rect box) {
    Calculator *a = w->user;
    int64_t dpi = a->dpi, one = 96 * IM_ONE;
    int right = (int)(box.right * dpi / one) + 1, bottom = (int)(box.bottom * dpi / one) + 1;
    return a->invalidate(w, (int)(box.left * dpi / one), (int)(box.top * dpi / one), right < a->width ? right : a->width,
                         bottom < a->height ? bottom : a->height);
}

typedef enum { SAME, PARTS, ALL } Change;

/* Ask for the changed parts. A menu that opens or closes has a shadow, and another page draws its own body. */
static Change ask(im_window *w, const Look *old) {
    Calculator *a = w->user;
    Look now = look(a);
    bool readout = now.revision != old->revision || now.scroll != old->scroll || now.notice != old->notice ||
                   now.clip_indicator != old->clip_indicator ||
                   now.kind != old->kind || now.notice_gen != old->notice_gen || now.leading != old->leading ||
                   now.live_preview != old->live_preview ||
                   now.preview_show_leading != old->preview_show_leading ||
                   now.preview_scroll != old->preview_scroll ||
                   now.preview_overflow != old->preview_overflow;
    if (now.page != old->page || now.angle != old->angle || now.menu != old->menu ||
        now.pmenu != old->pmenu || now.pmenu_state != old->pmenu_state ||
        now.tip_open != old->tip_open || now.tip_target != old->tip_target ||
        memcmp(&now.tip_rect, &old->tip_rect, sizeof now.tip_rect) ||
        !txt_eq(now.tip_text, old->tip_text) ||
        now.menu_count != old->menu_count || now.menu_disabled != old->menu_disabled ||
        !txt_eq(now.menu_undo, old->menu_undo) || !txt_eq(now.menu_redo, old->menu_redo) ||
        now.pane_open != old->pane_open || now.pane_docked != old->pane_docked ||
        now.prog_bits_view != old->prog_bits_view || now.prog_signed != old->prog_signed ||
        now.prog_shift_arith != old->prog_shift_arith || now.prog_rotate_carry != old->prog_rotate_carry ||
        now.grouping != old->grouping || now.prog_base != old->prog_base || now.prog_bits != old->prog_bits ||
        memcmp(&now.box, &old->box, sizeof now.box) ||
        memcmp(&now.pmenu_box, &old->pmenu_box, sizeof now.pmenu_box) ||
        (a->page == PROGRAMMER_PAGE && readout) ||
        (readout && !expr_page(a)))
        return ALL;
    Change change = SAME;
    if (a->page == PROGRAMMER_PAGE &&
        (now.prog_hover != old->prog_hover || now.prog_down != old->prog_down || now.prog_focus != old->prog_focus)) {
        int changed[6] = {old->prog_hover, now.prog_hover, old->prog_down, now.prog_down, old->prog_focus, now.prog_focus};
        for (int i = 0; i < 6; i++) {
            int ctl = changed[i];
            if (ctl == NO_CONTROL || ctl <= HISTORY) continue;
            bool dup = false;
            for (int j = 0; j < i; j++)
                if (changed[j] == ctl) { dup = true; break; }
            if (dup) continue;
            Area part = ringed(a, ctl);
            if (part.left >= part.right || !a->invalidate(w, part.left, part.top, part.right, part.bottom))
                return ALL;
            change = PARTS;
        }
    }
    bool pane_changed = now.pane_open && old->pane_open &&
                        (now.pane_tab != old->pane_tab || now.pane_focus != old->pane_focus ||
                         now.pane_disabled != old->pane_disabled ||
                         now.pane_arith_disabled != old->pane_arith_disabled ||
                         now.pane_hover != old->pane_hover ||
                         now.pane_down != old->pane_down || now.pane_focus_part != old->pane_focus_part ||
                         now.pane_hover_idx != old->pane_hover_idx || now.pane_down_idx != old->pane_down_idx ||
                         now.pane_focus_idx != old->pane_focus_idx || now.pane_actions_idx != old->pane_actions_idx ||
                         now.pane_scroll_y != old->pane_scroll_y || now.list_gen != old->list_gen);
    for (int i = 0; i <= HISTORY; i++) {
        if (now.control[i] == old->control[i] && !(i == RESULT && readout)) continue;
        /* A hover or a press on the result leaves the text above it as it is. */
        Area part = i == RESULT && !readout ? ringed(a, i) : calculator_extent(a, i);
        PadRect box;
        if (i == RESULT && a->page == SMALL_PAGE && now.control[i] == old->control[i] &&
            calculator_bounds(a, i, &box)) {
            /* Only a change of the focus reaches the sides of a new number. */
            part.left = box.x;
            part.right = box.x + box.w;
        }
        if (part.left >= part.right) continue;
        if (!a->invalidate(w, part.left, part.top, part.right, part.bottom)) return ALL;
        change = PARTS;
    }
    if (pane_changed) {
        int pl = (int)(((int64_t)a->pane.bounds.left * a->dpi) / (96 * IM_ONE));
        int pt = (int)(((int64_t)a->pane.bounds.top * a->dpi) / (96 * IM_ONE));
        int pr = (int)(((int64_t)a->pane.bounds.right * a->dpi + 96 * IM_ONE - 1) / (96 * IM_ONE));
        int pb = (int)(((int64_t)a->pane.bounds.bottom * a->dpi + 96 * IM_ONE - 1) / (96 * IM_ONE));
        if (pl < 0) pl = 0;
        if (pt < 0) pt = 0;
        if (pr > a->width) pr = a->width;
        if (pb > a->height) pb = a->height;
        if (pr > pl && pb > pt) {
            if (!a->invalidate(w, pl, pt, pr, pb)) return ALL;
            change = PARTS;
        }
    }
    if (now.menu &&
        (now.menu_hover != old->menu_hover || now.menu_pressed != old->menu_pressed ||
         now.menu_focus != old->menu_focus || now.menu_captured != old->menu_captured ||
         now.menu_keyboard != old->menu_keyboard)) {
        if (!ask_menu(w, now.box)) return ALL;
        change = PARTS;
    }
    return change;
}

static void sync_list_gen(im_window *window) {
    Calculator *a = window->user;
    uint64_t g = a->history.gen + (a->calc.memory ? a->calc.memory->gen : 0);
    if (g != a->list_gen) {
        a->list_gen = g;
        side_pane_on_list_mutation(window);
    }
}

void calculator_bump_list(Calculator *app) {
    app->list_gen = app->history.gen + (app->calc.memory ? app->calc.memory->gen : 0);
    if (app->calc.memory && app->calc.memory->gen != app->mem_gen_seen) {
        app->mem_gen_seen = app->calc.memory->gen;
        scientific_prune_stale_memory(app);
    }
}

void calculator_tick(im_window *window) {
    Calculator *app = window->user;
    sync_list_gen(window);
    Look old = look(app);
    uint32_t now = im_host_now_ms(&app->host);
    bool changed = app->notice && (int32_t)(now - app->notice_until) >= 0;
    if (changed) {
        app->notice = NULL;
        app->clip_loss_unpainted = false;
    }
    if (clipboard_tick(window, now)) changed = true;
    if (scientific_tooltip_tick(window, now)) changed = true;
    if (app->result_menu && im_menu_context_frame(&app->result_menu->context, now) &&
        app->result_menu->menu.depth) {
        result_menu_sync_peers(app->result_menu);
        cancel(app);
        changed = true;
    }
    if (programmer_menu_tick(window, now)) changed = true;
    if (side_pane_tick(window, now)) changed = true;
    if (repeats(app, app->down) && (int32_t)(now - app->repeat_at) >= 0) {
        changed = true;
        activate(window, app->down);
        app->repeated = true;
        app->repeat_at = now + 75;
    }
    int down = app->down;
    const char *notice = app->notice;
    uint32_t notice_until = app->notice_until;
    calculator_schedule_next(window);
    changed = changed || down != app->down || notice != app->notice || notice_until != app->notice_until;
    if (changed && ask(window, &old) == ALL)
        app->invalidate(window, 0, 0, app->width, app->height);
}

static bool hint_drag_active(const Calculator *a) {
    return a->page == SCIENTIFIC_PAGE && !a->sci.finished && a->sci.error && a->overflow > 0;
}

/* Nothing is there that Escape, which is C, would clear. */
static bool blank(const Standard *s) { return !s->error && !s->expression[0] && txt_eq(s->display, "0"); }

static bool dispatch(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    if ((e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP) &&
        e->pointer_kind == IM_POINTER_KIND_MOUSE && e->mouse_button != IM_MOUSE_BUTTON_PRIMARY)
        return false;
    int target = hit(a, e->x, e->y);
    switch (e->kind) {
    case IM_NUMBER_FORMAT_CHANGED:
        calculator_system_numbers(a);
        return true;
    case IM_THEME_CHANGED:
        stop_repeat(a);
        cancel(a);
        /* Leave this unhandled so the SDK invalidates the entire window. */
        return false;
    case IM_DISPLAYS_CHANGED:
    case IM_WINDOW_MOVED:
        return true;
    case IM_TOUCH_DOWN:
    case IM_POINTER_DOWN:
        if (target == RESULT && hint_drag_active(a)) {
            if (a->down != NO_CONTROL) {
                cancel(a);
                return true;
            }
            a->down = target;
            a->pointer = e->pointer_id;
            a->hint_dragging = true;
            a->hint_drag_start_x = e->x;
            a->hint_drag_start_scroll = a->scroll;
            return true;
        }
        if (target == EXPR_ROW && preview_hit_active(a)) {
            if (a->down != NO_CONTROL) {
                cancel(a);
                return true;
            }
            a->down = target;
            a->pointer = e->pointer_id;
            a->preview_dragging = true;
            a->preview_drag_start_x = e->x;
            a->preview_drag_start_scroll = a->preview_scroll;
            return true;
        }
        if (a->held[8]) a->blocked[8] = true;
        a->focus = NO_CONTROL;
        if (a->down != NO_CONTROL) {
            cancel(a);
            return true;
        }
        if (!calculator_enabled(a, target)) return true;
        a->down = target;
        a->pointer = e->pointer_id;
        if (repeats(a, target)) a->repeat_at = im_host_now_ms(&a->host) + 450;
        return true;
    case IM_TOUCH_MOVE:
    case IM_POINTER_MOVE:
        if (a->hint_dragging && a->pointer == e->pointer_id && hint_drag_active(a)) {
            im_fixed delta = (im_fixed)(e->x - a->hint_drag_start_x) * IM_ONE;
            im_fixed next = a->hint_drag_start_scroll + delta;
            if (next < 0) next = 0;
            if (next > a->overflow) next = a->overflow;
            a->scroll = next;
            a->show_leading = false;
            return true;
        }
        if (a->preview_dragging && a->pointer == e->pointer_id && preview_hit_active(a)) {
            im_fixed delta = (im_fixed)(e->x - a->preview_drag_start_x) * IM_ONE;
            im_fixed next = a->preview_drag_start_scroll + delta;
            if (next < 0) next = 0;
            if (next > a->preview_overflow) next = a->preview_overflow;
            a->preview_scroll = next;
            a->preview_show_leading = false;
            return true;
        }
        a->hover = (e->kind == IM_TOUCH_MOVE || target == EXPR_ROW) ? NO_CONTROL : target; /* a finger or pen on the glass does not hover */
        if (a->pointer == e->pointer_id && target != a->down) cancel(a);
        return true;
    case IM_TOUCH_UP:
    case IM_POINTER_UP:
        if (a->pointer != e->pointer_id) return false;
        if (a->hint_dragging && hint_drag_active(a)) {
            int dx = e->x - a->hint_drag_start_x;
            if (dx < 0) dx = -dx;
            if (dx < scale(a, 6) && target == RESULT) scientific_click_result(window, e->x);
            cancel(a);
            return true;
        }
        if (a->preview_dragging && preview_hit_active(a)) {
            int dx = e->x - a->preview_drag_start_x;
            if (dx < 0) dx = -dx;
            if (dx < scale(a, 6) && target == EXPR_ROW) scientific_preview_click(a, e->x);
            cancel(a);
            return true;
        }
        if (target != NO_CONTROL && a->down == target && !a->repeated) {
            if (e->kind == IM_TOUCH_UP && (target == SCI_UNDO || target == SCI_REDO) &&
                a->sci_tip.touch_holding && a->sci_tip.touch_pointer == e->pointer_id)
                (void)scientific_tooltip_tick(window, im_host_now_ms(&a->host));
            if ((target == SCI_UNDO || target == SCI_REDO) && a->sci_tip.suppress_activate)
                a->sci_tip.suppress_activate = false;
            else if (target == RESULT && a->page == SCIENTIFIC_PAGE)
                scientific_click_result(window, e->x);
            else if (target == EXPR_ROW)
                scientific_click_expr_row(window, e->x);
            else
                activate(window, target);
        }
        cancel(a);
        return true;
    case IM_POINTER_LEAVE:
        if (a->pointer == e->pointer_id) cancel(a);
        a->hover = NO_CONTROL;
        return true;
    case IM_POINTER_CANCEL:
    case IM_TOUCH_CANCEL:
        if (e->pointer_id != a->pointer) return false;
        /* fall through */
    case IM_DPI_CHANGED:
        stop_repeat(a);
        a->hover = NO_CONTROL;
        cancel(a);
        return true;
    case IM_WINDOW_ACTIVE_CHANGED:
        if (e->active) return true;
        /* fall through */
    case IM_WINDOW_FOCUS_LOST:
        calculator_cancel(a);
        memset(a->blocked, 0, sizeof a->blocked);
        return true;
    case IM_KEY_UP:
        if ((unsigned)e->key < 256) a->held[e->key] = a->blocked[e->key] = false;
        a->skip_text = false;
        return false;
    case IM_KEY_DOWN:
        if ((unsigned)e->key >= 256) return false;
        if (e->key_repeat && !a->held[e->key]) {
            a->skip_text = true;
            return true;
        }
        if (a->blocked[e->key]) {
            a->skip_text = true;
            return true;
        }
        if (e->key == 27 && a->down != NO_CONTROL) {
            a->blocked[27] = true;
            cancel(a);
            return true;
        }
        if (e->key == 27 && !e->mods && clipboard_pending(a)) {
            a->held[27] = a->blocked[27] = a->skip_text = true;
            clipboard_cancel_with_feedback(window);
            return true;
        }
        if (e->key != 8)
            stop_repeat(a);
        else if (a->down != NO_CONTROL)
            cancel(a);
        a->skip_text = a->held[e->key] && e->key != 8;
        a->held[e->key] = true;
        if (a->skip_text) return false;
        if (e->mods == IM_MOD_ALT) {
            if (e->key >= '1' && e->key <= '4') {
                Page page = (Page)(e->key - '1');
                if (a->page == SMALL_PAGE) {
                    calculator_leave_small(window, page);
                    return true;
                }
                return calculator_switch(window, page);
            }
            if (e->key != 'H' || !calculator_enabled(a, HISTORY)) return false;
            activate(window, HISTORY);
            return true;
        }
        if (e->mods == IM_MOD_CTRL && (e->key == 'C' || e->key == 'V')) {
            calculator_clipboard(window, e->key == 'V');
            return true;
        }
        if (e->key == 27 && !e->mods && a->page == SMALL_PAGE && blank(&a->calc)) {
            activate(window, PAGE_ACTION);
            return true;
        }
        if (e->key == 9 && !(e->mods & ~IM_MOD_SHIFT) && a->pane.open &&
            ((!e->mods && a->focus == calculator_last_key(a)) || (e->mods && a->focus == MODE)))
            return side_pane_traverse(window, e->mods != 0);
        if (e->key == 9 && !(e->mods & ~IM_MOD_SHIFT)) return traverse(a, e->mods != 0, false);
        if (a->page == PROGRAMMER_PAGE && programmer_nav_key(window, e)) return true;
        if (a->page == SCIENTIFIC_PAGE && scientific_preview_nav_key(a, e)) return true;
        if (a->page == SCIENTIFIC_PAGE && scientific_nav_key(window, e)) return true;
        if (standard_page(a) && !e->mods && a->overflow &&
            (a->focus == NO_CONTROL || a->focus == RESULT) && (e->key == 37 || e->key == 39)) {
            int step = scale(a, 32) * IM_ONE;
            if (e->key == 37)
                a->scroll = a->overflow - a->scroll < step ? a->overflow : a->scroll + step;
            else
                a->scroll = a->scroll < step ? 0 : a->scroll - step;
            return true;
        }
        if (a->focus >= 0 && a->focus < RESULT && !e->mods && e->key >= 37 && e->key <= 40)
            return move_key(a, e->key);
        if (a->focus >= MODE && !e->mods && e->key >= 37 && e->key <= 40)
            return traverse(a, e->key <= 38, true);
        if (!e->mods && (e->key == 13 || e->key == 32) && a->focus != NO_CONTROL &&
            !(a->page == SCIENTIFIC_PAGE && a->focus == RESULT && !a->sci.finished && e->key == 13)) {
            activate(window, a->focus);
            if (!calculator_enabled(a, a->focus)) traverse(a, false, false);
            a->skip_text = true;
            return true;
        }
        if (standard_page(a) && !e->mods && (e->key == 36 || e->key == 35)) {
            a->scroll = e->key == 36 ? a->overflow : 0;
            return true;
        }
        if (a->page == PROGRAMMER_PAGE) return programmer_key(window, e);
        if (a->page == SCIENTIFIC_PAGE) return scientific_key(window, e);
        break;
    case IM_TEXT_INPUT:
        if (e->codepoint == 32 && (e->mods & IM_MOD_ALT)) return false; /* Native system menu. */
        if (e->codepoint == 8 || (e->mods & IM_MOD_ALT)) return true;
        if (blocked_text(a, e->codepoint)) {
            a->skip_text = false;
            return true;
        }
        if (e->codepoint >= 32) stop_repeat(a);
        if (a->skip_text) {
            a->skip_text = false;
            return false;
        }
        if (a->page == PROGRAMMER_PAGE) return programmer_text(window, e->codepoint, e->mods);
        if (a->page == SCIENTIFIC_PAGE) return scientific_text(window, e->codepoint, e->mods);
        break;
    default:
        return false;
    }
    if (!standard_page(a)) return page_input(a, e);
    bool text = e->kind == IM_TEXT_INPUT;
    uint32_t code = text ? number_input(&a->format, e->codepoint) : (uint32_t)e->key;
    int control = pad_input(PAD_STD, text, code, e->mods);
    if (control < 0) return false;
    a->focus = NO_CONTROL;
    /* The small keypad leaves keys out. They stay on the keyboard. */
    StdKey key = (StdKey)pad_key(PAD_STD, control)->action;
    if (key_enabled(a, key)) press(window, key);
    return true;
}

bool calculator_event(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    sync_list_gen(window);
    bool pressing = a->down != NO_CONTROL;
    Look old = look(a);
    bool holding = repeats(a, a->down);
    bool pane_hold_before = a->pane.touch_holding;
    bool pane_anim_before = a->pane.scroll_animating;
    bool tip_open_before = a->sci_tip.tip.is_open;
    bool tip_pending_before = a->sci_tip.tip.is_pending;
    bool tip_hold_before = a->sci_tip.touch_holding;
    const char *notice = a->notice;
    uint32_t notice_gen = a->notice_gen;
    uint32_t deadline = a->notice_until;
    bool had_clip = clipboard_pending(a);
    uint32_t clip_gen = a->clip.gen;
    if (e->kind == IM_KEY_UP && (unsigned)e->key < 256)
        a->held[e->key] = a->blocked[e->key] = false;
    if (a->down != NO_CONTROL && e->pointer_id == a->pointer && !a->preview_dragging && !a->hint_dragging &&
        (e->kind == IM_POINTER_MOVE || e->kind == IM_TOUCH_MOVE ||
         e->kind == IM_POINTER_UP || e->kind == IM_TOUCH_UP)) {
        if (hit(a, e->x, e->y) != a->down) cancel(a);
    }
    bool is_global_shortcut = e->kind == IM_KEY_DOWN &&
                              ((e->mods == IM_MOD_ALT && (e->key == 'H' || (e->key >= '1' && e->key <= '4'))) ||
                               (e->mods == IM_MOD_CTRL &&
                                (e->key == 'C' || e->key == 'V' || e->key == 'M' || e->key == 'P' ||
                                 e->key == 'Q' || e->key == 'R' || e->key == 'L')));
    bool env_event = e->kind == IM_DPI_CHANGED || e->kind == IM_THEME_CHANGED ||
                     e->kind == IM_NUMBER_FORMAT_CHANGED || e->kind == IM_DISPLAYS_CHANGED ||
                     e->kind == IM_WINDOW_MOVED || e->kind == IM_WINDOW_FOCUS_LOST ||
                     e->kind == IM_WINDOW_ACTIVE_CHANGED;
    if (env_event) side_pane_on_env_change(window, e);
    bool handled = false;
    bool tip_esc_handled = false;
    bool pointer_ev = e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP || e->kind == IM_POINTER_MOVE ||
                      e->kind == IM_TOUCH_DOWN || e->kind == IM_TOUCH_UP || e->kind == IM_TOUCH_MOVE;
    int hit_target = (pointer_ev && side_pane_contains(&a->pane, a->dpi, e->x, e->y)) ? NO_CONTROL : hit(a, e->x, e->y);
    bool esc_priority = e->kind == IM_KEY_DOWN && e->key == 27 && !e->mods &&
                        (a->down != NO_CONTROL || clipboard_pending(a));
    if (result_menu_input(window, e, hit_target == RESULT)) {
        handled = true;
    } else if (a->pane.open && a->page != SCIENTIFIC_PAGE && e->kind == IM_KEY_DOWN &&
               e->mods == IM_MOD_CTRL && e->key == 'Z' &&
               (a->page == PROGRAMMER_PAGE
                    ? (a->pane.undo.active &&
                       (a->pane.has_focus || !a->prog_ui.undo.valid || a->pane.undo.seq > a->prog_ui.undo.seq))
                    : (a->pane.has_focus || a->pane.undo.active))) {
        if (e->key_repeat || a->held['Z']) {
            a->skip_text = true;
            handled = true;
        } else {
            a->held['Z'] = true;
            a->skip_text = true;
            handled = side_pane_undo(window);
        }
    } else if (programmer_menu_input(window, e, hit_target)) {
        handled = true;
    } else if (a->page == SCIENTIFIC_PAGE && a->sci_tip.tip.is_open &&
               e->kind == IM_KEY_DOWN && e->key == 27 && !e->mods &&
               !e->key_repeat && !a->blocked[27] && a->down == NO_CONTROL) {
        scientific_tooltip_on_event(window, e, hit_target);
        a->held[27] = a->blocked[27] = a->skip_text = true;
        tip_esc_handled = true;
        handled = true;
    } else {
        handled = (!is_global_shortcut && !esc_priority && side_pane_event(window, e)) ||
                  dispatch(window, e);
    }
    if (!tip_esc_handled) scientific_tooltip_on_event(window, e, hit_target);
    if (a->page == SCIENTIFIC_PAGE) calculator_reconcile_sci_focus(a);
    sync_list_gen(window);
    if (had_clip && clipboard_pending(a) && a->clip.gen == clip_gen) clipboard_check_paste_context(a);
    bool contact = e->kind == IM_TOUCH_DOWN || e->kind == IM_TOUCH_UP || e->kind == IM_TOUCH_CANCEL;
    if ((contact && (a->result_menu || a->prog_ui.menu || a->pane.open)) || pane_hold_before != a->pane.touch_holding ||
        pane_anim_before != a->pane.scroll_animating ||
        tip_open_before != a->sci_tip.tip.is_open || tip_pending_before != a->sci_tip.tip.is_pending ||
        tip_hold_before != a->sci_tip.touch_holding ||
        (e->kind == IM_POINTER_WHEEL && a->pane.open) ||
        holding != repeats(a, a->down) || notice != a->notice || notice_gen != a->notice_gen || deadline != a->notice_until ||
        had_clip != clipboard_pending(a) || clip_gen != a->clip.gen)
        calculator_schedule_next(window);
    /* A cancelled press needs the SDK's repaint even for a modifier with no action. */
    handled = handled || (pressing && a->down == NO_CONTROL && e->kind != IM_THEME_CHANGED);
    bool key = e->kind == IM_KEY_DOWN || e->kind == IM_TEXT_INPUT || (e->kind == IM_KEY_UP && old.menu);
    bool input = contact || e->kind == IM_POINTER_MOVE || e->kind == IM_POINTER_LEAVE ||
                 e->kind == IM_POINTER_CANCEL || e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP ||
                 e->kind == IM_TOUCH_MOVE || (key && (expr_page(a) || a->page == PROGRAMMER_PAGE)) || old.menu || old.pmenu;
    /* The SDK draws the whole window after a handled input that asked for nothing, so one that leaves the picture as it
       is counts as unhandled. With Alt, Windows would then act on the key itself. */
    if (handled && input && ask(window, &old) == SAME) {
        /* A key belongs to the open menu, also one that changes nothing there: Windows may not act on it. */
        if (key && old.menu) ask_menu(window, old.box);
        else if (!key || !(e->mods & IM_MOD_ALT)) return false;
    }
    return handled;
}

void calculator_set_live_preview(im_window *window, bool enabled) {
    if (!window || !window->user) return;
    Calculator *a = window->user;
    Look old = look(a);
    a->live_preview = enabled;
    if (a->page == SCIENTIFIC_PAGE) scientific_present(a);
    if (a->invalidate && ask(window, &old) == ALL)
        a->invalidate(window, 0, 0, a->width, a->height);
}

void calculator_set_grouping(im_window *window, bool grouping) {
    if (!window || !window->user) return;
    Calculator *a = window->user;
    Look old = look(a);
    a->grouping = grouping;
    if (a->page == PROGRAMMER_PAGE) programmer_present(a);
    else if (a->page == SCIENTIFIC_PAGE) scientific_present(a);
    else if (standard_page(a)) calculator_present_value(a);
    side_pane_on_list_mutation(window);
    if (a->invalidate && ask(window, &old) == ALL)
        a->invalidate(window, 0, 0, a->width, a->height);
}

bool calculator_init(Calculator *a, im_window *window) {
    const PageSpec *initial = &pages[STANDARD_PAGE];
    *a = (Calculator){.width = initial->width,
                      .height = initial->height,
                      .dpi = 96,
                      .focus = NO_CONTROL,
                      .hover = NO_CONTROL,
                      .down = NO_CONTROL,
                      .live_preview = true,
                      .window = window};
    *window = (im_window){.title = L"Calculator",
                          .width = initial->width,
                          .height = initial->height,
                          .min_width = initial->width,
                          .min_height = initial->height,
                          .user = a,
                          .paint = calculator_paint,
                          .backdrop = IM_BACKDROP_MICA,
                          .event = calculator_event,
                          .tick = calculator_tick};
    im_number_format_default(&a->format);
    calc_set_thread_id(im_thread_id);
    im_title_bar_init(&a->caption);
    a->set_caption = im_window_set_caption;
    a->set_minimum = im_window_set_min_size;
    a->set_client = im_window_set_client_size;
    a->get_placement = im_window_get_placement;
    a->set_placement = im_window_set_placement;
    a->get_monitor = im_window_monitor;
    a->set_maximum = im_window_set_max_size;
    a->set_topmost = im_window_set_topmost;
    a->set_place = im_window_set_placement;
    a->schedule = request_repeat;
    a->invalidate = im_window_invalidate;
    a->clipboard_error = im_clipboard_last_error;
    a->clipboard_sequence = im_clipboard_sequence;
    a->clip_start_thread = im_thread_start;
    a->clip_detach_thread = im_thread_detach;
    a->clip_cond_wait_ms = im_cond_wait_ms;
    a->clip_try_set = im_clipboard_try_set_text_if_seq;
    a->clip_try_get = im_clipboard_try_get_text_bounded;
    im_win_host_init(&a->host, window);
    side_pane_init(&a->pane, &a->host);
    a->key_alloc = im_host_allocator(&a->host);
    a->glyphs_ready = im_glyph_cache_init(&a->glyphs, a->key_alloc, 1024 * 1024);
    history_init(&a->history);
    if (!im_win_host_add_clipboard(&a->host) || !std_init(&a->calc, &a->history)) return false;
    a->default_clip_set = a->host.clipboard_set_utf8;
    a->default_clip_get = a->host.clipboard_get_utf8;
    prog_init(&a->prog, &a->history);
    programmer_init(a);
    a->command = NO_CONTROL;
    if (!sci_init(&a->sci, &a->history, a->calc.memory) || !calculator_faces(a) ||
        !calculator_row(a, a->page, a->width, 100, &a->row)) {
        calculator_free(a);
        return false;
    }
    scientific_tooltip_init(a);
    calculator_present_value(a);
    return true;
}

void calculator_free(Calculator *a) {
    clipboard_free(a);
    if (a->result_menu) {
        im_menu_flyout_close(&a->result_menu->menu);
        im_popup_manager_destroy(&a->result_menu->manager);
        if (a->result_menu->peer_tree_ready) {
            im_peer_tree_destroy(&a->result_menu->peer_tree);
            a->result_menu->peer_tree_ready = false;
        }
        calc_free(a->result_menu);
        a->result_menu = NULL;
    }
    calculator_background_free(&a->background, im_host_allocator(&a->host));
    if (a->glyphs_ready) {
        im_glyph_cache_destroy(&a->glyphs);
        a->glyphs_ready = false;
    }
    side_pane_free(&a->pane);
    im_title_bar_destroy(&a->caption);
    im_font_fallback_destroy(&a->fallback);
    im_win_font_fallback_store_destroy(&a->regional_fonts);
    scientific_tooltip_free(a);
    scientific_free_undo(a);
    programmer_free(a);
    sci_free(&a->sci);
    std_free(&a->calc);
    history_clear(&a->history);
}
