#include "standard.h"
#include "../engine/text.h"
#include "engine.h"
#include <impossible/clipboard.h>
#include <impossible/win_host.h>

static const DisplayLocale locale = {GROUP_COMMA, '.'};

static int scale(const Calculator *app, int value) { return (int)((value * (int64_t)app->dpi + 48) / 96); }

bool calculator_bounds(const Calculator *app, int control, PadRect *r) {
    int x = scale(app, 9), y = scale(app, 156);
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
        *r = (PadRect){x, scale(app, 101), width - 2 * x, y - scale(app, 101)};
        break;
    default:
        if (!pad_rect(PAD_STD, control, width, app->height, app->dpi, r)) return false;
    }
    return true;
}

bool calculator_enabled(const Calculator *app, int control) {
    PadRect box;
    if (control >= MODE) return calculator_bounds(app, control, &box);
    if (app->page != STANDARD_PAGE) return false;
    if (control == RESULT) return !app->calc.error;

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

void calculator_present_value(Calculator *app) {
    Standard *s = &app->calc;
    size_t caret;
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
    if (s->error || display_group(locale, raw, 0, app->shown, sizeof app->shown, &caret))
        txt_set(app->shown, sizeof app->shown, s->display);
    app->expression[0] = 0;
    const char *p = s->expression;
    while (*p) {
        if (*p < '0' || *p > '9') {
            txt_cat_char(app->expression, sizeof app->expression, *p++);
            continue;
        }
        size_t n = 0;
        while ((p[n] >= '0' && p[n] <= '9') || p[n] == '.')
            n++;
        char token[NUM_TEXT_MAX], grouped[256];
        if (n >= sizeof token) {
            txt_set(app->expression, sizeof app->expression, s->expression);
            break;
        }
        memcpy(token, p, n);
        token[n] = 0;
        if (display_group(locale, token, 0, grouped, sizeof grouped, &caret))
            txt_set(grouped, sizeof grouped, token);
        txt_cat(app->expression, sizeof app->expression, grouped);
        p += n;
    }
}

static void notify(im_window *window, const char *text) {
    Calculator *app = window->user;
    app->notice = text;
    app->notice_until = im_host_now_ms(&app->host) + 1200;
    im_window_request_frame(window, 1200);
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
    int err = display_paste(locale, buf, len, &n);
    if (!err) err = std_paste(&app->calc, &n);
    num_free(&n);
    if (err) {
        notify(window, calc_error_text(err));
        return;
    }
    app->places = 0;
    app->notice = NULL;
    app->scroll_start = false;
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
            if (!calculator_row(app, app->page, app->width * 96 / app->dpi, &row)) {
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
    if (err && (err == CALC_MEMORY || !s->error)) {
        notify(window, calc_error_text(err));
        return;
    }
    app->notice = NULL;
    app->places = places;
    app->scroll_start = false;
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

static bool traverse(Calculator *a, bool back) {
    int order[HISTORY + 1] = {MODE, PAGE_ACTION, HISTORY};
    for (int i = 0; i <= RESULT; i++)
        order[i + 3] = i;
    int at = back ? 0 : HISTORY;
    for (int i = 0; i <= HISTORY; i++)
        if (order[i] == a->focus) at = i;
    for (int i = 0; i <= HISTORY; i++) {
        at = (at + (back ? HISTORY : 1)) % (HISTORY + 1);
        if (calculator_enabled(a, order[at])) {
            a->focus = order[at];
            return true;
        }
    }
    return false;
}

void calculator_tick(im_window *window) {
    Calculator *app = window->user;
    uint32_t now = im_host_now_ms(&app->host);
    if (app->notice && (int32_t)(now - app->notice_until) >= 0) app->notice = NULL;
    if (app->down == pad_lookup(PAD_STD, 8) && (int32_t)(now - app->repeat_at) >= 0) {
        activate(window, app->down);
        app->repeated = true;
        app->repeat_at = now + 75;
    }
    if (app->notice || app->down == pad_lookup(PAD_STD, 8)) im_window_request_frame(window, 75);
    im_window_invalidate(window, 0, 0, app->width, app->height);
}

bool calculator_event(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    int target = hit(a, e->x, e->y);
    switch (e->kind) {
    case IM_THEME_CHANGED:
        /* Leave this unhandled so the SDK invalidates the entire window. */
        return false;
    case IM_TOUCH_DOWN:
    case IM_POINTER_DOWN:
        a->focus = NO_CONTROL;
        if (a->down != NO_CONTROL) {
            cancel(a);
            return true;
        }
        a->down = target;
        a->pointer = e->pointer_id;
        if (target == pad_lookup(PAD_STD, 8)) {
            a->repeat_at = im_host_now_ms(&a->host) + 450;
            im_window_request_frame(window, 450);
        }
        return true;
    case IM_TOUCH_MOVE:
    case IM_POINTER_MOVE:
        a->hover = target;
        if (a->pointer == e->pointer_id && target != a->down) cancel(a);
        return true;
    case IM_TOUCH_UP:
    case IM_POINTER_UP:
        if (a->pointer == e->pointer_id && a->down == target && !a->repeated) activate(window, target);
        cancel(a);
        return true;
    case IM_WINDOW_ACTIVE_CHANGED:
        if (e->active) return true;
        /* fall through */
    case IM_WINDOW_FOCUS_LOST:
    case IM_POINTER_CANCEL:
    case IM_TOUCH_CANCEL:
    case IM_DPI_CHANGED:
        calculator_cancel(a);
        memset(a->blocked, 0, sizeof a->blocked);
        return true;
    case IM_KEY_UP:
        if ((unsigned)e->key < 256) a->held[e->key] = a->blocked[e->key] = false;
        a->skip_text = false;
        return false;
    case IM_KEY_DOWN:
        if ((unsigned)e->key >= 256) return false;
        if (a->blocked[e->key]) return true;
        if (e->key == 27 && a->down != NO_CONTROL) {
            cancel(a);
            return true;
        }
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
        if (e->key == 9 && !(e->mods & ~IM_MOD_SHIFT)) return traverse(a, e->mods != 0);
        if (a->focus >= MODE && !e->mods && e->key >= 37 && e->key <= 40) return traverse(a, e->key <= 38);
        if (!e->mods && (e->key == 13 || e->key == 32) && a->focus != NO_CONTROL) {
            activate(window, a->focus);
            a->skip_text = true;
            return true;
        }
        if (a->page == STANDARD_PAGE && !e->mods && (e->key == 36 || e->key == 35)) {
            a->scroll_start = e->key == 36;
            return true;
        }
        break;
    case IM_TEXT_INPUT:
        if (e->mods & IM_MOD_ALT) return true;
        for (int i = 0; i < 256; i++)
            if (a->blocked[i]) return true;
        if (a->skip_text) {
            a->skip_text = false;
            return false;
        }
        break;
    default:
        return false;
    }
    if (a->page != STANDARD_PAGE) return page_input(a, e);
    int control = pad_input(PAD_STD, e->kind == IM_TEXT_INPUT,
                            e->kind == IM_TEXT_INPUT ? e->codepoint : (uint32_t)e->key, e->mods);
    if (control < 0) return false;
    a->focus = NO_CONTROL;
    activate(window, control);
    return true;
}

bool calculator_init(Calculator *a, im_window *window) {
    *a = (Calculator){
        .width = 320, .height = 481, .dpi = 96, .focus = NO_CONTROL, .hover = NO_CONTROL, .down = NO_CONTROL};
    *window = (im_window){.title = L"Calculator",
                          .width = 320,
                          .height = 481,
                          .min_width = 320,
                          .min_height = 481,
                          .user = a,
                          .paint = calculator_paint,
                          .backdrop = IM_BACKDROP_MICA,
                          .event = calculator_event,
                          .tick = calculator_tick};
    a->set_minimum = im_window_set_min_size;
    a->set_client = im_window_set_client_size;
    im_win_host_init(&a->host, window);
    history_init(&a->history);
    if (!im_win_host_add_clipboard(&a->host) || !std_init(&a->calc, &a->history)) return false;
    prog_init(&a->prog, &a->history);
    a->command = NO_CONTROL;
    if (!sci_init(&a->sci, &a->history, a->calc.memory) || !calculator_faces(a) ||
        !calculator_row(a, a->page, a->width, &a->row)) {
        calculator_free(a);
        return false;
    }
    calculator_present_value(a);
    return true;
}

void calculator_free(Calculator *a) {
    im_font_fallback_destroy(&a->fallback);
    sci_free(&a->sci);
    std_free(&a->calc);
    history_clear(&a->history);
}
