#include "standard.h"
#include "../engine/text.h"
#include "engine.h"
#include <impossible/clipboard.h>
#include <impossible/win_host.h>

static int scale(const Calculator *app, int value) { return (int)((value * (int64_t)app->dpi + 48) / 96); }

bool calculator_bounds(const Calculator *app, int control, PadRect *r) {
    int extra = scale(app, app->row.extra);
    int x = scale(app, 9);
    int width = app->width;
    if (control >= MODE) {
        for (int i = 0; i < app->row.count; ++i) {
            const RowItem *item = &app->row.items[i];
            if (item->control == control) {
                *r = row_bounds(item, app->dpi);
                return true;
            }
        }
        return false;
    }
    if (app->page != STANDARD_PAGE) return false;
    switch (control) {
    case RESULT:
        *r = (PadRect){x, extra + scale(app, 96), width - 2 * x, scale(app, 154) - scale(app, 96)};
        break;
    default:
        if (!pad_rect(PAD_STD, control, width, app->height - extra, app->dpi, r)) return false;
        r->y += extra;
    }
    return true;
}

bool calculator_enabled(const Calculator *app, int control) {
    PadRect box;
    if (control >= MODE) return calculator_bounds(app, control, &box);
    if (app->page != STANDARD_PAGE) return false;
    if (control == RESULT) return !app->calc.error && !app->unfinished;

    const PadKey *key = pad_key(PAD_STD, control);
    if (!key) return false;
    if (key->action == STD_KEY_MC) return std_has_memory(&app->calc);
    if (key->action == STD_KEY_MR) return !app->calc.error && std_has_memory(&app->calc);
    return !app->calc.error || key->action <= STD_KEY_POINT || key->action == STD_KEY_BACKSPACE ||
           key->action == STD_KEY_CE || key->action == STD_KEY_C;
}

static int hit(Calculator *app, int x, int y) {
    for (int i = 0; i <= HISTORY; i++) {
        PadRect r;
        if (calculator_bounds(app, i, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    return NO_CONTROL;
}

static bool digit(char c) { return c >= '0' && c <= '9'; }

static bool boundary(const im_number_format *f, size_t remaining) {
    if (!f->primary_group || remaining < f->primary_group) return false;
    remaining -= f->primary_group;
    return !remaining || (f->secondary_group && remaining % f->secondary_group == 0);
}

/* Only group integer runs. Fraction and exponent digits still use the same host snapshot. */
static void readout(const im_number_format *f, const char *p, char *out, size_t cap) {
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

void calculator_present_value(Calculator *app) {
    Standard *s = &app->calc;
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
    if (s->error)
        txt_set(app->shown, sizeof app->shown, s->display);
    else
        readout(&app->format, raw, app->shown, sizeof app->shown);
    readout(&app->format, s->expression, app->expression, sizeof app->expression);
}

void calculator_system_numbers(Calculator *a) {
    im_host_number_format(&a->host, &a->format);
    calculator_number_fonts(a);
    if (a->unfinished)
        readout(&a->format, a->calc.expression, a->expression, sizeof a->expression);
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

static void notify(im_window *window, const char *text) {
    Calculator *app = window->user;
    app->notice = text;
    uint32_t delay = txt_eq(text, "Copied") ? 900 : 1200;
    app->notice_until = im_host_now_ms(&app->host) + delay;
}

static void paste(im_window *window) {
    Calculator *app = window->user;
    char buf[DISPLAY_DIGITS * 2 + 33];
    size_t len = 0;
    if (im_host_clipboard_get_utf8(&app->host, buf, sizeof buf, &len) != IM_HOST_OK || !len ||
        len >= sizeof buf) {
        notify(window, "Paste unavailable");
        return;
    }
    Num n = {0};
    const im_number_format *f = &app->format;
    DisplayLocale locale = {txt_eq(f->grouping_sep, ".") ? GROUP_POINT :
                            txt_eq(f->grouping_sep, ",") ? GROUP_COMMA : GROUP_NONE,
                            txt_eq(f->decimal_sep, ",") ? ',' : '.'};
    int err = display_paste(locale, buf, len, &n);
    if (!err) err = std_paste(&app->calc, &n);
    num_free(&n);
    if (err) {
        notify(window, calc_error_text(err));
        return;
    }
    app->places = 0;
    app->notice = NULL;
    app->scroll = 0;
    calculator_present_value(app);
}

static void activate(im_window *window, int control) {
    Calculator *app = window->user;
    if (!calculator_enabled(app, control)) return;
    if (control >= MODE) {
        if (control == PAGE_ACTION && app->page == SCIENTIFIC_PAGE) {
            Angle old = app->sci.angle;
            sci_set_angle(&app->sci, old == ANGLE_DEG ? ANGLE_RAD : ANGLE_DEG);
            FirstRow row;
            if (!calculator_row(app, app->page, app->row.width, app->row.text_scale, &row)) {
                sci_set_angle(&app->sci, old);
                return;
            }
            app->row = row;
        } else if (app->page == STANDARD_PAGE) {
            notify(window, control == MODE      ? "Navigation unavailable"
                           : control == HISTORY ? "History unavailable"
                                                : "Keep on top unavailable");
        }
        app->command = control;
        return;
    }
    if (control == RESULT) {
        bool ok = im_host_clipboard_set_utf8(&app->host, app->shown, txt_len(app->shown)) == IM_HOST_OK;
        notify(window, ok ? "Copied" : "Copy failed");
        return;
    }
    StdKey key = (StdKey)pad_key(PAD_STD, control)->action;
    Standard *s = &app->calc;
    int places = app->places;
    if (key == STD_KEY_EQUALS && s->entering && s->pending == STD_OP_MULTIPLY) {
        const char *p = s->entry;
        while (*p && *p != '.')
            p++;
        if (*p) places = (int)txt_len(p + 1);
    } else if (key != STD_KEY_EQUALS && key != STD_KEY_MC && key != STD_KEY_MS && key != STD_KEY_MPLUS &&
               key != STD_KEY_MMINUS)
        places = 0;
    int err = std_key(s, key);
    if (err == CALC_UNFINISHED) {
        app->unfinished = true;
        app->notice = NULL;
        txt_set(app->shown, sizeof app->shown, calc_error_text(err));
        return;
    }
    if (err && (err == CALC_MEMORY || !s->error)) {
        notify(window, calc_error_text(err));
        return;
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
}

void calculator_cancel(Calculator *a) {
    cancel(a);
    a->hover = NO_CONTROL;
    memset(a->held, 0, sizeof a->held);
    a->skip_text = false;
}

static bool move_key(Calculator *a, int arrow) {
    int first = a->focus < 5 ? 0 : 5;
    int columns = first ? 4 : 5;
    int rows = first ? 6 : 1;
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
    int order[HISTORY + 1] = {MODE, PAGE_ACTION, HISTORY, RESULT};
    for (int i = 0; i < RESULT; i++)
        order[i + 4] = i;
    int count = row_only ? 3 : HISTORY + 1;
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

static bool blocked_text(const Calculator *a, uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') cp -= 'a' - 'A';
    if (cp >= '0' && cp <= '9' && a->blocked[96 + cp - '0']) return true;
    return cp < 128 && a->blocked[cp];
}

static bool request_repeat(im_window *w, uint32_t delay) {
    return !w->state || im_window_request_frame(w, delay);
}

static bool repeats(int control) {
    const PadKey *k = pad_key(PAD_STD, control);
    return k && (k->action <= STD_KEY_9 || k->action == STD_KEY_BACKSPACE);
}

/* The SDK owns one frame timer. A hold and a notice can both be pending. */
static void schedule_next(im_window *w) {
    Calculator *a = w->user;
    if (!a->notice && !repeats(a->down)) {
        if (w->state && w->frame_timer_active) im_window_cancel_frame(w);
        return;
    }
    uint32_t now = im_host_now_ms(&a->host);
    int32_t wait = a->notice ? (int32_t)(a->notice_until - now) : INT32_MAX;
    int32_t hold = (int32_t)(a->repeat_at - now);
    if (repeats(a->down) && hold < wait) wait = hold;
    uint32_t delay = wait > 0 ? (uint32_t)wait : 1;
    if (!a->schedule(w, delay) && !a->schedule(w, delay)) {
        cancel(a);
        a->notice = NULL;
    }
}

static void stop_repeat(Calculator *a) {
    if (repeats(a->down)) cancel(a);
    if (a->held[8]) a->blocked[8] = true;
}

void calculator_tick(im_window *window) {
    Calculator *app = window->user;
    uint32_t now = im_host_now_ms(&app->host);
    bool changed = app->notice && (int32_t)(now - app->notice_until) >= 0;
    if (changed) app->notice = NULL;
    if (repeats(app->down) && (int32_t)(now - app->repeat_at) >= 0) {
        changed = true;
        activate(window, app->down);
        app->repeated = true;
        app->repeat_at = now + 75;
    }
    int down = app->down;
    const char *notice = app->notice;
    schedule_next(window);
    if (changed || down != app->down || notice != app->notice)
        im_window_invalidate(window, 0, 0, app->width, app->height);
}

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
        /* Leave this unhandled so the SDK invalidates the entire window. */
        return false;
    case IM_TOUCH_DOWN:
    case IM_POINTER_DOWN:
        if (a->held[8]) a->blocked[8] = true;
        a->focus = NO_CONTROL;
        if (a->down != NO_CONTROL) {
            cancel(a);
            return true;
        }
        if (!calculator_enabled(a, target)) return true;
        a->down = target;
        a->pointer = e->pointer_id;
        if (repeats(target)) a->repeat_at = im_host_now_ms(&a->host) + 450;
        return true;
    case IM_TOUCH_MOVE:
    case IM_POINTER_MOVE:
        a->hover = target;
        if (a->pointer == e->pointer_id && target != a->down) cancel(a);
        return true;
    case IM_TOUCH_UP:
    case IM_POINTER_UP:
        if (a->pointer != e->pointer_id) return false;
        if (target != NO_CONTROL && a->down == target && !a->repeated) activate(window, target);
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
        if (e->key != 8)
            stop_repeat(a);
        else if (a->down != NO_CONTROL)
            cancel(a);
        a->skip_text = a->held[e->key] && e->key != 8;
        a->held[e->key] = true;
        if (a->skip_text) return false;
        if (e->mods == IM_MOD_ALT) {
            if (e->key >= '1' && e->key <= '4') return calculator_switch(window, (Page)(e->key - '1'));
            if (e->key != 'H' || !calculator_enabled(a, HISTORY)) return false;
            activate(window, HISTORY);
            return true;
        }
        if (a->page == STANDARD_PAGE && e->mods == IM_MOD_CTRL && (e->key == 'C' || e->key == 'V')) {
            if (e->key == 'C')
                activate(window, RESULT);
            else
                paste(window);
            return true;
        }
        if (e->key == 9 && !(e->mods & ~IM_MOD_SHIFT)) return traverse(a, e->mods != 0, false);
        if (a->page == STANDARD_PAGE && !e->mods && a->overflow &&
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
        if (!e->mods && (e->key == 13 || e->key == 32) && a->focus != NO_CONTROL) {
            activate(window, a->focus);
            if (!calculator_enabled(a, a->focus)) traverse(a, false, false);
            a->skip_text = true;
            return true;
        }
        if (a->page == STANDARD_PAGE && !e->mods && (e->key == 36 || e->key == 35)) {
            a->scroll = e->key == 36 ? a->overflow : 0;
            return true;
        }
        break;
    case IM_TEXT_INPUT:
        if (e->codepoint == 32 && e->mods == IM_MOD_ALT) return false; /* Native system menu. */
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
        break;
    default:
        return false;
    }
    if (a->page != STANDARD_PAGE) return page_input(a, e);
    bool text = e->kind == IM_TEXT_INPUT;
    uint32_t code = text ? number_input(&a->format, e->codepoint) : (uint32_t)e->key;
    int control = pad_input(PAD_STD, text, code, e->mods);
    if (control < 0) return false;
    a->focus = NO_CONTROL;
    activate(window, control);
    return true;
}

bool calculator_event(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    bool pressing = a->down != NO_CONTROL;
    bool holding = repeats(a->down);
    const char *notice = a->notice;
    uint32_t deadline = a->notice_until;
    bool handled = dispatch(window, e);
    if (holding != repeats(a->down) || notice != a->notice || deadline != a->notice_until)
        schedule_next(window);
    /* A cancelled press needs the SDK's repaint even for a modifier with no action. */
    return handled || (pressing && a->down == NO_CONTROL && e->kind != IM_THEME_CHANGED);
}

bool calculator_init(Calculator *a, im_window *window) {
    const PageSpec *initial = &pages[STANDARD_PAGE];
    *a = (Calculator){.width = initial->width,
                      .height = initial->height,
                      .dpi = 96,
                      .focus = NO_CONTROL,
                      .hover = NO_CONTROL,
                      .down = NO_CONTROL};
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
    im_title_bar_init(&a->caption);
    a->set_caption = im_window_set_caption;
    a->set_minimum = im_window_set_min_size;
    a->set_client = im_window_set_client_size;
    a->schedule = request_repeat;
    im_win_host_init(&a->host, window);
    a->key_alloc = im_host_allocator(&a->host);
    history_init(&a->history);
    if (!im_win_host_add_clipboard(&a->host) || !std_init(&a->calc, &a->history)) return false;
    prog_init(&a->prog, &a->history);
    a->command = NO_CONTROL;
    if (!sci_init(&a->sci, &a->history, a->calc.memory) || !calculator_faces(a) ||
        !calculator_row(a, a->page, a->width, 100, &a->row)) {
        calculator_free(a);
        return false;
    }
    calculator_present_value(a);
    return true;
}

void calculator_free(Calculator *a) {
    im_title_bar_destroy(&a->caption);
    im_font_fallback_destroy(&a->fallback);
    im_win_font_fallback_store_destroy(&a->regional_fonts);
    sci_free(&a->sci);
    std_free(&a->calc);
    history_clear(&a->history);
}
