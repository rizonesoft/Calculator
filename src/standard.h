#pragma once
#include "colours.h"
#include "engine.h"
#include "ui/text.h"
#include "ui/glyphs.h"
#include "ui/menu_flyout.h"

#include "controls/title_bar.h"
#include "host.h"
#include <impossible/window.h>
#include <impossible/clipboard.h>
#include <impossible/fonts.h>

#include "surface.h"
#include "side_pane.h"
#include "window.h"

typedef struct {
    im_menu_item copy;
    im_menu_context context;
    im_menu_flyout menu;
    im_popup_manager manager;
} ResultMenu;

typedef enum { INFO, COPIED, COPY_FAILED } NoticeKind;

typedef struct {
    bool valid;
    char text[SCI_MAX_EXPRESSION + 1];
    size_t length, caret;
    Angle angle;
    Num ans, prev_ans;
    bool has_prev_ans;
    Angle prev_angle;
    int error;
    bool finished;
    char display[NUM_TEXT_MAX];
} SciUndo;

enum { EXPR_ROW = -2, NO_CONTROL = -1, RESULT = 47, MODE, PAGE_ACTION, HISTORY };
typedef struct {
    Standard calc;
    ResultMenu *result_menu;
    im_number_format format;
    im_win_font_fallback_store regional_fonts;
    Scientific sci;
    SciUndo sci_undo;
    Prog prog;
    Page page;
    FirstRow row;
    im_title_bar caption;
    im_rect logo;
    Colors frame_colors;
    bool caption_ready, caption_retry;
    int caption_height;
    bool (*set_caption)(im_window *, int, im_caption_test);
    RowItem body[RESULT + 3]; /* expression, result, keys and Backspace symbol */
    int body_count, readouts;
    unsigned revision; /* counts each new number or expression */
    Background background;
    im_glyph_cache glyphs;
    bool glyphs_ready;
    im_fixed scroll, overflow, expression_overflow;
    bool show_leading;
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
    uint64_t list_gen;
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
    im_clipboard_error (*clipboard_error)(void);
    /* At most one UTF-8 group separator (15 bytes) per digit (7 bytes). */
    char shown[22 * (NUM_TEXT_MAX + STD_ENTRY_DIGITS + 1)], expression[22 * (HISTORY_EXPR_MAX + 2)];
} Calculator;

/* Two pages show the Standard calculation, each with its own keypad. */
static inline bool standard_page(const Calculator *a) { return a->page == STANDARD_PAGE || a->page == SMALL_PAGE; }
static inline bool expr_page(const Calculator *a) { return standard_page(a) || a->page == SCIENTIFIC_PAGE; }
static inline PadMode standard_pad(const Calculator *a) { return a->page == SMALL_PAGE ? PAD_SMALL : PAD_STD; }
static inline PadMode active_pad(const Calculator *a) {
    return a->page == SMALL_PAGE ? PAD_SMALL : a->page == SCIENTIFIC_PAGE ? PAD_SCI : PAD_STD;
}
static inline int calculator_last_key(const Calculator *a) { return pad_count(active_pad(a)) - 1; }
/* Where the line of the expression begins. */
static inline int standard_top(const Calculator *a) { return a->page == SMALL_PAGE ? 32 : 72 + a->row.extra; }
static inline bool grid_key(const Calculator *a, int control) { return a->page == SMALL_PAGE || control >= 5; }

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
bool scientific_save_undo(Calculator *a);
bool scientific_restore_undo(im_window *window);
void scientific_free_undo(Calculator *a);
void scientific_paint_expression(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc,
                                 int dpi, PadRect r, bool contrast);
void scientific_paint_error_expr(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc,
                                 int dpi, PadRect r, bool contrast);

im_text_style calculator_style(const Calculator *a, int weight, bool readout);
void calculator_system_numbers(Calculator *app);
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
void calculator_clipboard(im_window *window, bool paste);
void calculator_copy_value(im_window *window, const Num *value);
bool result_menu_input(im_window *w, const im_event *e, bool over_result);
void result_menu_cancel(Calculator *a);
