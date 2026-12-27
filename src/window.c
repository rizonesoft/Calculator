#include "../engine/text.h"
#include "standard.h"
#include "identity.h"
#include "ui/text.h"

const PageSpec pages[PAGE_COUNT] = {
    [STANDARD_PAGE] = {"standard", "Standard", 320, 481},
    [SCIENTIFIC_PAGE] = {"scientific", "Scientific", 474, 528},
    [PROGRAMMER_PAGE] = {"programmer", "Programmer", 400, 589},
    [DATE_PAGE] = {"date-calculation", "Date calculation", 360, 352},
    [ADD_DATE_PAGE] = {"add-to-a-date", "Date calculation", 360, 382},
    [CONVERTER_PAGE] = {"converter", NULL, 360, 499},
    [SETTINGS_PAGE] = {"settings", "Settings", 360, 643},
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

static int caption_height(const im_palette *palette, Page page, unsigned scale) {
    im_fixed height = im_value(palette, IM_VALUE_TitleBarCompactHeight)[0];
    im_fixed line = im_scale_text_size(16 * IM_ONE, scale);
    if (page != SMALL_PAGE && line > height) height = line;
    return (height + IM_ONE - 1) / IM_ONE;
}

bool calculator_row(Calculator *a, Page page, int width, uint32_t scale, FirstRow *row) {
    if ((unsigned)page >= PAGE_COUNT) return false;
    *row = (FirstRow){
        .width = width, .category = a->category, .text_scale = scale, .min_width = pages[page].width};
    if (page == SMALL_PAGE) {
        small_row(row);
        return true;
    }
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
    int needed = (right + IM_ONE - 1) / IM_ONE +
                 (page == SCIENTIFIC_PAGE ? 132 : page <= PROGRAMMER_PAGE ? 48 : 4);
    if (needed > row->min_width) row->min_width = needed;
    if (width < row->min_width) row->width = width = row->min_width;
    if (page == SCIENTIFIC_PAGE) {
        button(row, SCI_UNDO, "Undo", (width - 128) * IM_ONE, IM_ICON_UNDO, 18);
        button(row, SCI_REDO, "Redo", (width - 86) * IM_ONE, IM_ICON_REDO, 18);
    }
    if (page <= PROGRAMMER_PAGE)
        button(row, HISTORY, "History and memory", (width - 44) * IM_ONE, IM_ICON_HISTORY, 18);
    for (int i = 0; i < row->count; i++) {
        RowItem *item = &row->items[i];
        if (item->icon) item->y += row->extra * IM_ONE / 2;
        if (item->control != NO_CONTROL) item->height += row->extra * IM_ONE;
    }
    int offset = caption_height(&a->caption.options.palette, page, scale) - 32;
    for (int i = 0; i < row->count; i++) row->items[i].y += offset * IM_ONE;
    row->extra += offset;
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
    target.height += next.extra + (page == PROGRAMMER_PAGE ? programmer_extra_height_for(a, maximized ? width : next.min_width, next.text_scale) : 0);

    /* Stage only the operand being replaced. Other numbers, history and memory stay
     * borrowed until the SDK accepts the entire window change. */
    Page prev_page = a->page;
    bool prev_open = a->pane.open, prev_requested = a->pane.requested_open;
    bool prev_docked = a->pane.docked, prev_auto_grown = a->pane.auto_grown;
    int prev_width_dip = a->pane.expected_width_dip;
    Standard *s = &a->calc;
    Scientific *sci = &a->sci;
    bool valid = !s->error && !sci->error;
    if (valid && a->page == STANDARD_PAGE && page == SCIENTIFIC_PAGE && (!sci->length || sci->finished)) {
        SciUndo snap = {0};
        if (!scientific_capture_undo(a, &snap, "page switch")) {
            side_pane_rollback_page_switch(w, prev_page, prev_open, prev_requested, prev_docked, prev_auto_grown,
                                           prev_width_dip);
            return false;
        }
        Scientific staged = *sci;
        staged.ans = (Num){0};
        staged.prev_ans = (Num){0};
        staged.has_prev_ans = false;
        Num typed = {0};
        if (s->entering) typed = num_parse(s->entry, txt_len(s->entry));
        int err = s->entering ? num_err(&typed) : CALC_OK;
        if (!err) err = sci_recall(&staged, s->entering ? &typed : &s->cur);
        num_free(&typed);
        if (err || !resize_page(w, spec)) {
            num_free(&staged.ans);
            num_free(&staged.prev_ans);
            scientific_free_snapshot(a, &snap);
            side_pane_rollback_page_switch(w, prev_page, prev_open, prev_requested, prev_docked, prev_auto_grown,
                                           prev_width_dip);
            return false;
        }
        num_free(&sci->ans);
        num_free(&sci->prev_ans);
        *sci = staged;
        scientific_commit_if_changed(a, &snap);
    } else if (valid && a->page == SCIENTIFIC_PAGE && page == STANDARD_PAGE && sci->finished &&
               s->pending == STD_OP_NONE) {
        Standard staged = *s;
        staged.cur = (Num){0};
        if (std_paste(&staged, &sci->ans) || !resize_page(w, spec)) {
            num_free(&staged.cur);
            side_pane_rollback_page_switch(w, prev_page, prev_open, prev_requested, prev_docked, prev_auto_grown,
                                           prev_width_dip);
            return false;
        }
        num_free(&s->cur);
        *s = staged;
        a->places = 0;
    } else if (!resize_page(w, spec)) {
        side_pane_rollback_page_switch(w, prev_page, prev_open, prev_requested, prev_docked, prev_auto_grown,
                                       prev_width_dip);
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
    bool same = a->page == SMALL_PAGE; /* what the small window shows is Standard's already */
    a->page = page;
    a->row = next;
    if (!maximized) {
        a->width = (spec->width * a->dpi + 48) / 96;
        a->height = (spec->height * a->dpi + 48) / 96;
    }
    side_pane_on_page_switch(w, prev_page, page);
    if (page == STANDARD_PAGE && !same) calculator_present_value(a);
    else if (page == SCIENTIFIC_PAGE) scientific_present(a);
    else if (page == PROGRAMMER_PAGE) programmer_present(a);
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
        return false;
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

static im_fixed dips(int px, unsigned dpi) {
    return (im_fixed)((int64_t)px * 96 * IM_ONE / dpi);
}

im_caption_hit calculator_caption_hit(const im_window *window, int x, int y, unsigned dpi) {
    Calculator *a = window->user;
    if (!dpi || x < 0 || y < 0) return IM_CAPTION_CLIENT;
    im_fixed dx = dips(x, dpi), dy = dips(y, dpi);
    im_rect r = a->logo;
    int left = physical(r.left, dpi), top = physical(r.top, dpi);
    if (x >= left && x < left + physical(r.right - r.left, dpi) &&
        y >= top && y < top + physical(r.bottom - r.top, dpi)) return IM_CAPTION_ICON;
    PadRect back;
    if (a->page == SMALL_PAGE && calculator_target(a, PAGE_ACTION, &back) && x >= back.x && x < back.x + back.w &&
        y >= back.y && y < back.y + back.h) return IM_CAPTION_CONTROL;
    im_title_part part = im_title_bar_hit(&a->caption, dx, dy, IM_DEVICE_MOUSE);
    if (part == IM_TITLE_NATIVE && dx < a->caption.options.left_inset) return IM_CAPTION_DRAG;
    return part == IM_TITLE_DRAG ? IM_CAPTION_DRAG : IM_CAPTION_CLIENT;
}

/* The application identity is RGBA artwork, separate from the SDK symbol catalogue.
 * Reserve it in the leading inset so the SDK can lay out a compact caption. */
static void logo(im_surface *s, im_rect r, int dpi, bool inactive) {
    static const uint32_t *const icons[] = {identity_16, identity_20, identity_24, identity_28, identity_32,
                                            identity_36, identity_40, identity_44, identity_48};
    int size = physical(r.right - r.left, dpi);
    im_fixed opacity = im_value(&s->palette, IM_VALUE_TitleBarDeactivatedOpacity)[0];
    int slot = size < 16 ? 0 : size > 48 ? 8 : (size - 16 + 2) / 4;
    int side = 16 + 4 * slot;
    int left = physical(r.left, dpi), top = physical(r.top, dpi);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            uint32_t pixel = icons[slot][y * side / size * side + x * side / size];
            if (inactive) pixel = (pixel & (UINT32_MAX >> 8)) | ((((pixel >> 24) * opacity + IM_ONE / 2) / IM_ONE) << 24);
            if (!(pixel >> 24)) continue;
            im_fixed l = (left + x) * IM_ONE, t = (top + y) * IM_ONE;
            im_fill_argb(s, (im_rect){l, t, l + IM_ONE, t + IM_ONE}, (im_radii){0}, pixel);
        }
    }
}

bool calculator_caption(im_window *w, im_surface *s, bool accent) {
    Calculator *a = w->user;
    int height = caption_height(&s->palette, a->page, a->row.text_scale);
    im_fixed left = 0, right = 138 * IM_ONE;
    if (w->state) {
        /* The title bar's height joins the client, so keep the size from before it. */
        int client_width = w->width > w->min_width ? w->width : w->min_width;
        int client_height = w->height > w->min_height ? w->height : w->min_height;
        if (a->caption_height != height) {
            if (!a->set_caption(w, height, calculator_caption_hit)) return false;
            a->caption_height = height;
        }
        if (!a->caption_ready) {
            if (im_window_get_state(w) == IM_WINDOW_NORMAL && !a->set_client(w, client_width, client_height))
                return false;
            if (!im_window_set_icon_rgba(w, identity_64, 64, 64)) return false;
            a->caption_ready = true;
        }
        im_caption_metrics metrics;
        if (!im_window_caption_metrics(w, &metrics) || !metrics.dpi) return false;
        left = dips(metrics.left_inset, metrics.dpi);
        right = dips(metrics.right_inset, metrics.dpi);
    }
    im_fixed width = dips(s->width, a->dpi);
    im_fixed margin = im_value(&s->palette, IM_VALUE_TitleBarIconMargin)[2];
    im_fixed side = im_value(&s->palette, IM_VALUE_TitleBarIconMaxWidth)[0];
    im_fixed x = left + margin, y = (height * IM_ONE - side) / 2;
    a->logo = (im_rect){x, y, x + side, y + side};
    im_fixed padding = im_value(&s->palette, IM_VALUE_TitleBarLeftHeaderPaddingWidth)[0];
    im_title_bar_options o = {.width = width, .left_inset = a->logo.right + margin - padding,
                              .right_inset = right, .title = a->page == SMALL_PAGE ? NULL : "Calculator",
                              .name = "Calculator", .inactive = !w->active, .text_scale = a->row.text_scale,
                              .accent_title_bars = accent, .palette = s->palette, .caption = calculator_style(a, 400, false),
                              .alloc = im_host_allocator(&a->host)};
    o.caption.font_size = im_type_ramp(IM_TYPE_CAPTION)->font_size;
    o.caption.line_height = 16 * IM_ONE;
    /* The Date views centre their compact caption group, including the drag region. */
    if (a->page == DATE_PAGE || a->page == ADD_DATE_PAGE) {
        im_title_layout measured;
        if (!im_title_bar_measure(&o, &measured)) return false;
        im_fixed drag = im_value(&s->palette, IM_VALUE_TitleBarMinDragRegionWidth)[0];
        im_fixed spare = width - right - drag - measured.parts[IM_TITLE_TEXT].right;
        if (spare > 0) {
            o.left_inset += spare / 2;
            a->logo.left += spare / 2;
            a->logo.right += spare / 2;
        }
    }
    if (!im_title_bar_update(&a->caption, &o, im_host_now_ms(&a->host))) return false;
    logo(s, a->logo, a->dpi, !w->active);
    return im_title_bar_draw(&a->caption, s);
}
