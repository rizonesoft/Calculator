#include "standard.h"
#include "../engine/text.h"
#include "button.h"
#include "gradient.h"
#include "icon.h"
#include "ui/text.h"
#include <impossible/win_host.h>

enum {
    PANE_WIDTH_DIP = 240,
    PANE_TAB_HEIGHT_DIP = 40,
    PANE_ACTION_SIZE_DIP = 32,
    PANE_TOUCH_HOLD_MS = 500,
    PANE_TOUCH_MOVE_SLOP_DIP = 8
};

static int px_from_dip(im_fixed dip, int dpi) {
    return (int)(((int64_t)dip * dpi + 48 * IM_ONE) / (96 * IM_ONE));
}

static im_fixed dip_from_px(int px, int dpi) {
    return (im_fixed)((int64_t)px * 96 * IM_ONE / dpi);
}

static int width_dip_of(const Calculator *a) {
    return (a->width * 96 + a->dpi / 2) / a->dpi;
}

static int height_dip_of(const Calculator *a) {
    return (a->height * 96 + a->dpi / 2) / a->dpi;
}

static bool has_history_page(Page page) {
    return page <= PROGRAMMER_PAGE;
}

static im_fixed caption_top_dip(const Calculator *a) {
    im_fixed h = im_value(&a->caption.options.palette, IM_VALUE_TitleBarCompactHeight)[0];
    im_fixed line = im_scale_text_size(16 * IM_ONE, a->row.text_scale);
    if (a->page != SMALL_PAGE && line > h) h = line;
    return ((h + IM_ONE - 1) / IM_ONE) * IM_ONE;
}

static uint32_t active_list_count(const Calculator *a) {
    return a->pane.tab == PANE_TAB_HISTORY ? history_count(&a->history)
                                           : (uint32_t)a->calc.memory->count;
}

static im_fixed scaled_dip(int dip, uint32_t text_scale) {
    return im_scale_text_size(dip * IM_ONE, text_scale ? text_scale : 100);
}

static im_fixed text_advance(Calculator *a, const char *text, int size, int weight) {
    im_text_style style = calculator_style(a, weight, false);
    style.font_size = size * IM_ONE;
    im_text_layout layout;
    if (!text || !*text || !im_text_layout_build(&layout, im_host_allocator(&a->host), text, txt_len(text), &style))
        return 0;
    im_fixed unit = IM_ONE / 64;
    im_fixed w = (layout.width + unit - 1) / unit * unit;
    im_text_layout_destroy(&layout);
    return w;
}

static void record_item(SidePane *pane, RowItem item) {
    if (pane->layout_count < PANE_LAYOUT_MAX)
        pane->layout_items[pane->layout_count++] = item;
}

static void format_history_expr(const Calculator *a, const HistoryEntry *entry, char *out, size_t cap) {
    calculator_format_text(&a->format, entry->expression, out, cap);
    txt_cat(out, cap, " =");
}

static void format_history_val(const Calculator *a, const HistoryEntry *entry, char *out, size_t cap) {
    if (entry->mode == HISTORY_PROGRAMMER) {
        calculator_format_text(&a->format, entry->result, out, cap);
    } else {
        calculator_format_value(&a->format, &entry->exact, entry->places, out, cap);
    }
}

static void format_memory_val(const Calculator *a, int index, char *out, size_t cap) {
    const Num *v = memory_get(a->calc.memory, index);
    if (!v) {
        if (cap) out[0] = 0;
        return;
    }
    calculator_format_value(&a->format, v, memory_places(a->calc.memory, index), out, cap);
}

static im_fixed entry_base_h(const Calculator *a, PaneTab tab) {
    im_fixed expr_h = scaled_dip(20, a->row.text_scale);
    im_fixed val_h = scaled_dip(28, a->row.text_scale);
    return (tab == PANE_TAB_HISTORY ? expr_h : 0) + val_h + 16 * IM_ONE;
}

static void invalidate_height_cache(SidePane *pane) {
    pane->cache_valid = false;
    memset(pane->cached_h, 0, sizeof pane->cached_h);
}

static im_fixed measure_row_height(Calculator *a, im_allocator alloc, uint32_t index, im_fixed inner_w) {
    SidePane *pane = &a->pane;
    im_fixed base = entry_base_h(a, pane->tab);
    if (index >= 1000) return base;
    if (pane->cache_valid && pane->cached_h[index])
        return (im_fixed)pane->cached_h[index] * (IM_ONE / 16);

    im_fixed expr_line_h = scaled_dip(20, a->row.text_scale);
    im_fixed val_line_h = scaled_dip(28, a->row.text_scale);
    im_fixed total = 16 * IM_ONE;
    char buf[22 * (HISTORY_EXPR_MAX + 4)];

    if (pane->tab == PANE_TAB_HISTORY) {
        const HistoryEntry *entry = history_get(&a->history, index);
        if (!entry) return base;
        format_history_expr(a, entry, buf, sizeof buf);
        size_t elen = txt_len(buf);
        if (elen <= 22 && inner_w >= 180 * IM_ONE) {
            total += expr_line_h;
        } else {
            im_text_style style = calculator_style(a, 400, true);
            style.font_size = scaled_dip(14, a->row.text_scale);
            style.line_height = expr_line_h;
            style.max_width = inner_w;
            style.wrap = IM_TEXT_WRAP;
            style.align = IM_TEXT_ALIGN_RIGHT;
            im_fixed mw = 0, mh = expr_line_h;
            if (im_text_layout_measure(alloc, buf, elen, &style, &mw, &mh) && mh > expr_line_h)
                total += mh;
            else
                total += expr_line_h;
        }
        format_history_val(a, entry, buf, sizeof buf);
    } else {
        format_memory_val(a, (int)index, buf, sizeof buf);
    }
    size_t vlen = txt_len(buf);
    if (vlen <= 14 && inner_w >= 180 * IM_ONE) {
        total += val_line_h;
    } else {
        im_text_style style = calculator_style(a, 600, true);
        style.font_size = scaled_dip(21, a->row.text_scale);
        style.line_height = val_line_h;
        style.max_width = inner_w;
        style.wrap = IM_TEXT_WRAP;
        style.align = IM_TEXT_ALIGN_RIGHT;
        im_fixed mw = 0, mh = val_line_h;
        if (im_text_layout_measure(alloc, buf, vlen, &style, &mw, &mh) && mh > val_line_h)
            total += mh;
        else
            total += val_line_h;
    }
    int64_t ticks = ((int64_t)total * 16 + IM_ONE - 1) / IM_ONE;
    if (ticks > 0 && ticks <= UINT16_MAX) pane->cached_h[index] = (uint16_t)ticks;
    return total;
}

static void compute_pane_geometry(Calculator *a) {
    SidePane *pane = &a->pane;
    int w_dip = width_dip_of(a);
    int h_dip = height_dip_of(a);
    im_fixed cap_y = caption_top_dip(a);
    if (pane->docked) {
        im_fixed x = (im_fixed)(w_dip - PANE_WIDTH_DIP) * IM_ONE;
        pane->bounds = (im_rect){x, cap_y, (im_fixed)w_dip * IM_ONE, (im_fixed)h_dip * IM_ONE};
    } else {
        im_fixed body_h = (im_fixed)h_dip * IM_ONE - cap_y;
        im_fixed overlay_h = (im_fixed)(((int64_t)body_h * 62 + 50) / 100);
        im_fixed y = (im_fixed)h_dip * IM_ONE - overlay_h;
        pane->bounds = (im_rect){0, y, (im_fixed)w_dip * IM_ONE, (im_fixed)h_dip * IM_ONE};
    }

    im_fixed border_left = pane->docked ? IM_ONE : 0;
    im_fixed line_h = scaled_dip(20, a->row.text_scale);
    im_fixed tab_h = line_h + 20 * IM_ONE;
    if (tab_h < PANE_TAB_HEIGHT_DIP * IM_ONE) tab_h = PANE_TAB_HEIGHT_DIP * IM_ONE;
    pane->tab_h = tab_h;

    int tab_size = (int)((scaled_dip(14, a->row.text_scale) + IM_ONE / 2) / IM_ONE);
    im_fixed hw = text_advance(a, "History", tab_size, pane->tab == PANE_TAB_HISTORY ? 600 : 400) + 20 * IM_ONE;
    im_fixed mw = text_advance(a, "Memory", tab_size, pane->tab == PANE_TAB_MEMORY ? 600 : 400) + 20 * IM_ONE;
    im_fixed tx = pane->bounds.left + border_left + 8 * IM_ONE;
    pane->tab_rect[0] = (im_rect){tx, pane->bounds.top, tx + hw, pane->bounds.top + tab_h};
    pane->tab_rect[1] = (im_rect){tx + hw, pane->bounds.top, tx + hw + mw, pane->bounds.top + tab_h};

    im_fixed clear_y = pane->bounds.top + (tab_h - 36 * IM_ONE) / 2;
    im_fixed clear_r = pane->bounds.right - 8 * IM_ONE;
    pane->clear_rect = (im_rect){clear_r - 40 * IM_ONE, clear_y, clear_r, clear_y + 36 * IM_ONE};

    pane->list_rect = (im_rect){
        pane->bounds.left + border_left + 6 * IM_ONE,
        pane->bounds.top + tab_h,
        pane->bounds.right - 6 * IM_ONE,
        pane->bounds.bottom
    };
    if (pane->list_rect.right < pane->list_rect.left) pane->list_rect.right = pane->list_rect.left;
    if (pane->list_rect.bottom < pane->list_rect.top) pane->list_rect.bottom = pane->list_rect.top;
}

static bool rect_contains(im_rect r, im_fixed x, im_fixed y) {
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}

static int64_t pane_max_logical(const SidePane *pane) {
    int64_t vp = (int64_t)pane->list_rect.bottom - (int64_t)pane->list_rect.top;
    if (vp < 0) vp = 0;
    return pane->content_h > vp ? pane->content_h - vp : 0;
}

static im_fixed pane_max_view(const SidePane *pane) {
    int64_t max_l = pane_max_logical(pane);
    int div = pane->scroll_div > 0 ? pane->scroll_div : 1;
    return max_l > 0 ? (im_fixed)((max_l + div - 1) / div) : 0;
}

static int64_t pane_scroll_y(const SidePane *pane) {
    int64_t max_l = pane_max_logical(pane);
    if (max_l <= 0) return 0;
    im_fixed max_v = pane_max_view(pane);
    im_fixed off = pane->scroll.scroller.axis[IM_SCROLLER_Y].offset;
    if (off <= 0) return 0;
    if (max_v > 0 && off >= max_v) return max_l;
    int div = pane->scroll_div > 0 ? pane->scroll_div : 1;
    int64_t y = (int64_t)off * (int64_t)div;
    return y > max_l ? max_l : y;
}

static void pane_scroll_to_logical(SidePane *pane, int64_t logical_y, uint32_t now_ms) {
    int64_t max_l = pane_max_logical(pane);
    if (logical_y < 0) logical_y = 0;
    if (logical_y > max_l) logical_y = max_l;
    im_fixed view_y = 0;
    if (max_l > 0) {
        if (logical_y >= max_l) {
            view_y = pane_max_view(pane);
        } else {
            int div = pane->scroll_div > 0 ? pane->scroll_div : 1;
            view_y = (im_fixed)(logical_y / div);
        }
    }
    (void)im_scroll_view_scroll_to(&pane->scroll, 0, view_y, IM_SCROLLER_PAST_POINTS, now_ms);
}

static int64_t ensure_height_cache(Calculator *a, im_allocator alloc) {
    SidePane *pane = &a->pane;
    int w_dip = width_dip_of(a);
    if (!pane->cache_valid || pane->cache_gen != a->list_gen || pane->cache_tab != (int)pane->tab ||
        pane->cache_width_dip != w_dip || pane->cache_dpi != a->dpi || pane->cache_scale != a->row.text_scale) {
        invalidate_height_cache(pane);
        pane->cache_gen = a->list_gen;
        pane->cache_tab = (int)pane->tab;
        pane->cache_width_dip = w_dip;
        pane->cache_dpi = a->dpi;
        pane->cache_scale = a->row.text_scale;
        pane->cache_valid = true;
    }
    uint32_t count = active_list_count(a);
    pane->list_count = count;
    im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
    if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
    int64_t total = 0;
    im_fixed base = entry_base_h(a, pane->tab);
    for (uint32_t i = 0; i < count; i++) {
        if (i < 1000 && pane->cached_h[i])
            total += (int64_t)pane->cached_h[i] * (IM_ONE / 16);
        else
            total += base;
    }
    if (count > 0) total += 6 * IM_ONE;
    (void)alloc;
    pane->content_h = total;
    int64_t max_l = pane_max_logical(pane);
    pane->scroll_div = max_l > (int64_t)16000 * IM_ONE ? (int)(max_l / ((int64_t)16000 * IM_ONE)) + 1 : 1;
    return total;
}

static bool find_monitor_for_placement(const Calculator *a, const im_window_placement *pl, im_monitor *out) {
    if (!a->get_monitor) return false;
    int cx = pl->left + pl->width / 2;
    int cy = pl->top + pl->height / 2;
    bool found_any = false;
    im_monitor first = {0};
    for (unsigned i = 0; i < 16; i++) {
        im_monitor m;
        if (!a->get_monitor(i, &m)) break;
        if (!found_any) {
            first = m;
            found_any = true;
        }
        if (cx >= m.x && cx < m.x + m.width && cy >= m.y && cy < m.y + m.height) {
            *out = m;
            return true;
        }
    }
    if (found_any) *out = first;
    return found_any;
}

static void save_tab_scroll(SidePane *pane) {
    pane->tab_scroll[pane->tab] = pane_scroll_y(pane);
}

static void restore_tab_scroll(SidePane *pane, uint32_t now_ms) {
    pane_scroll_to_logical(pane, pane->tab_scroll[pane->tab], now_ms);
}

static void on_vbar_scrolled(im_scroll_bar *ctl, im_fixed value, void *ctx) {
    (void)ctl;
    Calculator *a = ctx;
    if (!a) return;
    (void)im_scroll_view_scroll_to(&a->pane.scroll, 0, value, IM_SCROLLER_PAST_POINTS, im_host_now_ms(&a->host));
}

static void sync_vbar(Calculator *a, const im_palette *palette, uint32_t now_ms) {
    SidePane *pane = &a->pane;
    pane->vbar.ctx = a;
    im_fixed dpi_scale = (im_fixed)((int64_t)a->dpi * IM_ONE / 96);
    if (palette) (void)im_scroll_bar_set_palette(&pane->vbar, palette, now_ms);
    im_fixed vp_h = pane->list_rect.bottom - pane->list_rect.top;
    if (vp_h < 0) vp_h = 0;
    im_fixed max_v = pane_max_view(pane);
    int div = pane->scroll_div > 0 ? pane->scroll_div : 1;
    im_fixed vbar_vp = vp_h / div;
    if (max_v > 0 && vbar_vp < IM_ONE) vbar_vp = IM_ONE;
    (void)im_scroll_bar_set_range(&pane->vbar, 0, max_v, vbar_vp);
    im_fixed small_c = (24 * IM_ONE) / div;
    if (small_c <= 0) small_c = IM_ONE;
    (void)im_scroll_bar_set_changes(&pane->vbar, small_c, vbar_vp > 0 ? vbar_vp : vp_h);
    (void)im_scroll_bar_set_value(&pane->vbar, pane->scroll.scroller.axis[IM_SCROLLER_Y].offset);
    (void)im_scroll_bar_set_always_show(&pane->vbar, !pane->scroll.auto_hide, now_ms);
    im_scroll_indicator ind = im_scroll_view_indicator(&pane->scroll, now_ms);
    im_scroll_bar_mode mode = (max_v <= 0 || ind == IM_SCROLL_INDICATOR_NONE) ? IM_SCROLL_BAR_NO_INDICATOR
                              : ind == IM_SCROLL_INDICATOR_MOUSE ? IM_SCROLL_BAR_MOUSE_INDICATOR
                              : IM_SCROLL_BAR_TOUCH_INDICATOR;
    im_scroll_bar_set_mode(&pane->vbar, mode, now_ms);
    im_rect br = im_scroll_view_bar_rect(&pane->scroll, IM_SCROLLER_Y);
    im_scroll_bar_layout(&pane->vbar, br, dpi_scale);
}

void side_pane_init(SidePane *pane, const im_host *host) {
    im_appearance app;
    if (host && host->appearance) {
        if (host->appearance(host->ctx, &app) != IM_HOST_OK) im_appearance_defaults(&app);
    } else {
        im_appearance_defaults(&app);
    }
    *pane = (SidePane){.actions_index = -1, .hover_index = -1, .down_index = -1, .focus_index = -1,
                       .scroll_div = 1};
    im_scroll_view_init(&pane->scroll, &app.palette);
    pane->scroll.bar_visibility[IM_SCROLLER_X] = IM_SCROLL_BAR_HIDDEN;
    pane->scroll.bar_visibility[IM_SCROLLER_Y] = IM_SCROLL_BAR_AUTO;
    im_scroll_view_set_reduced_motion(&pane->scroll, true);
    im_scroll_bar_init(&pane->vbar, &app.palette, false);
    pane->vbar.scrolled = on_vbar_scrolled;
    im_scroll_bar_set_reduced_motion(&pane->vbar, true, 0);
}

void side_pane_free(SidePane *pane) {
    if (!pane) return;
    im_scroll_bar_destroy(&pane->vbar);
    im_scroll_view_destroy(&pane->scroll);
}

void side_pane_cancel_pending(im_window *window) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    pane->down_part = PANE_PART_NONE;
    pane->down_index = -1;
    pane->down_pointer = 0;
    pane->touch_holding = false;
    pane->touch_hold_until = 0;
    pane->actions_pinned_touch = false;
    pane->down_gen = a->list_gen;
    if (pane->hover_part == PANE_PART_NONE) pane->actions_index = pane->focus_index;
}

void side_pane_on_list_mutation(im_window *window) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    side_pane_cancel_pending(window);
    invalidate_height_cache(pane);
    uint32_t count = active_list_count(a);
    if (pane->hover_index >= (int)count) {
        pane->hover_index = -1;
        if (pane->hover_part >= PANE_PART_ENTRY) pane->hover_part = PANE_PART_NONE;
    }
    if (pane->actions_index >= (int)count) pane->actions_index = -1;
    if (pane->focus_part >= PANE_PART_ENTRY) {
        if (count == 0) {
            pane->focus_part = pane->tab == PANE_TAB_HISTORY ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
            pane->focus_index = -1;
            pane->actions_index = -1;
        } else if (pane->focus_index >= (int)count) {
            pane->focus_index = (int)count - 1;
            pane->actions_index = pane->focus_index;
        }
    }
    if (pane->focus_part == PANE_PART_CLEAR_ALL && count == 0) {
        pane->focus_part = pane->tab == PANE_TAB_HISTORY ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
        pane->focus_index = -1;
    }
}

static bool try_restore_auto_width(im_window *w) {
    Calculator *a = w->user;
    SidePane *pane = &a->pane;
    if (!pane->auto_grown) return true;
    int cur_w = width_dip_of(a);
    bool normal = !w->state || im_window_get_state(w) == IM_WINDOW_NORMAL;
    if (!normal || cur_w != pane->expected_width_dip) {
        pane->auto_grown = false;
        return true;
    }
    int restore_dip = cur_w - pane->auto_added_dip;
    if (restore_dip < a->row.min_width) restore_dip = a->row.min_width;
    if (!w->state) {
        a->width = (restore_dip * a->dpi + 48) / 96;
        pane->auto_grown = false;
        return true;
    }
    im_window_placement pl;
    if (!a->get_placement || !a->set_placement || !a->get_placement(w, &pl)) {
        calculator_notify(w, "Could not restore window size");
        return false;
    }
    im_window_placement next = pl;
    next.width = pane->saved_width_px;
    if (pane->shifted_left) next.left = pane->saved_left_px;
    if (pane->saved_dpi && pane->saved_dpi != pl.dpi) {
        next.width = (restore_dip * a->dpi + 48) / 96 + (pl.width - (cur_w * a->dpi + 48) / 96);
    }
    if (!a->set_placement(w, &next)) {
        calculator_notify(w, "Could not restore window size");
        return false;
    }
    pane->auto_grown = false;
    return true;
}

static void open_pane(im_window *w) {
    Calculator *a = w->user;
    SidePane *pane = &a->pane;
    int threshold_dip = a->row.min_width + PANE_WIDTH_DIP;
    int cur_w = width_dip_of(a);
    pane->open = true;
    pane->requested_open = true;
    pane->auto_grown = false;
    pane->shifted_left = false;
    pane->hover_part = PANE_PART_NONE;
    pane->hover_index = -1;
    pane->actions_index = -1;

    if (cur_w >= threshold_dip) {
        pane->docked = true;
    } else if (w->state && im_window_get_state(w) != IM_WINDOW_NORMAL) {
        pane->docked = false;
    } else if (!w->state) {
        im_monitor mon;
        if (a->get_monitor && a->get_monitor(0, &mon) &&
            (int)((int64_t)mon.width * 96 / a->dpi) < threshold_dip) {
            pane->docked = false;
        } else {
            pane->auto_grown = true;
            pane->auto_added_dip = threshold_dip - cur_w;
            pane->expected_width_dip = threshold_dip;
            pane->saved_width_px = a->width;
            pane->saved_dpi = a->dpi;
            a->width = (threshold_dip * a->dpi + 48) / 96;
            pane->docked = true;
        }
    } else {
        im_window_placement pl;
        im_monitor mon;
        if (!a->get_placement || !a->set_placement || !a->get_placement(w, &pl) ||
            !find_monitor_for_placement(a, &pl, &mon)) {
            pane->docked = false;
        } else {
            int mon_w_dip = (int)((int64_t)mon.width * 96 / a->dpi);
            if (mon_w_dip < threshold_dip) {
                pane->docked = false;
            } else {
                int add_dip = threshold_dip - cur_w;
                int add_px = (add_dip * a->dpi + 48) / 96;
                im_window_placement next = pl;
                next.width = pl.width + add_px;
                if (next.left + next.width > mon.x + mon.width) {
                    next.left = mon.x + mon.width - next.width;
                    if (next.left < mon.x) next.left = mon.x;
                }
                if (a->set_placement(w, &next)) {
                    im_window_placement after = {0};
                    if (a->get_placement(w, &after) && after.width >= pl.width + add_px - 2) {
                        pane->auto_grown = true;
                        pane->auto_added_dip = add_dip;
                        pane->expected_width_dip = threshold_dip;
                        pane->saved_left_px = pl.left;
                        pane->saved_width_px = pl.width;
                        pane->saved_dpi = pl.dpi;
                        pane->shifted_left = (next.left != pl.left);
                        pane->docked = true;
                    } else {
                        (void)a->set_placement(w, &pl);
                        pane->docked = false;
                    }
                } else {
                    pane->docked = false;
                }
            }
        }
    }

    compute_pane_geometry(a);
    restore_tab_scroll(pane, im_host_now_ms(&a->host));
    FirstRow row;
    if (calculator_row(a, a->page, calculator_main_width_dip(a), a->row.text_scale, &row))
        a->row = row;
    if (w->state) im_window_invalidate(w, 0, 0, a->width, a->height);
}

static void close_pane(im_window *w, bool restore_focus) {
    Calculator *a = w->user;
    SidePane *pane = &a->pane;
    save_tab_scroll(pane);
    side_pane_cancel_pending(w);
    pane->open = false;
    pane->requested_open = false;
    pane->docked = false;
    pane->has_focus = false;
    pane->focus_part = PANE_PART_NONE;
    pane->focus_index = -1;
    pane->actions_index = -1;
    pane->hover_part = PANE_PART_NONE;
    pane->hover_index = -1;
    (void)try_restore_auto_width(w);
    if (restore_focus) a->focus = HISTORY;
    FirstRow row;
    if (calculator_row(a, a->page, calculator_main_width_dip(a), a->row.text_scale, &row))
        a->row = row;
    if (w->state) im_window_invalidate(w, 0, 0, a->width, a->height);
}

bool side_pane_toggle(im_window *window) {
    Calculator *a = window->user;
    if (!has_history_page(a->page)) return false;
    if (a->pane.open) close_pane(window, a->pane.has_focus);
    else open_pane(window);
    return true;
}

void side_pane_sync_layout(im_window *window) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return;
    int cur_w = width_dip_of(a);
    if (pane->auto_grown && cur_w != pane->expected_width_dip) pane->auto_grown = false;
    bool new_docked = cur_w >= a->row.min_width + PANE_WIDTH_DIP;
    if (new_docked != pane->docked) {
        side_pane_cancel_pending(window);
        pane->docked = new_docked;
    }
    compute_pane_geometry(a);
}

void side_pane_on_env_change(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return;
    if (e->kind == IM_POINTER_CANCEL || e->kind == IM_TOUCH_CANCEL ||
        e->kind == IM_WINDOW_FOCUS_LOST || e->kind == IM_DPI_CHANGED ||
        e->kind == IM_THEME_CHANGED || e->kind == IM_NUMBER_FORMAT_CHANGED ||
        (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active)) {
        side_pane_cancel_pending(window);
        pane->hover_part = PANE_PART_NONE;
        pane->hover_index = -1;
        if (e->kind == IM_DPI_CHANGED || e->kind == IM_NUMBER_FORMAT_CHANGED)
            invalidate_height_cache(pane);
    }
    if (e->kind == IM_DISPLAYS_CHANGED || e->kind == IM_DPI_CHANGED || e->kind == IM_WINDOW_MOVED) {
        side_pane_sync_layout(window);
    }
}

void side_pane_on_page_switch(im_window *window, Page from, Page to) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (has_history_page(from) && !has_history_page(to) && pane->open) {
        save_tab_scroll(pane);
        side_pane_cancel_pending(window);
        pane->open = false;
        pane->docked = false;
        pane->has_focus = false;
        pane->focus_part = PANE_PART_NONE;
        pane->focus_index = -1;
        pane->actions_index = -1;
        pane->auto_grown = false;
    } else if (!has_history_page(from) && has_history_page(to) && pane->requested_open && !pane->open) {
        open_pane(window);
    }
}

void side_pane_rollback_page_switch(im_window *window, Page prev, bool prev_open, bool prev_requested,
                                    bool prev_docked, bool prev_auto_grown, int prev_width_dip) {
    (void)prev;
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    pane->open = prev_open;
    pane->requested_open = prev_requested;
    pane->docked = prev_docked;
    pane->auto_grown = prev_auto_grown;
    pane->expected_width_dip = prev_width_dip;
    if (pane->open) compute_pane_geometry(a);
}

static void switch_tab(im_window *window, PaneTab tab) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (pane->tab == tab) return;
    side_pane_cancel_pending(window);
    save_tab_scroll(pane);
    pane->tab = tab;
    pane->hover_part = PANE_PART_NONE;
    pane->hover_index = -1;
    pane->actions_index = -1;
    if (pane->has_focus) {
        pane->focus_part = tab == PANE_TAB_HISTORY ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
        pane->focus_index = -1;
    }
    invalidate_height_cache(pane);
    compute_pane_geometry(a);
    restore_tab_scroll(pane, im_host_now_ms(&a->host));
}

static void row_rect_for_index(Calculator *a, im_allocator alloc, uint32_t target, int64_t *out_y, im_fixed *out_h) {
    SidePane *pane = &a->pane;
    im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
    if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
    im_fixed base = entry_base_h(a, pane->tab);
    int64_t y = 0;
    for (uint32_t i = 0; i < target; i++) {
        if (pane->cache_valid && i < 1000 && pane->cached_h[i])
            y += (int64_t)pane->cached_h[i] * (IM_ONE / 16);
        else
            y += base;
    }
    if (out_y) *out_y = y;
    if (out_h) *out_h = measure_row_height(a, alloc, target, inner_w);
}

static void action_rects(im_rect row, im_rect *copy_r, im_rect *rem_r) {
    im_fixed size = PANE_ACTION_SIZE_DIP * IM_ONE;
    im_fixed x = row.left + 4 * IM_ONE;
    im_fixed y = row.bottom - size - 2 * IM_ONE;
    if (y < row.top) y = row.top;
    *copy_r = (im_rect){x, y, x + size, y + size};
    *rem_r = (im_rect){x + size + 2 * IM_ONE, y, x + 2 * size + 2 * IM_ONE, y + size};
}

static bool hit_pane(Calculator *a, im_fixed dx, im_fixed dy, PanePart *out_part, int *out_index) {
    SidePane *pane = &a->pane;
    *out_part = PANE_PART_NONE;
    *out_index = -1;
    if (!pane->open || !rect_contains(pane->bounds, dx, dy)) return false;
    if (rect_contains(pane->tab_rect[0], dx, dy)) {
        *out_part = PANE_PART_TAB_HISTORY;
        return true;
    }
    if (rect_contains(pane->tab_rect[1], dx, dy)) {
        *out_part = PANE_PART_TAB_MEMORY;
        return true;
    }
    if (rect_contains(pane->clear_rect, dx, dy)) {
        if (active_list_count(a) > 0) *out_part = PANE_PART_CLEAR_ALL;
        return true;
    }
    if (!rect_contains(pane->list_rect, dx, dy)) return true;

    im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
    if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
    uint32_t count = active_list_count(a);
    im_fixed base = entry_base_h(a, pane->tab);
    int64_t y = (int64_t)pane->list_rect.top - pane_scroll_y(pane);
    im_allocator alloc = im_host_allocator(&a->host);
    for (uint32_t i = 0; i < count; i++) {
        im_fixed h = (pane->cache_valid && i < 1000 && pane->cached_h[i])
                         ? (im_fixed)pane->cached_h[i] * (IM_ONE / 16)
                         : base;
        if (y + h <= (int64_t)pane->list_rect.top) {
            y += h;
            continue;
        }
        if (y >= (int64_t)pane->list_rect.bottom) break;
        h = measure_row_height(a, alloc, i, inner_w);
        im_fixed y_dip = (im_fixed)y;
        im_rect r = {pane->list_rect.left, y_dip, pane->list_rect.right, y_dip + h};
        if (rect_contains(r, dx, dy)) {
            if ((int)i == pane->actions_index) {
                im_rect copy_r, rem_r;
                action_rects(r, &copy_r, &rem_r);
                if (rect_contains(copy_r, dx, dy)) {
                    *out_part = PANE_PART_ACTION_COPY;
                    *out_index = (int)i;
                    return true;
                }
                if (rect_contains(rem_r, dx, dy)) {
                    *out_part = PANE_PART_ACTION_REMOVE;
                    *out_index = (int)i;
                    return true;
                }
            }
            *out_part = PANE_PART_ENTRY;
            *out_index = (int)i;
            return true;
        }
        y += h;
    }
    return true;
}

static void recall_entry(im_window *window, int index) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (index < 0 || (uint32_t)index >= active_list_count(a)) return;
    if (pane->tab == PANE_TAB_HISTORY) {
        const HistoryEntry *entry = history_get(&a->history, (uint32_t)index);
        if (!entry) return;
        if (entry->mode == HISTORY_PROGRAMMER) {
            Num wval = {0};
            int err = history_word_to_num(entry->word, &wval);
            if (!err) {
                err = std_recall_value(&a->calc, &wval);
                num_free(&wval);
            }
            if (err) {
                calculator_notify(window, calc_error_text(err));
                return;
            }
            a->places = 0;
        } else {
            int err = std_recall_value(&a->calc, &entry->exact);
            if (err) {
                calculator_notify(window, calc_error_text(err));
                return;
            }
            a->places = entry->places;
        }
    } else {
        const Num *val = memory_get(a->calc.memory, index);
        if (!val) return;
        int err = std_recall_value(&a->calc, val);
        if (err) {
            calculator_notify(window, calc_error_text(err));
            return;
        }
        a->places = memory_places(a->calc.memory, index);
    }
    a->notice = NULL;
    calculator_present_value(a);
}

static void copy_entry(im_window *window, int index) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (index < 0 || (uint32_t)index >= active_list_count(a)) return;
    if (pane->tab == PANE_TAB_HISTORY) {
        const HistoryEntry *entry = history_get(&a->history, (uint32_t)index);
        if (!entry) return;
        if (entry->mode == HISTORY_PROGRAMMER) {
            Num wval = {0};
            int err = history_word_to_num(entry->word, &wval);
            if (err) {
                calculator_notify(window, calc_error_text(err));
                return;
            }
            calculator_copy_value(window, &wval);
            num_free(&wval);
        } else {
            calculator_copy_value(window, &entry->exact);
        }
    } else {
        const Num *val = memory_get(a->calc.memory, index);
        if (val) calculator_copy_value(window, val);
    }
}

static void remove_entry(im_window *window, int index) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    bool ok = pane->tab == PANE_TAB_HISTORY ? history_remove(&a->history, (uint32_t)index)
                                            : memory_remove(a->calc.memory, index);
    if (!ok) return;
    calculator_bump_list(a);
    uint32_t left = active_list_count(a);
    if (pane->has_focus) {
        if (left == 0) {
            pane->focus_part = pane->tab == PANE_TAB_HISTORY ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
            pane->focus_index = -1;
            pane->actions_index = -1;
        } else {
            pane->focus_part = PANE_PART_ENTRY;
            pane->focus_index = (uint32_t)index < left ? index : (int)left - 1;
            pane->actions_index = pane->focus_index;
        }
    }
}

static void clear_active_list(im_window *window) {
    Calculator *a = window->user;
    if (!active_list_count(a)) return;
    if (a->pane.tab == PANE_TAB_HISTORY) history_clear(&a->history);
    else memory_clear(a->calc.memory);
    calculator_bump_list(a);
}

static void execute_part(im_window *window, PanePart part, int index) {
    switch (part) {
    case PANE_PART_TAB_HISTORY: switch_tab(window, PANE_TAB_HISTORY); break;
    case PANE_PART_TAB_MEMORY: switch_tab(window, PANE_TAB_MEMORY); break;
    case PANE_PART_CLEAR_ALL: clear_active_list(window); break;
    case PANE_PART_ENTRY: recall_entry(window, index); break;
    case PANE_PART_ACTION_COPY: copy_entry(window, index); break;
    case PANE_PART_ACTION_REMOVE: remove_entry(window, index); break;
    default: break;
    }
}

static void scroll_entry_into_view(im_window *window, int index) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (index < 0 || (uint32_t)index >= active_list_count(a)) return;
    im_allocator alloc = im_host_allocator(&a->host);
    uint32_t now_ms = im_host_now_ms(&a->host);
    compute_pane_geometry(a);
    (void)ensure_height_cache(a, alloc);
    im_fixed vp_h = pane->list_rect.bottom - pane->list_rect.top;
    if (vp_h < 0) vp_h = 0;
    im_fixed view_h = vp_h + pane_max_view(pane);
    im_scroll_view_layout(&pane->scroll, pane->list_rect, pane->list_rect.right - pane->list_rect.left,
                          view_h, now_ms);
    int64_t y = 0;
    im_fixed h = 0;
    row_rect_for_index(a, alloc, (uint32_t)index, &y, &h);
    int64_t cur = pane_scroll_y(pane);
    if (y < cur) {
        pane_scroll_to_logical(pane, y, now_ms);
    } else if (y + h > cur + vp_h) {
        pane_scroll_to_logical(pane, y + h - vp_h, now_ms);
    }
    sync_vbar(a, NULL, now_ms);
}

bool side_pane_contains_px(const im_window *window, int x, int y) {
    const Calculator *a = window->user;
    if (!a->pane.open) return false;
    return rect_contains(a->pane.bounds, dip_from_px(x, a->dpi), dip_from_px(y, a->dpi));
}

bool side_pane_traverse(im_window *window, bool back) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return false;
    uint32_t count = active_list_count(a);
    if (!pane->has_focus) {
        pane->has_focus = true;
        a->focus = NO_CONTROL;
        if (back && count > 0) {
            pane->focus_part = PANE_PART_ENTRY;
            pane->focus_index = (int)count - 1;
            pane->actions_index = pane->focus_index;
            scroll_entry_into_view(window, pane->focus_index);
        } else if (back && count == 0) {
            pane->focus_part = PANE_PART_TAB_MEMORY;
            pane->focus_index = -1;
            pane->actions_index = -1;
        } else {
            pane->focus_part = PANE_PART_TAB_HISTORY;
            pane->focus_index = -1;
            pane->actions_index = -1;
        }
        return true;
    }
    if (!back) {
        if (pane->focus_part == PANE_PART_TAB_HISTORY) {
            pane->focus_part = PANE_PART_TAB_MEMORY;
            return true;
        }
        if (pane->focus_part == PANE_PART_TAB_MEMORY && count > 0) {
            pane->focus_part = PANE_PART_CLEAR_ALL;
            return true;
        }
        if ((pane->focus_part == PANE_PART_TAB_MEMORY && count == 0) ||
            pane->focus_part == PANE_PART_CLEAR_ALL) {
            if (count > 0) {
                pane->focus_part = PANE_PART_ENTRY;
                pane->focus_index = 0;
                pane->actions_index = 0;
                scroll_entry_into_view(window, 0);
                return true;
            }
        }
        pane->has_focus = false;
        pane->focus_part = PANE_PART_NONE;
        pane->focus_index = -1;
        pane->actions_index = -1;
        a->focus = MODE;
        return true;
    }
    if (pane->focus_part >= PANE_PART_ENTRY) {
        pane->actions_index = -1;
        pane->focus_index = -1;
        pane->focus_part = count > 0 ? PANE_PART_CLEAR_ALL : PANE_PART_TAB_MEMORY;
        return true;
    }
    if (pane->focus_part == PANE_PART_CLEAR_ALL) {
        pane->focus_part = PANE_PART_TAB_MEMORY;
        return true;
    }
    if (pane->focus_part == PANE_PART_TAB_MEMORY) {
        pane->focus_part = PANE_PART_TAB_HISTORY;
        return true;
    }
    pane->has_focus = false;
    pane->focus_part = PANE_PART_NONE;
    pane->focus_index = -1;
    pane->actions_index = -1;
    a->focus = RESULT - 1;
    return true;
}

bool side_pane_escape(im_window *window) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return false;
    if (pane->down_part != PANE_PART_NONE || pane->touch_holding) {
        side_pane_cancel_pending(window);
        return true;
    }
    if (pane->actions_pinned_touch || pane->focus_part == PANE_PART_ACTION_COPY ||
        pane->focus_part == PANE_PART_ACTION_REMOVE) {
        pane->actions_pinned_touch = false;
        if (pane->focus_part == PANE_PART_ACTION_COPY || pane->focus_part == PANE_PART_ACTION_REMOVE) {
            pane->focus_part = PANE_PART_ENTRY;
        } else {
            pane->actions_index = -1;
        }
        return true;
    }
    if (!pane->docked) {
        close_pane(window, true);
        return true;
    }
    if (pane->has_focus) {
        pane->has_focus = false;
        pane->focus_part = PANE_PART_NONE;
        pane->focus_index = -1;
        pane->actions_index = -1;
        a->focus = HISTORY;
        return true;
    }
    return false;
}

bool side_pane_next_deadline_ms(im_window *window, uint32_t now_ms, uint32_t *out_delay_ms) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open || !pane->touch_holding) return false;
    int32_t wait = (int32_t)(pane->touch_hold_until - now_ms);
    if (out_delay_ms) *out_delay_ms = wait > 0 ? (uint32_t)wait : 1;
    return true;
}

bool side_pane_tick(im_window *window, uint32_t now_ms) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return false;
    bool changed = im_scroll_view_step(&pane->scroll, now_ms);
    if (im_scroll_bar_step(&pane->vbar, now_ms)) changed = true;
    if (pane->touch_holding && (int32_t)(now_ms - pane->touch_hold_until) >= 0) {
        pane->touch_holding = false;
        if (pane->down_gen == a->list_gen && pane->down_part == PANE_PART_ENTRY &&
            pane->down_index >= 0 && (uint32_t)pane->down_index < active_list_count(a)) {
            pane->actions_index = pane->down_index;
            pane->actions_pinned_touch = true;
            pane->down_part = PANE_PART_NONE;
            changed = true;
        }
    }
    if (changed) sync_vbar(a, NULL, now_ms);
    return changed;
}

static bool handle_pane_key(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open || !pane->has_focus) return false;
    if (e->key == 9 && !(e->mods & ~IM_MOD_SHIFT)) return side_pane_traverse(window, e->mods != 0);
    if (e->mods) return false;
    uint32_t count = active_list_count(a);
    switch (e->key) {
    case 37: /* Left */
        if (pane->focus_part == PANE_PART_TAB_MEMORY) pane->focus_part = PANE_PART_TAB_HISTORY;
        else if (pane->focus_part == PANE_PART_CLEAR_ALL) pane->focus_part = PANE_PART_TAB_MEMORY;
        else if (pane->focus_part == PANE_PART_ENTRY) {
            pane->actions_index = pane->focus_index;
            pane->focus_part = PANE_PART_ACTION_REMOVE;
        } else if (pane->focus_part == PANE_PART_ACTION_REMOVE) pane->focus_part = PANE_PART_ACTION_COPY;
        return true;
    case 39: /* Right */
        if (pane->focus_part == PANE_PART_TAB_HISTORY) pane->focus_part = PANE_PART_TAB_MEMORY;
        else if (pane->focus_part == PANE_PART_TAB_MEMORY && count > 0) pane->focus_part = PANE_PART_CLEAR_ALL;
        else if (pane->focus_part == PANE_PART_ACTION_COPY) pane->focus_part = PANE_PART_ACTION_REMOVE;
        else if (pane->focus_part == PANE_PART_ACTION_REMOVE) pane->focus_part = PANE_PART_ENTRY;
        return true;
    case 38: /* Up */
        if (pane->focus_part >= PANE_PART_ENTRY && pane->focus_index > 0) {
            pane->focus_index--;
            pane->focus_part = PANE_PART_ENTRY;
            pane->actions_index = pane->focus_index;
            scroll_entry_into_view(window, pane->focus_index);
            return true;
        }
        return true;
    case 40: /* Down */
        if (pane->focus_part >= PANE_PART_ENTRY && (uint32_t)(pane->focus_index + 1) < count) {
            pane->focus_index++;
            pane->focus_part = PANE_PART_ENTRY;
            pane->actions_index = pane->focus_index;
            scroll_entry_into_view(window, pane->focus_index);
            return true;
        }
        return true;
    case 36: /* Home */
        if (count > 0) {
            pane->focus_part = PANE_PART_ENTRY;
            pane->focus_index = 0;
            pane->actions_index = 0;
            scroll_entry_into_view(window, 0);
            return true;
        }
        return true;
    case 35: /* End */
        if (count > 0) {
            pane->focus_part = PANE_PART_ENTRY;
            pane->focus_index = (int)count - 1;
            pane->actions_index = pane->focus_index;
            scroll_entry_into_view(window, pane->focus_index);
            return true;
        }
        return true;
    case 46: /* Delete */
        if (pane->focus_part >= PANE_PART_ENTRY && pane->focus_index >= 0) {
            remove_entry(window, pane->focus_index);
            return true;
        }
        return false;
    case 13: /* Enter */
    case 32: /* Space */
        execute_part(window, pane->focus_part, pane->focus_index);
        return true;
    default:
        return false;
    }
}

bool side_pane_event(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return false;
    if (e->kind == IM_KEY_DOWN) {
        if (e->key == 27 && !e->mods && side_pane_escape(window)) return true;
        return handle_pane_key(window, e);
    }
    if (e->kind == IM_KEY_UP || e->kind == IM_TEXT_INPUT) return false;

    im_fixed dx = dip_from_px(e->x, a->dpi);
    im_fixed dy = dip_from_px(e->y, a->dpi);
    bool inside = rect_contains(pane->bounds, dx, dy);
    im_fixed dpi_scale = (im_fixed)((int64_t)a->dpi * IM_ONE / 96);
    uint32_t now_ms = im_host_now_ms(&a->host);
    sync_vbar(a, NULL, now_ms);

    if (e->kind == IM_POINTER_WHEEL) {
        if (!inside) return false;
        im_input_event in;
        if (im_win_event_to_input(e, &in)) {
            in.timestamp_ms = now_ms;
            side_pane_cancel_pending(window);
            (void)im_scroll_view_on_event(&pane->scroll, &in, dpi_scale);
            sync_vbar(a, NULL, now_ms);
        }
        return true;
    }
    if (e->kind == IM_POINTER_MOVE || e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP ||
        e->kind == IM_POINTER_LEAVE || e->kind == IM_POINTER_CANCEL || e->kind == IM_TOUCH_CANCEL) {
        im_rect bar_rect = im_scroll_view_bar_rect(&pane->scroll, IM_SCROLLER_Y);
        bool on_bar = (bar_rect.right > bar_rect.left && bar_rect.bottom > bar_rect.top &&
                       rect_contains(bar_rect, dx, dy));
        im_scroll_view_over_bar(&pane->scroll, IM_SCROLLER_Y, on_bar && e->kind != IM_POINTER_LEAVE, now_ms);
        if (e->kind == IM_POINTER_MOVE && rect_contains(pane->list_rect, dx, dy)) {
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = now_ms;
                (void)im_scroll_view_on_event(&pane->scroll, &in, dpi_scale);
                sync_vbar(a, NULL, now_ms);
            }
        }
        if (im_scroll_bar_is_dragging(&pane->vbar) || on_bar || e->kind == IM_POINTER_LEAVE ||
            e->kind == IM_POINTER_CANCEL || e->kind == IM_TOUCH_CANCEL) {
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = now_ms;
                bool bar_used = im_scroll_bar_on_event(&pane->vbar, &in, dpi_scale, now_ms);
                im_scroll_view_drag_bar(&pane->scroll, im_scroll_bar_is_dragging(&pane->vbar), now_ms);
                if (bar_used && e->kind != IM_POINTER_LEAVE && e->kind != IM_POINTER_CANCEL &&
                    e->kind != IM_TOUCH_CANCEL) {
                    if (pane->down_part != PANE_PART_NONE) side_pane_cancel_pending(window);
                    sync_vbar(a, NULL, now_ms);
                    return true;
                }
            }
        }
    }
    if (e->kind == IM_POINTER_LEAVE) {
        if (pane->down_part != PANE_PART_NONE && e->pointer_id == pane->down_pointer)
            side_pane_cancel_pending(window);
        pane->hover_part = PANE_PART_NONE;
        pane->hover_index = -1;
        if (!pane->has_focus && !pane->actions_pinned_touch) pane->actions_index = -1;
        return false;
    }
    if (e->kind == IM_POINTER_CANCEL || e->kind == IM_TOUCH_CANCEL) {
        side_pane_cancel_pending(window);
        return false;
    }
    if ((e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP) &&
        e->pointer_kind == IM_POINTER_KIND_MOUSE && e->mouse_button != IM_MOUSE_BUTTON_PRIMARY) {
        return inside;
    }
    if (e->kind == IM_POINTER_MOVE || e->kind == IM_TOUCH_MOVE) {
        if (e->kind == IM_TOUCH_MOVE && pane->touch_holding) {
            int slop = px_from_dip(PANE_TOUCH_MOVE_SLOP_DIP * IM_ONE, a->dpi);
            int ddx = e->x - pane->touch_start_x, ddy = e->y - pane->touch_start_y;
            if (ddx * ddx + ddy * ddy > slop * slop) {
                pane->touch_holding = false;
                pane->down_part = PANE_PART_NONE;
            }
        }
        if (e->kind == IM_TOUCH_MOVE && inside) {
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = im_host_now_ms(&a->host);
                (void)im_scroll_view_on_event(&pane->scroll, &in, dpi_scale);
            }
        }
        if (e->kind == IM_POINTER_MOVE) {
            PanePart part = PANE_PART_NONE;
            int idx = -1;
            if (hit_pane(a, dx, dy, &part, &idx)) {
                pane->hover_part = part;
                pane->hover_index = idx;
                if (part >= PANE_PART_ENTRY) pane->actions_index = idx;
                else if (!pane->has_focus && !pane->actions_pinned_touch) pane->actions_index = -1;
                if (pane->down_part != PANE_PART_NONE && e->pointer_id == pane->down_pointer &&
                    (part != pane->down_part || idx != pane->down_index))
                    side_pane_cancel_pending(window);
                return true;
            }
            pane->hover_part = PANE_PART_NONE;
            pane->hover_index = -1;
            if (!pane->has_focus && !pane->actions_pinned_touch) pane->actions_index = -1;
        }
        return inside;
    }
    if (e->kind == IM_POINTER_DOWN || e->kind == IM_TOUCH_DOWN) {
        if (!inside) {
            if (pane->has_focus) {
                pane->has_focus = false;
                pane->focus_part = PANE_PART_NONE;
                pane->focus_index = -1;
            }
            pane->actions_pinned_touch = false;
            if (!pane->docked) pane->actions_index = -1;
            return false;
        }
        a->focus = NO_CONTROL;
        pane->has_focus = false;
        pane->focus_part = PANE_PART_NONE;
        pane->focus_index = -1;
        PanePart part = PANE_PART_NONE;
        int idx = -1;
        (void)hit_pane(a, dx, dy, &part, &idx);
        pane->down_part = part;
        pane->down_index = idx;
        pane->down_pointer = e->pointer_id;
        pane->down_gen = a->list_gen;
        if (e->kind == IM_TOUCH_DOWN && part == PANE_PART_ENTRY) {
            pane->touch_holding = true;
            pane->touch_hold_until = im_host_now_ms(&a->host) + PANE_TOUCH_HOLD_MS;
            pane->touch_start_x = e->x;
            pane->touch_start_y = e->y;
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = im_host_now_ms(&a->host);
                (void)im_scroll_view_on_event(&pane->scroll, &in, dpi_scale);
            }
        }
        return true;
    }
    if (e->kind == IM_POINTER_UP || e->kind == IM_TOUCH_UP) {
        bool own_press = pane->down_part != PANE_PART_NONE && e->pointer_id == pane->down_pointer;
        if (e->kind == IM_TOUCH_UP && inside) {
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = im_host_now_ms(&a->host);
                (void)im_scroll_view_on_event(&pane->scroll, &in, dpi_scale);
            }
        }
        if (own_press) {
            PanePart part = PANE_PART_NONE;
            int idx = -1;
            (void)hit_pane(a, dx, dy, &part, &idx);
            bool valid_gen = (a->list_gen == pane->down_gen);
            bool match = (part == pane->down_part && idx == pane->down_index);
            bool suppressed = (pane->actions_pinned_touch && part == PANE_PART_ENTRY);
            PanePart act_part = pane->down_part;
            int act_idx = pane->down_index;
            pane->touch_holding = false;
            pane->down_part = PANE_PART_NONE;
            pane->down_index = -1;
            if (valid_gen && match && !suppressed) execute_part(window, act_part, act_idx);
            return true;
        }
        if (pane->touch_holding && e->pointer_id == pane->down_pointer) {
            pane->touch_holding = false;
        }
        return inside;
    }
    return inside;
}

static im_rect px_rect_from_dip(im_rect r, int dpi) {
    int l = px_from_dip(r.left, dpi), t = px_from_dip(r.top, dpi);
    int ri = px_from_dip(r.right, dpi), b = px_from_dip(r.bottom, dpi);
    return (im_rect){l * IM_ONE, t * IM_ONE, ri * IM_ONE, b * IM_ONE};
}

static void draw_pane_text(Calculator *a, im_surface *surface, im_allocator alloc, im_rect box_dip,
                           const char *text, int size_dip, int line_height_dip, int weight, uint32_t color,
                           im_text_align align, im_text_wrap wrap, bool tabular, int dpi,
                           bool emit, const char *name_override) {
    if (!text || !*text) return;
    static const im_opentype_feature tnum = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    im_text_style style = calculator_style(a, weight, tabular);
    style.font_size = (im_fixed)px_from_dip(scaled_dip(size_dip, a->row.text_scale), dpi) * IM_ONE;
    if (wrap != IM_TEXT_NO_WRAP && line_height_dip > 0)
        style.line_height = (im_fixed)px_from_dip(scaled_dip(line_height_dip, a->row.text_scale), dpi) * IM_ONE;
    style.max_width = wrap == IM_TEXT_NO_WRAP ? 0 : (im_fixed)px_from_dip(box_dip.right - box_dip.left, dpi) * IM_ONE;
    style.align = align;
    style.wrap = wrap;
    style.color = color;
    if (tabular) {
        style.features = &tnum;
        style.feature_count = 1;
    }
    im_text_layout layout;
    if (!im_text_layout_build(&layout, alloc, text, txt_len(text), &style)) {
        a->failed = true;
        return;
    }
    im_rect pr = px_rect_from_dip(box_dip, dpi);
    im_fixed x = pr.left;
    if (wrap == IM_TEXT_NO_WRAP) {
        if (align == IM_TEXT_ALIGN_CENTER) x = pr.left + (pr.right - pr.left - layout.width) / 2;
        else if (align == IM_TEXT_ALIGN_RIGHT) x = pr.right - layout.width;
    }
    im_fixed y = pr.top + (pr.bottom - pr.top - layout.height) / 2;
    if (layout.line_count && wrap == IM_TEXT_NO_WRAP) {
        int baseline = layout.lines[0].baseline;
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (layout.height - baseline + IM_ONE / 2) / IM_ONE;
        int h_px = (pr.bottom - pr.top) / IM_ONE;
        y = pr.top + ((h_px + ascent - descent) / 2) * IM_ONE - baseline;
    } else if (wrap != IM_TEXT_NO_WRAP) {
        y = pr.top;
    }
    if (!im_text_layout_draw(surface, alloc, &layout, &style, x, y)) a->failed = true;
    im_text_layout_destroy(&layout);
    if (emit) {
        int sz = (int)((scaled_dip(size_dip, a->row.text_scale) + IM_ONE / 2) / IM_ONE);
        record_item(&a->pane, (RowItem){
            .name = name_override ? name_override : text,
            .text = text,
            .x = box_dip.left,
            .y = box_dip.top,
            .width = box_dip.right - box_dip.left,
            .height = box_dip.bottom - box_dip.top,
            .size = sz,
            .weight = weight,
            .radius = 0,
            .ink = color
        });
    }
}

void side_pane_paint(im_window *window, im_surface *surface, const Colors *c, im_allocator alloc,
                     int dpi, bool transparency) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    pane->layout_count = 0;
    if (!pane->open) return;

    bool contrast = surface->palette.theme == IM_CONTRAST;
    compute_pane_geometry(a);
    (void)ensure_height_cache(a, alloc);
    uint32_t now_ms = im_host_now_ms(&a->host);
    im_fixed vp_h = pane->list_rect.bottom - pane->list_rect.top;
    if (vp_h < 0) vp_h = 0;
    im_fixed view_h = vp_h + pane_max_view(pane);
    (void)im_scroll_view_set_palette(&pane->scroll, &surface->palette, now_ms);
    im_scroll_view_layout(&pane->scroll, pane->list_rect, pane->list_rect.right - pane->list_rect.left,
                          view_h, now_ms);
    sync_vbar(a, &surface->palette, now_ms);

    im_rect outer = px_rect_from_dip(pane->bounds, dpi);
    uint32_t fill = contrast
                        ? surface->palette.slot[IM_SLOT_COLOR_WINDOW]
                        : pane->docked
                              ? im_brush_over(&surface->palette, IM_BRUSH_LayerFillColorDefault, 0, 0, IM_ONE)
                              : (!transparency ? c->flyout_opaque : c->flyout);
    im_radii rad = pane->docked
                       ? (im_radii){0}
                       : (im_radii){px_from_dip(8 * IM_ONE, dpi) * IM_ONE,
                                    px_from_dip(8 * IM_ONE, dpi) * IM_ONE, 0, 0};

    uint32_t border = contrast ? surface->palette.slot[IM_SLOT_COLOR_WINDOW_TEXT]
                               : im_brush_over(&surface->palette, IM_BRUSH_SurfaceStrokeColorFlyout, 0, 0, IM_ONE);
    if (!pane->docked && !contrast) {
        im_fixed sh_h = px_from_dip(24 * IM_ONE, dpi) * IM_ONE;
        im_fixed sh_over = rad.top_left;
        im_fixed end_y = (im_fixed)(((int64_t)sh_h * IM_ONE) / (sh_h + sh_over));
        im_fixed edge_w = px_from_dip(16 * IM_ONE, dpi) * IM_ONE;
        im_linear_gradient grad = {
            .start_x = 0, .start_y = 0, .end_x = 0, .end_y = end_y,
            .mapping = IM_MAPPING_RELATIVE, .spread = IM_SPREAD_PAD,
            .space = IM_GRAD_SPACE_SRGB, .stops = c->sheet_shadow, .stop_count = 4
        };
        if (outer.right - outer.left > 2 * edge_w) {
            im_rect mid_box = {outer.left + edge_w, outer.top - sh_h, outer.right - edge_w, outer.top + sh_over};
            im_gradient_fill_rect_linear(surface, mid_box, (im_radii){0}, &grad);
        }
        static const int h_pct[8] = {52, 60, 68, 76, 84, 90, 95, 98};
        for (int s = 0; s < 8; s++) {
            im_fixed x0 = outer.left + px_from_dip((s * 2) * IM_ONE, dpi) * IM_ONE;
            im_fixed x1 = outer.left + px_from_dip(((s + 1) * 2) * IM_ONE, dpi) * IM_ONE;
            im_fixed rx0 = outer.right - px_from_dip(((s + 1) * 2) * IM_ONE, dpi) * IM_ONE;
            im_fixed rx1 = outer.right - px_from_dip((s * 2) * IM_ONE, dpi) * IM_ONE;
            im_gradient_stop stops[4];
            calculator_sheet_shadow(c, h_pct[s], stops);
            grad.stops = stops;
            im_rect lbox = {x0, outer.top - sh_h, x1, outer.top + sh_over};
            im_rect rbox = {rx0, outer.top - sh_h, rx1, outer.top + sh_over};
            im_gradient_fill_rect_linear(surface, lbox, (im_radii){0}, &grad);
            im_gradient_fill_rect_linear(surface, rbox, (im_radii){0}, &grad);
        }
        im_fixed bw = px_from_dip(IM_ONE, dpi) * IM_ONE;
        if (bw < IM_ONE) bw = IM_ONE;
        im_rect border_r = {outer.left - bw, outer.top - bw, outer.right + bw, outer.bottom + bw};
        im_radii border_rad = {rad.top_left + bw / 2, rad.top_right + bw / 2, 0, 0};
        im_stroke_argb(surface, border_r, border_rad, bw, border);
    }
    im_fill_argb(surface, outer, rad, fill);
    if (pane->docked) {
        im_stroke_edges_argb(surface, outer, (im_radii){0}, IM_ONE, 0, 0, 0, c->rule);
    } else if (contrast) {
        im_fixed bw = px_from_dip(IM_ONE, dpi) * IM_ONE;
        if (bw < IM_ONE) bw = IM_ONE;
        im_stroke_argb(surface, outer, rad, bw, border);
    }
    record_item(pane, (RowItem){
        .name = pane->docked ? "aside" : "flyhist",
        .x = pane->bounds.left,
        .y = pane->bounds.top,
        .width = pane->bounds.right - pane->bounds.left,
        .height = pane->bounds.bottom - pane->bounds.top,
        .radius = pane->docked ? 0 : 8,
        .ink = c->ink,
        .fill = fill
    });

    /* Tabs: History and Memory. */
    const char *tab_names[2] = {"History", "Memory"};
    for (int t = 0; t < 2; t++) {
        bool active = ((int)pane->tab == t);
        PanePart part_id = t == 0 ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
        bool focused = pane->has_focus && pane->focus_part == part_id;
        im_rect tr = pane->tab_rect[t];
        im_rect tpr = px_rect_from_dip(tr, dpi);
        if (!contrast && pane->hover_part == part_id) {
            im_fill_argb(surface, tpr, (im_radii){4 * IM_ONE, 4 * IM_ONE, 4 * IM_ONE, 4 * IM_ONE},
                         im_brush_over(&surface->palette, IM_BRUSH_SubtleFillColorSecondary, 0, 0, IM_ONE));
        }
        uint32_t ink = active ? c->ink : c->dim;
        draw_pane_text(a, surface, alloc, tr, tab_names[t], 14, 0, active ? 600 : 400, ink,
                       IM_TEXT_ALIGN_CENTER, IM_TEXT_NO_WRAP, false, dpi, true, tab_names[t]);
        if (active) {
            im_fixed pw = px_from_dip(16 * IM_ONE, dpi) * IM_ONE;
            im_fixed ph = px_from_dip(3 * IM_ONE, dpi) * IM_ONE;
            im_fixed py = tpr.bottom - px_from_dip(4 * IM_ONE, dpi) * IM_ONE - ph;
            im_fixed px = tpr.left + (tpr.right - tpr.left - pw) / 2;
            im_fixed pr = ph / 2;
            im_fill_argb(surface, (im_rect){px, py, px + pw, py + ph}, (im_radii){pr, pr, pr, pr}, c->accent);
        }
        if (focused) {
            im_fixed r = px_from_dip(4 * IM_ONE, dpi) * IM_ONE;
            im_stroke_argb(surface, tpr, (im_radii){r, r, r, r}, px_from_dip(2 * IM_ONE, dpi) * IM_ONE, c->focus);
        }
    }

    /* Clear all button. */
    uint32_t count = active_list_count(a);
    bool clear_enabled = count > 0;
    im_rect cpr = px_rect_from_dip(pane->clear_rect, dpi);
    im_button_state clear_st = !clear_enabled ? IM_DISABLED
                               : pane->down_part == PANE_PART_CLEAR_ALL ? IM_PRESSED
                               : pane->hover_part == PANE_PART_CLEAR_ALL ? IM_HOVER : IM_REST;
    im_draw_button(surface, cpr, IM_BUTTON_SUBTLE, clear_st);
    if (pane->has_focus && pane->focus_part == PANE_PART_CLEAR_ALL) {
        im_fixed r = px_from_dip(4 * IM_ONE, dpi) * IM_ONE;
        im_stroke_argb(surface, cpr, (im_radii){r, r, r, r}, px_from_dip(2 * IM_ONE, dpi) * IM_ONE, c->focus);
    }
    uint32_t clear_ink = clear_enabled ? c->ink : c->disabled;
    record_item(pane, (RowItem){
        .name = "Clear all",
        .x = pane->clear_rect.left,
        .y = pane->clear_rect.top,
        .width = pane->clear_rect.right - pane->clear_rect.left,
        .height = pane->clear_rect.bottom - pane->clear_rect.top,
        .radius = 4,
        .ink = clear_ink
    });
    im_fixed icon_side = 18 * IM_ONE;
    im_rect icon_dip = {
        pane->clear_rect.left + (pane->clear_rect.right - pane->clear_rect.left - icon_side) / 2,
        pane->clear_rect.top + (pane->clear_rect.bottom - pane->clear_rect.top - icon_side) / 2,
        pane->clear_rect.left + (pane->clear_rect.right - pane->clear_rect.left + icon_side) / 2,
        pane->clear_rect.top + (pane->clear_rect.bottom - pane->clear_rect.top + icon_side) / 2
    };
    im_surface icon_surf = *surface;
    icon_surf.scale = IM_ONE;
    if (!im_icon_draw_grid(&icon_surf, alloc, IM_ICON_DELETE, IM_ICON_REGULAR, IM_ICON_GRID_20,
                           px_rect_from_dip(icon_dip, dpi), clear_ink, c->accent, false))
        a->failed = true;
    record_item(pane, (RowItem){
        .name = "symbol",
        .x = icon_dip.left,
        .y = icon_dip.top,
        .width = icon_side,
        .height = icon_side,
        .icon = IM_ICON_DELETE,
        .ink = clear_ink
    });

    /* List viewport clipped over im_scroll_view. */
    im_rect clip_px = px_rect_from_dip(pane->list_rect, dpi);
    bool clipped = im_layer_push_clip_irect(surface->layers, clip_px.left / IM_ONE, clip_px.top / IM_ONE,
                                            clip_px.right / IM_ONE, clip_px.bottom / IM_ONE);
    if (count == 0) {
        const char *empty = pane->tab == PANE_TAB_HISTORY
                                ? "There\xE2\x80\x99s no history yet."
                                : "There\xE2\x80\x99s nothing saved in memory.";
        im_rect er = {pane->list_rect.left + 10 * IM_ONE, pane->list_rect.top + 8 * IM_ONE,
                      pane->list_rect.right - 10 * IM_ONE, pane->list_rect.top + 28 * IM_ONE};
        draw_pane_text(a, surface, alloc, er, empty, 14, 20, 400, c->dim,
                       IM_TEXT_ALIGN_LEFT, IM_TEXT_WRAP, false, dpi, true, empty);
    } else {
        im_fixed inner_x = pane->list_rect.left + 10 * IM_ONE;
        im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
        if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
        im_fixed expr_line_h = scaled_dip(20, a->row.text_scale);
        im_fixed val_line_h = scaled_dip(28, a->row.text_scale);
        im_fixed base = entry_base_h(a, pane->tab);
        int64_t y = (int64_t)pane->list_rect.top - pane_scroll_y(pane);
        static char row_text_buf[PANE_LAYOUT_MAX][2][22 * (HISTORY_EXPR_MAX + 4)];
        int buf_slot = 0;

        for (uint32_t i = 0; i < count; i++) {
            im_fixed h = (pane->cache_valid && i < 1000 && pane->cached_h[i])
                             ? (im_fixed)pane->cached_h[i] * (IM_ONE / 16)
                             : base;
            if (y + h <= (int64_t)pane->list_rect.top) {
                y += h;
                continue;
            }
            if (y >= (int64_t)pane->list_rect.bottom) break;
            h = measure_row_height(a, alloc, i, inner_w);
            im_fixed y_dip = (im_fixed)y;

            im_rect row_dip = {pane->list_rect.left, y_dip, pane->list_rect.right, y_dip + h};
            im_rect row_px = px_rect_from_dip(row_dip, dpi);
            bool hovered = pane->hover_part >= PANE_PART_ENTRY && pane->hover_index == (int)i;
            bool focused = pane->has_focus && pane->focus_part == PANE_PART_ENTRY && pane->focus_index == (int)i;
            if (hovered || focused) {
                im_fixed rr = px_from_dip(4 * IM_ONE, dpi) * IM_ONE;
                if (!contrast) {
                    im_fill_argb(surface, row_px, (im_radii){rr, rr, rr, rr},
                                 im_brush_over(&surface->palette, IM_BRUSH_SubtleFillColorSecondary, 0, 0, IM_ONE));
                }
                if (focused) {
                    im_stroke_argb(surface, row_px, (im_radii){rr, rr, rr, rr},
                                   px_from_dip(2 * IM_ONE, dpi) * IM_ONE, c->focus);
                }
            }

            char *expr_str = row_text_buf[buf_slot % PANE_LAYOUT_MAX][0];
            char *val_str = row_text_buf[buf_slot % PANE_LAYOUT_MAX][1];
            buf_slot++;
            im_fixed ty = y_dip + 8 * IM_ONE;
            if (pane->tab == PANE_TAB_HISTORY) {
                const HistoryEntry *entry = history_get(&a->history, i);
                if (entry) {
                    format_history_expr(a, entry, expr_str, sizeof row_text_buf[0][0]);
                    im_fixed eh = h - 16 * IM_ONE - val_line_h;
                    if (eh < expr_line_h) eh = expr_line_h;
                    draw_pane_text(a, surface, alloc, (im_rect){inner_x, ty, inner_x + inner_w, ty + eh},
                                   expr_str, 14, 20, 400, c->dim, IM_TEXT_ALIGN_RIGHT, IM_TEXT_WRAP, false,
                                   dpi, true, NULL);
                    ty += eh;
                    format_history_val(a, entry, val_str, sizeof row_text_buf[0][1]);
                }
            } else {
                format_memory_val(a, (int)i, val_str, sizeof row_text_buf[0][1]);
            }
            im_fixed vh = (y_dip + h - 8 * IM_ONE) - ty;
            if (vh < val_line_h) vh = val_line_h;
            draw_pane_text(a, surface, alloc, (im_rect){inner_x, ty, inner_x + inner_w, ty + vh},
                           val_str, 21, 28, 600, c->ink, IM_TEXT_ALIGN_RIGHT, IM_TEXT_WRAP, false,
                           dpi, true, NULL);

            if ((int)i == pane->actions_index) {
                im_rect copy_r, rem_r;
                action_rects(row_dip, &copy_r, &rem_r);
                im_rect act_rects[2] = {copy_r, rem_r};
                im_icon_id act_icons[2] = {IM_ICON_COPY, IM_ICON_DELETE};
                PanePart act_parts[2] = {PANE_PART_ACTION_COPY, PANE_PART_ACTION_REMOVE};
                for (int k = 0; k < 2; k++) {
                    im_rect apr = px_rect_from_dip(act_rects[k], dpi);
                    im_button_state st = (pane->down_part == act_parts[k] && pane->down_index == (int)i) ? IM_PRESSED
                                       : (pane->hover_part == act_parts[k] && pane->hover_index == (int)i) ? IM_HOVER
                                       : IM_REST;
                    im_draw_button(surface, apr, IM_BUTTON_SUBTLE, st);
                    if (pane->has_focus && pane->focus_part == act_parts[k] && pane->focus_index == (int)i) {
                        im_fixed ar = px_from_dip(4 * IM_ONE, dpi) * IM_ONE;
                        im_stroke_argb(surface, apr, (im_radii){ar, ar, ar, ar},
                                       px_from_dip(2 * IM_ONE, dpi) * IM_ONE, c->focus);
                    }
                    im_fixed iside = 15 * IM_ONE;
                    im_rect idip = {
                        act_rects[k].left + (act_rects[k].right - act_rects[k].left - iside) / 2,
                        act_rects[k].top + (act_rects[k].bottom - act_rects[k].top - iside) / 2,
                        act_rects[k].left + (act_rects[k].right - act_rects[k].left + iside) / 2,
                        act_rects[k].top + (act_rects[k].bottom - act_rects[k].top + iside) / 2
                    };
                    if (!im_icon_draw_grid(&icon_surf, alloc, act_icons[k], IM_ICON_REGULAR, IM_ICON_GRID_20,
                                           px_rect_from_dip(idip, dpi), c->ink, c->accent, false))
                        a->failed = true;
                }
            }
            y += h;
        }
    }
    if (clipped) im_layer_pop_clip(surface->layers);
    if (pane->content_h > ((int64_t)pane->list_rect.bottom - (int64_t)pane->list_rect.top)) {
        im_surface bar_surf = *surface;
        bar_surf.scale = (im_fixed)((int64_t)dpi * IM_ONE / 96);
        if (!im_scroll_bar_draw(&pane->vbar, &bar_surf, alloc, now_ms)) a->failed = true;
    }
}
