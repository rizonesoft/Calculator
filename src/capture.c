#include "parts/png/png.h"
#include "standard.h"
#include <impossible/file.h>
#include <impossible/text.h>
#ifdef CALCULATOR_FILE_FAULTS
#include <impossible/file_test.h>
static bool fail_icon, icon_failed;
#endif

static void number(im_text *out, unsigned n) { im_add_number(out, n, 1); }

static void coordinate(im_text *out, im_fixed n) {
    unsigned hundredths = (unsigned)(((int64_t)n * 100 + IM_ONE / 2) / IM_ONE);
    number(out, hundredths / 100);
    im_add(out, ".");
    im_add_number(out, hundredths % 100, 2);
}

static void ink(im_text *out, uint32_t color) {
    unsigned alpha = color >> 24;
    im_add(out, alpha == 255 ? "rgb(" : "rgba(");
    for (int shift = 16; shift >= 0; shift -= 8) {
        if (shift != 16) im_add(out, ", ");
        number(out, (color >> shift) & 255);
    }
    if (alpha != 255) {
        im_add(out, ", 0.");
        /* CSS serializes opacity at the shortest precision that round-trips to the same byte. */
        unsigned percent = (alpha * 100 + 127) / 255;
        if ((percent * 255 + 50) / 100 == alpha)
            im_add_number(out, percent % 10 ? percent : percent / 10, percent % 10 ? 2 : 1);
        else
            im_add_number(out, (alpha * 1000 + 127) / 255, 3);
    }
    im_add(out, ")");
}

static const char *state_name(const Calculator *a) {
    if (a->result_menu && a->result_menu->menu.depth) {
        if (a->page == SCIENTIFIC_PAGE) return "scientific-result-menu";
        return "result-menu";
    }
    if (a->page == SCIENTIFIC_PAGE && a->sci_tip.tip.is_open) return "scientific-undo-tooltip";
    if (a->prog_ui.menu && a->prog_ui.menu->menu.depth) {
        if (a->prog_ui.menu->kind == PROG_MENU_WORD) return "programmer-word-menu";
        if (a->prog_ui.menu->kind == PROG_MENU_ROL) return "programmer-rol-menu";
        if (a->prog_ui.menu->kind == PROG_MENU_ROR) return "programmer-ror-menu";
        return "programmer-shift-menu";
    }
    if (a->pane.open && !a->pane.docked) return "narrow-history";
    if (a->pane.open && a->pane.tab == PANE_TAB_MEMORY && a->pane.actions_index >= 0) return "memory-actions";
    if (a->pane.open && a->pane.tab == PANE_TAB_MEMORY) return "memory-pane";
    if (a->pane.open) return "history-pane";
    if (a->notice && a->notice_kind == COPIED) return "copied";
    if (a->notice && notice_is_copy_error(a->notice_kind)) return "copy-failed";
    if (!a->notice && clipboard_pending_indicator(a))
        return a->clip.paste ? "clipboard-pending-paste" : "clipboard-pending";
    if (a->page == SCIENTIFIC_PAGE && !a->sci.finished && a->sci.error) return "scientific-error";
    if (a->page == SCIENTIFIC_PAGE && !a->sci.finished && scientific_can_redo(a) && a->sci.angle == ANGLE_DEG &&
        a->live_preview && a->expression[0])
        return "scientific-undo";
    if (a->page == SCIENTIFIC_PAGE && !a->sci.finished && a->sci.angle == ANGLE_DEG && a->live_preview &&
        a->expression[0])
        return "scientific-preview";
    if (a->page == SCIENTIFIC_PAGE && !a->sci.finished) return "scientific-edit";
    if (a->page == PROGRAMMER_PAGE && (a->prog_ui.shift_arithmetic || a->prog_ui.rotate_carry) && !a->prog_ui.bits_view)
        return "programmer-shift";
    if (a->page == PROGRAMMER_PAGE && a->prog.carry && !a->prog_ui.bits_view) return "programmer-carry";
    if (a->page == PROGRAMMER_PAGE && a->prog_ui.bits_view) return "programmer-bits";
    return a->caption.options.inactive ? "inactive-window" : pages[a->page].state;
}

/* The labels in the row are fixed app strings, never user input. */
static void layout(im_text *out, const Calculator *a) {
    im_add(out, "{\"");
    im_add(out, state_name(a));
    im_add(out, "\":{\"size\":[");
    number(out, a->width);
    im_add(out, ",");
    number(out, a->height);
    im_add(out, "],\"items\":[");
    const im_title_bar_options *o = &a->caption.options;
    im_rect r = a->caption.layout.parts[IM_TITLE_TEXT];
    RowItem win = {.name = "win", .width = a->width * IM_ONE, .height = a->height * IM_ONE,
                   .ink = a->frame_colors.ink};
    RowItem title = {.name = o->title, .text = o->title, .x = r.left, .y = r.top,
                     .width = r.right - r.left, .height = r.bottom - r.top,
                     .size = o->caption.font_size / IM_ONE, .weight = im_type_ramp(IM_TYPE_CAPTION)->font_weight,
                     .ink = im_brush_over(&o->palette, o->inactive ? IM_BRUSH_TitleBarDeactivatedForegroundBrush
                                                                 : IM_BRUSH_TitleBarForegroundBrush, 0, 0, IM_ONE)};
    if (o->inactive) win.fill = im_brush_over(&o->palette, IM_BRUSH_SolidBackgroundFillColorBase, 0, 0, IM_ONE);
    int pane_count = a->pane.open ? a->pane.layout_count : 0;
    int body_count = (expr_page(a) || a->page == PROGRAMMER_PAGE) ? a->body_count : 0;
    int body_end = a->row.count + body_count;
    int count = body_end + pane_count;
    int start = o->title ? -2 : -1;
    for (int i = start; i < count; i++) {
        const RowItem *item = i == start ? &win : i < 0 ? &title :
                              i < a->row.count ? &a->row.items[i] :
                              i < body_end ? &a->body[i - a->row.count] :
                              &a->pane.layout_items[i - body_end];
        if (i != start) im_add(out, ",");
        im_add(out, "{\"name\":\"");
        im_add(out, item->name);
        im_add(out, "\",\"box\":[");
        coordinate(out, item->x);
        im_add(out, ",");
        coordinate(out, item->y);
        im_add(out, ",");
        coordinate(out, item->width);
        im_add(out, ",");
        coordinate(out, item->height);
        im_add(out, "],\"radius\":");
        number(out, item->radius);
        if (item->text) {
            im_add(out, ",\"text\":\"");
            im_add(out, item->text);
            im_add(out, "\",\"type\":[");
            number(out, item->size);
            im_add(out, ",");
            number(out, item->weight);
            im_add(out, "]");
        }
        im_add(out, ",\"ink\":\"");
        ink(out, item->ink);
        im_add(out, "\",\"fill\":\"");
        if (item == &win && !win.fill) {
            const im_gradient_stop *stops = a->frame_colors.background;
            im_add(out, "linear-gradient(160deg, ");
            ink(out, stops[0].argb);
            im_add(out, ", ");
            ink(out, stops[1].argb);
            im_add(out, " ");
            number(out, (stops[1].offset * 100 + IM_ONE / 2) / IM_ONE);
            im_add(out, "%, ");
            ink(out, stops[2].argb);
            im_add(out, ")");
        } else if (item->gradient_end) {
            im_add(out, "linear-gradient(");
            ink(out, item->fill);
            im_add(out, ", ");
            ink(out, item->gradient_end);
            im_add(out, ")");
        } else if (item->fill)
            ink(out, item->fill);
        im_add(out, "\"}");
    }
    im_add(out, "]");
    if (a->result_menu && a->result_menu->menu.depth) {
        const im_menu_level *level = a->result_menu->menu.levels[0];
        im_add(out, ",\"menu\":{\"label\":\"");
        im_add(out, level->menu.items[0].label);
        im_add(out, "\",\"hint\":\"");
        im_add(out, level->menu.items[0].hint);
        im_add(out, "\",\"count\":");
        number(out, (unsigned)level->menu.count);
        im_add(out, ",\"items\":[");
        for (size_t i = 0; i < level->menu.count; i++) {
            if (i) im_add(out, ",");
            const im_menu_item *mi = &level->menu.items[i];
            if (mi->kind == IM_MENU_SEPARATOR) {
                im_add(out, "{\"kind\":\"separator\"}");
            } else {
                im_add(out, "{\"kind\":\"command\",\"label\":\"");
                im_add(out, mi->label ? mi->label : "");
                im_add(out, "\",\"hint\":\"");
                im_add(out, mi->hint ? mi->hint : "");
                im_add(out, "\",\"disabled\":");
                im_add(out, mi->disabled ? "true}" : "false}");
            }
        }
        im_add(out, "],\"left\":");
        coordinate(out, level->bounds.left);
        im_add(out, ",\"top\":");
        coordinate(out, level->bounds.top);
        im_add(out, ",\"right\":");
        coordinate(out, level->bounds.right);
        im_add(out, ",\"bottom\":");
        coordinate(out, level->bounds.bottom);
        im_add(out, ",\"focused\":");
        im_add(out, level->menu.keyboard && !level->menu.focus && level->painted ? "true}" : "false}");
    }
    if (a->page == SCIENTIFIC_PAGE && a->sci_tip.tip.is_open) {
        im_add(out, ",\"tooltip\":{\"text\":\"");
        im_add(out, a->sci_tip.text);
        im_add(out, "\",\"left\":");
        coordinate(out, a->sci_tip.tip.placed_rect.left);
        im_add(out, ",\"top\":");
        coordinate(out, a->sci_tip.tip.placed_rect.top);
        im_add(out, ",\"right\":");
        coordinate(out, a->sci_tip.tip.placed_rect.right);
        im_add(out, ",\"bottom\":");
        coordinate(out, a->sci_tip.tip.placed_rect.bottom);
        im_add(out, "}");
    }
    im_add(out, "}}");
}

static im_host_result fixed_style(void *ctx, im_appearance *style) {
    (void)ctx;
    im_appearance_defaults(style);
    style->transparency_enabled = false;
    return IM_HOST_OK;
}

static im_host_result fixed_transparency(void *ctx, bool *out) {
    (void)ctx;
    *out = false;
    return IM_HOST_OK;
}

/* A picture of any size goes alone into a folder that is there: no layout but that of 100 percent is compared.
   The lock refuses a link on the whole way, and while it is open in the folder nobody can put another in its place.
   Its empty file stays, as everywhere in the SDK: nobody could tell for sure whose file it would delete. */
static bool save_picture(const char *dir, const char *name, const uint8_t *bytes, size_t length) {
    im_text path = {0};
    im_add(&path, dir);
    im_add(&path, "/");
    im_add(&path, name);
    im_file_lock *lock = NULL;
    bool ok = !path.failed && im_file_lock_acquire(path.data, 0, &lock) == IM_OK;
    if (ok) {
        (void)im_file_lock_clean_abandoned(lock, NULL); /* what an interrupted capture left */
        ok = im_file_lock_write(lock, bytes, length, false) == IM_OK;
        im_file_lock_release(lock);
    }
    im_text_free(&path);
    return ok;
}

static bool save(Calculator *a, im_canvas *canvas, const char *dir, bool alone, const char *file_state) {
    im_text png = {0}, data = {0};
    im_add(&png, file_state ? file_state : state_name(a));
    im_add(&png, a->light ? "-light.png" : "-dark.png");
    if (!alone) layout(&data, a);
    im_image image = {.width = a->width,
                      .height = a->height,
                      .stride = a->width * 4,
                      .format = IM_PIXEL_BGRA8,
                      .pixels = (uint8_t *)canvas->pixels,
                      .byte_size = (size_t)a->width * a->height * 4};
    for (int i = 0; i < a->width * a->height; i++)
        canvas->pixels[i] |= 255u << 24;
    im_png_write_options options = {.mode = IM_PNG_WRITE_RGB, .effort = IM_DEFLATE_BALANCED};
    im_png_alloc alloc = {a->host.alloc, a->host.free, a->host.ctx};
    uint8_t *bytes = NULL;
    size_t length = 0;
    bool ok = false;
    if (!data.failed && !png.failed &&
        im_png_encode(&image, &options, &alloc, &bytes, &length) == IM_IMAGE_OK) {
        im_publish_entry pair[] = {{png.data, bytes, length}, {"layout.json", data.data, data.length}};
        ok = alone ? save_picture(dir, png.data, bytes, length) : im_publish_dir(dir, pair, 2) == IM_OK;
    }
    if (bytes) alloc.free(alloc.ctx, bytes, length);
    im_text_free(&data);
    im_text_free(&png);
    return ok;
}

static bool example(im_window *w) {
    Calculator *a = w->user;
    const char *steps[] = {"8*120=", "24*12=", "960+288=", "*1.15="};
    const char *results[] = {"960", "288", "1248", "1435.2"};
    for (unsigned i = 0; i < 4; ++i) {
        for (const char *s = steps[i]; *s; ++s)
            if (!w->event(w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = (uint32_t)*s})) return false;
        const HistoryEntry *entry = history_get(&a->history, 0);
        if (history_count(&a->history) != i + 1 || !entry || !im_equal(entry->result, results[i])) return false;
    }
    return true;
}

static bool narrow_monitor(unsigned index, im_monitor *out) {
    if (index || !out) return false;
    *out = (im_monitor){.x = 0, .y = 0, .width = 320, .height = 481, .primary = true};
    return true;
}

static bool wide_monitor(unsigned index, im_monitor *out) {
    if (index || !out) return false;
    *out = (im_monitor){.x = 0, .y = 0, .width = 4096, .height = 3072, .primary = true};
    return true;
}

static bool example_with_memory(im_window *w) {
    Calculator *a = w->user;
    const char *steps[] = {"8*120=", "24*12=", "960+288=", "*1.15="};
    const char *results[] = {"960", "288", "1248", "1435.2"};
    for (unsigned i = 0; i < 4; ++i) {
        for (const char *s = steps[i]; *s; ++s)
            if (!w->event(w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = (uint32_t)*s})) return false;
        const HistoryEntry *entry = history_get(&a->history, 0);
        if (history_count(&a->history) != i + 1 || !entry || !im_equal(entry->result, results[i])) return false;
        if (i == 1 || i == 3) {
            (void)w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 'M', .mods = IM_MOD_CTRL});
            (void)w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 'M'});
            if (a->calc.memory->count != (i == 1 ? 1 : 2)) return false;
        }
    }
    return true;
}

/* Capture never writes to the user's clipboard. */
static im_host_result capture_copy(void *ctx, const char *text, size_t n) {
    (void)ctx;
    return n == 6 && im_equal(text, "1435.2") ? IM_HOST_OK : IM_HOST_FAILED;
}

static uint32_t capture_clock_ms = 1000u;

static uint32_t capture_clock(void *ctx) {
    (void)ctx;
    return capture_clock_ms;
}

static im_clipboard_error capture_busy_error(void) {
    return IM_CLIPBOARD_ERR_BUSY;
}

static im_host_result capture_busy_set(void *ctx, const char *text, size_t n) {
    (void)ctx;
    (void)text;
    (void)n;
    return IM_HOST_FAILED;
}

static im_host_result capture_busy_get(void *ctx, char *out, size_t cap, size_t *out_len) {
    (void)ctx;
    (void)out;
    (void)cap;
    if (out_len) *out_len = 0;
    return IM_HOST_FAILED;
}

static uint32_t capture_sequence(void) {
    return 1u;
}

/* 100 to 500 in steps of 25, as Windows offers them and each a whole number of dots for an inch, or 0. */
static int percent(const char *text) {
    int value = 0;
    if (*text == '0') return 0;
    for (; *text >= '0' && *text <= '9' && value <= 500; text++) value = value * 10 + *text - '0';
    return !*text && value >= 100 && value <= 500 && value % 25 == 0 ? value : 0;
}

static void capture_click_key(im_window *w, int index) {
    Calculator *a = w->user;
    PadRect r;
    if (!calculator_bounds(a, index, &r)) return;
    int x = r.x + r.w / 2, y = r.y + r.h / 2;
    w->event(w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = x, .y = y});
    w->event(w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = x, .y = y});
}

static bool capture_type(im_window *w, const char *s) {
    for (; *s; s++) {
        uint32_t cp = (unsigned char)*s;
        if (cp >= 0xC0) {
            size_t len = 1;
            if ((cp & 0xE0) == 0xC0) len = 2;
            else if ((cp & 0xF0) == 0xE0) len = 3;
            else if ((cp & 0xF8) == 0xF0) len = 4;
            if (!im_utf8_decode(s, len, &cp)) return false;
            s += len - 1;
        }
        if (!w->event(w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = cp})) return false;
    }
    return true;
}

static bool scientific_example(im_window *w) {
    Calculator *a = w->user;
    capture_click_key(w, 5); /* sin( */
    if (!capture_type(w, "30)+")) return false;
    capture_click_key(w, 15); /* √( */
    if (!capture_type(w, "16)")) return false;
    capture_click_key(w, 22); /* × */
    if (!capture_type(w, "2^3")) return false;
    capture_click_key(w, 40); /* = */
    return a->sci.finished && !a->sci.error;
}

static bool scientific_preview_example(im_window *w) {
    Calculator *a = w->user;
    capture_click_key(w, 5); /* sin( */
    if (!capture_type(w, "30)+")) return false;
    capture_click_key(w, 15); /* √( */
    if (!capture_type(w, "16)")) return false;
    capture_click_key(w, 22); /* × */
    if (!capture_type(w, "2^3")) return false;
    return !a->sci.finished && !a->sci.error && a->sci.angle == ANGLE_DEG && a->live_preview &&
           im_equal(a->expression, "= 32.5");
}

static bool scientific_edit_example(im_window *w) {
    Calculator *a = w->user;
    capture_click_key(w, PAGE_ACTION); /* RAD */
    capture_click_key(w, 5); /* sin( */
    if (!capture_type(w, "30)+")) return false;
    capture_click_key(w, 15); /* √( */
    if (!capture_type(w, "16)")) return false;
    capture_click_key(w, 22); /* × */
    if (!capture_type(w, "2^3")) return false;
    for (int i = 0; i < 8; i++) {
        w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 37}); /* Left to byte 11 (after √) */
        w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 37});
    }
    return !a->sci.finished && a->sci.angle == ANGLE_RAD;
}

static bool scientific_error_example(im_window *w) {
    Calculator *a = w->user;
    capture_click_key(w, 5); /* sin( */
    if (!capture_type(w, "30+)+2^3")) return false;
    capture_click_key(w, 40); /* = */
    return !a->sci.finished && a->sci.error == CALC_SYNTAX && a->sci.has_error_pos &&
           a->sci.error_diag.kind == SCI_DIAG_MISSING_OPERAND &&
           txt_eq(a->shown, "Enter a number after +") && a->sci.error_pos == 7 && a->sci.caret == 7;
}

static bool scientific_undo_example(im_window *w) {
    Calculator *a = w->user;
    return scientific_example(w) && scientific_restore_undo(w) && !a->sci.finished &&
           scientific_can_undo(a) && scientific_can_redo(a) && im_equal(a->expression, "= 32.5");
}

static bool programmer_example(im_window *w) {
    Calculator *a = w->user;
    if (!capture_type(w, "FF00|2A=")) return false;
    return a->prog.value == 0xFF2Au && a->prog.base == 16 && a->prog.bits == 64 && a->prog.is_signed;
}

static bool programmer_bits_example(im_window *w) {
    Calculator *a = w->user;
    if (!programmer_example(w)) return false;
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 113}); /* F2 -> DWORD */
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 113});
    capture_click_key(w, PROG_VIEW_BITS);
    return a->prog_ui.bits_view && a->prog.bits == 32 && a->prog.value == 0xFF2Au;
}

static bool programmer_carry_example(im_window *w) {
    Calculator *a = w->user;
    for (int i = 0; i < 3; i++) {
        w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 113}); /* F2 -> BYTE */
        w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 113});
    }
    capture_click_key(w, PROG_SIGNED); /* Signed -> Unsigned */
    if (!capture_type(w, "FF+1=")) return false;
    return a->prog.value == 0 && a->prog.carry && a->prog.base == 16 && a->prog.bits == 8 && !a->prog.is_signed;
}

static bool programmer_shift_example(im_window *w) {
    Calculator *a = w->user;
    for (int i = 0; i < 3; i++) {
        w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 113}); /* F2 -> BYTE */
        w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 113});
    }
    capture_click_key(w, PROG_SIGNED); /* Signed -> Unsigned */
    if (!capture_type(w, "80")) return false;
    if (!programmer_menu_open(w, PROG_MENU_SHIFT_RIGHT, 9, 0, true)) return false;
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 40});
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 40});
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 13});
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 13});
    if (!capture_type(w, "1=")) return false;
    if (!programmer_menu_open(w, PROG_MENU_ROL, 30, 0, true)) return false;
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 40});
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 40});
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 13});
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 13});
    if (!capture_type(w, "1=")) return false;
    capture_click_key(w, 9); /* ASR (persistent) */
    return a->prog_ui.shift_arithmetic && a->prog_ui.rotate_carry &&
           a->prog.pending == PROG_OP_SHR_ARITHMETIC && a->prog.after_op &&
           a->prog.value == 0x80u && a->prog.carry && a->prog.base == 16 &&
           a->prog.bits == 8 && !a->prog.is_signed && txt_eq(a->prog_ui.expr, "80 ASR");
}

/* --design-state <state> --theme light|dark [--scale <percent>] [--pending copy|paste] --out <folder> */
static bool capture(int count, char **args) {
    bool alone = false;
    int scale = 100;
    bool pending_copy_opt = false;
    bool pending_paste_opt = false;
    if (count < 7 || !im_equal(args[1], "--design-state") || !im_equal(args[3], "--theme") ||
        !im_equal(args[count - 2], "--out"))
        return false;
    for (int i = 5; i < count - 2; ) {
        if (im_equal(args[i], "--scale") && i + 1 < count - 2 && !alone) {
            scale = percent(args[i + 1]);
            if (!scale) return false;
            alone = true;
            i += 2;
        } else if (im_equal(args[i], "--pending") && i + 1 < count - 2 && !pending_copy_opt && !pending_paste_opt) {
            if (im_equal(args[i + 1], "copy")) pending_copy_opt = true;
            else if (im_equal(args[i + 1], "paste")) pending_paste_opt = true;
            else return false;
            i += 2;
        } else {
            return false;
        }
    }
    const char *out = args[count - 1];
    if (!*out || im_is_link(out) || out[im_length(out) - 1] == ':')
        return false;
    Page page = STANDARD_PAGE;
    bool inactive = im_equal(args[2], "inactive-window");
    bool menu = im_equal(args[2], "result-menu");
    bool copied = im_equal(args[2], "copied"), failed = im_equal(args[2], "copy-failed");
    bool clip_pend_copy = im_equal(args[2], "clipboard-pending");
    bool clip_pend_paste = im_equal(args[2], "clipboard-pending-paste");
    bool hist_alias = im_equal(args[2], "history");
    bool hist_pane = hist_alias || im_equal(args[2], "history-pane");
    bool mem_actions = im_equal(args[2], "memory-actions");
    bool mem_pane = mem_actions || im_equal(args[2], "memory-pane");
    bool narrow_hist = im_equal(args[2], "narrow-history");
    bool sci_edit = im_equal(args[2], "scientific-edit");
    bool sci_error = im_equal(args[2], "scientific-error");
    bool sci_preview = im_equal(args[2], "scientific-preview");
    bool sci_undo = im_equal(args[2], "scientific-undo");
    bool sci_undo_tip = im_equal(args[2], "scientific-undo-tooltip");
    bool sci_res_menu = im_equal(args[2], "scientific-result-menu");
    bool prog_bits = im_equal(args[2], "programmer-bits");
    bool prog_carry = im_equal(args[2], "programmer-carry");
    bool prog_shift = im_equal(args[2], "programmer-shift");
    bool prog_word_menu = im_equal(args[2], "programmer-word-menu");
    bool prog_shift_menu = im_equal(args[2], "programmer-shift-menu");
    bool prog_rol_menu = im_equal(args[2], "programmer-rol-menu");
    bool prog_ror_menu = im_equal(args[2], "programmer-ror-menu");
    if (sci_edit || sci_error || sci_preview || sci_undo || sci_undo_tip || sci_res_menu)
        page = SCIENTIFIC_PAGE;
    else if (prog_bits || prog_carry || prog_shift || prog_word_menu || prog_shift_menu || prog_rol_menu || prog_ror_menu)
        page = PROGRAMMER_PAGE;
    else
        while (!inactive && !menu && !copied && !failed && !clip_pend_copy && !clip_pend_paste &&
               !hist_pane && !mem_pane && !narrow_hist &&
               page < PAGE_COUNT && !im_equal(args[2], pages[page].state))
            page++;
    bool light = im_equal(args[4], "light");
    if (page == PAGE_COUNT || (!light && !im_equal(args[4], "dark"))) return false;
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) return false;
#ifdef CALCULATOR_FILE_FAULTS
    if (fail_icon) a.key_alloc = (im_allocator){0};
#endif
    a.host.appearance = fixed_style;
    a.host.transparency_enabled = fixed_transparency;
    a.host.number_format = NULL; /* Keep SDK defaults even on a settings notification. */
    a.theme = light ? FORCE_LIGHT : FORCE_DARK;
    a.dpi = 96 * scale / 100;
    a.width = (a.width * a.dpi + 48) / 96;
    a.height = (a.height * a.dpi + 48) / 96;
    w.active = !inactive;
    bool ok = false;
    if (calculator_switch(&w, page) &&
        (sci_edit                  ? scientific_edit_example(&w)
         : sci_error               ? scientific_error_example(&w)
         : sci_preview             ? scientific_preview_example(&w)
         : (sci_undo || sci_undo_tip || sci_res_menu) ? scientific_undo_example(&w)
         : page == SCIENTIFIC_PAGE ? scientific_example(&w)
         : prog_bits               ? programmer_bits_example(&w)
         : prog_carry              ? programmer_carry_example(&w)
         : (prog_shift || prog_rol_menu) ? programmer_shift_example(&w)
         : page == PROGRAMMER_PAGE ? programmer_example(&w)
         : !standard_page(&a)      ? true
         : (mem_pane ? example_with_memory(&w) : example(&w)))) {
        if (prog_word_menu) {
            programmer_menu_open(&w, PROG_MENU_WORD, PROG_WORD_SIZE, 0, true);
        } else if (prog_shift_menu) {
            programmer_menu_open(&w, PROG_MENU_SHIFT_RIGHT, 9, 0, true);
        } else if (prog_rol_menu) {
            programmer_menu_open(&w, PROG_MENU_ROL, 30, 0, true);
        } else if (prog_ror_menu) {
            programmer_menu_open(&w, PROG_MENU_ROR, 31, 0, true);
        }
        if (narrow_hist) a.get_monitor = narrow_monitor;
        else if (hist_pane || mem_pane) a.get_monitor = wide_monitor;
        if (hist_pane || mem_pane || narrow_hist) {
            w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'H', .mods = IM_MOD_ALT});
            if (mem_pane && a.pane.open) {
                int mx = (int)(((int64_t)(a.pane.tab_rect[1].left + a.pane.tab_rect[1].right) / 2) * a.dpi / (96 * IM_ONE));
                int my = (int)(((int64_t)(a.pane.tab_rect[1].top + a.pane.tab_rect[1].bottom) / 2) * a.dpi / (96 * IM_ONE));
                w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .x = mx, .y = my, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
                w.event(&w, &(im_event){.kind = IM_POINTER_UP, .x = mx, .y = my, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
                if (mem_actions) {
                    int hx = (int)(((int64_t)(a.pane.list_rect.left + a.pane.list_rect.right) / 2) * a.dpi / (96 * IM_ONE));
                    int hy = (int)(((int64_t)a.pane.list_rect.top + 20 * IM_ONE) * a.dpi / (96 * IM_ONE));
                    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hx, .y = hy});
                }
            }
        } else if (menu || sci_res_menu) {
            a.focus = RESULT;
            w.event(&w, &(im_event){.kind=IM_KEY_DOWN, .key=0x5d});
        } else if (sci_undo_tip) {
            a.focus = SCI_UNDO;
            scientific_tooltip_refresh(&a);
            (void)im_tooltip_on_owner_focus(&a.sci_tip.tip, true, im_host_now_ms(&a.host));
        } else if (copied || failed) {
            a.host.clipboard_set_utf8 = failed ? NULL : capture_copy;
            a.clipboard_sequence = capture_sequence;
            w.event(&w, &(im_event){.kind=IM_KEY_DOWN, .key='C', .mods=IM_MOD_CTRL});
        } else if (clip_pend_copy || clip_pend_paste || pending_copy_opt || pending_paste_opt) {
            bool do_paste = clip_pend_paste || pending_paste_opt;
            capture_clock_ms = 1000u;
            a.host.now_ms = capture_clock;
            a.host.clipboard_set_utf8 = capture_busy_set;
            a.host.clipboard_get_utf8 = capture_busy_get;
            a.clipboard_error = capture_busy_error;
            a.clipboard_sequence = capture_sequence;
            w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = do_paste ? 'V' : 'C', .mods = IM_MOD_CTRL});
            capture_clock_ms = 1250u;
            w.tick(&w);
        }
        im_canvas canvas = {.width = a.width,
                            .height = a.height,
                            .scale = (float)a.dpi / 96.0f,
                            .pixels = im_alloc((size_t)a.width * a.height * 4)};
        if (canvas.pixels) {
            w.paint(&w, &canvas);
#ifdef CALCULATOR_FILE_FAULTS
            icon_failed = a.key_failed;
#endif
            const char *want_state = pending_paste_opt ? "clipboard-pending-paste"
                                   : pending_copy_opt  ? "clipboard-pending"
                                   : args[2];
            ok = !a.failed && !a.key_failed &&
                 (im_equal(state_name(&a), want_state) || (hist_alias && im_equal(state_name(&a), "history-pane"))) &&
                 save(&a, &canvas, out, alone, hist_alias ? "history" : NULL);
            if (ok && sci_preview) {
                /* Verify the accent caret is actually painted inside RESULT right of the expression. */
                Colors cols = calculator_colours(&a.caption.options.palette, a.theme);
                PadRect rb;
                int caret_px = 0;
                if (calculator_bounds(&a, RESULT, &rb)) {
                    for (int y = rb.y; y < rb.y + rb.h && y < canvas.height; y++) {
                        for (int x = rb.x + rb.w - 16; x < rb.x + rb.w && x < canvas.width; x++) {
                            if (x >= 0 && (canvas.pixels[y * canvas.width + x] & 0x00ffffffu) ==
                                              (cols.accent & 0x00ffffffu))
                                caret_px++;
                        }
                    }
                }
                if (caret_px < 40) ok = false;
            }
            im_free(canvas.pixels);
        }
    }
    calculator_free(&a);
    return ok;
}

#ifdef CALCULATOR_FILE_FAULTS
/* Another program that wants the folder away after it was looked at, to put a link in its place. */
typedef struct Swap {
    const char *folder;
    bool tried, moved;
} Swap;

static void take_away(im_file_tx_stage stage, const char *target, const char *path, void *user) {
    (void)target, (void)path;
    Swap *swap = user;
    if (stage != IM_FILE_TX_AFTER_FLUSH_BEFORE_REPLACE) return;
    im_text away = {0};
    im_add(&away, swap->folder);
    im_add(&away, " away");
    swap->tried = true;
    swap->moved = !away.failed && im_move(swap->folder, away.data) == IM_OK;
    im_text_free(&away);
}

static void compete(im_file_tx_stage stage, const char *target, const char *path, void *user) {
    (void)path;
    if (stage == IM_FILE_TX_AFTER_FLUSH_BEFORE_REPLACE)
        *(bool *)user = im_write(target, "foreign", 7, false, "race") == IM_OK;
}
#endif

int im_main(void) {
    int count = 0;
    char **args = im_args(&count);
#ifdef CALCULATOR_FILE_FAULTS
    if (args && count == 8 && im_equal(args[1], "--fail-icon")) {
        fail_icon = true;
        bool saved = capture(count - 1, args + 1);
        im_args_free(args);
        return !saved && icon_failed ? 42 : 1;
    }
    /* A picture that goes alone into a folder: the disk is full, it cannot be given its name, or the run is cut off. */
    if (args && count == 10 &&
        (im_equal(args[1], "--full") || im_equal(args[1], "--refused") || im_equal(args[1], "--cut-off"))) {
        im_file_test_reset();
        im_file_test_fail_next(im_equal(args[1], "--full")      ? IM_FILE_FAULT_DISK_FULL
                               : im_equal(args[1], "--refused") ? IM_FILE_FAULT_REPLACE
                                                                : IM_FILE_FAULT_ABANDON_BEFORE_REPLACE, 0);
        bool saved = capture(count - 1, args + 1);
        im_args_free(args);
        return saved ? 1 : 42;
    }
    if (args && count == 10 && im_equal(args[1], "--swap")) {
        Swap swap = {.folder = args[9]};
        im_file_test_reset();
        im_file_test_set_observer(take_away, &swap);
        bool saved = capture(count - 1, args + 1);
        im_file_test_reset();
        im_args_free(args);
        return swap.tried && !swap.moved && saved ? 42 : 1;
    }
    if (args && count == 8 && (im_equal(args[1], "--short-png") || im_equal(args[1], "--short-layout"))) {
        unsigned index = im_equal(args[1], "--short-layout") ? 1 : 0;
        im_file_test_reset();
        im_file_test_fail_next_output(IM_FILE_FAULT_WRITE_SHORT, index, 0);
        bool saved = capture(count - 1, args + 1);
        im_file_test_stats stats = im_file_test_get_stats();
        im_args_free(args);
        return saved && stats.write_calls >= 3 ? 0 : 1;
    }
    /* Only the fault suite owns the entire parent directory and can clean abandoned siblings. */
    if (args && count == 8 && im_equal(args[1], "--abandon")) {
        size_t removed = 0;
        im_file_test_reset();
        im_file_test_fail_next(IM_FILE_FAULT_ABANDON_BEFORE_REPLACE, 0);
        bool saved = capture(count - 1, args + 1);
        bool clean = !saved && im_publish_dir_clean_abandoned(args[7], &removed) == IM_OK;
        im_args_free(args);
        return clean && removed == 1 ? 42 : 1;
    }
    if (args && count == 8 && im_equal(args[1], "--compete")) {
        bool won = false;
        im_file_test_reset();
        im_file_test_set_observer(compete, &won);
        bool saved = capture(count - 1, args + 1);
        im_file_test_reset();
        im_args_free(args);
        return won && !saved ? 42 : 1;
    }
    if (args && count == 8 && (im_equal(args[1], "--fail-png") || im_equal(args[1], "--fail-layout"))) {
        unsigned index = im_equal(args[1], "--fail-layout") ? 1 : 0;
        im_file_test_reset();
        im_file_test_fail_next_output(IM_FILE_FAULT_DISK_FULL, index, 0);
        bool saved = capture(count - 1, args + 1);
        im_file_test_stats stats = im_file_test_get_stats();
        im_args_free(args);
        bool failed = !saved && stats.disk_full_partial_bytes && stats.flush_calls == index && !stats.replace_calls;
        return failed ? 42 : 1;
    }
#endif
    bool ok = args && capture(count, args);
    im_args_free(args);
    return ok ? 0 : 2;
}
