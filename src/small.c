#include "standard.h"

enum { LARGEST_WIDTH = 400 };

/* The small window is Standard at another size, in front of other windows. Each of the two keeps its own place. */

/* Width of its button: the caption's parts share what a narrow window lacks, as they do in the design. */
void small_row(FirstRow *row) {
    enum { ICON = 48, DRAG = 48, BUTTON = 40, NATIVE = 138 };
    int spare = row->width - ICON - DRAG - BUTTON - NATIVE;
    im_fixed x = (ICON + DRAG + (spare > 0 ? spare : 0)) * IM_ONE;
    im_fixed width = BUTTON * IM_ONE;
    if (spare < 0) width += (im_fixed)((int64_t)spare * BUTTON * IM_ONE / (BUTTON + NATIVE));
    row->items[row->count++] = (RowItem){.name = "Back to full view", .x = x, .y = 2 * IM_ONE, .width = width,
                                         .height = 28 * IM_ONE, .control = PAGE_ACTION, .radius = 4};
    row->items[row->count++] = (RowItem){.name = "symbol", .x = x + (width - 16 * IM_ONE) / 2, .y = 8 * IM_ONE,
                                         .width = 16 * IM_ONE, .height = 16 * IM_ONE, .control = NO_CONTROL,
                                         .icon = IM_ICON_BACK_TO_WINDOW};
}

/* Only a normal window takes a new size. The place it had comes back with its state. */
static bool leave_place(im_window *w, im_window_placement *place) {
    if (!im_window_get_placement(w, place)) return false;
    return im_window_get_state(w) == IM_WINDOW_NORMAL || im_window_set_state(w, IM_WINDOW_NORMAL);
}

static bool hold(im_window *w, bool small) {
    Calculator *a = w->user;
    return a->set_maximum(w, small ? LARGEST_WIDTH : 0, small ? pages[SMALL_PAGE].height : 0) &&
           a->set_topmost(w, small);
}

/* Another page opens from the small window as from the full one. Where it cannot, the small window stays. */
bool calculator_leave_small(im_window *w, Page page) {
    if (calculator_small(w, false)) {
        if (calculator_switch(w, page)) return true;
        calculator_small(w, true);
    }
    calculator_notify(w, "Page change failed");
    return false;
}

static void sync_size(im_window *w) {
    Calculator *a = w->user;
    if (w->state && w->width > 0 && w->height > 0) {
        a->width = (w->width * a->dpi + 48) / 96;
        a->height = (w->height * a->dpi + 48) / 96;
    }
    if (a->pane.open) side_pane_sync_layout(w);
    FirstRow row;
    int main_width = calculator_main_width_dip(a);
    if (a->row.width != main_width && calculator_row(a, a->page, main_width, a->row.text_scale, &row))
        a->row = row;
}

bool calculator_small(im_window *w, bool small) {
    Calculator *a = w->user;
    Page from = a->page, to = small ? SMALL_PAGE : STANDARD_PAGE;
    if (from == to) return true;
    if (!w->state) return calculator_switch(w, to);
    im_window_placement here;
    if (!leave_place(w, &here)) return false;
    /* Defer restoring the side pane until the full window placement is back. */
    bool defer_ok = !small && a->placed[0];
    if (defer_ok) a->pane.defer_open = true;
    /* A limit is lifted before the window grows and set after it has shrunk. */
    a->switching_small = true;
    bool ok = (small || hold(w, false)) && calculator_switch(w, to) && (!small || hold(w, true));
    if (ok && a->placed[small]) ok = a->set_place(w, &a->place[small]);
    if (ok) {
        a->switching_small = false;
        clipboard_cancel(a);
        a->pane.defer_open = false;
        a->place[!small] = here;
        a->placed[!small] = true;
        sync_size(w);
        if (!small) {
            side_pane_finish_restore(w);
            sync_size(w);
        }
        return true;
    }
    /* Back to the window that was there. */
    a->pane.defer_open = small;
    bool back = (!small || hold(w, false)) && calculator_switch(w, from) && (small || hold(w, true)) &&
                a->set_place(w, &here);
    a->switching_small = false;
    a->pane.defer_open = false;
    if (back) {
        sync_size(w);
        if (small) {
            side_pane_finish_restore(w);
            sync_size(w);
        }
    }
    if (!back) {
        a->failed = true;
        im_window_close(w);
    }
    return false;
}
