#pragma once
#include "colours.h"
#include "engine.h"
#include "store.h"
#include "ui/text.h"
#include "ui/glyphs.h"
#include "ui/menu_flyout.h"

#include "controls/title_bar.h"
#include "controls/tooltip.h"
#include "host.h"
#include <impossible/window.h>
#include <impossible/clipboard.h>
#include <impossible/fonts.h>
#include <impossible/thread.h>

#include "surface.h"
#include "side_pane.h"
#include "window.h"

typedef struct {
    im_menu_item items[4];
    size_t item_count;
    int restore_focus;
    char undo_label[64], redo_label[64];
    char help[4][96];
    im_menu_context context;
    im_menu_flyout menu;
    im_popup_manager manager;
    im_peer_tree peer_tree;
    im_peer_id peer_root;
    bool peer_tree_ready;
} ResultMenu;

typedef struct {
    im_tooltip_service service;
    im_tooltip tip;
    int target;
    uint32_t touch_hold_until;
    uint32_t touch_pointer;
    int touch_start_x, touch_start_y;
    bool touch_holding, suppress_activate;
    char text[128];
} SciTooltip;

typedef enum { INFO, COPIED, COPY_FAILED, COPY_LOST } NoticeKind;

static inline bool notice_is_copy_error(NoticeKind kind) {
    return kind == COPY_FAILED || kind == COPY_LOST;
}

enum { CLIP_RETRY_INTERVAL_MS = 25, CLIP_PENDING_DELAY_MS = 250, CLIP_RETRY_BUDGET_MS = 1500 };

typedef struct ClipWorker ClipWorker;
typedef struct ClipJob ClipJob;

typedef struct {
    Page page;
    unsigned revision;
    size_t sci_caret, sci_length;
    Angle sci_angle;
    bool sci_finished;
    int prog_base, prog_bits;
    bool prog_signed, prog_bits_view;
    uint64_t prog_value, list_gen;
} ClipPasteSnap;

typedef struct {
    bool active, paste, use_worker;
    uint32_t gen;
    uint32_t start_ms;
    uint32_t next_try_ms, deadline_ms;
    uint32_t start_seq;
    bool indicator_shown, indicator_announced;
    char *copy_text;
    size_t copy_len;
    ClipPasteSnap paste_snap;
    ClipJob *job;
} ClipRetry;

#define SCI_UNDO_CAP 32

typedef enum {
    SCI_UNDO_EXPR = 0,
    SCI_UNDO_MEMORY = 1
} SciUndoKind;

typedef struct {
    bool valid;
    SciUndoKind kind;
    char action[24];
    bool mem_created;
    uint64_t mem_target_id, mem_expected_entry_gen, mem_expected_list_gen;
    Num mem_val;
    uint8_t mem_places;
    char text[SCI_MAX_EXPRESSION + 1];
    size_t length, caret, error_pos;
    Angle angle;
    Num ans, prev_ans;
    bool has_prev_ans, has_error_pos;
    SciDiagDetail error_diag;
    Angle prev_angle;
    int error;
    bool finished;
    char display[NUM_TEXT_MAX];
} SciUndo;

typedef struct {
    SciUndo undo[SCI_UNDO_CAP];
    SciUndo redo[SCI_UNDO_CAP];
    uint8_t undo_head, undo_count;
    uint8_t redo_head, redo_count;
} SciUndoStack;

typedef enum {
    PROG_EXPR_NONE,
    PROG_EXPR_PENDING,
    PROG_EXPR_BINARY,
    PROG_EXPR_NOT
} ProgExprKind;

typedef struct {
    bool valid;
    uint64_t seq;
    Prog prog;
    ProgExprKind expr_kind;
    ProgOp expr_op;
    uint64_t expr_left, expr_right;
    bool expr_has_right;
} ProgUndo;

typedef enum {
    PROG_MENU_NONE,
    PROG_MENU_WORD,
    PROG_MENU_SHIFT_RIGHT,
    PROG_MENU_ROL,
    PROG_MENU_ROR,
    PROG_MENU_BASE_COPY
} ProgMenuKind;

typedef struct {
    im_popup_manager manager;
    im_menu_flyout menu;
    im_menu_context context;
    im_menu_item items[4];
    size_t item_count;
    ProgMenuKind kind;
    int anchor_control;
    int copy_base;
    bool ready;
} ProgMenu;

typedef struct {
    bool bits_view;
    bool shift_arithmetic;
    bool rotate_carry;
    int extra_prog;
    int row_h;
    int strip_h;
    int bits_top;
    uint32_t strip_cache_scale;
    int strip_cache_dpi;
    int strip_cache_bits;
    bool strip_cache_signed;
    im_fixed strip_signed_w;
    im_fixed strip_word_w;
    im_fixed strip_carry_w;
    ProgExprKind expr_kind;
    ProgOp expr_op;
    uint64_t expr_left, expr_right;
    bool expr_has_right;
    char expr[256];
    ProgUndo undo;
    ProgMenu *menu;
} ProgUi;

enum {
    EXPR_ROW = -2,
    NO_CONTROL = -1,
    RESULT = 47,
    MODE,
    PAGE_ACTION,
    SCI_UNDO,
    SCI_REDO,
    HISTORY,
    PROG_BASE_HEX,
    PROG_BASE_DEC,
    PROG_BASE_OCT,
    PROG_BASE_BIN,
    PROG_VIEW_KEYS,
    PROG_VIEW_BITS,
    PROG_SIGNED,
    PROG_WORD_SIZE,
    PROG_BIT_BASE,
    PROG_CONTROL_END = PROG_BIT_BASE + 64
};
typedef struct {
    Standard calc;
    ResultMenu *result_menu;
    im_number_format format;
    im_win_font_fallback_store regional_fonts;
    Scientific sci;
    SciUndoStack *sci_undo;
    Prog prog;
    ProgUi prog_ui;
    bool grouping;
    Page page;
    FirstRow row;
    im_title_bar caption;
    im_rect logo;
    Colors frame_colors;
    bool caption_ready, caption_retry;
    int caption_height;
    bool (*set_caption)(im_window *, int, im_caption_test);
    RowItem body[128]; /* expression, result, keys, base rows, strip, or 64-bit grid */
    int body_count, readouts;
    unsigned revision; /* counts each new number or expression */
    Background background;
    im_glyph_cache glyphs;
    bool glyphs_ready;
    im_fixed scroll, overflow, expression_overflow;
    bool show_leading;
    bool live_preview, preview_show_leading, preview_dragging;
    int preview_drag_start_x;
    im_fixed preview_scroll, preview_overflow, preview_drag_start_scroll;
    bool hint_dragging;
    int hint_drag_start_x;
    im_fixed hint_drag_start_scroll;
    uint32_t sci_preview_evals;
    im_allocator key_alloc;
    bool key_failed, unfinished;
    bool (*schedule)(im_window *, uint32_t);
    bool (*invalidate)(im_window *, int, int, int, int);
    bool (*set_minimum)(im_window *, int, int);
    bool (*set_client)(im_window *, int, int);
    bool (*get_placement)(const im_window *, im_window_placement *);
    bool (*set_placement)(im_window *, const im_window_placement *);
    im_window_state_kind (*get_state)(const im_window *);
    bool (*get_monitor)(unsigned, im_monitor *);
    SidePane pane;
    SciTooltip sci_tip;
    uint64_t undo_seq;
    uint64_t list_gen;
    uint64_t mem_gen_seen;
    bool (*set_maximum)(im_window *, int, int);
    bool (*set_topmost)(im_window *, bool);
    bool (*set_place)(im_window *, const im_window_placement *);
    im_window_placement place[2]; /* of the full window and the small one */
    bool placed[2];
    int category, command;
    bool blocked[256];
    History history;
    im_host host;
    im_font thin, regular, label_regular, semibold, bold;
    im_font_fallback fallback;
    ThemeChoice theme;
    int width, height, dpi;
    int hover, down, focus;
    bool held[256], skip_text;
    uint32_t pointer, repeat_at, notice_until;
    bool light, repeated, failed;
    int places;
    const char *notice;
    NoticeKind notice_kind;
    uint32_t notice_gen;
    char notice_buf[128];
    im_clipboard_error (*clipboard_error)(void);
    uint32_t (*clipboard_sequence)(void);
    im_host_result (*default_clip_set)(IM_CONTEXT void *, const char *, size_t);
    im_host_result (*default_clip_get)(IM_CONTEXT void *, char *, size_t, size_t *);
    im_status (*clip_start_thread)(im_thread **, void (*)(IM_CONTEXT void *), IM_CONTEXT void *);
    im_status (*clip_detach_thread)(im_thread **);
    im_status (*clip_cond_wait_ms)(im_cond *, im_mutex *, uint32_t);
    bool (*clip_try_set)(im_window *, const char *, size_t, uint32_t, const volatile int32_t *, bool *);
    bool (*clip_try_get)(im_window *, uint32_t, size_t, char *, size_t, size_t *, const volatile int32_t *);
    ClipRetry clip;
    const char *clip_notice_keep;
    bool clip_loss_unpainted;
    ClipJob *cancelled_copy;
    ClipWorker *clip_worker;
    im_window *window;
    bool switching_small;
    /* At most one UTF-8 group separator (15 bytes) per digit (7 bytes). */
    char shown[22 * (NUM_TEXT_MAX + STD_ENTRY_DIGITS + 1)], expression[22 * (HISTORY_EXPR_MAX + 2)];
} Calculator;

/* Two pages show the Standard calculation, each with its own keypad. */
static inline bool standard_page(const Calculator *a) { return a->page == STANDARD_PAGE || a->page == SMALL_PAGE; }
static inline bool expr_page(const Calculator *a) { return standard_page(a) || a->page == SCIENTIFIC_PAGE; }
static inline PadMode standard_pad(const Calculator *a) { return a->page == SMALL_PAGE ? PAD_SMALL : PAD_STD; }
static inline PadMode active_pad(const Calculator *a) {
    return a->page == SMALL_PAGE ? PAD_SMALL
         : a->page == SCIENTIFIC_PAGE ? PAD_SCI
         : a->page == PROGRAMMER_PAGE ? PAD_PROG
         : PAD_STD;
}
static inline int calculator_last_key(const Calculator *a) {
    if (a->page == PROGRAMMER_PAGE && a->prog_ui.bits_view) return PROG_BIT_BASE;
    return pad_count(active_pad(a)) - 1;
}
/* Where the line of the expression begins. */
static inline int standard_top(const Calculator *a) { return a->page == SMALL_PAGE ? 32 : 72 + a->row.extra; }
static inline bool grid_key(const Calculator *a, int control) {
    if (a->page == PROGRAMMER_PAGE) return control >= 0 && control < 36;
    return a->page == SMALL_PAGE || control >= 5;
}

void programmer_init(Calculator *a);
void programmer_free(Calculator *a);
void programmer_present(Calculator *a);
void programmer_set_grouping(Calculator *a, bool grouping);
size_t programmer_format_value(const Calculator *a, const Prog *p, int base, bool grouped, char *out, size_t cap);
size_t programmer_format_copy(const im_number_format *f, const Prog *p, int base, char *out, size_t cap);
void programmer_format_history_expr(const Calculator *a, const HistoryEntry *entry, char *out, size_t cap);
int programmer_parse_paste(const im_number_format *f, int base, int bits, bool is_signed, const char *text, size_t len,
                           uint64_t *out);
int programmer_num_to_word(const Num *v, int bits, bool is_signed, uint64_t *out);
bool programmer_bounds(const Calculator *a, int control, PadRect *r);
bool programmer_enabled(const Calculator *a, int control);
bool programmer_repeats(const Calculator *a, int control);
int programmer_hit(const Calculator *a, int x, int y);
void programmer_press(im_window *window, int control);
void programmer_activate(im_window *window, int control);
bool programmer_key(im_window *window, const im_event *e);
bool programmer_text(im_window *window, uint32_t cp, uint32_t mods);
bool programmer_nav_key(im_window *window, const im_event *e);
bool programmer_move_key(Calculator *a, int arrow);
bool programmer_traverse(Calculator *a, bool back);
bool programmer_menu_input(im_window *w, const im_event *e, int target);
bool programmer_menu_tick(im_window *w, uint32_t now_ms);
void programmer_menu_cancel(Calculator *a);
bool programmer_menu_open(im_window *w, ProgMenuKind kind, int anchor_control, int copy_base, bool keyboard);
bool programmer_menu_box(const Calculator *a, im_rect *out);
uint8_t programmer_menu_state(const Calculator *a);
bool programmer_menu_next_deadline_ms(const Calculator *a, uint32_t now_ms, uint32_t *out_delay_ms);
bool programmer_undo(im_window *window);
void programmer_on_recall(Calculator *a);
void programmer_to_store(const Calculator *a, Store *s);
void programmer_from_store(Calculator *a, const Store *s);
void programmer_paint(im_window *window, im_surface *surface, const Colors *c, im_allocator alloc, int dpi);
int programmer_extra_height(const Calculator *a);
int programmer_extra_height_for(const Calculator *a, int main_w, uint32_t ts);
void programmer_memory_key(im_window *window, MemoryKey key);
void programmer_rebuild_expr(Calculator *a);
bool programmer_copy_base_row(im_window *window, int base);

void scientific_key_info(const PadKey *k, bool *is_number, bool *is_op, bool *is_equals, bool *is_backspace,
                         const char **name_out);
bool scientific_enabled(const Calculator *a, int control);
bool scientific_repeats(const Calculator *a, int control);
void scientific_fit_scroll(Calculator *a);
void scientific_present(Calculator *a);
void scientific_press(im_window *window, int control);
bool scientific_text(im_window *window, uint32_t cp, uint32_t mods);
bool scientific_nav_key(im_window *window, const im_event *e);
bool scientific_key(im_window *window, const im_event *e);
bool scientific_click_result(im_window *window, int x_px);
bool scientific_click_expr_row(im_window *window, int x_px);
void scientific_format_expr(const im_number_format *fmt, const char *eng, size_t eng_len, char *disp, size_t disp_cap,
                            size_t *eng_to_disp);
bool scientific_capture_undo(Calculator *a, SciUndo *out, const char *action);
bool scientific_capture_memory_undo(Calculator *a, uint64_t target_id, const Num *prev_val, uint8_t prev_places,
                                    const char *action, SciUndo *out);
void scientific_commit_memory_undo(Calculator *a, SciUndo *snap, uint64_t new_entry_gen);
void scientific_prune_stale_memory(Calculator *a);
void scientific_commit_undo(Calculator *a, SciUndo *snap);
bool scientific_commit_if_changed(Calculator *a, SciUndo *snap);
void scientific_free_snapshot(Calculator *a, SciUndo *snap);
void scientific_restore_snapshot_direct(Calculator *a, SciUndo *snap);
bool scientific_restore_undo(im_window *window);
bool scientific_restore_redo(im_window *window);
bool scientific_can_undo(const Calculator *a);
bool scientific_can_redo(const Calculator *a);
bool scientific_undo_enabled(const Calculator *a);
bool scientific_redo_enabled(const Calculator *a);
const char *scientific_undo_action(const Calculator *a);
const char *scientific_redo_action(const Calculator *a);
void scientific_command_tooltip(const Calculator *a, bool is_redo, char *out, size_t cap);
void scientific_command_menu_label(const Calculator *a, bool is_redo, char *out, size_t cap);
void scientific_tooltip_init(Calculator *a);
void scientific_tooltip_free(Calculator *a);
void scientific_tooltip_dismiss(Calculator *a);
void scientific_tooltip_refresh(Calculator *a);
bool scientific_tooltip_next_deadline_ms(const Calculator *a, uint32_t now_ms, uint32_t *out_delay_ms);
bool scientific_tooltip_tick(im_window *w, uint32_t now_ms);
void scientific_tooltip_on_event(im_window *w, const im_event *e, int hit_target);
void calculator_reconcile_sci_focus(Calculator *a);
void result_menu_refresh(im_window *w);
void result_menu_sync_peers(ResultMenu *m);
const SciUndo *scientific_undo_top(const Calculator *a);
const SciUndo *scientific_redo_top(const Calculator *a);
size_t scientific_undo_count(const Calculator *a);
size_t scientific_redo_count(const Calculator *a);
void scientific_free_undo(Calculator *a);
void scientific_paint_expression(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc,
                                 int dpi, PadRect r, bool contrast);
void scientific_paint_error_expr(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc,
                                 int dpi, PadRect r, bool contrast);
void scientific_to_store(const Calculator *a, Store *s);
void scientific_from_store(Calculator *a, const Store *s);
bool scientific_preview_nav_key(Calculator *a, const im_event *e);
bool scientific_preview_click(Calculator *a, int x_px);

im_text_style calculator_style(const Calculator *a, int weight, bool readout);
void calculator_system_numbers(Calculator *app);
void calculator_set_live_preview(im_window *window, bool enabled);
void calculator_set_grouping(im_window *window, bool grouping);
im_number_format calculator_effective_format(const Calculator *a);
void calculator_number_fonts(Calculator *app);
bool calculator_faces(Calculator *app);
bool calculator_init(Calculator *app, im_window *window);
void calculator_free(Calculator *app);
bool calculator_event(im_window *window, const im_event *event);
void calculator_tick(im_window *window);
void calculator_paint(im_window *window, im_canvas *canvas);
bool calculator_bounds(const Calculator *app, int control, PadRect *r);
bool calculator_target(const Calculator *app, int control, PadRect *r);
bool calculator_enabled(const Calculator *app, int control);
bool calculator_switch(im_window *w, Page page);
void small_row(FirstRow *row);
bool calculator_small(im_window *w, bool small);
bool calculator_leave_small(im_window *w, Page page);
bool calculator_row(Calculator *app, Page page, int width, uint32_t scale, FirstRow *row);
void calculator_cancel(Calculator *app);
void calculator_present_value(Calculator *app);
void calculator_format_text(const im_number_format *f, const char *raw, char *out, size_t cap);
void calculator_format_value(const im_number_format *f, const Num *value, int places, char *out, size_t cap);
int calculator_main_width_px(const Calculator *app);
int calculator_main_width_dip(const Calculator *app);
void calculator_bump_list(Calculator *app);
bool page_input(Calculator *app, const im_event *event);
Area calculator_extent(const Calculator *app, int control);
PadRect row_bounds(const RowItem *item, int dpi);
bool calculator_caption(im_window *window, im_surface *surface, bool accent);
im_caption_hit calculator_caption_hit(const im_window *window, int x, int y, unsigned dpi);
void calculator_notify(im_window *window, const char *text);
void calculator_message(im_window *window, NoticeKind kind, const char *text);
bool calculator_loss_notice_active(const Calculator *app, uint32_t now);
void calculator_clear_notice(Calculator *app);
void calculator_clipboard(im_window *window, bool paste);
void calculator_copy_text(im_window *window, const char *text);
void calculator_copy_value(im_window *window, const Num *value);
void calculator_schedule_next(im_window *w);
bool clipboard_pending(const Calculator *a);
const char *clipboard_pending_indicator(const Calculator *a);
bool clipboard_next_deadline_ms(const Calculator *a, uint32_t now_ms, uint32_t *out_delay_ms);
bool clipboard_tick(im_window *window, uint32_t now_ms);
void clipboard_cancel(Calculator *a);
void clipboard_cancel_with_feedback(im_window *window);
void clipboard_cancel_paste(Calculator *a);
void clipboard_check_paste_context(Calculator *a);
void clipboard_on_schedule_failed(im_window *window);
void clipboard_free(Calculator *a);
int calculator_clip_workers_live(void);
bool side_pane_memory_arith_disabled(const Calculator *a);
bool result_menu_input(im_window *w, const im_event *e, bool over_result);
void result_menu_cancel(Calculator *a);
