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
    if (entry->mode == HISTORY_SCIENTIFIC) {
        scientific_format_expr(&a->format, entry->expression, txt_len(entry->expression), out, cap, NULL);
        txt_cat(out, cap, " =");
    } else if (entry->mode == HISTORY_PROGRAMMER) {
        programmer_format_history_expr(a, entry, out, cap);
    } else {
        im_number_format fmt = calculator_effective_format(a);
        calculator_format_text(&fmt, entry->expression, out, cap);
        txt_cat(out, cap, " =");
    }
}

static void format_history_val(const Calculator *a, const HistoryEntry *entry, char *out, size_t cap) {
    if (entry->mode == HISTORY_PROGRAMMER) {
        Prog tmp = {.value = entry->word.value, .base = entry->word.base,
                    .bits = entry->word.bits, .is_signed = entry->word.is_signed};
        programmer_format_value(a, &tmp, entry->word.base, a->grouping, out, cap);
    } else {
        im_number_format fmt = calculator_effective_format(a);
        calculator_format_value(&fmt, &entry->exact, entry->places, out, cap);
    }
}

static void format_memory_val(const Calculator *a, int index, char *out, size_t cap) {
    const Num *v = memory_get(a->calc.memory, index);
    if (!v) {
        if (cap) out[0] = 0;
        return;
    }
    im_number_format fmt = calculator_effective_format(a);
    calculator_format_value(&fmt, v, memory_places(a->calc.memory, index), out, cap);
}

static im_fixed memory_action_size(const Calculator *a) {
    im_fixed sz = scaled_dip(20, a->row.text_scale) + 12 * IM_ONE;
    return sz < PANE_ACTION_SIZE_DIP * IM_ONE ? PANE_ACTION_SIZE_DIP * IM_ONE : sz;
}

bool side_pane_memory_arith_disabled(const Calculator *a) {
    return (standard_page(a) && a->calc.error != CALC_OK) ||
           (a->page == SCIENTIFIC_PAGE && a->sci.error != CALC_OK) ||
           (a->page == PROGRAMMER_PAGE && a->prog.error != CALC_OK);
}

static im_fixed entry_base_h(const Calculator *a, PaneTab tab) {
    im_fixed expr_h = scaled_dip(20, a->row.text_scale);
    im_fixed val_h = scaled_dip(28, a->row.text_scale);
    if (tab == PANE_TAB_MEMORY)
        return val_h + 4 * IM_ONE + memory_action_size(a) + 16 * IM_ONE;
    return expr_h + val_h + 16 * IM_ONE;
}

static void invalidate_height_cache(SidePane *pane) {
    pane->cache_valid = false;
    pane->cache_actions_index = -1;
    memset(pane->cached_h, 0, sizeof pane->cached_h);
    memset(pane->row_delta, 0, sizeof pane->row_delta);
    memset(pane->bit_delta, 0, sizeof pane->bit_delta);
}

static im_fixed measure_row_parts(Calculator *a, im_allocator alloc, uint32_t index, im_fixed inner_w,
                                  bool with_actions, im_fixed *out_expr_h, im_fixed *out_val_h,
                                  char *out_expr, size_t expr_cap, char *out_val, size_t val_cap) {
    SidePane *pane = &a->pane;
    pane->measure_count++;
    im_fixed expr_line_h = scaled_dip(20, a->row.text_scale);
    im_fixed val_line_h = scaled_dip(28, a->row.text_scale);
    im_fixed expr_h = pane->tab == PANE_TAB_HISTORY ? expr_line_h : 0;
    im_fixed val_h = val_line_h;
    im_fixed val_w = (pane->tab == PANE_TAB_HISTORY && with_actions && inner_w > 88 * IM_ONE) ? (inner_w - 72 * IM_ONE) : inner_w;
    char local_expr[22 * (HISTORY_EXPR_MAX + 4)];
    char local_val[22 * (HISTORY_RESULT_MAX + 4)];
    char *ebuf = out_expr && expr_cap ? out_expr : local_expr;
    size_t ecap = out_expr && expr_cap ? expr_cap : sizeof local_expr;
    char *vbuf = out_val && val_cap ? out_val : local_val;
    size_t vcap = out_val && val_cap ? val_cap : sizeof local_val;
    ebuf[0] = 0;
    vbuf[0] = 0;

    uint32_t ts = a->row.text_scale > 0 ? a->row.text_scale : 100;
    int64_t expr_max = ((int64_t)(inner_w / IM_ONE) * 100) / (int64_t)(12 * ts);
    int64_t val_max = ((int64_t)(val_w / IM_ONE) * 100) / (int64_t)(16 * ts);
    static const im_opentype_feature tnum = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};

    if (pane->tab == PANE_TAB_HISTORY) {
        const HistoryEntry *entry = history_get(&a->history, index);
        if (!entry) {
            if (out_expr_h) *out_expr_h = expr_h;
            if (out_val_h) *out_val_h = val_h;
            return expr_h + val_h + 16 * IM_ONE;
        }
        format_history_expr(a, entry, ebuf, ecap);
        size_t elen = txt_len(ebuf);
        if (ts > 100 || (int64_t)elen >= expr_max || inner_w < 180 * IM_ONE) {
            im_text_style style = calculator_style(a, 400, true);
            style.font_size = scaled_dip(14, a->row.text_scale);
            style.line_height = expr_line_h;
            style.max_width = inner_w;
            style.wrap = IM_TEXT_WRAP;
            style.align = IM_TEXT_ALIGN_RIGHT;
            style.features = &tnum;
            style.feature_count = 1;
            im_fixed mw = 0, mh = expr_line_h;
            if (im_text_layout_measure(alloc, ebuf, elen, &style, &mw, &mh) && mh > expr_line_h)
                expr_h = mh;
        }
        format_history_val(a, entry, vbuf, vcap);
    } else {
        format_memory_val(a, (int)index, vbuf, vcap);
    }
    size_t vlen = txt_len(vbuf);
    if (ts > 100 || (int64_t)vlen >= val_max || val_w < 180 * IM_ONE) {
        im_text_style style = calculator_style(a, 600, false);
        style.font_size = scaled_dip(21, a->row.text_scale);
        style.line_height = val_line_h;
        style.max_width = val_w;
        style.wrap = IM_TEXT_WRAP;
        style.align = IM_TEXT_ALIGN_RIGHT;
        im_fixed mw = 0, mh = val_line_h;
        if (im_text_layout_measure(alloc, vbuf, vlen, &style, &mw, &mh) && mh > val_line_h)
            val_h = mh;
    }
    if (out_expr_h) *out_expr_h = expr_h;
    if (out_val_h) *out_val_h = val_h;
    im_fixed total = 16 * IM_ONE + expr_h + val_h;
    if (pane->tab == PANE_TAB_MEMORY)
        total += 4 * IM_ONE + memory_action_size(a);
    if ((!with_actions || pane->tab == PANE_TAB_MEMORY) && index < 1000) {
        int64_t ticks = ((int64_t)total * 16 + IM_ONE - 1) / IM_ONE;
        if (ticks > 0 && ticks <= UINT16_MAX) pane->cached_h[index] = (uint16_t)ticks;
    }
    return total;
}

static im_fixed measure_row_height(Calculator *a, im_allocator alloc, uint32_t index, im_fixed inner_w) {
    SidePane *pane = &a->pane;
    im_fixed base = entry_base_h(a, pane->tab);
    if (index >= 1000) return base;
    bool with_actions = ((int)index == pane->actions_index);
    if (!with_actions && pane->cache_valid && pane->cached_h[index])
        return (im_fixed)pane->cached_h[index] * (IM_ONE / 16);
    return measure_row_parts(a, alloc, index, inner_w, with_actions, NULL, NULL, NULL, 0, NULL, 0);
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
    im_fixed row1_h = line_h + 20 * IM_ONE;
    if (row1_h < PANE_TAB_HEIGHT_DIP * IM_ONE) row1_h = PANE_TAB_HEIGHT_DIP * IM_ONE;

    if (pane->cached_tab_active != (int)pane->tab || pane->cached_tab_dpi != a->dpi ||
        pane->cached_tab_scale != a->row.text_scale || pane->cached_tab_w[0] <= 0) {
        int tab_size = (int)((scaled_dip(14, a->row.text_scale) + IM_ONE / 2) / IM_ONE);
        pane->cached_tab_w[0] = text_advance(a, "History", tab_size, pane->tab == PANE_TAB_HISTORY ? 600 : 400) + 20 * IM_ONE;
        pane->cached_tab_w[1] = text_advance(a, "Memory", tab_size, pane->tab == PANE_TAB_MEMORY ? 600 : 400) + 20 * IM_ONE;
        pane->cached_tab_active = (int)pane->tab;
        pane->cached_tab_dpi = a->dpi;
        pane->cached_tab_scale = a->row.text_scale;
    }
    im_fixed hw = pane->cached_tab_w[0];
    im_fixed mw = pane->cached_tab_w[1];
    im_fixed tx = pane->bounds.left + border_left + 8 * IM_ONE;
    im_fixed clear_r = pane->bounds.right - 8 * IM_ONE;
    im_fixed tabs_max_r = clear_r - 40 * IM_ONE - 4 * IM_ONE;
    im_fixed max_tabs_full = pane->bounds.right - 8 * IM_ONE;

    if (tx + hw + mw <= tabs_max_r) {
        pane->tab_h = row1_h;
        pane->tab_rect[0] = (im_rect){tx, pane->bounds.top, tx + hw, pane->bounds.top + row1_h};
        pane->tab_rect[1] = (im_rect){tx + hw, pane->bounds.top, tx + hw + mw, pane->bounds.top + row1_h};
        im_fixed clear_y = pane->bounds.top + (row1_h - 36 * IM_ONE) / 2;
        pane->clear_rect = (im_rect){clear_r - 40 * IM_ONE, clear_y, clear_r, clear_y + 36 * IM_ONE};
    } else {
        im_fixed tab0_r = tx + hw;
        im_fixed tab1_r = tab0_r + mw;
        if (tab1_r > max_tabs_full) {
            im_fixed avail = max_tabs_full - tx;
            if (avail < 2 * IM_ONE) avail = 2 * IM_ONE;
            im_fixed half = avail / 2;
            tab0_r = tx + half;
            tab1_r = max_tabs_full;
        }
        pane->tab_rect[0] = (im_rect){tx, pane->bounds.top, tab0_r, pane->bounds.top + row1_h};
        pane->tab_rect[1] = (im_rect){tab0_r, pane->bounds.top, tab1_r, pane->bounds.top + row1_h};
        im_fixed clear_y = pane->bounds.top + row1_h + 2 * IM_ONE;
        pane->clear_rect = (im_rect){clear_r - 40 * IM_ONE, clear_y, clear_r, clear_y + 36 * IM_ONE};
        pane->tab_h = row1_h + 40 * IM_ONE;
    }

    pane->list_rect = (im_rect){
        pane->bounds.left + border_left + 6 * IM_ONE,
        pane->bounds.top + pane->tab_h,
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
            view_y = (im_fixed)((logical_y + div / 2) / div);
        }
    }
    (void)im_scroll_view_scroll_to(&pane->scroll, 0, view_y, IM_SCROLLER_PAST_POINTS, now_ms);
}

static void bit_add(SidePane *pane, uint32_t i, int64_t d) {
    for (uint32_t k = i + 1; k <= 1000; k += k & (~k + 1)) {
        pane->bit_delta[k] += d;
        pane->height_ops++;
    }
}

static int64_t bit_sum(const SidePane *pane, uint32_t count) {
    int64_t sum = 0;
    if (count > 1000) count = 1000;
    for (uint32_t k = count; k > 0; k &= k - 1) sum += pane->bit_delta[k];
    return sum;
}

static int64_t pane_row_y(const SidePane *pane, uint32_t i) {
    if (i > 1000) i = 1000;
    return (int64_t)i * pane->cache_base_h + bit_sum(pane, i);
}

static im_fixed cached_row_h(const Calculator *a, uint32_t i) {
    const SidePane *pane = &a->pane;
    if (pane->cache_valid && i < pane->list_count && i < 1000)
        return (im_fixed)((int64_t)pane->cache_base_h + pane->row_delta[i]);
    return entry_base_h(a, pane->tab);
}

static void update_scroll_div_preserving_offset(Calculator *a, int64_t max_l) {
    SidePane *pane = &a->pane;
    int old_div = pane->scroll_div > 0 ? pane->scroll_div : 1;
    int new_div = max_l > (int64_t)16000 * IM_ONE ? (int)(max_l / ((int64_t)16000 * IM_ONE)) + 1 : 1;
    if (new_div == old_div) return;
    int64_t logical = (int64_t)pane->scroll.scroller.axis[IM_SCROLLER_Y].offset * (int64_t)old_div;
    if (logical < 0) logical = 0;
    if (logical > max_l) logical = max_l;
    pane->scroll_div = new_div;
    im_fixed vp_h = pane->list_rect.bottom - pane->list_rect.top;
    if (vp_h < 0) vp_h = 0;
    uint32_t now_ms = im_host_now_ms(&a->host);
    im_scroll_view_layout(&pane->scroll, pane->list_rect, pane->list_rect.right - pane->list_rect.left,
                          vp_h + pane_max_view(pane), now_ms);
    pane_scroll_to_logical(pane, logical, now_ms);
}

static void update_cached_row_height(Calculator *a, uint32_t i, im_fixed new_h) {
    SidePane *pane = &a->pane;
    if (!pane->cache_valid || i >= pane->list_count || i >= 1000) return;
    int64_t old_h = (int64_t)pane->cache_base_h + pane->row_delta[i];
    int64_t delta = (int64_t)new_h - old_h;
    if (!delta) return;
    pane->row_delta[i] = (int32_t)((int64_t)new_h - pane->cache_base_h);
    bit_add(pane, i, delta);
    pane->content_h += delta;
    update_scroll_div_preserving_offset(a, pane_max_logical(pane));
}

static int64_t ensure_height_cache(Calculator *a, im_allocator alloc) {
    SidePane *pane = &a->pane;
    int w_dip = width_dip_of(a);
    bool key_match = pane->cache_valid && pane->cache_gen == a->list_gen && pane->cache_tab == (int)pane->tab &&
                     pane->cache_width_dip == w_dip && pane->cache_dpi == a->dpi &&
                     pane->cache_scale == a->row.text_scale;
    if (key_match) {
        if (pane->cache_actions_index == pane->actions_index) return pane->content_h;
        int old_idx = pane->cache_actions_index;
        pane->cache_actions_index = pane->actions_index;
        uint32_t n = pane->list_count > 1000 ? 1000 : pane->list_count;
        if (old_idx >= 0 && (uint32_t)old_idx < n) {
            im_fixed rest_h = pane->cached_h[old_idx]
                                  ? (im_fixed)pane->cached_h[old_idx] * (IM_ONE / 16)
                                  : pane->cache_base_h;
            update_cached_row_height(a, (uint32_t)old_idx, rest_h);
        }
        if (pane->actions_index >= 0 && (uint32_t)pane->actions_index < n) {
            im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
            if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
            im_fixed rh = measure_row_parts(a, alloc, (uint32_t)pane->actions_index, inner_w, true,
                                            NULL, NULL, NULL, 0, NULL, 0);
            update_cached_row_height(a, (uint32_t)pane->actions_index, rh);
        }
        return pane->content_h;
    }
    invalidate_height_cache(pane);
    pane->cache_gen = a->list_gen;
    pane->cache_tab = (int)pane->tab;
    pane->cache_width_dip = w_dip;
    pane->cache_dpi = a->dpi;
    pane->cache_scale = a->row.text_scale;
    pane->cache_valid = true;
    pane->cache_actions_index = pane->actions_index;
    pane->prefix_rebuilds++;
    uint32_t count = active_list_count(a);
    uint32_t n = count > 1000 ? 1000 : count;
    pane->list_count = count;
    pane->cache_base_h = entry_base_h(a, pane->tab);
    pane->content_h = (int64_t)n * pane->cache_base_h + (n > 0 ? 6 * IM_ONE : 0);
    if (pane->actions_index >= 0 && (uint32_t)pane->actions_index < n) {
        im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
        if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
        im_fixed rh = measure_row_parts(a, alloc, (uint32_t)pane->actions_index, inner_w, true,
                                        NULL, NULL, NULL, 0, NULL, 0);
        update_cached_row_height(a, (uint32_t)pane->actions_index, rh);
    }
    update_scroll_div_preserving_offset(a, pane_max_logical(pane));
    return pane->content_h;
}

static uint32_t first_visible_row(const SidePane *pane, uint32_t count, int64_t scroll_y) {
    if (count == 0 || scroll_y <= 0) return 0;
    uint32_t n = count > 1000 ? 1000 : count;
    uint32_t lo = 0, hi = n;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (pane_row_y(pane, mid + 1) <= scroll_y) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static bool find_monitor_for_placement(const Calculator *a, const im_window_placement *pl, im_monitor *out) {
    if (!a->get_monitor) return false;
    int cx = pl->left + pl->width / 2;
    int cy = pl->top + pl->height / 2;
    for (unsigned i = 0; i < 16; i++) {
        im_monitor m;
        if (!a->get_monitor(i, &m)) break;
        if (cx >= m.x && cx < m.x + m.width && cy >= m.y && cy < m.y + m.height) {
            *out = m;
            return true;
        }
    }
    return false;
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

static void clear_pane_undo(PaneUndo *u) {
    if (!u) return;
    if (u->hist_items) {
        for (uint32_t i = 0; i < u->count; i++) {
            if (u->hist_items[i].mode != HISTORY_PROGRAMMER) num_free(&u->hist_items[i].exact);
            if (u->hist_items[i].mode == HISTORY_SCIENTIFIC) num_free(&u->hist_items[i].previous);
        }
        calc_free(u->hist_items);
    }
    if (u->mem_vals) {
        for (uint32_t i = 0; i < u->count; i++) num_free(&u->mem_vals[i]);
        calc_free(u->mem_vals);
    }
    if (u->mem_places) calc_free(u->mem_places);
    memset(u, 0, sizeof *u);
}

static bool snapshot_history_entry(HistoryEntry *dst, const HistoryEntry *src) {
    memset(dst, 0, sizeof *dst);
    dst->mode = src->mode;
    dst->word = src->word;
    dst->angle = src->angle;
    dst->places = src->places;
    txt_set(dst->expression, sizeof dst->expression, src->expression);
    txt_set(dst->result, sizeof dst->result, src->result);
    if (src->mode != HISTORY_PROGRAMMER) {
        dst->exact = num_copy(&src->exact);
        if (num_err(&dst->exact)) {
            num_free(&dst->exact);
            return false;
        }
    }
    if (src->mode == HISTORY_SCIENTIFIC) {
        dst->previous = num_copy(&src->previous);
        if (num_err(&dst->previous)) {
            if (src->mode != HISTORY_PROGRAMMER) num_free(&dst->exact);
            num_free(&dst->previous);
            return false;
        }
    }
    return true;
}

void side_pane_init(SidePane *pane, const im_host *host) {
    im_appearance app;
    if (host && host->appearance) {
        if (host->appearance(host->ctx, &app) != IM_HOST_OK) im_appearance_defaults(&app);
    } else {
        im_appearance_defaults(&app);
    }
    *pane = (SidePane){.actions_index = -1, .hover_index = -1, .down_index = -1, .focus_index = -1,
                       .scroll_div = 1, .saved_focus = NO_CONTROL, .cached_tab_active = -1,
                       .cache_actions_index = -1};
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
    clear_pane_undo(&pane->undo);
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
    pane->touch_long_fired = false;
    pane->scroll_touch_active = false;
    pane->actions_pinned_touch = false;
    pane->down_gen = a->list_gen;
    if (pane->hover_part == PANE_PART_NONE) pane->actions_index = pane->has_focus ? pane->focus_index : -1;
}

static void set_focus_entry_id(Calculator *a, int index) {
    SidePane *pane = &a->pane;
    if (pane->tab == PANE_TAB_MEMORY && index >= 0 && index < a->calc.memory->count)
        pane->focus_entry_id = memory_id(a->calc.memory, index);
    else
        pane->focus_entry_id = 0;
}

static void scroll_entry_into_view(im_window *window, int index);
static void scroll_action_into_view(im_window *window, int index);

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
            pane->focus_entry_id = 0;
        } else if (pane->tab == PANE_TAB_MEMORY && pane->focus_entry_id != 0) {
            int found = memory_find_id(a->calc.memory, pane->focus_entry_id);
            if (found >= 0) {
                pane->focus_index = found;
                pane->actions_index = found;
                if (pane->has_focus) {
                    if (pane->focus_part > PANE_PART_ENTRY) scroll_action_into_view(window, found);
                    else scroll_entry_into_view(window, found);
                }
            } else {
                pane->focus_part = PANE_PART_TAB_MEMORY;
                pane->focus_index = -1;
                pane->actions_index = -1;
                pane->focus_entry_id = 0;
            }
        } else if (pane->focus_index >= (int)count) {
            pane->focus_index = (int)count - 1;
            pane->actions_index = pane->focus_index;
            set_focus_entry_id(a, pane->focus_index);
        }
    }
    if (pane->focus_part == PANE_PART_CLEAR_ALL && count == 0) {
        pane->focus_part = pane->tab == PANE_TAB_HISTORY ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
        pane->focus_index = -1;
        pane->focus_entry_id = 0;
    }
}

static im_window_state_kind pane_window_state(const Calculator *a, const im_window *w) {
    if (a->get_state) return a->get_state(w);
    return w->state ? im_window_get_state(w) : IM_WINDOW_NORMAL;
}

static bool pane_has_placement(const Calculator *a, const im_window *w) {
    return w->state != NULL || a->get_state != NULL;
}

static bool try_restore_auto_width(im_window *w) {
    Calculator *a = w->user;
    SidePane *pane = &a->pane;
    if (!pane->auto_grown) return true;
    int cur_w = width_dip_of(a);
    bool has_pl = pane_has_placement(a, w);
    bool normal = !has_pl || pane_window_state(a, w) == IM_WINDOW_NORMAL;
    if (!normal || cur_w != pane->expected_width_dip) {
        pane->auto_grown = false;
        return true;
    }
    int restore_dip = cur_w - pane->auto_added_dip;
    if (restore_dip < a->row.min_width) restore_dip = a->row.min_width;
    if (!has_pl) {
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
    if (pane->saved_dpi && pane->saved_dpi != pl.dpi) {
        next.width = (restore_dip * a->dpi + 48) / 96 + (pl.width - (cur_w * a->dpi + 48) / 96);
    }
    if (pane->shifted_left) {
        int dl = pl.left - pane->grown_left_px;
        int dt = pl.top - pane->grown_top_px;
        bool same_origin = (dl >= -2 && dl <= 2 && dt >= -2 && dt <= 2);
        im_monitor mon;
        bool fits_mon = find_monitor_for_placement(a, &pl, &mon) &&
                        pane->saved_left_px >= mon.x &&
                        pane->saved_left_px + next.width <= mon.x + mon.width;
        if (same_origin && fits_mon) next.left = pane->saved_left_px;
    }
    if (!a->set_placement(w, &next)) {
        calculator_notify(w, "Could not restore window size");
        return false;
    }
    a->width = (w->state && w->width > 0) ? (w->width * a->dpi + 48) / 96
                                          : (restore_dip * a->dpi + 48) / 96;
    pane->auto_grown = false;
    pane->shifted_left = false;
    return true;
}

static bool try_auto_grow_for_dock(im_window *w, const im_window_placement *pl,
                                   const im_monitor *mon, int threshold_dip) {
    Calculator *a = w->user;
    SidePane *pane = &a->pane;
    int cur_w = width_dip_of(a);
    int add_dip = threshold_dip - cur_w;
    int pl_dpi = pl->dpi > 0 ? pl->dpi : a->dpi;
    int add_px = (add_dip * pl_dpi + 48) / 96;
    im_window_placement next = *pl;
    next.width = pl->width + add_px;
    if (next.left + next.width > mon->x + mon->width) {
        next.left = mon->x + mon->width - next.width;
        if (next.left < mon->x) next.left = mon->x;
    }
    if (a->set_placement(w, &next)) {
        im_window_placement after = {0};
        if (a->get_placement(w, &after) && after.width >= pl->width + add_px - 2) {
            a->width = (w->state && w->width > 0) ? (w->width * a->dpi + 48) / 96
                                                  : (threshold_dip * a->dpi + 48) / 96;
            pane->auto_grown = true;
            pane->auto_added_dip = add_dip;
            pane->expected_width_dip = width_dip_of(a);
            pane->saved_left_px = pl->left;
            pane->saved_width_px = pl->width;
            pane->saved_dpi = pl->dpi;
            pane->shifted_left = (next.left != pl->left);
            pane->grown_left_px = after.left;
            pane->grown_top_px = after.top;
            pane->docked = true;
            pane->want_dock_growth = false;
            pane->force_overlay = false;
            return true;
        }
        if (!a->set_placement(w, pl)) {
            pane->force_overlay = true;
            calculator_notify(w, "Could not restore window size");
        }
    }
    pane->docked = false;
    return false;
}

static void open_pane(im_window *w) {
    Calculator *a = w->user;
    SidePane *pane = &a->pane;
    int threshold_dip = a->row.min_width + PANE_WIDTH_DIP;
    int cur_w = width_dip_of(a);
    bool keep_auto = pane->auto_grown && cur_w == pane->expected_width_dip;
    pane->saved_focus = a->focus;
    pane->open = true;
    pane->requested_open = true;
    pane->force_overlay = false;
    pane->want_dock_growth = false;
    if (!keep_auto) {
        pane->auto_grown = false;
        pane->shifted_left = false;
    }
    pane->hover_part = PANE_PART_NONE;
    pane->hover_index = -1;
    pane->actions_index = -1;

    if (cur_w >= threshold_dip) {
        pane->docked = true;
    } else if (pane_has_placement(a, w) && pane_window_state(a, w) != IM_WINDOW_NORMAL) {
        pane->docked = false;
    } else if (!pane_has_placement(a, w)) {
        im_monitor mon;
        if (a->get_monitor && a->get_monitor(0, &mon) &&
            (int)((int64_t)mon.width * 96 / a->dpi) < threshold_dip) {
            pane->docked = false;
            pane->want_dock_growth = true;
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
            int pl_dpi = pl.dpi > 0 ? pl.dpi : a->dpi;
            int mon_w_dip = (int)((int64_t)mon.width * 96 / pl_dpi);
            if (mon_w_dip < threshold_dip) {
                pane->docked = false;
                pane->want_dock_growth = true;
            } else {
                (void)try_auto_grow_for_dock(w, &pl, &mon, threshold_dip);
            }
        }
    }

    compute_pane_geometry(a);
    (void)ensure_height_cache(a, im_host_allocator(&a->host));
    uint32_t open_now = im_host_now_ms(&a->host);
    im_fixed open_vp_h = pane->list_rect.bottom - pane->list_rect.top;
    if (open_vp_h < 0) open_vp_h = 0;
    im_scroll_view_layout(&pane->scroll, pane->list_rect, pane->list_rect.right - pane->list_rect.left,
                          open_vp_h + pane_max_view(pane), open_now);
    restore_tab_scroll(pane, open_now);
    FirstRow row;
    if (calculator_row(a, a->page, calculator_main_width_dip(a), a->row.text_scale, &row))
        a->row = row;
    if (w->state) im_window_invalidate(w, 0, 0, a->width, a->height);
}

static int restore_target_focus(const Calculator *a) {
    int sf = a->pane.saved_focus;
    if (sf != NO_CONTROL && calculator_enabled(a, sf)) return sf;
    return HISTORY;
}

static void close_pane(im_window *w, bool restore_focus) {
    Calculator *a = w->user;
    SidePane *pane = &a->pane;
    save_tab_scroll(pane);
    side_pane_cancel_pending(w);
    pane->open = false;
    pane->requested_open = false;
    pane->docked = false;
    pane->want_dock_growth = false;
    pane->force_overlay = false;
    pane->saved_auto_valid = false;
    pane->has_focus = false;
    pane->focus_part = PANE_PART_NONE;
    pane->focus_index = -1;
    pane->actions_index = -1;
    pane->hover_part = PANE_PART_NONE;
    pane->hover_index = -1;
    (void)try_restore_auto_width(w);
    if (restore_focus) a->focus = restore_target_focus(a);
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
    bool new_docked = !pane->force_overlay && (cur_w >= a->row.min_width + PANE_WIDTH_DIP);
    if (new_docked) pane->want_dock_growth = false;
    if (new_docked != pane->docked) {
        side_pane_cancel_pending(window);
        pane->docked = new_docked;
    }
    bool old_docked = pane->docked;
    im_rect old_list = pane->list_rect;
    im_fixed old_tab_h = pane->tab_h;
    compute_pane_geometry(a);
    bool geom_changed = old_docked != pane->docked || old_tab_h != pane->tab_h ||
                        old_list.left != pane->list_rect.left || old_list.top != pane->list_rect.top ||
                        old_list.right != pane->list_rect.right || old_list.bottom != pane->list_rect.bottom;
    if (geom_changed && pane->has_focus && pane->focus_part > PANE_PART_ENTRY && pane->actions_index >= 0)
        scroll_action_into_view(window, pane->actions_index);
}

void side_pane_on_env_change(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return;
    if (e->kind == IM_POINTER_CANCEL || e->kind == IM_TOUCH_CANCEL) {
        if (pane->scroll_touch_active) {
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = im_host_now_ms(&a->host);
                (void)im_scroll_view_on_event(&pane->scroll, &in,
                                              (im_fixed)((int64_t)a->dpi * IM_ONE / 96));
            }
            pane->scroll_touch_active = false;
        }
        side_pane_cancel_pending(window);
        pane->hover_part = PANE_PART_NONE;
        pane->hover_index = -1;
        return;
    }
    if (e->kind == IM_WINDOW_FOCUS_LOST || e->kind == IM_DPI_CHANGED ||
        e->kind == IM_THEME_CHANGED || e->kind == IM_NUMBER_FORMAT_CHANGED ||
        (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active)) {
        side_pane_cancel_pending(window);
        pane->hover_part = PANE_PART_NONE;
        pane->hover_index = -1;
        if (e->kind == IM_DPI_CHANGED || e->kind == IM_NUMBER_FORMAT_CHANGED)
            invalidate_height_cache(pane);
    }
    if (e->kind == IM_DISPLAYS_CHANGED || e->kind == IM_DPI_CHANGED || e->kind == IM_WINDOW_MOVED) {
        int threshold_dip = a->row.min_width + PANE_WIDTH_DIP;
        if (pane_has_placement(a, window) && a->get_placement && (e->kind == IM_DISPLAYS_CHANGED || e->kind == IM_WINDOW_MOVED)) {
            im_window_placement pl;
            im_monitor mon;
            if (!a->get_placement(window, &pl) || !find_monitor_for_placement(a, &pl, &mon)) {
                side_pane_cancel_pending(window);
                if (pane->docked || pane->auto_grown) pane->want_dock_growth = true;
                if (pane->auto_grown) (void)try_restore_auto_width(window);
                pane->docked = false;
                compute_pane_geometry(a);
                return;
            }
            if (e->kind == IM_WINDOW_MOVED && pane->auto_grown && pane->shifted_left) {
                int dl = pl.left - pane->grown_left_px;
                int dt = pl.top - pane->grown_top_px;
                if (dl < -2 || dl > 2 || dt < -2 || dt > 2) pane->shifted_left = false;
            }
            int pl_dpi = pl.dpi > 0 ? pl.dpi : a->dpi;
            int mon_w_dip = (int)((int64_t)mon.width * 96 / pl_dpi);
            if (mon_w_dip < threshold_dip) {
                side_pane_cancel_pending(window);
                if (pane->docked || pane->auto_grown) pane->want_dock_growth = true;
                if (pane->auto_grown) (void)try_restore_auto_width(window);
                pane->docked = false;
                compute_pane_geometry(a);
                return;
            }
            if (!pane->docked && pane->want_dock_growth && !pane->force_overlay &&
                pane_window_state(a, window) == IM_WINDOW_NORMAL && a->set_placement &&
                width_dip_of(a) < threshold_dip) {
                if (try_auto_grow_for_dock(window, &pl, &mon, threshold_dip)) {
                    compute_pane_geometry(a);
                    FirstRow row;
                    if (calculator_row(a, a->page, calculator_main_width_dip(a), a->row.text_scale, &row))
                        a->row = row;
                    if (window->state) im_window_invalidate(window, 0, 0, a->width, a->height);
                    return;
                }
            }
            if (pane->docked && pl.left + pl.width > mon.x + mon.width) {
                im_window_placement next = pl;
                next.left = mon.x + mon.width - next.width;
                if (next.left < mon.x) next.left = mon.x;
                if (!a->set_placement || !a->set_placement(window, &next)) {
                    side_pane_cancel_pending(window);
                    pane->docked = false;
                } else {
                    pane->shifted_left = false;
                }
            }
        }
        side_pane_sync_layout(window);
        if (pane->actions_index >= 0) scroll_action_into_view(window, pane->actions_index);
    }
}

void side_pane_finish_restore(im_window *window) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!has_history_page(a->page) || !pane->requested_open || pane->open) return;
    open_pane(window);
    if (pane->saved_auto_valid) {
        if (pane->docked && !pane->auto_grown && width_dip_of(a) == pane->saved_expected_width_dip) {
            pane->auto_grown = true;
            pane->auto_added_dip = pane->saved_auto_added_dip;
            pane->expected_width_dip = pane->saved_expected_width_dip;
            pane->saved_left_px = pane->saved_origin_left_px;
            pane->saved_width_px = pane->saved_origin_width_px;
            pane->saved_dpi = pane->saved_origin_dpi;
            pane->shifted_left = pane->saved_shifted_left;
            pane->grown_left_px = pane->saved_grown_left_px;
            pane->grown_top_px = pane->saved_grown_top_px;
        }
        pane->saved_auto_valid = false;
    }
    if (pane->saved_has_focus) {
        uint32_t count = active_list_count(a);
        pane->has_focus = true;
        pane->focus_part = pane->saved_focus_part;
        if (pane->focus_part >= PANE_PART_ENTRY) {
            if (count == 0) {
                pane->focus_part = pane->tab == PANE_TAB_HISTORY ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
                pane->focus_index = -1;
            } else {
                pane->focus_index = pane->saved_focus_index < (int)count ? pane->saved_focus_index : (int)count - 1;
                if (pane->focus_index < 0) pane->focus_index = 0;
                pane->actions_index = pane->focus_index;
            }
        } else {
            pane->focus_index = -1;
        }
        pane->saved_has_focus = false;
    }
}

void side_pane_on_page_switch(im_window *window, Page from, Page to) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    side_pane_cancel_pending(window);
    if (has_history_page(from) && !has_history_page(to) && pane->open) {
        save_tab_scroll(pane);
        pane->saved_has_focus = pane->has_focus;
        pane->saved_focus_part = pane->focus_part;
        pane->saved_focus_index = pane->focus_index;
        pane->saved_auto_valid = pane->auto_grown;
        if (pane->auto_grown) {
            pane->saved_auto_added_dip = pane->auto_added_dip;
            pane->saved_expected_width_dip = pane->expected_width_dip;
            pane->saved_origin_left_px = pane->saved_left_px;
            pane->saved_origin_width_px = pane->saved_width_px;
            pane->saved_origin_dpi = pane->saved_dpi;
            pane->saved_shifted_left = pane->shifted_left;
            pane->saved_grown_left_px = pane->grown_left_px;
            pane->saved_grown_top_px = pane->grown_top_px;
        }
        pane->open = false;
        pane->docked = false;
        pane->has_focus = false;
        pane->focus_part = PANE_PART_NONE;
        pane->focus_index = -1;
        pane->actions_index = -1;
        pane->auto_grown = false;
        pane->force_overlay = false;
    } else if (!has_history_page(from) && has_history_page(to) && pane->requested_open && !pane->open) {
        if (!pane->defer_open) side_pane_finish_restore(window);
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
    pane->focus_entry_id = 0;
    if (pane->has_focus) {
        pane->focus_part = tab == PANE_TAB_HISTORY ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
        pane->focus_index = -1;
    }
    invalidate_height_cache(pane);
    compute_pane_geometry(a);
    (void)ensure_height_cache(a, im_host_allocator(&a->host));
    uint32_t tab_now = im_host_now_ms(&a->host);
    im_fixed tab_vp_h = pane->list_rect.bottom - pane->list_rect.top;
    if (tab_vp_h < 0) tab_vp_h = 0;
    im_scroll_view_layout(&pane->scroll, pane->list_rect, pane->list_rect.right - pane->list_rect.left,
                          tab_vp_h + pane_max_view(pane), tab_now);
    restore_tab_scroll(pane, tab_now);
}

static void row_rect_for_index(Calculator *a, im_allocator alloc, uint32_t target, int64_t *out_y, im_fixed *out_h) {
    SidePane *pane = &a->pane;
    im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
    if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
    int64_t y = (pane->cache_valid && target <= 1000) ? pane_row_y(pane, target) : 0;
    if (!pane->cache_valid || target > 1000) {
        im_fixed base = entry_base_h(a, pane->tab);
        for (uint32_t i = 0; i < target; i++) y += base;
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

static void action_rects_memory(const Calculator *a, im_rect row, im_rect out[4]) {
    im_fixed size = memory_action_size(a);
    im_fixed gap = 4 * IM_ONE;
    im_fixed right = row.right - 6 * IM_ONE;
    im_fixed y = row.bottom - 8 * IM_ONE - size;
    if (y < row.top) y = row.top;
    im_fixed max_w = ((row.right - row.left) - 12 * IM_ONE - 3 * gap) / 4;
    im_fixed w = size;
    if (max_w > 0 && w > max_w) w = max_w;
    for (int i = 3; i >= 0; i--) {
        out[i] = (im_rect){right - w, y, right, y + size};
        right -= w + gap;
    }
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
    int64_t scroll_y = pane_scroll_y(pane);
    uint32_t start = pane->cache_valid ? first_visible_row(pane, count, scroll_y) : 0;
    int64_t y = (int64_t)pane->list_rect.top - scroll_y + (pane->cache_valid ? pane_row_y(pane, start) : 0);
    im_allocator alloc = im_host_allocator(&a->host);
    for (uint32_t i = start; i < count; i++) {
        im_fixed h = cached_row_h(a, i);
        if (y + h <= (int64_t)pane->list_rect.top) {
            y += h;
            continue;
        }
        if (y >= (int64_t)pane->list_rect.bottom) break;
        h = measure_row_height(a, alloc, i, inner_w);
        update_cached_row_height(a, i, h);
        im_fixed y_dip = (im_fixed)y;
        im_rect r = {pane->list_rect.left, y_dip, pane->list_rect.right, y_dip + h};
        if (rect_contains(r, dx, dy)) {
            if ((int)i == pane->actions_index) {
                if (pane->tab == PANE_TAB_MEMORY) {
                    im_rect mr[4];
                    action_rects_memory(a, r, mr);
                    static const PanePart mparts[4] = {
                        PANE_PART_ACTION_ADD, PANE_PART_ACTION_SUB,
                        PANE_PART_ACTION_COPY, PANE_PART_ACTION_REMOVE
                    };
                    for (int k = 0; k < 4; k++) {
                        if (rect_contains(mr[k], dx, dy)) {
                            *out_part = mparts[k];
                            *out_index = (int)i;
                            return true;
                        }
                    }
                } else {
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
    if (a->page == PROGRAMMER_PAGE) {
        if (pane->tab == PANE_TAB_HISTORY) {
            const HistoryEntry *entry = history_get(&a->history, (uint32_t)index);
            if (!entry) return;
            if (entry->mode == HISTORY_PROGRAMMER) {
                if (!prog_recall(&a->prog, entry)) {
                    calculator_notify(window, calc_error_text(CALC_INVALID));
                    return;
                }
                programmer_on_recall(a);
            } else {
                uint64_t word = 0;
                int err = programmer_num_to_word(&entry->exact, a->prog.bits, a->prog.is_signed, &word);
                if (err) {
                    calculator_notify(window, calc_error_text(err));
                    return;
                }
                prog_paste(&a->prog, word);
                programmer_on_recall(a);
            }
        } else {
            const Num *val = memory_get(a->calc.memory, index);
            if (!val) return;
            uint64_t word = 0;
            int err = programmer_num_to_word(val, a->prog.bits, a->prog.is_signed, &word);
            if (err) {
                calculator_notify(window, calc_error_text(err));
                return;
            }
            prog_paste(&a->prog, word);
            programmer_on_recall(a);
        }
        return;
    }
    if (a->page == SCIENTIFIC_PAGE) {
        SciUndo snap = {0};
        if (!scientific_capture_undo(a, &snap, "recall")) {
            calculator_notify(window, calc_error_text(CALC_MEMORY));
            return;
        }
        int err = CALC_OK;
        if (pane->tab == PANE_TAB_HISTORY) {
            const HistoryEntry *entry = history_get(&a->history, (uint32_t)index);
            if (!entry) {
                scientific_free_snapshot(a, &snap);
                return;
            }
            if (entry->mode == HISTORY_SCIENTIFIC) {
                err = sci_recall_expression(&a->sci, entry);
                if (!err) {
                    FirstRow row;
                    if (!calculator_row(a, a->page, calculator_main_width_dip(a), a->row.text_scale, &row)) {
                        scientific_restore_snapshot_direct(a, &snap);
                        calculator_notify(window, calc_error_text(CALC_MEMORY));
                        return;
                    }
                    a->row = row;
                }
            } else if (entry->mode == HISTORY_PROGRAMMER) {
                Num wval = {0};
                err = history_word_to_num(entry->word, &wval);
                if (!err) err = sci_recall_at(&a->sci, &wval);
                num_free(&wval);
            } else {
                err = sci_recall_at(&a->sci, &entry->exact);
            }
        } else {
            const Num *val = memory_get(a->calc.memory, index);
            if (!val) {
                scientific_free_snapshot(a, &snap);
                return;
            }
            err = sci_recall_at(&a->sci, val);
        }
        if (err) {
            scientific_free_snapshot(a, &snap);
            calculator_notify(window, calc_error_text(err));
            return;
        }
        scientific_commit_if_changed(a, &snap);
        a->notice = NULL;
        scientific_present(a);
        calculator_reconcile_sci_focus(a);
        result_menu_refresh(window);
        scientific_tooltip_refresh(a);
        return;
    }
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
            if (!history_word_valid(entry->word)) {
                calculator_notify(window, calc_error_text(CALC_INVALID));
                return;
            }
            Prog tmp = {.value = entry->word.value, .base = entry->word.base,
                        .bits = entry->word.bits, .is_signed = entry->word.is_signed};
            char buf[512];
            programmer_format_copy(&a->format, &tmp, entry->word.base, buf, sizeof buf);
            calculator_copy_text(window, buf);
        } else {
            calculator_copy_value(window, &entry->exact);
        }
    } else {
        const Num *val = memory_get(a->calc.memory, index);
        if (val) calculator_copy_value(window, val);
    }
}

static void scroll_entry_into_view(im_window *window, int index);
static void scroll_action_into_view(im_window *window, int index);

static bool memory_entry_arith(im_window *window, int index, MemoryKey key) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (pane->tab != PANE_TAB_MEMORY || index < 0 || index >= a->calc.memory->count) {
        calculator_notify(window, calc_error_text(CALC_INVALID));
        return false;
    }
    if (side_pane_memory_arith_disabled(a)) {
        int err = standard_page(a) ? a->calc.error : a->page == SCIENTIFIC_PAGE ? a->sci.error : a->prog.error;
        calculator_notify(window, calc_error_text(err ? err : CALC_INVALID));
        return false;
    }
    const Num *src = memory_get(a->calc.memory, index);
    if (!src) {
        calculator_notify(window, calc_error_text(CALC_INVALID));
        return false;
    }
    uint64_t target_id = memory_id(a->calc.memory, index);
    bool is_sci = a->page == SCIENTIFIC_PAGE;
    SciUndo sci_snap = {0};
    PaneUndo next_undo = {0};
    if (is_sci) {
        const char *label = key == MEM_ADD ? "memory add" : "memory subtract";
        if (!scientific_capture_memory_undo(a, target_id, src, memory_places(a->calc.memory, index), label, &sci_snap)) {
            calculator_notify(window, "Out of memory");
            return false;
        }
    } else {
        next_undo = (PaneUndo){.active = true, .is_replace = true, .tab = PANE_TAB_MEMORY,
                               .index = (uint32_t)index, .count = 1, .target_id = target_id,
                               .focus_part = pane->focus_part, .focus_index = pane->focus_index,
                               .scroll_y = pane_scroll_y(pane)};
        next_undo.mem_vals = calc_alloc(sizeof *next_undo.mem_vals);
        next_undo.mem_places = calc_alloc(sizeof *next_undo.mem_places);
        if (!next_undo.mem_vals || !next_undo.mem_places) {
            clear_pane_undo(&next_undo);
            calculator_notify(window, "Out of memory");
            return false;
        }
        next_undo.mem_vals[0] = num_copy(src);
        next_undo.mem_places[0] = memory_places(a->calc.memory, index);
        if (num_err(&next_undo.mem_vals[0])) {
            clear_pane_undo(&next_undo);
            calculator_notify(window, "Out of memory");
            return false;
        }
    }
    int err = CALC_OK;
    int std_places = a->places;
    if (standard_page(a)) {
        if (a->calc.entering) {
            const char *p = a->calc.entry;
            while (*p && *p != '.') p++;
            std_places = *p ? (int)txt_len(p + 1) : 0;
        }
        uint8_t op_places = (uint8_t)(std_places < 0 ? 0 : std_places > NUM_SHOWN_DIGITS ? NUM_SHOWN_DIGITS : std_places);
        err = std_memory_at(&a->calc, key, index, op_places);
    } else if (is_sci) {
        err = sci_memory_at(&a->sci, key, index);
    } else if (a->page == PROGRAMMER_PAGE) {
        Num val = {0};
        HistoryWord hw = {a->prog.value, a->prog.base, a->prog.bits, a->prog.is_signed};
        err = history_word_to_num(hw, &val);
        if (!err) err = memory_update_at(a->calc.memory, key, index, &val, 0);
        num_free(&val);
    } else {
        err = CALC_INVALID;
    }
    if (err) {
        if (is_sci) scientific_free_snapshot(a, &sci_snap);
        else clear_pane_undo(&next_undo);
        calculator_notify(window, calc_error_text(err));
        return false;
    }
    if (is_sci) {
        scientific_commit_memory_undo(a, &sci_snap, memory_entry_gen(a->calc.memory, index));
    } else {
        clear_pane_undo(&pane->undo);
        next_undo.post_count = (uint32_t)a->calc.memory->count;
        next_undo.expected_entry_gen = memory_entry_gen(a->calc.memory, index);
        next_undo.seq = ++a->undo_seq;
        pane->undo = next_undo;
    }
    a->notice = NULL;
    if (standard_page(a)) {
        a->places = std_places;
        a->scroll = 0;
        calculator_present_value(a);
    }
    uint32_t new_count = (uint32_t)a->calc.memory->count;
    calculator_bump_list(a);
    if (pane->cache_valid && pane->cache_tab == PANE_TAB_MEMORY && pane->list_count == new_count &&
        pane->cache_width_dip == width_dip_of(a) && pane->cache_dpi == a->dpi &&
        pane->cache_scale == a->row.text_scale && index >= 0 && (uint32_t)index < new_count &&
        (uint32_t)index < 1000) {
        pane->cache_gen = a->list_gen;
        pane->cached_h[index] = 0;
        im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
        if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
        im_fixed rh = measure_row_parts(a, im_host_allocator(&a->host), (uint32_t)index, inner_w,
                                        (int)index == pane->actions_index, NULL, NULL, NULL, 0, NULL, 0);
        update_cached_row_height(a, (uint32_t)index, rh);
        im_fixed vp_h = pane->list_rect.bottom - pane->list_rect.top;
        if (vp_h < 0) vp_h = 0;
        im_scroll_view_layout(&pane->scroll, pane->list_rect, pane->list_rect.right - pane->list_rect.left,
                              vp_h + pane_max_view(pane), im_host_now_ms(&a->host));
    } else {
        invalidate_height_cache(pane);
    }
    if (pane->has_focus && pane->focus_part >= PANE_PART_ENTRY) {
        pane->focus_index = index;
        pane->actions_index = index;
        pane->focus_entry_id = target_id;
        scroll_action_into_view(window, index);
    }
    const Num *updated = memory_get(a->calc.memory, index);
    char formatted[22 * (NUM_TEXT_MAX + STD_ENTRY_DIGITS + 1)];
    im_number_format fmt = calculator_effective_format(a);
    calculator_format_value(&fmt, updated, memory_places(a->calc.memory, index), formatted, sizeof formatted);
    im_host_announce(&a->host, formatted[0] ? formatted : "Memory updated");
    if (is_sci) {
        calculator_reconcile_sci_focus(a);
        result_menu_refresh(window);
        scientific_tooltip_refresh(a);
    }
    return true;
}

static void remove_entry(im_window *window, int index) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (index < 0 || (uint32_t)index >= active_list_count(a)) return;
    PaneUndo next_undo = {.active = true, .is_clear = false, .tab = pane->tab,
                          .index = (uint32_t)index, .count = 1,
                          .focus_part = pane->focus_part, .focus_index = pane->focus_index,
                          .scroll_y = pane_scroll_y(pane)};
    if (pane->tab == PANE_TAB_HISTORY) {
        const HistoryEntry *src = history_get(&a->history, (uint32_t)index);
        if (src) {
            next_undo.hist_items = calc_alloc(sizeof *next_undo.hist_items);
            if (!next_undo.hist_items || !snapshot_history_entry(&next_undo.hist_items[0], src)) {
                clear_pane_undo(&next_undo);
            }
        }
    } else {
        const Num *src = memory_get(a->calc.memory, index);
        if (src) {
            next_undo.mem_vals = calc_alloc(sizeof *next_undo.mem_vals);
            next_undo.mem_places = calc_alloc(sizeof *next_undo.mem_places);
            if (!next_undo.mem_vals || !next_undo.mem_places) {
                clear_pane_undo(&next_undo);
            } else {
                next_undo.mem_vals[0] = num_copy(src);
                next_undo.mem_places[0] = memory_places(a->calc.memory, index);
                if (num_err(&next_undo.mem_vals[0])) clear_pane_undo(&next_undo);
            }
        }
    }
    if (!next_undo.active) {
        calculator_notify(window, "Out of memory");
        return;
    }
    bool ok = pane->tab == PANE_TAB_HISTORY ? history_remove(&a->history, (uint32_t)index)
                                            : memory_remove(a->calc.memory, index);
    if (!ok) {
        clear_pane_undo(&next_undo);
        return;
    }
    clear_pane_undo(&pane->undo);
    pane->undo = next_undo;
    pane->undo.post_count = active_list_count(a);
    pane->undo.seq = ++a->undo_seq;
    calculator_bump_list(a);
    uint32_t left = active_list_count(a);
    if (pane->has_focus) {
        if (left == 0) {
            pane->focus_part = pane->tab == PANE_TAB_HISTORY ? PANE_PART_TAB_HISTORY : PANE_PART_TAB_MEMORY;
            pane->focus_index = -1;
            pane->actions_index = -1;
            pane->focus_entry_id = 0;
        } else {
            pane->focus_part = PANE_PART_ENTRY;
            pane->focus_index = (uint32_t)index < left ? index : (int)left - 1;
            pane->actions_index = pane->focus_index;
            set_focus_entry_id(a, pane->focus_index);
        }
    }
}

static void clear_active_list(im_window *window) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    uint32_t count = active_list_count(a);
    if (!count) return;
    PaneUndo next_undo = {.active = true, .is_clear = true, .tab = pane->tab,
                          .index = 0, .count = count,
                          .focus_part = pane->focus_part, .focus_index = pane->focus_index,
                          .scroll_y = pane_scroll_y(pane)};
    if (pane->tab == PANE_TAB_HISTORY) {
        next_undo.hist_items = calc_alloc((size_t)count * sizeof *next_undo.hist_items);
        if (!next_undo.hist_items) {
            clear_pane_undo(&next_undo);
        } else {
            for (uint32_t i = 0; i < count; i++) {
                const HistoryEntry *src = history_get(&a->history, i);
                if (!src || !snapshot_history_entry(&next_undo.hist_items[i], src)) {
                    next_undo.count = i;
                    clear_pane_undo(&next_undo);
                    break;
                }
            }
        }
    } else {
        next_undo.mem_vals = calc_alloc((size_t)count * sizeof *next_undo.mem_vals);
        next_undo.mem_places = calc_alloc((size_t)count * sizeof *next_undo.mem_places);
        if (!next_undo.mem_vals || !next_undo.mem_places) {
            clear_pane_undo(&next_undo);
        } else {
            for (uint32_t i = 0; i < count; i++) {
                const Num *src = memory_get(a->calc.memory, (int)i);
                next_undo.mem_vals[i] = src ? num_copy(src) : (Num){0};
                next_undo.mem_places[i] = memory_places(a->calc.memory, (int)i);
                if (!src || num_err(&next_undo.mem_vals[i])) {
                    next_undo.count = i + 1;
                    clear_pane_undo(&next_undo);
                    break;
                }
            }
        }
    }
    if (!next_undo.active) {
        calculator_notify(window, "Out of memory");
        return;
    }
    clear_pane_undo(&pane->undo);
    pane->undo = next_undo;
    pane->undo.post_count = 0;
    pane->undo.seq = ++a->undo_seq;
    if (pane->tab == PANE_TAB_HISTORY) history_clear(&a->history);
    else memory_clear(a->calc.memory);
    calculator_bump_list(a);
}

bool side_pane_undo(im_window *window) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open || !pane->undo.active || !pane->undo.count) return false;
    PaneUndo u = pane->undo;
    memset(&pane->undo, 0, sizeof pane->undo);
    uint32_t shift = 0;
    if (u.tab == PANE_TAB_HISTORY) {
        uint32_t cur_count = history_count(&a->history);
        if (a->history.disabled || !u.hist_items || cur_count + u.count > HISTORY_CAPACITY) {
            pane->undo = u;
            calculator_notify(window, "Could not undo");
            return false;
        }
        if (u.is_clear) {
            uint32_t base = cur_count;
            shift = base;
            uint32_t inserted = 0;
            for (uint32_t i = 0; i < u.count; i++) {
                if (history_insert_at(&a->history, base + i, &u.hist_items[i]) != CALC_OK) {
                    for (uint32_t j = inserted; j > 0; j--) history_remove(&a->history, base + j - 1);
                    pane->undo = u;
                    calculator_notify(window, "Could not undo");
                    return false;
                }
                inserted++;
            }
        } else {
            shift = cur_count > u.post_count ? cur_count - u.post_count : 0;
            uint32_t idx = u.index + shift;
            if (idx > cur_count) idx = cur_count;
            if (history_insert_at(&a->history, idx, &u.hist_items[0]) != CALC_OK) {
                pane->undo = u;
                calculator_notify(window, "Could not undo");
                return false;
            }
        }
    } else if (u.is_replace) {
        int idx = memory_find_id(a->calc.memory, u.target_id);
        if (!u.mem_vals || !u.mem_places || idx < 0 ||
            memory_entry_gen(a->calc.memory, idx) != u.expected_entry_gen) {
            clear_pane_undo(&u);
            calculator_notify(window, "Could not undo");
            return false;
        }
        int err = memory_replace_at(a->calc.memory, idx, &u.mem_vals[0], u.mem_places[0]);
        if (err) {
            pane->undo = u;
            calculator_notify(window, "Could not undo");
            return false;
        }
        shift = (uint32_t)(idx - (int)u.index);
    } else {
        uint32_t cur_count = (uint32_t)a->calc.memory->count;
        if (!u.mem_vals || !u.mem_places || cur_count + u.count > MEMORY_LIMIT) {
            pane->undo = u;
            calculator_notify(window, "Could not undo");
            return false;
        }
        if (u.is_clear) {
            uint32_t base = cur_count;
            shift = base;
            uint32_t inserted = 0;
            for (uint32_t i = 0; i < u.count; i++) {
                if (memory_insert_at(a->calc.memory, (int)(base + i), &u.mem_vals[i], u.mem_places[i]) != CALC_OK) {
                    for (uint32_t j = inserted; j > 0; j--) memory_remove(a->calc.memory, (int)(base + j - 1));
                    pane->undo = u;
                    calculator_notify(window, "Could not undo");
                    return false;
                }
                inserted++;
            }
        } else {
            shift = cur_count > u.post_count ? cur_count - u.post_count : 0;
            uint32_t idx = u.index + shift;
            if (idx > cur_count) idx = cur_count;
            if (memory_insert_at(a->calc.memory, (int)idx, &u.mem_vals[0], u.mem_places[0]) != CALC_OK) {
                pane->undo = u;
                calculator_notify(window, "Could not undo");
                return false;
            }
        }
    }
    pane->tab = u.tab;
    pane->focus_part = u.focus_part;
    if (u.focus_part >= PANE_PART_ENTRY) {
        int fi = u.is_replace ? memory_find_id(a->calc.memory, u.target_id) : (u.focus_index + (int)shift);
        uint32_t nc = active_list_count(a);
        if (fi < 0) fi = 0;
        if (fi >= (int)nc) fi = (int)nc - 1;
        pane->focus_index = nc ? fi : -1;
        pane->actions_index = pane->focus_index;
        set_focus_entry_id(a, pane->focus_index);
    } else {
        pane->focus_index = u.focus_index;
        pane->actions_index = -1;
        pane->focus_entry_id = 0;
    }
    pane->tab_scroll[u.tab] = u.scroll_y;
    clear_pane_undo(&u);
    calculator_bump_list(a);
    invalidate_height_cache(pane);
    compute_pane_geometry(a);
    (void)ensure_height_cache(a, im_host_allocator(&a->host));
    uint32_t now_ms = im_host_now_ms(&a->host);
    im_fixed vp_h = pane->list_rect.bottom - pane->list_rect.top;
    if (vp_h < 0) vp_h = 0;
    im_scroll_view_layout(&pane->scroll, pane->list_rect, pane->list_rect.right - pane->list_rect.left,
                          vp_h + pane_max_view(pane), now_ms);
    restore_tab_scroll(pane, now_ms);
    return true;
}

static void execute_part(im_window *window, PanePart part, int index) {
    switch (part) {
    case PANE_PART_TAB_HISTORY: switch_tab(window, PANE_TAB_HISTORY); break;
    case PANE_PART_TAB_MEMORY: switch_tab(window, PANE_TAB_MEMORY); break;
    case PANE_PART_CLEAR_ALL: clear_active_list(window); break;
    case PANE_PART_ENTRY: recall_entry(window, index); break;
    case PANE_PART_ACTION_ADD: memory_entry_arith(window, index, MEM_ADD); break;
    case PANE_PART_ACTION_SUB: memory_entry_arith(window, index, MEM_SUBTRACT); break;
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
    im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
    if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
    if (pane->tab == PANE_TAB_MEMORY) {
        for (uint32_t i = 0; i <= (uint32_t)index && i < 1000; i++) {
            if ((int)i == pane->actions_index || !pane->cached_h[i]) {
                im_fixed rh = measure_row_parts(a, alloc, i, inner_w, (int)i == pane->actions_index,
                                                NULL, NULL, NULL, 0, NULL, 0);
                update_cached_row_height(a, i, rh);
            }
        }
        update_scroll_div_preserving_offset(a, pane_max_logical(pane));
    }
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

static void scroll_action_into_view(im_window *window, int index) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (index < 0 || (uint32_t)index >= active_list_count(a)) return;
    im_allocator alloc = im_host_allocator(&a->host);
    uint32_t now_ms = im_host_now_ms(&a->host);
    compute_pane_geometry(a);
    (void)ensure_height_cache(a, alloc);
    im_fixed inner_w = pane->list_rect.right - pane->list_rect.left - 20 * IM_ONE;
    if (inner_w < 16 * IM_ONE) inner_w = 16 * IM_ONE;
    if (pane->tab == PANE_TAB_MEMORY) {
        for (uint32_t i = 0; i <= (uint32_t)index && i < 1000; i++) {
            if ((int)i == pane->actions_index || !pane->cached_h[i]) {
                im_fixed rh = measure_row_parts(a, alloc, i, inner_w, (int)i == pane->actions_index,
                                                NULL, NULL, NULL, 0, NULL, 0);
                update_cached_row_height(a, i, rh);
            }
        }
        update_scroll_div_preserving_offset(a, pane_max_logical(pane));
    }
    im_fixed vp_h = pane->list_rect.bottom - pane->list_rect.top;
    if (vp_h < 0) vp_h = 0;
    im_fixed view_h = vp_h + pane_max_view(pane);
    im_scroll_view_layout(&pane->scroll, pane->list_rect, pane->list_rect.right - pane->list_rect.left,
                          view_h, now_ms);
    int64_t y = 0;
    im_fixed h = 0;
    row_rect_for_index(a, alloc, (uint32_t)index, &y, &h);
    im_fixed act_h = pane->tab == PANE_TAB_MEMORY ? memory_action_size(a) : PANE_ACTION_SIZE_DIP * IM_ONE;
    im_fixed pad_b = pane->tab == PANE_TAB_MEMORY ? 8 * IM_ONE : 2 * IM_ONE;
    int64_t act_bottom = y + h - pad_b;
    int64_t act_top = act_bottom - act_h;
    if (act_top < y) act_top = y;
    int64_t cur = pane_scroll_y(pane);
    if (act_bottom > cur + vp_h) {
        pane_scroll_to_logical(pane, act_bottom - vp_h, now_ms);
    } else if (act_top < cur) {
        pane_scroll_to_logical(pane, act_top, now_ms);
    }
    sync_vbar(a, NULL, now_ms);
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
            set_focus_entry_id(a, pane->focus_index);
            scroll_entry_into_view(window, pane->focus_index);
        } else if (back && count == 0) {
            pane->focus_part = PANE_PART_TAB_MEMORY;
            pane->focus_index = -1;
            pane->actions_index = -1;
            pane->focus_entry_id = 0;
        } else {
            pane->focus_part = PANE_PART_TAB_HISTORY;
            pane->focus_index = -1;
            pane->actions_index = -1;
            pane->focus_entry_id = 0;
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
                set_focus_entry_id(a, 0);
                scroll_entry_into_view(window, 0);
                return true;
            }
        }
        pane->has_focus = false;
        pane->focus_part = PANE_PART_NONE;
        pane->focus_index = -1;
        pane->actions_index = -1;
        pane->focus_entry_id = 0;
        a->focus = MODE;
        return true;
    }
    if (pane->focus_part >= PANE_PART_ENTRY) {
        pane->actions_index = -1;
        pane->focus_index = -1;
        pane->focus_entry_id = 0;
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
    a->focus = calculator_last_key(a);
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
    if (pane->actions_pinned_touch || pane->focus_part == PANE_PART_ACTION_ADD ||
        pane->focus_part == PANE_PART_ACTION_SUB || pane->focus_part == PANE_PART_ACTION_COPY ||
        pane->focus_part == PANE_PART_ACTION_REMOVE) {
        pane->actions_pinned_touch = false;
        if (pane->focus_part > PANE_PART_ENTRY) {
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
        a->focus = restore_target_focus(a);
        return true;
    }
    return false;
}

bool side_pane_next_deadline_ms(im_window *window, uint32_t now_ms, uint32_t *out_delay_ms) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return false;
    bool have = false;
    uint32_t best = 0;
    if (pane->touch_holding) {
        int32_t wait = (int32_t)(pane->touch_hold_until - now_ms);
        best = wait > 0 ? (uint32_t)wait : 1;
        have = true;
    }
    if (pane->scroll_animating) {
        if (!have || 16 < best) best = 16;
        have = true;
    }
    if (have && out_delay_ms) *out_delay_ms = best;
    return have;
}

bool side_pane_tick(im_window *window, uint32_t now_ms) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return false;
    bool v_anim = im_scroll_view_step(&pane->scroll, now_ms);
    bool b_anim = im_scroll_bar_step(&pane->vbar, now_ms);
    pane->scroll_animating = v_anim || b_anim;
    bool changed = pane->scroll_animating;
    if (pane->touch_holding && (int32_t)(now_ms - pane->touch_hold_until) >= 0) {
        pane->touch_holding = false;
        pane->touch_long_fired = true;
        if (pane->down_gen == a->list_gen && pane->down_part == PANE_PART_ENTRY &&
            pane->down_index >= 0 && (uint32_t)pane->down_index < active_list_count(a)) {
            pane->actions_index = pane->down_index;
            pane->actions_pinned_touch = true;
            pane->down_part = PANE_PART_NONE;
            scroll_action_into_view(window, pane->actions_index);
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
    bool is_repeat = e->key_repeat || ((unsigned)e->key < 256 && a->held[e->key]);
    bool handled = false;
    if (e->key == 9 && !(e->mods & ~IM_MOD_SHIFT)) {
        handled = is_repeat ? true : side_pane_traverse(window, e->mods != 0);
    } else if (!e->mods) {
        if (is_repeat && e->key != 38 && e->key != 40) {
            handled = true;
        } else {
            uint32_t count = active_list_count(a);
            switch (e->key) {
            case 37: /* Left */
                if (pane->focus_part == PANE_PART_TAB_MEMORY) pane->focus_part = PANE_PART_TAB_HISTORY;
                else if (pane->focus_part == PANE_PART_CLEAR_ALL) pane->focus_part = PANE_PART_TAB_MEMORY;
                else if (pane->focus_part == PANE_PART_ENTRY) {
                    pane->actions_index = pane->focus_index;
                    set_focus_entry_id(a, pane->focus_index);
                    pane->focus_part = PANE_PART_ACTION_REMOVE;
                    scroll_action_into_view(window, pane->focus_index);
                } else if (pane->focus_part == PANE_PART_ACTION_REMOVE) {
                    pane->focus_part = PANE_PART_ACTION_COPY;
                    scroll_action_into_view(window, pane->focus_index);
                } else if (pane->focus_part == PANE_PART_ACTION_COPY && pane->tab == PANE_TAB_MEMORY) {
                    pane->focus_part = PANE_PART_ACTION_SUB;
                    scroll_action_into_view(window, pane->focus_index);
                } else if (pane->focus_part == PANE_PART_ACTION_SUB) {
                    pane->focus_part = PANE_PART_ACTION_ADD;
                    scroll_action_into_view(window, pane->focus_index);
                }
                handled = true;
                break;
            case 39: /* Right */
                if (pane->focus_part == PANE_PART_TAB_HISTORY) pane->focus_part = PANE_PART_TAB_MEMORY;
                else if (pane->focus_part == PANE_PART_TAB_MEMORY && count > 0) pane->focus_part = PANE_PART_CLEAR_ALL;
                else if (pane->focus_part == PANE_PART_ACTION_ADD) {
                    pane->focus_part = PANE_PART_ACTION_SUB;
                    scroll_action_into_view(window, pane->focus_index);
                } else if (pane->focus_part == PANE_PART_ACTION_SUB) {
                    pane->focus_part = PANE_PART_ACTION_COPY;
                    scroll_action_into_view(window, pane->focus_index);
                } else if (pane->focus_part == PANE_PART_ACTION_COPY) {
                    pane->focus_part = PANE_PART_ACTION_REMOVE;
                    scroll_action_into_view(window, pane->focus_index);
                } else if (pane->focus_part == PANE_PART_ACTION_REMOVE) {
                    pane->focus_part = PANE_PART_ENTRY;
                }
                handled = true;
                break;
            case 38: /* Up */
                if (pane->focus_part >= PANE_PART_ENTRY && pane->focus_index > 0) {
                    bool keep_mem_op = pane->tab == PANE_TAB_MEMORY &&
                                       (pane->focus_part == PANE_PART_ACTION_ADD ||
                                        pane->focus_part == PANE_PART_ACTION_SUB);
                    pane->focus_index--;
                    if (!keep_mem_op) pane->focus_part = PANE_PART_ENTRY;
                    pane->actions_index = pane->focus_index;
                    set_focus_entry_id(a, pane->focus_index);
                    if (keep_mem_op) scroll_action_into_view(window, pane->focus_index);
                    else scroll_entry_into_view(window, pane->focus_index);
                }
                handled = true;
                break;
            case 40: /* Down */
                if (pane->focus_part >= PANE_PART_ENTRY && (uint32_t)(pane->focus_index + 1) < count) {
                    bool keep_mem_op = pane->tab == PANE_TAB_MEMORY &&
                                       (pane->focus_part == PANE_PART_ACTION_ADD ||
                                        pane->focus_part == PANE_PART_ACTION_SUB);
                    pane->focus_index++;
                    if (!keep_mem_op) pane->focus_part = PANE_PART_ENTRY;
                    pane->actions_index = pane->focus_index;
                    set_focus_entry_id(a, pane->focus_index);
                    if (keep_mem_op) scroll_action_into_view(window, pane->focus_index);
                    else scroll_entry_into_view(window, pane->focus_index);
                }
                handled = true;
                break;
            case 36: /* Home */
                if (count > 0) {
                    pane->focus_part = PANE_PART_ENTRY;
                    pane->focus_index = 0;
                    pane->actions_index = 0;
                    set_focus_entry_id(a, 0);
                    scroll_entry_into_view(window, 0);
                }
                handled = true;
                break;
            case 35: /* End */
                if (count > 0) {
                    pane->focus_part = PANE_PART_ENTRY;
                    pane->focus_index = (int)count - 1;
                    pane->actions_index = pane->focus_index;
                    set_focus_entry_id(a, pane->focus_index);
                    scroll_entry_into_view(window, pane->focus_index);
                }
                handled = true;
                break;
            case 46: /* Delete */
                if (pane->focus_part >= PANE_PART_ENTRY && pane->focus_index >= 0) {
                    if (pane->tab != PANE_TAB_MEMORY || !pane->focus_entry_id ||
                        memory_find_id(a->calc.memory, pane->focus_entry_id) == pane->focus_index) {
                        remove_entry(window, pane->focus_index);
                    }
                    handled = true;
                }
                break;
            case 13: /* Enter */
            case 32: /* Space */
                if (pane->focus_part > PANE_PART_ENTRY) {
                    if (pane->actions_index != pane->focus_index ||
                        (pane->tab == PANE_TAB_MEMORY && pane->focus_entry_id &&
                         memory_find_id(a->calc.memory, pane->focus_entry_id) != pane->focus_index)) {
                        handled = true;
                        break;
                    }
                } else if (pane->focus_part == PANE_PART_ENTRY && pane->tab == PANE_TAB_MEMORY &&
                           pane->focus_entry_id &&
                           memory_find_id(a->calc.memory, pane->focus_entry_id) != pane->focus_index) {
                    handled = true;
                    break;
                }
                execute_part(window, pane->focus_part, pane->focus_index);
                handled = true;
                break;
            default:
                break;
            }
        }
    }
    if (handled && (unsigned)e->key < 256) {
        a->held[e->key] = true;
        a->skip_text = true;
    }
    return handled;
}

bool side_pane_contains(const SidePane *pane, int dpi, int x, int y) {
    if (!pane || !pane->open || !dpi) return false;
    return rect_contains(pane->bounds, dip_from_px(x, dpi), dip_from_px(y, dpi));
}

bool side_pane_event(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    SidePane *pane = &a->pane;
    if (!pane->open) return false;
    if (e->kind == IM_KEY_DOWN) {
        if (e->key == 27 && !e->mods && side_pane_escape(window)) {
            a->held[27] = true;
            a->skip_text = true;
            return true;
        }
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
            if (pane->scroll_div > 1) {
                int32_t acc = pane->wheel_rem + in.wheel_dy;
                in.wheel_dy = acc / pane->scroll_div;
                pane->wheel_rem = acc % pane->scroll_div;
                if (in.wheel_dy == 0) return true;
            }
            side_pane_cancel_pending(window);
            if (im_scroll_view_on_event(&pane->scroll, &in, dpi_scale)) pane->scroll_animating = true;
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
        if (pane->scroll_touch_active) {
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = now_ms;
                (void)im_scroll_view_on_event(&pane->scroll, &in, dpi_scale);
            }
            pane->scroll_touch_active = false;
        }
        pane->hover_part = PANE_PART_NONE;
        pane->hover_index = -1;
        side_pane_cancel_pending(window);
        return false;
    }
    if ((e->kind == IM_POINTER_DOWN || e->kind == IM_POINTER_UP) &&
        e->pointer_kind == IM_POINTER_KIND_MOUSE && e->mouse_button != IM_MOUSE_BUTTON_PRIMARY) {
        return inside;
    }
    if (e->kind == IM_POINTER_MOVE || e->kind == IM_TOUCH_MOVE) {
        if (e->kind == IM_TOUCH_MOVE && pane->down_part != PANE_PART_NONE && e->pointer_id == pane->down_pointer) {
            int slop = px_from_dip(PANE_TOUCH_MOVE_SLOP_DIP * IM_ONE, a->dpi);
            int ddx = e->x - pane->touch_start_x, ddy = e->y - pane->touch_start_y;
            if (ddx * ddx + ddy * ddy > slop * slop) {
                pane->touch_holding = false;
                pane->down_part = PANE_PART_NONE;
                pane->down_index = -1;
            }
        }
        if (e->kind == IM_TOUCH_MOVE && (inside || pane->scroll_touch_active)) {
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = now_ms;
                if (pane->scroll_div > 1) {
                    im_fixed oy = (im_fixed)px_from_dip(pane->touch_origin_y_dip, a->dpi) * IM_ONE;
                    in.dev_y = oy + (in.dev_y - oy) / pane->scroll_div;
                }
                if (im_scroll_view_on_event(&pane->scroll, &in, dpi_scale)) pane->scroll_animating = true;
            }
        }
        if (e->kind == IM_POINTER_MOVE) {
            PanePart part = PANE_PART_NONE;
            int idx = -1;
            if (hit_pane(a, dx, dy, &part, &idx)) {
                pane->hover_part = part;
                pane->hover_index = idx;
                if (!(pane->has_focus && pane->focus_part > PANE_PART_ENTRY)) {
                    if (part >= PANE_PART_ENTRY) pane->actions_index = idx;
                    else if (!pane->has_focus && !pane->actions_pinned_touch) pane->actions_index = -1;
                }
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
                pane->focus_entry_id = 0;
            }
            pane->actions_pinned_touch = false;
            if (!pane->docked) pane->actions_index = -1;
            return false;
        }
        a->focus = NO_CONTROL;
        pane->has_focus = false;
        pane->focus_part = PANE_PART_NONE;
        pane->focus_index = -1;
        pane->focus_entry_id = 0;
        PanePart part = PANE_PART_NONE;
        int idx = -1;
        (void)hit_pane(a, dx, dy, &part, &idx);
        if (e->kind == IM_TOUCH_DOWN && idx != pane->actions_index) {
            pane->actions_pinned_touch = false;
            pane->touch_long_fired = false;
        }
        if (pane->tab == PANE_TAB_MEMORY &&
            (part == PANE_PART_ACTION_ADD || part == PANE_PART_ACTION_SUB) &&
            side_pane_memory_arith_disabled(a)) {
            pane->down_part = PANE_PART_NONE;
            pane->down_index = -1;
            return true;
        }
        pane->down_part = part;
        pane->down_index = idx;
        pane->down_pointer = e->pointer_id;
        pane->down_gen = a->list_gen;
        if (e->kind == IM_TOUCH_DOWN && rect_contains(pane->list_rect, dx, dy)) {
            pane->scroll_touch_active = true;
            pane->touch_origin_y_dip = dy;
            pane->touch_start_x = e->x;
            pane->touch_start_y = e->y;
            if (part == PANE_PART_ENTRY) {
                pane->touch_holding = true;
                pane->touch_long_fired = false;
                pane->touch_hold_until = now_ms + PANE_TOUCH_HOLD_MS;
            }
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = now_ms;
                (void)im_scroll_view_on_event(&pane->scroll, &in, dpi_scale);
            }
        }
        return true;
    }
    if (e->kind == IM_POINTER_UP || e->kind == IM_TOUCH_UP) {
        bool own_press = pane->down_part != PANE_PART_NONE && e->pointer_id == pane->down_pointer;
        if (e->kind == IM_TOUCH_UP && (inside || pane->scroll_touch_active)) {
            im_input_event in;
            if (im_win_event_to_input(e, &in)) {
                in.timestamp_ms = now_ms;
                if (pane->scroll_div > 1) {
                    im_fixed oy = (im_fixed)px_from_dip(pane->touch_origin_y_dip, a->dpi) * IM_ONE;
                    in.dev_y = oy + (in.dev_y - oy) / pane->scroll_div;
                }
                if (im_scroll_view_on_event(&pane->scroll, &in, dpi_scale)) pane->scroll_animating = true;
            }
            pane->scroll_touch_active = false;
        }
        if (own_press) {
            PanePart part = PANE_PART_NONE;
            int idx = -1;
            (void)hit_pane(a, dx, dy, &part, &idx);
            bool valid_gen = (a->list_gen == pane->down_gen);
            bool match = (part == pane->down_part && idx == pane->down_index);
            bool suppressed = (pane->touch_long_fired && part == PANE_PART_ENTRY);
            PanePart act_part = pane->down_part;
            int act_idx = pane->down_index;
            pane->touch_holding = false;
            pane->touch_long_fired = false;
            pane->down_part = PANE_PART_NONE;
            pane->down_index = -1;
            if (valid_gen && match && !suppressed) execute_part(window, act_part, act_idx);
            return true;
        }
        if (e->kind == IM_TOUCH_UP && pane->touch_long_fired) {
            pane->touch_long_fired = false;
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

static bool make_clipped_direct_surface(im_surface *surface, im_surface *out, int *out_ox, int *out_oy) {
    if (!surface || !surface->layers || surface->transform || surface->layers->frame_count > 1) return false;
    im_layer_ctx *lc = surface->layers;
    for (uint32_t i = 0; i < lc->clips.count; i++) {
        const im_clip_entry *ce = &lc->clips.entries[i];
        if (ce->is_rounded ||
            (ce->eff_left & (IM_ONE - 1)) || (ce->eff_top & (IM_ONE - 1)) ||
            (ce->eff_right & (IM_ONE - 1)) || (ce->eff_bottom & (IM_ONE - 1))) {
            return false;
        }
    }
    int bl = 0, bt = 0, br = 0, bb = 0;
    im_layer_draw_bounds(lc, &bl, &bt, &br, &bb);
    if (bl >= br || bt >= bb) {
        *out = *surface;
        out->width = 0;
        out->height = 0;
        out->layers = NULL;
        *out_ox = bl;
        *out_oy = bt;
        return true;
    }
    if (lc->frame_count == 0) {
        *out = *surface;
        out->pixels = surface->pixels + (size_t)bt * (size_t)surface->stride + (size_t)bl;
        out->width = br - bl;
        out->height = bb - bt;
        out->layers = NULL;
        *out_ox = bl;
        *out_oy = bt;
        return true;
    }
    const im_layer_frame *f = &lc->frames[0];
    if (f->is_fallback || !f->pixels || f->empty_bounds) return false;
    if (bl < f->x) bl = f->x;
    if (bt < f->y) bt = f->y;
    if (br > f->x + f->width) br = f->x + f->width;
    if (bb > f->y + f->height) bb = f->y + f->height;
    if (bl >= br || bt >= bb) {
        *out = *surface;
        out->width = 0;
        out->height = 0;
        out->layers = NULL;
        *out_ox = bl;
        *out_oy = bt;
        return true;
    }
    *out = *surface;
    out->pixels = f->pixels + (size_t)(bt - f->y) * (size_t)f->width + (size_t)(bl - f->x);
    out->width = br - bl;
    out->height = bb - bt;
    out->stride = f->width;
    out->premul_alpha = true;
    out->layers = NULL;
    *out_ox = bl;
    *out_oy = bt;
    return true;
}

static void fill_rect_fast(im_surface *surface, im_rect r, uint32_t argb) {
    im_surface direct;
    int ox = 0, oy = 0;
    if (make_clipped_direct_surface(surface, &direct, &ox, &oy)) {
        if (!direct.width || !direct.height) return;
        im_rect shifted = {r.left - ox * IM_ONE, r.top - oy * IM_ONE, r.right - ox * IM_ONE, r.bottom - oy * IM_ONE};
        im_fill_argb(&direct, shifted, (im_radii){0}, argb);
        return;
    }
    im_fill_argb(surface, r, (im_radii){0}, argb);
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
    im_surface draw_s;
    int ox = 0, oy = 0;
    if (make_clipped_direct_surface(surface, &draw_s, &ox, &oy)) {
        if (draw_s.width && draw_s.height &&
            !im_text_layout_draw(&draw_s, alloc, &layout, &style, x - ox * IM_ONE, y - oy * IM_ONE))
            a->failed = true;
    } else if (!im_text_layout_draw(surface, alloc, &layout, &style, x, y)) {
        a->failed = true;
    }
    im_text_layout_destroy(&layout);
    if (emit && a->pane.layout_count < PANE_LAYOUT_MAX) {
        int slot = a->pane.layout_count;
        const char *stored = text;
        if (!name_override) {
            txt_set(a->pane.layout_text[slot], sizeof a->pane.layout_text[slot], text);
            stored = a->pane.layout_text[slot];
        }
        int sz = (int)((scaled_dip(size_dip, a->row.text_scale) + IM_ONE / 2) / IM_ONE);
        record_item(&a->pane, (RowItem){
            .name = name_override ? name_override : stored,
            .text = name_override ? text : stored,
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
    pane->measure_count = 0;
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
    if (pane->docked) fill_rect_fast(surface, outer, fill);
    else im_fill_argb(surface, outer, rad, fill);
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
    im_surface icon_surf;
    int iox = 0, ioy = 0;
    bool icon_direct = make_clipped_direct_surface(surface, &icon_surf, &iox, &ioy);
    if (!icon_direct) icon_surf = *surface;
    icon_surf.scale = IM_ONE;
    im_rect del_px = px_rect_from_dip(icon_dip, dpi);
    if (icon_direct) del_px = (im_rect){del_px.left - iox * IM_ONE, del_px.top - ioy * IM_ONE,
                                        del_px.right - iox * IM_ONE, del_px.bottom - ioy * IM_ONE};
    if ((!icon_direct || (icon_surf.width && icon_surf.height)) &&
        !im_icon_draw_grid(&icon_surf, alloc, IM_ICON_DELETE, IM_ICON_REGULAR, IM_ICON_GRID_20,
                           del_px, clear_ink, c->accent, false))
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
        int64_t scroll_y = pane_scroll_y(pane);
        uint32_t start = pane->cache_valid ? first_visible_row(pane, count, scroll_y) : 0;
        int64_t y = (int64_t)pane->list_rect.top - scroll_y + (pane->cache_valid ? pane_row_y(pane, start) : 0);
        char expr_str[22 * (HISTORY_EXPR_MAX + 4)];
        char val_str[22 * (HISTORY_RESULT_MAX + 4)];

        for (uint32_t i = start; i < count; i++) {
            bool with_actions = ((int)i == pane->actions_index);
            im_fixed h = cached_row_h(a, i);
            if (y + h <= (int64_t)pane->list_rect.top) {
                y += h;
                continue;
            }
            if (y >= (int64_t)pane->list_rect.bottom) break;
            im_fixed expr_h = pane->tab == PANE_TAB_HISTORY ? expr_line_h : 0;
            im_fixed val_h = val_line_h;
            expr_str[0] = 0;
            val_str[0] = 0;
            h = measure_row_parts(a, alloc, i, inner_w, with_actions, &expr_h, &val_h,
                                  expr_str, sizeof expr_str, val_str, sizeof val_str);
            update_cached_row_height(a, i, h);
            im_fixed y_dip = (im_fixed)y;

            im_rect row_dip = {pane->list_rect.left, y_dip, pane->list_rect.right, y_dip + h};
            im_rect row_px = px_rect_from_dip(row_dip, dpi);
            bool hovered = pane->hover_part >= PANE_PART_ENTRY && pane->hover_index == (int)i;
            bool focused = pane->has_focus && pane->focus_part == PANE_PART_ENTRY && pane->focus_index == (int)i;
            bool mem_active = (pane->tab == PANE_TAB_MEMORY && with_actions);
            if (hovered || focused || mem_active) {
                im_fixed rr = px_from_dip(4 * IM_ONE, dpi) * IM_ONE;
                uint32_t row_fill = contrast ? 0 : im_brush_over(&surface->palette, IM_BRUSH_SubtleFillColorSecondary, 0, 0, IM_ONE);
                if (!contrast) {
                    im_fill_argb(surface, row_px, (im_radii){rr, rr, rr, rr}, row_fill);
                }
                if (focused) {
                    im_stroke_argb(surface, row_px, (im_radii){rr, rr, rr, rr},
                                   px_from_dip(2 * IM_ONE, dpi) * IM_ONE, c->focus);
                }
                if (mem_active) {
                    record_item(pane, (RowItem){
                        .name = "ent",
                        .x = row_dip.left,
                        .y = row_dip.top,
                        .width = row_dip.right - row_dip.left,
                        .height = row_dip.bottom - row_dip.top,
                        .radius = 4,
                        .ink = c->ink,
                        .fill = row_fill
                    });
                }
            }

            im_fixed ty = y_dip + 8 * IM_ONE;
            if (pane->tab == PANE_TAB_HISTORY && expr_str[0]) {
                draw_pane_text(a, surface, alloc, (im_rect){inner_x, ty, inner_x + inner_w, ty + expr_h},
                               expr_str, 14, 20, 400, c->dim, IM_TEXT_ALIGN_RIGHT, IM_TEXT_WRAP, true,
                               dpi, true, NULL);
                ty += expr_h;
            }
            im_fixed val_x = (pane->tab == PANE_TAB_HISTORY && with_actions && inner_w > 88 * IM_ONE) ? (inner_x + 72 * IM_ONE) : inner_x;
            draw_pane_text(a, surface, alloc, (im_rect){val_x, ty, inner_x + inner_w, ty + val_h},
                           val_str, 21, 28, 600, c->ink, IM_TEXT_ALIGN_RIGHT, IM_TEXT_WRAP, false,
                           dpi, true, NULL);

            if (with_actions) {
                if (pane->tab == PANE_TAB_MEMORY) {
                    im_rect mr[4];
                    action_rects_memory(a, row_dip, mr);
                    static const PanePart mparts[4] = {
                        PANE_PART_ACTION_ADD, PANE_PART_ACTION_SUB,
                        PANE_PART_ACTION_COPY, PANE_PART_ACTION_REMOVE
                    };
                    static const char *mnames[4] = {
                        "Add to memory entry", "Subtract from memory entry", "Copy", "Remove"
                    };
                    static const char *mlabels[2] = {"M+", "M\xE2\x88\x92"};
                    static const im_icon_id micons[2] = {IM_ICON_COPY, IM_ICON_CLEAR};
                    bool arith_off = side_pane_memory_arith_disabled(a);
                    for (int k = 0; k < 4; k++) {
                        bool dis = (k < 2) && arith_off;
                        im_rect apr = px_rect_from_dip(mr[k], dpi);
                        im_button_state st = dis ? IM_DISABLED
                                           : (pane->down_part == mparts[k] && pane->down_index == (int)i) ? IM_PRESSED
                                           : (pane->hover_part == mparts[k] && pane->hover_index == (int)i) ? IM_HOVER
                                           : IM_REST;
                        im_draw_button(surface, apr, IM_BUTTON_SUBTLE, st);
                        if (pane->has_focus && pane->focus_part == mparts[k] && pane->focus_index == (int)i) {
                            im_fixed ar = px_from_dip(4 * IM_ONE, dpi) * IM_ONE;
                            im_stroke_argb(surface, apr, (im_radii){ar, ar, ar, ar},
                                           px_from_dip(2 * IM_ONE, dpi) * IM_ONE, c->focus);
                        }
                        uint32_t btn_ink = dis ? c->disabled : (contrast ? c->ink : c->dim);
                        if (k < 2) {
                            draw_pane_text(a, surface, alloc, mr[k], mlabels[k], 12, 0, 600, btn_ink,
                                           IM_TEXT_ALIGN_CENTER, IM_TEXT_NO_WRAP, false, dpi, false, mnames[k]);
                            int sz = (int)((scaled_dip(12, a->row.text_scale) + IM_ONE / 2) / IM_ONE);
                            record_item(pane, (RowItem){
                                .name = mnames[k],
                                .text = mlabels[k],
                                .x = mr[k].left,
                                .y = mr[k].top,
                                .width = mr[k].right - mr[k].left,
                                .height = mr[k].bottom - mr[k].top,
                                .size = sz,
                                .weight = 600,
                                .radius = 4,
                                .ink = btn_ink
                            });
                        } else {
                            record_item(pane, (RowItem){
                                .name = mnames[k],
                                .x = mr[k].left,
                                .y = mr[k].top,
                                .width = mr[k].right - mr[k].left,
                                .height = mr[k].bottom - mr[k].top,
                                .radius = 4,
                                .ink = btn_ink
                            });
                            im_fixed iside = 16 * IM_ONE;
                            im_rect idip = {
                                mr[k].left + (mr[k].right - mr[k].left - iside) / 2,
                                mr[k].top + (mr[k].bottom - mr[k].top - iside) / 2,
                                mr[k].left + (mr[k].right - mr[k].left + iside) / 2,
                                mr[k].top + (mr[k].bottom - mr[k].top + iside) / 2
                            };
                            im_surface act_icon_surf;
                            int aox = 0, aoy = 0;
                            bool act_direct = make_clipped_direct_surface(surface, &act_icon_surf, &aox, &aoy);
                            if (!act_direct) act_icon_surf = *surface;
                            act_icon_surf.scale = IM_ONE;
                            im_rect act_px = px_rect_from_dip(idip, dpi);
                            if (act_direct) act_px = (im_rect){act_px.left - aox * IM_ONE, act_px.top - aoy * IM_ONE,
                                                               act_px.right - aox * IM_ONE, act_px.bottom - aoy * IM_ONE};
                            if ((!act_direct || (act_icon_surf.width && act_icon_surf.height)) &&
                                !im_icon_draw_grid(&act_icon_surf, alloc, micons[k - 2], IM_ICON_REGULAR, IM_ICON_GRID_20,
                                                   act_px, btn_ink, c->accent, false))
                                a->failed = true;
                            record_item(pane, (RowItem){
                                .name = "symbol",
                                .x = idip.left,
                                .y = idip.top,
                                .width = iside,
                                .height = iside,
                                .icon = micons[k - 2],
                                .ink = btn_ink
                            });
                        }
                    }
                } else {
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
                        im_surface act_icon_surf;
                        int aox = 0, aoy = 0;
                        bool act_direct = make_clipped_direct_surface(surface, &act_icon_surf, &aox, &aoy);
                        if (!act_direct) act_icon_surf = *surface;
                        act_icon_surf.scale = IM_ONE;
                        im_rect act_px = px_rect_from_dip(idip, dpi);
                        if (act_direct) act_px = (im_rect){act_px.left - aox * IM_ONE, act_px.top - aoy * IM_ONE,
                                                           act_px.right - aox * IM_ONE, act_px.bottom - aoy * IM_ONE};
                        if ((!act_direct || (act_icon_surf.width && act_icon_surf.height)) &&
                            !im_icon_draw_grid(&act_icon_surf, alloc, act_icons[k], IM_ICON_REGULAR, IM_ICON_GRID_20,
                                               act_px, c->ink, c->accent, false))
                            a->failed = true;
                    }
                }
            }
            if (pane->tab == PANE_TAB_MEMORY && i + 1 < count && !hovered && !focused && !with_actions) {
                im_rect div_dip = {inner_x, row_dip.bottom - IM_ONE, inner_x + inner_w, row_dip.bottom};
                im_fill_argb(surface, px_rect_from_dip(div_dip, dpi), (im_radii){0}, c->rule);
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
