#pragma once
#include "colours.h"
#include "controls/scroll_bar.h"
#include "controls/scroll_view.h"
#include "host.h"
#include "window.h"

typedef enum {
    PANE_TAB_HISTORY = 0,
    PANE_TAB_MEMORY = 1
} PaneTab;

typedef enum {
    PANE_PART_NONE = 0,
    PANE_PART_TAB_HISTORY,
    PANE_PART_TAB_MEMORY,
    PANE_PART_CLEAR_ALL,
    PANE_PART_ENTRY,
    PANE_PART_ACTION_ADD,
    PANE_PART_ACTION_SUB,
    PANE_PART_ACTION_COPY,
    PANE_PART_ACTION_REMOVE
} PanePart;

enum { PANE_LAYOUT_MAX = 64 };

typedef struct {
    bool active, is_clear, is_replace;
    PaneTab tab;
    uint32_t index, count, post_count;
    uint64_t target_id, expected_entry_gen;
    HistoryEntry *hist_items;
    Num *mem_vals;
    uint8_t *mem_places;
    PanePart focus_part;
    int focus_index;
    int64_t scroll_y;
} PaneUndo;

typedef struct {
    bool open, requested_open, docked;
    PaneTab tab;
    im_scroll_view scroll;
    im_scroll_bar vbar;
    int64_t tab_scroll[2];
    PaneUndo undo;

    /* Automatic placement tracking when opening a narrow window. */
    bool auto_grown;
    int auto_added_dip;
    int expected_width_dip;
    int saved_left_px;
    int saved_width_px;
    int saved_dpi;
    bool shifted_left;
    int grown_left_px;
    int grown_top_px;
    bool want_dock_growth;
    bool force_overlay;
    bool defer_open;
    bool saved_auto_valid;
    int saved_auto_added_dip;
    int saved_expected_width_dip;
    int saved_origin_left_px;
    int saved_origin_width_px;
    int saved_origin_dpi;
    bool saved_shifted_left;
    int saved_grown_left_px;
    int saved_grown_top_px;

    /* Pointer, touch, keyboard and mutation-generation state. */
    PanePart hover_part, down_part, focus_part;
    int hover_index, down_index, focus_index;
    uint64_t focus_entry_id;
    bool last_action_was_memory;
    int actions_index;
    bool actions_pinned_touch;
    bool touch_long_fired;
    bool scroll_touch_active;
    bool scroll_animating;
    im_fixed touch_origin_y_dip;
    int32_t wheel_rem;
    uint32_t down_pointer;
    uint32_t touch_hold_until;
    bool touch_holding;
    int touch_start_x, touch_start_y;
    uint64_t down_gen;
    bool has_focus;
    int saved_focus;
    bool saved_has_focus;
    PanePart saved_focus_part;
    int saved_focus_index;

    /* Cached pane outer rect and tab/list geometry in DIPs (updated on layout/paint). */
    im_rect bounds;
    im_rect tab_rect[2];
    im_rect clear_rect;
    im_rect list_rect;
    im_fixed tab_h;
    int64_t content_h;
    int scroll_div;
    uint32_t list_count;

    /* Cached tab widths (invalidated on tab/scale/dpi change). */
    im_fixed cached_tab_w[2];
    int cached_tab_active;
    int cached_tab_dpi;
    uint32_t cached_tab_scale;

    /* Per-entry cached heights and Fenwick tree (BIT) deltas for O(log N) updates and lookups. */
    uint16_t cached_h[1000];
    im_fixed cache_base_h;
    int32_t row_delta[1000];
    int64_t bit_delta[1001];
    uint64_t cache_gen;
    int cache_tab;
    int cache_width_dip;
    int cache_dpi;
    uint32_t cache_scale;
    int cache_actions_index;
    bool cache_valid;
    uint32_t measure_count;
    uint32_t prefix_rebuilds;
    uint32_t height_ops;

    /* Snapshot of live rendered pane items for capture layout.json emission. */
    RowItem layout_items[PANE_LAYOUT_MAX];
    char layout_text[PANE_LAYOUT_MAX][96];
    int layout_count;
} SidePane;

void side_pane_init(SidePane *pane, const im_host *host);
void side_pane_free(SidePane *pane);

/* Toggle visibility on the current page (History-capable pages only). */
bool side_pane_toggle(im_window *window);

/* Cancel any held press, touch long-press, or pending action. */
void side_pane_cancel_pending(im_window *window);

/* Called whenever history or memory is mutated (insert, M+/M-, remove, clear, disabled change). */
void side_pane_on_list_mutation(im_window *window);

/* Called on resize, DPI, display, move, focus, theme, or number-format changes. */
void side_pane_on_env_change(im_window *window, const im_event *e);

/* Sync docked vs narrow overlay placement with current window width and effective minimum width. */
void side_pane_sync_layout(im_window *window);

/* Hide pane cleanly on switch to a non-History page, or restore on return if requested_open. */
void side_pane_on_page_switch(im_window *window, Page from, Page to);
void side_pane_finish_restore(im_window *window);
void side_pane_rollback_page_switch(im_window *window, Page prev, bool prev_open, bool prev_requested,
                                    bool prev_docked, bool prev_auto_grown, int prev_width_dip);

/* Event, timer, keyboard traversal and painting entry points. */
bool side_pane_contains(const SidePane *pane, int dpi, int x, int y);
bool side_pane_event(im_window *window, const im_event *e);
bool side_pane_traverse(im_window *window, bool back);
bool side_pane_escape(im_window *window);
bool side_pane_undo(im_window *window);
bool side_pane_next_deadline_ms(im_window *window, uint32_t now_ms, uint32_t *out_delay_ms);
bool side_pane_tick(im_window *window, uint32_t now_ms);
void side_pane_paint(im_window *window, im_surface *surface, const Colors *colors, im_allocator alloc,
                     int dpi, bool transparency);
