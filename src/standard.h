#pragma once
#include "colours.h"
#include "engine.h"
#include "font.h"
#include "host.h"
#include <impossible/window.h>

#include "window.h"

enum { NO_CONTROL = -1, RESULT = 29, MODE, PAGE_ACTION, HISTORY };
typedef struct {
    Standard calc;
    Scientific sci;
    Prog prog;
    Page page;
    FirstRow row;
    int category, command;
    bool blocked[256];
    History history;
    im_host host;
    im_font thin, regular, semibold, bold, math;
    ThemeChoice theme;
    int width, height, dpi;
    int hover, down, focus;
    bool held[256], skip_text;
    uint32_t pointer, repeat_at, notice_until;
    bool light, repeated, scroll_start, failed;
    int places;
    const char *notice;
    char shown[256], expression[2 * HISTORY_EXPR_MAX];
} Calculator;

const im_font *calculator_face(const Calculator *a, int weight, uint32_t cp);
bool calculator_faces(Calculator *app);
bool calculator_init(Calculator *app, im_window *window);
void calculator_free(Calculator *app);
bool calculator_event(im_window *window, const im_event *event);
void calculator_tick(im_window *window);
void calculator_paint(im_window *window, im_canvas *canvas);
bool calculator_bounds(const Calculator *app, int control, PadRect *r);
bool calculator_enabled(const Calculator *app, int control);
bool calculator_switch(im_window *w, Page page);
bool calculator_row(Calculator *app, Page page, int width, FirstRow *row);
void calculator_cancel(Calculator *app);
void calculator_present_value(Calculator *app);
bool page_input(Calculator *app, const im_event *event);
PadRect row_bounds(const RowItem *item, int dpi);
