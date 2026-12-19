#include "../engine/text.h"
#include "standard.h"
#include "ui/text.h"

const PageSpec pages[PAGE_COUNT] = {
    [STANDARD_PAGE] = {"standard", "Standard", 320, 481},
    [SCIENTIFIC_PAGE] = {"scientific", "Scientific", 474, 528},
    [PROGRAMMER_PAGE] = {"programmer", "Programmer", 400, 589},
    [DATE_PAGE] = {"date-calculation", "Date calculation", 360, 352},
    [ADD_DATE_PAGE] = {"add-to-a-date", "Date calculation", 360, 382},
    [CONVERTER_PAGE] = {"converter", NULL, 360, 499},
    [SETTINGS_PAGE] = {"settings", "Settings", 360, 583},
    [SMALL_PAGE] = {"keep-on-top", NULL, 248, 305},
};

static im_fixed measure(Calculator *a, const char *text, int size) {
    im_text_style style = calculator_style(a, 600, false);
    style.font_size = size * IM_ONE;
    im_text_layout layout;
    if (!text || !im_text_layout_build(&layout, im_host_allocator(&a->host), text, txt_len(text), &style))
        return 0;
    /* CSS intrinsic widths occupy whole 1/64 px layout units. */
    im_fixed unit = IM_ONE / 64;
    im_fixed width = (layout.width + unit - 1) / unit * unit;
    im_text_layout_destroy(&layout);
    return width;
}

static void button(FirstRow *row, int id, const char *name, im_fixed x, im_icon_id icon, int side) {
    row->items[row->count++] = (RowItem){.name = name,
                                         .x = x,
                                         .y = 34 * IM_ONE,
                                         .width = 40 * IM_ONE,
                                         .height = 36 * IM_ONE,
                                         .control = id,
                                         .radius = 4};
    row->items[row->count++] = (RowItem){.name = "symbol",
                                         .x = x + (40 - side) * IM_ONE / 2,
                                         .y = (52 - side / 2) * IM_ONE,
                                         .width = side * IM_ONE,
                                         .height = side * IM_ONE,
                                         .control = NO_CONTROL,
                                         .icon = icon};
}

bool calculator_row(Calculator *a, Page page, int width, uint32_t scale, FirstRow *row) {
    if ((unsigned)page >= PAGE_COUNT) return false;
    *row = (FirstRow){
        .width = width, .category = a->category, .text_scale = scale, .min_width = pages[page].width};
    if (page == SMALL_PAGE) return true;
    const char *name = pages[page].heading;
    if (page == CONVERTER_PAGE)
        name = a->category == 1 ? "Weight and mass" : units_category_name(a->category);
    int title = (im_scale_text_size(18 * IM_ONE, scale) + IM_ONE / 2) / IM_ONE;
    int line = (im_scale_text_size(24 * IM_ONE, scale) + IM_ONE / 2) / IM_ONE;
    row->extra = line - 24;
    im_fixed advance = measure(a, name, title);
    if (!advance) return false;
    bool date = page == DATE_PAGE || page == ADD_DATE_PAGE;
    im_fixed x = (date ? 33 : 4) * IM_ONE;
    button(row, MODE, "Open navigation", x, IM_ICON_GLOBAL_NAV_BUTTON, date ? 16 : 18);
    x += 48 * IM_ONE;
    row->items[row->count++] = (RowItem){.name = name,
                                         .text = name,
                                         .x = x,
                                         .y = 40 * IM_ONE,
                                         .width = advance,
                                         .height = line * IM_ONE,
                                         .control = NO_CONTROL,
                                         .size = title,
                                         .weight = 600};
    x += advance + 6 * IM_ONE;
    if (page == STANDARD_PAGE) button(row, PAGE_ACTION, "Keep on top", x, IM_ICON_OPEN_IN_NEW_WINDOW, 18);
    if (page == SCIENTIFIC_PAGE) {
        const char *angle = a->sci.angle == ANGLE_RAD ? "RAD" : "DEG";
        int size = (im_scale_text_size(14 * IM_ONE, scale) + IM_ONE / 2) / IM_ONE;
        im_fixed label = measure(a, angle, size);
        if (!label) return false;
        row->items[row->count++] = (RowItem){.name = "Switch degrees and radians",
                                             .text = angle,
                                             .x = x,
                                             .y = 34 * IM_ONE,
                                             .width = label + 20 * IM_ONE,
                                             .height = 36 * IM_ONE,
                                             .control = PAGE_ACTION,
                                             .size = size,
                                             .radius = 4,
                                             .weight = 600};
    }
    /* Keep the trailing button clear of the scaled heading and its inline action. */
    im_fixed right = 0;
    for (int i = 0; i < row->count; ++i) {
        im_fixed edge = row->items[i].x + row->items[i].width;
        if (edge > right) right = edge;
    }
    int needed = (right + IM_ONE - 1) / IM_ONE + (page <= PROGRAMMER_PAGE ? 48 : 4);
    if (needed > row->min_width) row->min_width = needed;
    if (width < row->min_width) row->width = width = row->min_width;
    if (page <= PROGRAMMER_PAGE)
        button(row, HISTORY, "History and memory", (width - 44) * IM_ONE, IM_ICON_HISTORY, 18);
    for (int i = 0; i < row->count; i++) {
        RowItem *item = &row->items[i];
        if (item->icon) item->y += row->extra * IM_ONE / 2;
        if (item->control != NO_CONTROL) item->height += row->extra * IM_ONE;
    }
    return true;
}

/* Lower limits before shrinking. Raising them first can grow the native client even
 * if the subsequent size request fails. The SDK rolls back a failed client fit. */
static bool resize_page(im_window *w, const PageSpec *spec) {
    Calculator *a = w->user;
    if (!w->state) {
        w->width = w->min_width = spec->width;
        w->height = w->min_height = spec->height;
        return true;
    }
    if (im_window_get_state(w) == IM_WINDOW_MAXIMIZED) return a->set_minimum(w, spec->width, spec->height);
    int mw = w->min_width, mh = w->min_height;
    /* Use the painted client. The SDK retains the last requested size across manual resizes. */
    int width = (a->width * 96 + a->dpi / 2) / a->dpi;
    int height = (a->height * 96 + a->dpi / 2) / a->dpi;
    if (!a->set_minimum(w, 0, 0)) return false;
    if (!a->set_client(w, spec->width, spec->height)) {
        im_window_set_min_size(w, mw, mh);
        return false;
    }
    if (!a->set_minimum(w, spec->width, spec->height)) {
        if (!im_window_set_client_size(w, width, height)) a->failed = true;
        im_window_set_min_size(w, mw, mh);
        return false;
    }
    return true;
}

bool calculator_switch(im_window *w, Page page) {
    Calculator *a = w->user;
    if ((unsigned)page >= PAGE_COUNT) return false;
    if (a->page == page) return true;
    PageSpec target = pages[page];
    const PageSpec *spec = &target;
    bool maximized = w->state && im_window_get_state(w) == IM_WINDOW_MAXIMIZED;
    int width = maximized ? (a->width * 96 + a->dpi / 2) / a->dpi : target.width;
    FirstRow next;
    if (!calculator_row(a, page, width, a->row.text_scale, &next)) return false;
    target.width = next.min_width;
    target.height += next.extra;

    /* Stage only the operand being replaced. Other numbers, history and memory stay
     * borrowed until the SDK accepts the entire window change. */
    Standard *s = &a->calc;
    Scientific *sci = &a->sci;
    bool valid = !s->error && !sci->error;
    if (valid && a->page == STANDARD_PAGE && page == SCIENTIFIC_PAGE && (!sci->length || sci->finished)) {
        Scientific staged = *sci;
        staged.ans = (Num){0};
        Num typed = {0};
        if (s->entering) typed = num_parse(s->entry, txt_len(s->entry));
        int err = s->entering ? num_err(&typed) : CALC_OK;
        if (!err) err = sci_recall(&staged, s->entering ? &typed : &s->cur);
        num_free(&typed);
        if (err || !resize_page(w, spec)) {
            num_free(&staged.ans);
            return false;
        }
        num_free(&sci->ans);
        *sci = staged;
    } else if (valid && a->page == SCIENTIFIC_PAGE && page == STANDARD_PAGE && sci->finished &&
               s->pending == STD_OP_NONE) {
        Standard staged = *s;
        staged.cur = (Num){0};
        if (std_paste(&staged, &sci->ans) || !resize_page(w, spec)) {
            num_free(&staged.cur);
            return false;
        }
        num_free(&s->cur);
        *s = staged;
        a->places = 0;
    } else if (!resize_page(w, spec)) {
        return false;
    }
    /* A rejected transition keeps the outgoing press. Only a committed switch releases capture. */
    if (w->state) im_window_cancel_capture(w);
    for (int i = 0; i < 256; ++i)
        /* Modifier keys have no repeating action or queued text of their own. */
        if (a->held[i] && (i < 16 || i > 18)) a->blocked[i] = true;
    calculator_cancel(a);
    a->focus = a->command = NO_CONTROL;
    a->notice = NULL;
    a->page = page;
    a->row = next;
    if (!maximized) {
        a->width = (spec->width * a->dpi + 48) / 96;
        a->height = (spec->height * a->dpi + 48) / 96;
    }
    if (page == STANDARD_PAGE) calculator_present_value(a);
    if (w->state) im_window_invalidate(w, 0, 0, a->width, a->height);
    return true;
}

bool page_input(Calculator *a, const im_event *e) {
    int key = e->kind == IM_TEXT_INPUT ? (int)e->codepoint : e->key;
    if (e->kind == IM_KEY_DOWN && key != 8 && key != 13 && key != 27) return false;
    if (a->page == SCIENTIFIC_PAGE) {
        if (key == 8)
            sci_backspace(&a->sci);
        else if (key == 27)
            sci_clear(&a->sci);
        else if (key == '=' || key == 13)
            sci_equals(&a->sci);
        else if (key >= 32 && key < 127)
            sci_insert(&a->sci, (char[]){(char)key, 0});
        else
            return false;
        return true;
    }
    if (a->page == PROGRAMMER_PAGE) {
        if (key >= '0' && key <= '9')
            prog_key(&a->prog, (ProgKey)(key - '0'));
        else if (key == 8)
            prog_key(&a->prog, PROG_KEY_BACKSPACE);
        else if (key == 27)
            prog_key(&a->prog, PROG_KEY_CLEAR);
        else
            return false;
        return true;
    }
    return false;
}

static int physical(im_fixed value, int dpi) {
    return (int)(((int64_t)value * dpi + 48 * IM_ONE) / (96 * IM_ONE));
}

PadRect row_bounds(const RowItem *item, int dpi) {
    int x = physical(item->x, dpi), y = physical(item->y, dpi);
    return (PadRect){x, y, physical(item->x + item->width, dpi) - x,
                     physical(item->y + item->height, dpi) - y};
}
