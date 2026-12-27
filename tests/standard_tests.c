#include "../engine/text.h"
#include "../src/standard.h"
#include "../src/store_file.h"
#include "../src/surface.h"
#include <impossible/clipboard.h>
#include <impossible/file.h>
#include <impossible/pointer.h>
#include <impossible/text.h>
#include <impossible/thread.h>
#include <impossible/win_host.h>
#include "ui/layer.h"
#include "ui/paragraph.h"
#include "ui/text.h"
#include "guide_fixture.h"

static int failures, reads, writes;
static uint32_t test_clip_seq = 1u;
static char clipboard[230000];
static bool busy;
static int busy_attempts;
static im_clipboard_error test_clip_err = IM_CLIPBOARD_ERR_BUSY;
static im_clipboard_error test_clipboard_error(void) {
    return test_clip_err;
}
static uint32_t test_clipboard_sequence(void) {
    return test_clip_seq;
}
#define TEST(x)                                                                                              \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            im_print("Failed: " #x "\n");                                                                    \
            failures++;                                                                                      \
        }                                                                                                    \
    } while (0)

static im_host_result read_text(void *ctx, char *buf, size_t cap, size_t *len) {
    (void)ctx;
    reads++;
    if (busy_attempts > 0) {
        busy_attempts--;
        return IM_HOST_FAILED;
    }
    if (busy) return IM_HOST_FAILED;
    *len = txt_len(clipboard);
    txt_set(buf, cap, clipboard);
    return IM_HOST_OK;
}
static im_host_result write_text(void *ctx, const char *buf, size_t n) {
    (void)ctx;
    writes++;
    if (busy_attempts > 0) {
        busy_attempts--;
        return IM_HOST_FAILED;
    }
    if (busy || n >= sizeof clipboard) return IM_HOST_FAILED;
    txt_set(clipboard, sizeof clipboard, buf);
    test_clip_seq++;
    return IM_HOST_OK;
}
static void key(im_window *w, int vk, int mods) {
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = vk, .mods = (uint32_t)mods});
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = vk});
}
static void type(im_window *w, const char *text) {
    while (*text) {
        uint32_t cp = (unsigned char)*text;
        size_t len = 1;
        if (cp >= 0xC0) {
            if ((cp & 0xE0) == 0xC0) len = 2;
            else if ((cp & 0xF0) == 0xE0) len = 3;
            else if ((cp & 0xF8) == 0xF0) len = 4;
            if (!im_utf8_decode(text, len, &cp)) cp = (unsigned char)*text;
        }
        w->event(w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = cp});
        text += len;
    }
}
static void point(im_window *w, int index, im_event_kind kind) {
    PadRect r;
    if (!calculator_bounds(w->user, index, &r)) {
        TEST(false);
        return;
    }
    im_mouse_button button =
        kind == IM_POINTER_DOWN || kind == IM_POINTER_UP ? IM_MOUSE_BUTTON_PRIMARY : IM_MOUSE_BUTTON_NONE;
    w->event(w, &(im_event){.kind = kind, .mouse_button = button, .x = r.x + r.w / 2, .y = r.y + r.h / 2});
}
static void click(im_window *w, int index) {
    point(w, index, IM_POINTER_DOWN);
    point(w, index, IM_POINTER_UP);
}
static int colored(const im_canvas *canvas, int x, int y, int side, bool light) {
    int n = 0;
    for (int row = y; row < y + side; row++)
        for (int col = x; col < x + side; col++)
            if ((((canvas->pixels[row * canvas->width + col] >> 8) & 255) < 128) == light) n++;
    return n;
}

static im_host_result contrast(void *ctx, im_appearance *appearance) {
    (void)ctx;
    im_appearance_defaults(appearance);
    appearance->palette.theme = IM_CONTRAST;
    appearance->palette.slot[IM_SLOT_COLOR_WINDOW] = 0xff111111;
    appearance->palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = 0xffffffff;
    appearance->palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = 0xffffffff;
    appearance->palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = 0xffffff00;
    return IM_HOST_OK;
}

static bool contact(void *ctx, uint32_t id, im_win_pointer_sample *sample) {
    *sample = *(im_win_pointer_sample *)ctx;
    return id == sample->pointer_id;
}

static void test_paint(im_window *w) {
    Calculator *a = w->user;
    for (int i = 0; i < 6; i++) {
        int dpi = (int[]){96, 120, 144, 192, 288, 96}[i];
        if (i == 5) a->host.appearance = contrast;
        int width = (320 * dpi + 48) / 96, height = (481 * dpi + 48) / 96;
        im_canvas canvas = {.width = width, .height = height, .scale = (float)dpi / 96.0f};
        canvas.pixels = im_alloc((size_t)width * height * 4);
        if (!canvas.pixels) {
            TEST(false);
            return;
        }
        w->paint(w, &canvas);
        TEST(!a->failed && a->dpi == dpi);
        TEST(a->caption.layout.height == 32 * IM_ONE && a->caption.options.right_inset == 138 * IM_ONE);
        TEST(a->caption.layout.parts[IM_TITLE_TEXT].left == 48 * IM_ONE);
        TEST(calculator_caption_hit(w, 24 * dpi / 96, 16 * dpi / 96, dpi) == IM_CAPTION_ICON);
        TEST(calculator_caption_hit(w, 32 * dpi / 96, 16 * dpi / 96, dpi) == IM_CAPTION_DRAG);
        TEST(calculator_caption_hit(w, 110 * dpi / 96, 32 * dpi / 96, dpi) == IM_CAPTION_CLIENT);
        TEST(calculator_caption_hit(w, 205 * dpi / 96, 16 * dpi / 96, dpi) == IM_CAPTION_CLIENT);
        for (int pen = 0; pen <= 1; pen++) {
            im_win_pointer_sample sample = {.pointer_id = 21, .in_contact = true,
                                            .kind = pen ? IM_POINTER_KIND_PEN : IM_POINTER_KIND_TOUCH,
                                            .screen_x = 110 * dpi / 96, .screen_y = 16 * dpi / 96};
            im_win_pointer_ops ops = {.query_pointer = contact, .user = &sample};
            im_win_set_pointer_ops(&ops);
            im_event event;
            char before[NUM_TEXT_MAX];
            txt_set(before, sizeof before, a->calc.display);
            TEST(im_win_pointer_decode_message(NULL, 0x246, 21, 0, 0, &event)); /* WM_POINTERDOWN */
            TEST(event.kind == IM_TOUCH_DOWN && event.pointer_kind == sample.kind);
            TEST(calculator_caption_hit(w, event.x, event.y, dpi) == IM_CAPTION_DRAG);
            w->event(w, &event);
            TEST(a->down == NO_CONTROL);
            TEST(im_win_pointer_decode_message(NULL, 0x24c, 21, 0, 0, &event)); /* WM_POINTERCAPTURECHANGED */
            TEST(event.kind == IM_TOUCH_CANCEL && event.pointer_kind == sample.kind);
            w->event(w, &event);
            sample.screen_x = 24 * dpi / 96;
            TEST(im_win_pointer_decode_message(NULL, 0x246, 21, 0, 0, &event));
            TEST(calculator_caption_hit(w, event.x, event.y, dpi) == IM_CAPTION_ICON);
            sample.screen_y = 52 * dpi / 96;
            TEST(im_win_pointer_decode_message(NULL, 0x246, 21, 0, 0, &event));
            TEST(calculator_caption_hit(w, event.x, event.y, dpi) == IM_CAPTION_CLIENT);
            w->event(w, &event);
            TEST(a->down == MODE);
            sample.canceled = true;
            TEST(im_win_pointer_decode_message(NULL, 0x247, 21, 0, 0, &event)); /* WM_POINTERUP */
            w->event(w, &event);
            im_win_set_pointer_ops(NULL);
            TEST(a->down == NO_CONTROL && txt_eq(before, a->calc.display));
        }
        uint32_t base = canvas.pixels[width / 2];
        if (i == 5) TEST((base & 0xffffff) == 0x111111);
        int side = 20 * dpi / 96;
        TEST(colored(&canvas, width - 36 * dpi / 96, 8 * dpi / 96, side, i != 5) == 0);
        TEST(colored(&canvas, 14 * dpi / 96, 42 * dpi / 96, side, i != 5) > 10);
        TEST(colored(&canvas, width - 36 * dpi / 96, 45 * dpi / 96, side, i != 5) > 10);
        PadRect r;
        TEST(calculator_bounds(a, 5, &r) && r.x == (9 * dpi + 48) / 96);
        TEST(r.y == (194 * dpi + 48) / 96);
        im_free(canvas.pixels);
    }
}

static void test_digits(Calculator *a) {
    static const int original[2][10] = {{1137, 824, 1137, 1137, 1180, 1137, 1143, 1098, 1137, 1143},
                                        {1055, 730, 1055, 1055, 1087, 1055, 1055, 1022, 1055, 1055}};
    for (int light = 0; light < 2; light++) {
        const im_font *face = light ? &a->thin : &a->semibold;
        im_fixed size = (light ? 40 : 43) * IM_ONE;
        for (int numeric = 0; numeric < 2; numeric++) {
            im_text_style style = {.font = face, .font_size = size, .kerning = true};
            static const im_opentype_feature tnum = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
            if (numeric) {
                style.features = &tnum;
                style.feature_count = 1;
                style.letter_spacing = -IM_ONE;
            }
            im_text_layout layout;
            if (!im_text_layout_build(&layout, im_host_allocator(&a->host), "0123456789", 10, &style)) {
                TEST(false);
                continue;
            }
            TEST(layout.glyph_count == 10);
            im_fixed x = 0;
            for (int i = 0; i < 10 && i < (int)layout.glyph_count; i++) {
                const im_text_glyph *g = &layout.glyphs[i];
                int units = numeric ? (light ? 1087 : 1180) : original[light][i];
                im_fixed width = im_font_scale_units(face, units, size);
                TEST(g->glyph_id && g->nominal_adv == width);
                if (numeric) {
                    TEST(g->x == x);
                    for (int j = 0; j < i; j++) TEST(g->glyph_id != layout.glyphs[j].glyph_id);
                    x += width - (i == 9 ? 0 : IM_ONE);
                }
            }
            if (numeric) TEST(layout.width == x);
            im_text_layout_destroy(&layout);
        }
    }
}

static void test_fallback(Calculator *a) {
    const char *sample = "1√πˣʸ2";
    im_text_style style = calculator_style(a, 400, false);
    style.font_size = 16 * IM_ONE;
    im_text_layout layout;
    if (!im_text_layout_build(&layout, im_host_allocator(&a->host), sample, txt_len(sample), &style)) {
        TEST(false);
        return;
    }
    TEST(layout.glyph_count == 6 && a->fallback.count == 1);
    if (layout.glyph_count == 6 && a->fallback.count == 1) {
        for (int i = 0; i < 6; i++) {
            const im_text_glyph *g = &layout.glyphs[i];
            TEST(g->glyph_id && !g->missing_cp);
            TEST(g->font == (i == 0 || i == 5 ? style.font : a->fallback.entries[0].font));
        }
    }
    im_text_layout_destroy(&layout);
}

static void test_advances(Calculator *a) {
    static const struct {
        int cp, size, weight, advance;
    } cases[] = {
#include "advances.inc"
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        im_text_style style = calculator_style(a, cases[i].weight, false);
        uint32_t cp = cases[i].cp, missing = 0;
        const im_font *face = im_fallback_resolve_cluster(style.font, style.fallback, &cp, 1, 0, &missing);
        TEST(face && !missing);
        if (!face) continue;
        uint16_t id = im_font_glyph_index(face, cases[i].cp);
        im_glyph_metrics metrics;
        TEST(id && im_font_glyph_metrics(face, id, &metrics));
        if (!id) continue;
        int size = cases[i].size * IM_ONE;
        int diff = im_font_scale_units(face, metrics.advance_width, size) - cases[i].advance;
        TEST(diff >= -IM_ONE / 4 && diff <= IM_ONE / 4);
        uint32_t pixels[64 * 64] = {0};
        im_surface surface = {.pixels = pixels, .width = 64, .height = 64, .stride = 64, .scale = IM_ONE};
        TEST(im_font_draw_glyph(&surface, im_host_allocator(&a->host), face, id, 6 * IM_ONE, 48 * IM_ONE,
                                size, 0xffffffff));
        int ink = 0;
        for (int j = 0; j < 64 * 64; j++)
            if (pixels[j]) ink++;
        TEST((ink != 0) == (cases[i].cp != 32));
    }
}

static im_appearance system_style;

static im_host_result appearance(void *ctx, im_appearance *style) {
    (void)ctx;
    *style = system_style;
    return IM_HOST_OK;
}

static im_host_result transparency(void *ctx, bool *out) {
    (void)ctx;
    *out = system_style.transparency_enabled;
    return IM_HOST_OK;
}

static bool near_colour(uint32_t got, uint32_t want) {
    for (int shift = 0; shift < 24; shift += 8) {
        int difference = (int)((got >> shift) & 255) - (int)((want >> shift) & 255);
        if (difference < -1 || difference > 1) return false;
    }
    return true;
}

static void check_background(im_canvas *canvas, bool light, bool mica, bool backdrop) {
    /* Project pixel centres directly on the gradient axis. Sample both margins. */
    static const int rgb[2][3][3] = {{{31, 41, 54}, {27, 35, 47}, {26, 36, 52}},
                                     {{238, 244, 250}, {234, 240, 247}, {230, 238, 248}}};
    for (int j = 0; j < 20; j++) {
        int x = j % 2 ? 318 : 1, y = 12 + j * 24;
        double t =
            ((x + .5) * .3420201433 + (y + .5) * .9396926208) / (320 * .3420201433 + 481 * .9396926208);
        int k = t < .55 ? 0 : 1;
        double part = k ? (t - .55) / .45 : t / .55;
        uint32_t expected = 0;
        for (int i = 0; i < 3; i++) {
            double value = rgb[light][k][i] * (1 - part) + rgb[light][k + 1][i] * part;
            expected = expected * 256 + (uint32_t)(value * (mica ? .8 : 1) + .5);
        }
        uint32_t got = canvas->pixels[y * 320 + x];
        TEST(near_colour(got, expected));
        if (backdrop) TEST((got >> 24) == (mica ? 204 : 255));
    }
}

/* The SDK schedules a full repaint only for unhandled, undamaged theme events. */
static void theme_frame(im_window *w, im_canvas *canvas) {
    bool handled = w->event(w, &(im_event){.kind = IM_THEME_CHANGED});
    TEST(!handled);
    if (!handled) w->paint(w, canvas);
}

static void retained(im_window *w, size_t *count) {
    Calculator *a = w->user;
    TEST(txt_eq(a->shown, "45") && *count == history_count(&a->history));
    const HistoryEntry *entry = history_get(&a->history, *count - 1);
    TEST(entry && txt_eq(entry->result, "15"));
    type(w, "+1=");
    TEST(txt_eq(a->shown, "46"));
    entry = history_get(&a->history, 0);
    TEST(entry && txt_eq(entry->result, "46"));
    (*count)++;
    type(w, "45");
}

static int refused;
static im_alloc_fn allocate;
static void *limit_frame(void *ctx, size_t bytes) {
    if (bytes == 320 * 481 * 4) {
        refused++;
        return NULL;
    }
    return allocate(ctx, bytes);
}

static void test_keys(im_window *w, im_canvas *canvas) {
    Calculator *a = w->user;
    PadRect key;
    TEST(calculator_bounds(a, 13, &key));
    int row = (key.y + 12) * 320;
    uint32_t *pixels = canvas->pixels;
    TEST(colored(canvas, 191, 260, 8, a->light) >= 8);
    TEST(colored(canvas, 191, 254, 5, a->light) == 0);
    if (a->light) {
        TEST((pixels[row + key.x - 1] & 255) + 5 < (pixels[row + key.x - 2] & 255));
        TEST((pixels[row + key.x + key.w] & 255) + 5 < (pixels[row + key.x + key.w + 1] & 255));
    }
    point(w, 13, IM_POINTER_MOVE);
    w->paint(w, canvas);
    if (a->light) TEST((pixels[row + key.x + 10] & 0xffffff) == 0xffffff);
    point(w, 13, IM_POINTER_DOWN);
    w->paint(w, canvas);
    if (a->light) {
        TEST(near_colour(pixels[row + key.x + 10], 0xdbdbdb));
        TEST((pixels[row + key.x] & 255) > 220);
    }
    point(w, 13, IM_POINTER_CANCEL);
}

static void test_resources(const im_palette *palette) {
    bool light = palette->theme == IM_LIGHT;
#define RESOURCE(name, dark_value, light_value)                                                              \
    TEST(im_brush_over(palette, IM_BRUSH_##name, 0, 0, IM_ONE) == (light ? light_value : dark_value))
    RESOURCE(TextFillColorPrimary, 0xffffffff, 0xe4000000);
    RESOURCE(TextFillColorSecondary, 0xc5ffffff, 0x9e000000);
    RESOURCE(TextFillColorTertiary, 0x87ffffff, 0x72000000);
    RESOURCE(TextFillColorDisabled, 0x5dffffff, 0x5c000000);
    RESOURCE(SubtleFillColorSecondary, 0x0fffffff, 0x09000000);
    RESOURCE(SubtleFillColorTertiary, 0x0affffff, 0x06000000);
    RESOURCE(ControlFillColorDefault, 0x0fffffff, 0xb3ffffff);
    RESOURCE(ControlFillColorSecondary, 0x15ffffff, 0x80f9f9f9);
    RESOURCE(ControlFillColorTertiary, 0x08ffffff, 0x4df9f9f9);
    RESOURCE(ControlStrokeColorDefault, 0x12ffffff, 0x0f000000);
    RESOURCE(ControlStrokeColorSecondary, 0x18ffffff, 0x29000000);
    RESOURCE(ControlStrongStrokeColorDefault, 0x8bffffff, 0x72000000);
    RESOURCE(ControlAltFillColorSecondary, 0x19000000, 0x06000000);
    RESOURCE(SolidBackgroundFillColorBase, 0xff202020, 0xfff3f3f3);
    RESOURCE(LayerFillColorDefault, 0x4c3a3a3a, 0x80ffffff);
    RESOURCE(CardBackgroundFillColorDefault, 0x0dffffff, 0xb3ffffff);
    RESOURCE(CardStrokeColorDefault, 0x19000000, 0x0f000000);
    RESOURCE(DividerStrokeColorDefault, 0x15ffffff, 0x0f000000);
    RESOURCE(SurfaceStrokeColorFlyout, 0x33000000, 0x0f000000);
    RESOURCE(SurfaceStrokeColorDefault, 0x66757575, 0x66757575);
    RESOURCE(SmokeFillColorDefault, 0x4d000000, 0x4d000000);
#undef RESOURCE
}

static void test_appearance(im_window *w) {
    Calculator *a = w->user;
    w->active = true;
    a->host.appearance = appearance;
    a->host.transparency_enabled = transparency;
    a->theme = FOLLOW_SYSTEM;
    im_appearance_defaults(&system_style);
    key(w, 27, 0);
    history_clear(&a->history);
    type(w, "12+3=45");
    size_t count = history_count(&a->history);
    TEST(count > 0 && txt_eq(a->shown, "45"));
    im_canvas canvas = {.width = 320, .height = 481, .scale = 1, .pixels = im_alloc(320 * 481 * 4)};
    if (!canvas.pixels) {
        TEST(false);
        return;
    }
    /* The SDK draws the actual missing scalar in hex, even alongside mathematical marks. */
    system_style.palette.theme = IM_DARK;
    uint32_t first[320 * 58];
    for (int i = 0; i < 2; i++) {
        txt_set(a->shown, sizeof a->shown, i ? "√πˣʸ\u0379" : "√πˣʸ\u0378");
        w->paint(w, &canvas);
        TEST(!a->failed);
        if (!i)
            memcpy(first, canvas.pixels + 96 * 320, sizeof first);
        else
            TEST(memcmp(first, canvas.pixels + 96 * 320, sizeof first) != 0);
    }
    /* A changing suffix must not move the leading 8 of a right-aligned result. */
    int start[2] = {320, 320};
    for (int i = 0; i < 2; i++) {
        txt_set(a->shown, sizeof a->shown, i ? "8444" : "8111");
        w->paint(w, &canvas);
        for (int y = 103; y < 155; y++)
            for (int x = 9; x < start[i]; x++)
                if ((canvas.pixels[320 * y + x] & 255) > 160) start[i] = x;
    }
    TEST(start[0] < 320 && start[0] == start[1]);
    calculator_present_value(a);
    for (int light = 0; light < 2; light++) {
        system_style.palette.theme = light ? IM_LIGHT : IM_DARK;
        im_palette palette = system_style.palette;
        Colors c = calculator_colours(&palette, FOLLOW_SYSTEM);
        test_resources(&palette);
        TEST(c.ink == (light ? 0xe4000000 : 0xffffffff) && c.dim == (light ? 0x9e000000 : 0xc5ffffff));
        TEST(c.disabled == (light ? 0x5c000000 : 0x5dffffff));
        TEST(c.num == (light ? 0xe6ffffff : 0x14ffffff) && c.sub == (light ? 0x8cffffff : 0x0bffffff));
        TEST(c.accent == (light ? 0xff006a86 : 0xff6be4fb) && c.orange == (light ? 0xffb64d00 : 0xffffa95c));
        TEST(c.rule == (light ? 0x170b2540 : 0x17ffffff) && c.hot == (light ? 0x66ffffff : 0x1cffffff));
        TEST(c.dialogtop == (light ? 0xffffffff : 0x0dffffff) &&
             c.flyout == (light ? 0xfaf9fbfd : 0xf72b323c));
        TEST(c.frame == (light ? 0x4d1c3a5c : 0x804a545f) && c.action_text == 0xff231504);
        for (int state = 0; state < 3; state++) {
            w->backdrop_active = state != 0;
            system_style.transparency_enabled = state != 2;
            theme_frame(w, &canvas);
            TEST(!a->failed && a->light == light);
            check_background(&canvas, light, state == 1, w->backdrop_active);
            PadRect r;
            if (state != 1) {
                /* CSS gradient at the pixel centre, then source-over key or key2 in straight sRGB. */
                TEST(near_colour(canvas.pixels[306 * 320 + 18], light ? 0xfdfefe : 0x2d3540));
                TEST(near_colour(canvas.pixels[260 * 320 + 18], light ? 0xf6f9fc : 0x262e39));
            }
            TEST(calculator_bounds(a, 28, &r));
            TEST(near_colour(canvas.pixels[(r.y + 2) * 320 + r.x + 10], 0xffb165));
            TEST(near_colour(canvas.pixels[(r.y + r.h - 3) * 320 + r.x + 10], 0xff9b3f));
            retained(w, &count);
            if (!state) test_keys(w, &canvas);
            w->paint(w, &canvas);
            if (im_has_argument(L"--frames")) {
                const char *names[2][3] = {{"dark.raw", "dark-mica.raw", "dark-off.raw"},
                                           {"light.raw", "light-mica.raw", "light-off.raw"}};
                TEST(im_write(names[light][state], canvas.pixels, 320 * 481 * 4, false, "frame") == IM_OK);
            }
        }
        allocate = a->host.alloc;
        a->host.alloc = limit_frame;
        refused = 0;
        w->paint(w, &canvas);
        TEST(!refused && !a->failed);
        system_style.transparency_enabled = true;
        memset(canvas.pixels, 0, 320 * 481 * 4);
        w->paint(w, &canvas);
        TEST(refused == 1 && !a->failed);
        check_background(&canvas, light, false, true);
        TEST((canvas.pixels[450 * 320 + 250] >> 24) == 255);
        a->host.alloc = allocate;
        for (int mica = 0; mica < 2; mica++) {
            w->backdrop_active = mica != 0;
            point(w, 8, IM_POINTER_DOWN);
            w->active = false;
            TEST(w->event(w, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = false}));
            TEST(a->down == NO_CONTROL);
            w->paint(w, &canvas);
            TEST(a->caption.options.inactive);
            uint32_t faded = canvas.pixels[12 * 320 + 23];
            uint32_t mask = mica ? UINT32_MAX : 0xffffff;
            for (int j = 0; j < 20; j++)
                TEST((canvas.pixels[320 * 24 * j] & mask) == ((light ? 0xfff3f3f3 : 0xff202020) & mask));
            if (mica && im_has_argument(L"--frames"))
                TEST(im_write(light ? "light-inactive.raw" : "dark-inactive.raw", canvas.pixels,
                              320 * 481 * 4, false, "frame") == IM_OK);
            w->active = true;
            TEST(w->event(w, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true}));
            point(w, 8, IM_POINTER_UP);
            w->paint(w, &canvas);
            TEST(!a->caption.options.inactive && canvas.pixels[12 * 320 + 23] != faded);
            check_background(&canvas, light, mica, mica);
            retained(w, &count);
        }
    }
    w->backdrop_active = false;
    const ThemeChoice choices[] = {FOLLOW_SYSTEM, FORCE_DARK, FORCE_LIGHT};
    for (int choice = 0; choice < 3; choice++) {
        const im_window_theme_mode modes[] = {IM_WINDOW_THEME_AUTO, IM_WINDOW_THEME_DARK,
                                              IM_WINDOW_THEME_LIGHT};
        a->theme = choices[choice];
        system_style.palette.theme = choice == 2 ? IM_DARK : IM_LIGHT;
        theme_frame(w, &canvas);
        TEST(w->theme_mode == modes[choice]);
        check_background(&canvas, choice != 1, false, false);
        retained(w, &count);
        system_style.palette.theme = IM_CONTRAST;
        system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = 0xff111111;
        system_style.palette.slot[IM_SLOT_COLOR_BUTTON_FACE] = 0xff112233;
        system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = 0xffffff00;
        system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT_TEXT] = 0xff000000;
        theme_frame(w, &canvas);
        TEST((canvas.pixels[0] & 0xffffff) == 0x111111);
        TEST((canvas.pixels[306 * 320 + 18] & 0xffffff) == 0x112233);
        TEST((canvas.pixels[450 * 320 + 250] & 0xffffff) == 0x112233);
        TEST((canvas.pixels[120 * 320 + 28] & 0xffffff) == 0x111111);
        int equals_ink = 0;
        for (int y = 440; y < 460; y++)
            for (int x = 265; x < 285; x++)
                if ((canvas.pixels[320 * y + x] & 0xffffff) == 0xffffff) equals_ink++;
        TEST(equals_ink > 10);
        if (choice == 2 && im_has_argument(L"--frames"))
            TEST(im_write("contrast.raw", canvas.pixels, 320 * 481 * 4, false, "frame") == IM_OK);
        TEST(a->theme == choices[choice] && w->theme_mode == modes[choice]);
        retained(w, &count);
        system_style.palette.theme = choice == 1 ? IM_LIGHT : IM_DARK;
        theme_frame(w, &canvas);
        TEST(a->theme == choices[choice] && a->light == (choice == 2));
        check_background(&canvas, choice == 2, false, false);
        retained(w, &count);
    }
    system_style.palette.theme = IM_DARK;
    for (int i = 0; i < 2; i++) {
        a->focus = 13;
        uint32_t accent = i ? 0xffff0011 : 0xff00ff11;
        system_style.palette.slot[IM_SLOT_ACCENT] = accent;
        theme_frame(w, &canvas);
        check_background(&canvas, true, false, false);
        int hits = 0;
        for (int j = 0; j < 320 * 481; j++)
            if ((canvas.pixels[j] & 0xffffff) == (accent & 0xffffff)) hits++;
        TEST(hits > 30);
        TEST(!a->failed);
        retained(w, &count);
    }
    im_free(canvas.pixels);
}

static void test_activation(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    if (im_window_open(&w, true)) {
        TEST(im_window_is_active(&w));
        type(&w, "45");
        click(&w, 4);
        im_popup_config config = {.anchor = {10, 10, 20, 20},
                                  .width_dip = 40,
                                  .height_dip = 40,
                                  .placement = IM_POPUP_EDGE_BELOW,
                                  .anchor_is_client_dip = true};
        im_popup_handle popup = im_popup_open(&w, &config);
        TEST(im_popup_is_open(popup) && im_window_is_active(&w));
        point(&w, 8, IM_POINTER_DOWN);
        TEST(im_window_set_state(&w, IM_WINDOW_MINIMIZED));
        TEST(!im_window_is_active(&w) && !im_popup_is_open(popup));
        TEST(a.down == NO_CONTROL);
        TEST(im_window_set_state(&w, IM_WINDOW_NORMAL));
        TEST(im_window_is_active(&w));
        point(&w, 8, IM_POINTER_UP);
        TEST(!a.failed && txt_eq(a.shown, "45") && std_has_memory(&a.calc));
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        TEST(w.width == 474 && w.height == 528 && w.min_width == 474 && w.min_height == 528);
        TEST(calculator_switch(&w, STANDARD_PAGE));
        TEST(im_window_set_state(&w, IM_WINDOW_MAXIMIZED));
        key(&w, '2', IM_MOD_ALT);
        TEST(a.page == SCIENTIFIC_PAGE && im_window_get_state(&w) == IM_WINDOW_MAXIMIZED);
        TEST(w.min_width == 474 && w.min_height == 528);
        TEST(im_window_set_state(&w, IM_WINDOW_NORMAL));
        TEST(calculator_switch(&w, STANDARD_PAGE));
        TEST(im_window_close(&w));
    } else {
        TEST(false);
    }
    calculator_free(&a);
}


static void row_states(im_window *w) {
    Calculator *a = w->user;
    a->theme = FORCE_LIGHT;
    system_style.palette.theme = IM_LIGHT;
    system_style.palette.slot[IM_SLOT_ACCENT] = 0xff00ff11;
    a->host.appearance = appearance;
    a->host.transparency_enabled = transparency;
    a->focus = NO_CONTROL;
    a->hover = NO_CONTROL;
    im_canvas canvas = {.width = 320, .height = 481, .scale = 1, .pixels = im_alloc(320 * 481 * 4)};
    if (!canvas.pixels) {
        TEST(false);
        return;
    }
    w->paint(w, &canvas);
    uint32_t rest = canvas.pixels[52 * 320 + 9];
    key(w, 9, 0);
    w->paint(w, &canvas);
    TEST(a->focus == MODE);
    TEST((canvas.pixels[52 * 320 + 1] & 0xffffff) == 0x00ff11);
    TEST((canvas.pixels[52 * 320 + 3] & 0xffffff) != 0x00ff11);
    point(w, MODE, IM_POINTER_MOVE);
    w->paint(w, &canvas);
    uint32_t hover = canvas.pixels[52 * 320 + 9];
    TEST(rest != hover);
    im_event pen = {
        .kind = IM_POINTER_DOWN, .pointer_kind = IM_POINTER_KIND_PEN, .x = 20, .y = 50, .pointer_id = 9};
    w->event(w, &pen);
    w->paint(w, &canvas);
    TEST(a->focus == NO_CONTROL && a->down == MODE && canvas.pixels[52 * 320 + 9] != hover);
    TEST((canvas.pixels[52 * 320 + 1] & 0xffffff) != 0x00ff11);
    w->event(w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
    pen.kind = IM_POINTER_UP;
    w->event(w, &pen);
    TEST(a->command == NO_CONTROL);
    a->command = NO_CONTROL;
    click(w, HISTORY);
    TEST(a->command == HISTORY && a->pane.open);
    click(w, HISTORY);
    TEST(!a->pane.open);
    a->command = NO_CONTROL;
    point(w, HISTORY, IM_POINTER_UP);
    TEST(a->command == NO_CONTROL);
    im_free(canvas.pixels);
}

static void pages_test(im_window *w) {
    Calculator *a = w->user;
    key(w, 27, 0);
    type(w, "1/3=");
    key(w, '2', IM_MOD_ALT);
    TEST(a->page == SCIENTIFIC_PAGE && a->sci.finished);
    type(w, "*3=");
    TEST(txt_eq(a->sci.display, "1") && txt_eq(a->sci.text, "ans×3"));
    type(w, "1/3=");
    key(w, '1', IM_MOD_ALT);
    type(w, "*3=");
    TEST(txt_eq(a->shown, "1"));
    type(w, "2+3");
    key(w, '2', IM_MOD_ALT);
    TEST(txt_eq(a->sci.display, "3"));
    type(w, "7=");
    key(w, '1', IM_MOD_ALT);
    TEST(txt_eq(a->shown, "3") && a->calc.pending == STD_OP_ADD);
    type(w, "=");
    TEST(txt_eq(a->shown, "5"));
    key(w, '2', IM_MOD_ALT);
    type(w, "3+");
    key(w, '3', IM_MOD_ALT);
    type(w, "4");
    TEST(txt_eq(a->prog.display, "4"));
    key(w, '4', IM_MOD_ALT);
    TEST(a->page == DATE_PAGE);
    type(w, "9");
    TEST(txt_eq(a->prog.display, "4") && txt_eq(a->sci.text, "3+"));
    key(w, '1', IM_MOD_ALT);
    TEST(txt_eq(a->shown, "5"));
    type(w, "8");
    key(w, '2', IM_MOD_ALT);
    TEST(txt_eq(a->sci.text, "3+"));
    type(w, "9=");
    TEST(txt_eq(a->sci.display, "12"));
    click(w, PAGE_ACTION);
    TEST(a->sci.angle == ANGLE_RAD);
    point(w, PAGE_ACTION, IM_TOUCH_DOWN);
    point(w, PAGE_ACTION, IM_TOUCH_CANCEL);
    point(w, PAGE_ACTION, IM_TOUCH_UP);
    TEST(a->sci.angle == ANGLE_RAD);
    key(w, 9, 0);
    key(w, 9, 0);
    key(w, 13, 0);
    TEST(a->focus == PAGE_ACTION && a->sci.angle == ANGLE_DEG);
    key(w, '1', IM_MOD_ALT);
    TEST(txt_eq(a->shown, "12"));
    point(w, MODE, IM_POINTER_DOWN);
    key(w, 27, 0);
    point(w, MODE, IM_POINTER_UP);
    TEST(a->command == NO_CONTROL && txt_eq(a->shown, "12"));
    click(w, MODE);
    TEST(a->command == MODE);
    key(w, 'H', IM_MOD_ALT);
    TEST(a->command == HISTORY && a->pane.open);
    key(w, 'H', IM_MOD_ALT);
    TEST(!a->pane.open);
    key(w, 9, 0);
    TEST(a->focus == MODE);
    key(w, 39, 0);
    TEST(a->focus == PAGE_ACTION);
    key(w, 32, 0);
    TEST(a->command == PAGE_ACTION);
    PadRect held;
    TEST(calculator_bounds(a, 8, &held));
    w->event(w, &(im_event){.kind = IM_TOUCH_DOWN, .x = held.x + 1, .y = held.y + 1, .pointer_id = 42});
    TEST(a->pointer == 42 && a->down == 8);
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = '8'});
    key(w, '2', IM_MOD_ALT);
    TEST(a->down == NO_CONTROL && a->pointer == 0 && a->repeat_at == 0 && a->focus == NO_CONTROL);
    w->tick(w);
    w->event(w, &(im_event){.kind = IM_TOUCH_UP, .x = 295, .y = 210, .pointer_id = 42});
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = '8'});
    type(w, "8");
    TEST(a->sci.finished && txt_eq(a->sci.display, "12"));
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = '8'});
    type(w, "8=");
    TEST(txt_eq(a->sci.display, "8"));
    key(w, '1', IM_MOD_ALT);
    TEST(txt_eq(a->shown, "8"));
    /* Windows opens the system menu on Alt+Space whatever else is with. */
    uint32_t with[] = {0, IM_MOD_SHIFT, IM_MOD_CTRL, IM_MOD_SHIFT | IM_MOD_CTRL};
    for (size_t k = 0; k < sizeof with / sizeof *with; k++) {
        TEST(!w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 32, .mods = IM_MOD_ALT | with[k]}));
        TEST(!w->event(w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = 32, .mods = IM_MOD_ALT | with[k]}));
        w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 32, .mods = IM_MOD_ALT | with[k]});
    }
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = 18, .mods = IM_MOD_ALT});
    key(w, '2', IM_MOD_ALT);
    type(w, "6=");
    TEST(txt_eq(a->sci.display, "6"));
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = 18});
    key(w, '1', IM_MOD_ALT);
    type(w, "8=");
    key(w, '2', IM_MOD_ALT);
    key(w, '1', IM_MOD_ALT);
    type(w, "1/0=");
    TEST(a->calc.error == CALC_DIV_ZERO);
    key(w, '2', IM_MOD_ALT);
    TEST(txt_eq(a->sci.display, "8"));
    key(w, '1', IM_MOD_ALT);
    TEST(a->calc.error == CALC_DIV_ZERO);
    key(w, 27, 0);
    type(w, "91");
    a->focus = MODE;
    calc_fail_allocation(1, true);
    TEST(!calculator_switch(w, SCIENTIFIC_PAGE));
    calc_fail_allocation(0, false);
    TEST(a->page == STANDARD_PAGE && a->focus == MODE && txt_eq(a->sci.display, "8") &&
         txt_eq(a->shown, "91"));
    TEST(calculator_switch(w, SCIENTIFIC_PAGE) && txt_eq(a->sci.display, "91"));
    TEST(calculator_switch(w, STANDARD_PAGE));
    size_t bytes = calc_live_bytes();
    int windows = im_window_open_count();
    for (int i = 0; i < 500; i++) {
        TEST(calculator_switch(w, SCIENTIFIC_PAGE));
        TEST(calculator_switch(w, STANDARD_PAGE));
        TEST(calc_live_bytes() == bytes && im_window_open_count() == windows);
    }
    TEST(calculator_switch(w, CONVERTER_PAGE));
    im_canvas canvas = {.width = 360, .height = 499, .scale = 1, .pixels = im_alloc(360 * 499 * 4)};
    TEST(canvas.pixels != NULL);
    for (int i = 0; i < units_category_count(); i++) {
        a->category = i;
        if (canvas.pixels) w->paint(w, &canvas);
        TEST(txt_eq(a->row.items[2].name, i == 1 ? "Weight and mass" : units_category_name(i)));
    }
    im_free(canvas.pixels);
    TEST(calculator_switch(w, STANDARD_PAGE));
}

static uint32_t clock_ms, requested;
static bool refuse_frame, refuse_once;
static uint32_t test_time(void *ctx) {
    (void)ctx;
    return clock_ms;
}

static bool schedule(im_window *w, uint32_t delay) {
    (void)w;
    requested = delay;
    if (refuse_once) {
        refuse_once = false;
        return false;
    }
    return !refuse_frame;
}

static im_dirty_rect parts[IM_WINDOW_MAX_DIRTY_RECTS];
static int part_count;
static bool collect(im_window *w, int left, int top, int right, int bottom) {
    (void)w;
    if (part_count == IM_WINDOW_MAX_DIRTY_RECTS) return false;
    parts[part_count++] = (im_dirty_rect){left, top, right, bottom};
    return true;
}

static void print_part(const im_canvas *kept, const im_canvas *fresh) {
    int box[4] = {kept->width, kept->height, 0, 0};
    for (int y = 0; y < kept->height; y++)
        for (int x = 0; x < kept->width; x++)
            if (kept->pixels[y * kept->width + x] != fresh->pixels[y * kept->width + x]) {
                if (x < box[0]) box[0] = x;
                if (y < box[1]) box[1] = y;
                if (x > box[2]) box[2] = x;
                if (y > box[3]) box[3] = y;
            }
    im_text out = {0};
    im_add(&out, "wrong pixels in");
    for (int i = 0; i < 4; i++) {
        im_add(&out, " ");
        im_add_number(&out, (unsigned)box[i], 1);
    }
    im_add(&out, "\n");
    im_print(out.data);
    im_text_free(&out);
}

/* Draw what one input asked for over the last frame and the whole window beside it. Every pixel and every
 * described item must agree. Return the share of the window that was drawn, in thousandths and never less. */
static int whole; /* inputs that may draw the whole window */
static bool must_match; /* also when nothing was asked for, or the next input would paint over what is missing */
static int redraw(im_window *w, im_canvas *kept, im_canvas *fresh, bool handled) {
    Calculator *a = w->user;
    int64_t pixels = 0, window = (int64_t)kept->width * kept->height;
    kept->full_redraw = handled && !part_count;
    kept->dirty_rects = parts;
    kept->dirty_count = part_count;
    for (int i = 0; i < part_count; i++)
        pixels += (int64_t)(parts[i].right - parts[i].left) * (parts[i].bottom - parts[i].top);
    if (kept->full_redraw) pixels = window;
    if (!pixels && !must_match) return 0;
    a->background.drawn = 0;
    if (pixels) w->paint(w, kept);
    pixels = a->background.drawn; /* what was drawn, whatever was asked for */
    int count = a->body_count;
    RowItem body[sizeof a->body / sizeof *a->body];
    memcpy(body, a->body, sizeof body);
    im_fixed scroll = a->scroll, overflow = a->overflow;
    w->paint(w, fresh);
    TEST(!a->failed && count == a->body_count && scroll == a->scroll && overflow == a->overflow);
    for (int i = 0; i < count; i++)
        TEST(body[i].name == a->body[i].name && body[i].ink == a->body[i].ink && body[i].fill == a->body[i].fill &&
             body[i].size == a->body[i].size && body[i].x == a->body[i].x && body[i].y == a->body[i].y);
    int wrong = 0;
    for (int64_t i = 0; i < window; i++) wrong += kept->pixels[i] != fresh->pixels[i];
    TEST(!wrong);
    if (wrong) print_part(kept, fresh);
    return (int)((pixels * 1000 + window - 1) / window);
}

/* The share in thousandths of the window that an input may draw: a press on one key, a hover or press, the same where
   it enters or leaves the result, whose box alone is 11 percent, and a release, a typed character and Backspace for the
   number, and beside it the keys that they switch on or off: a digit after an error lights ten of them. Only another
   page and a menu that opens or closes may draw everything. No other line holds a share. */
enum { ONE_KEY_SHARE = 40, KEY_SHARE = 80, RESULT_SHARE = 170, NUMBER_SHARE = 300, WHOLE = 1000,
       SMALL_RESULT_SHARE = 210 }; /* of the small window its result is 16 percent */

typedef struct Before {
    int hover, down, focus;
    unsigned revision;
    Page page;
    bool menu, pane, on[HISTORY + 1];
} Before;

/* The menu stays in memory after its first use, so only its depth says that it is open. */
static bool menu_open(const Calculator *a) {
    return a->result_menu && a->result_menu->menu.depth;
}

static Before before(const Calculator *a) {
    Before b = {.hover = a->hover, .down = a->down, .focus = a->focus, .revision = a->revision, .page = a->page,
                .menu = menu_open(a), .pane = a->pane.open};
    for (int i = 0; i <= HISTORY; i++) b.on[i] = calculator_enabled(a, i);
    return b;
}

static int allowed(const Calculator *a, const im_event *e, const Before *b, int64_t window) {
    if (b->page != a->page || b->menu != menu_open(a) || b->pane != a->pane.open) return WHOLE;
    if (b->menu) return KEY_SHARE;
    if (e->kind != IM_POINTER_UP && e->kind != IM_TOUCH_UP && e->kind != IM_TEXT_INPUT && e->kind != IM_KEY_DOWN)
        return (b->hover == RESULT) != (a->hover == RESULT) || (b->down == RESULT) != (a->down == RESULT) ||
               (b->focus == RESULT) != (a->focus == RESULT)
                   ? a->page == SMALL_PAGE ? SMALL_RESULT_SHARE : RESULT_SHARE : KEY_SHARE;
    int64_t switched = 0;
    for (int i = 0; i < RESULT; i++) {
        if (b->on[i] == calculator_enabled(a, i)) continue;
        Area box = calculator_extent(a, i);
        switched += (int64_t)(box.right - box.left) * (box.bottom - box.top);
    }
    return NUMBER_SHARE + (int)((switched * 1000 + window - 1) / window);
}

/* Every input goes through here, so none escapes its share or the comparison with a whole redraw. */
static int fed(im_window *w, im_canvas *kept, im_canvas *fresh, im_event e) {
    Calculator *a = w->user;
    Before b = before(a);
    part_count = 0;
    bool handled = w->event(w, &e);
    int most = allowed(a, &e, &b, (int64_t)kept->width * kept->height);
    whole += most == WHOLE;
    must_match = b.hover != a->hover || b.down != a->down || b.focus != a->focus || b.revision != a->revision || b.menu;
    int share = redraw(w, kept, fresh, handled);
    must_match = false;
    TEST(share <= most);
    if (share > most) {
        im_text out = {0};
        im_add_number(&out, (unsigned)share, 1);
        im_add(&out, " thousandths of the window instead of ");
        im_add_number(&out, (unsigned)most, 1);
        im_add(&out, "\n");
        im_print(out.data);
        im_text_free(&out);
    }
    return share;
}

static int aimed(im_window *w, im_canvas *kept, im_canvas *fresh, int index, im_event_kind kind) {
    PadRect r;
    TEST(calculator_bounds(w->user, index, &r));
    return fed(w, kept, fresh, (im_event){.kind = kind, .pointer_kind = IM_POINTER_KIND_MOUSE,
               .mouse_button = kind == IM_POINTER_MOVE ? IM_MOUSE_BUTTON_NONE : IM_MOUSE_BUTTON_PRIMARY,
               .x = r.x + r.w / 2, .y = r.y + r.h / 2});
}

/* Type characters, Escape and Backspace. */
static void typed(im_window *w, im_canvas *kept, im_canvas *fresh, const char *text) {
    for (; *text; text++) {
        bool key = *text == 27 || *text == 8;
        im_event e = {.kind = key ? IM_KEY_DOWN : IM_TEXT_INPUT};
        if (key) e.key = *text;
        else e.codepoint = (uint32_t)*text;
        fed(w, kept, fresh, e);
        e.kind = IM_KEY_UP;
        if (key) fed(w, kept, fresh, e);
    }
}

/* A press by mouse, finger or pen that moves a little on the key before it ends. */
static void pressed_by(im_window *w, im_canvas *kept, im_canvas *fresh, int index, int device) {
    const im_pointer_kind kinds[] = {IM_POINTER_KIND_MOUSE, IM_POINTER_KIND_TOUCH, IM_POINTER_KIND_PEN};
    PadRect r;
    TEST(calculator_bounds(w->user, index, &r));
    bool mouse = !device;
    im_event e = {.pointer_kind = kinds[device], .pointer_id = mouse ? 0 : 7, .x = r.x + r.w / 2, .y = r.y + r.h / 2};
    if (mouse) e.mouse_button = IM_MOUSE_BUTTON_PRIMARY;
    e.kind = mouse ? IM_POINTER_DOWN : IM_TOUCH_DOWN;
    fed(w, kept, fresh, e);
    e.kind = mouse ? IM_POINTER_MOVE : IM_TOUCH_MOVE;
    fed(w, kept, fresh, e);
    TEST(((Calculator *)w->user)->hover == (mouse ? index : NO_CONTROL)); /* a finger or pen does not hover */
    e.x++;
    TEST(fed(w, kept, fresh, e) == 0);
    e.kind = mouse ? IM_POINTER_UP : IM_TOUCH_UP;
    fed(w, kept, fresh, e);
    TEST(((Calculator *)w->user)->down == NO_CONTROL);
}

/* The SDK draws the whole window after a change of its size, scale, colours or activation, whatever parts wait. */
static void compare_new(im_window *w, im_canvas *kept, im_canvas *fresh) {
    Calculator *a = w->user;
    TEST(part_count > 0);
    im_dirty_rect waiting[IM_WINDOW_MAX_DIRTY_RECTS];
    memcpy(waiting, parts, sizeof waiting);
    int count = part_count;
    part_count = 0;
    redraw(w, kept, fresh, true);
    /* A background of the old look would be in both pictures, so draw one more without any that was kept. */
    calculator_background_free(&a->background, im_host_allocator(&a->host));
    w->paint(w, fresh);
    int wrong = 0;
    for (int i = 0; i < kept->width * kept->height; i++) wrong += kept->pixels[i] != fresh->pixels[i];
    TEST(!wrong);
    /* The parts that waited are drawn once more and change nothing. */
    memcpy(parts, waiting, sizeof waiting);
    part_count = count;
    redraw(w, kept, fresh, false);
}

static void change(im_window *w, im_canvas *kept, im_canvas *fresh, im_event_kind kind) {
    w->event(w, &(im_event){.kind = kind, .active = w->active});
    compare_new(w, kept, fresh);
}

/* Leave a part to be drawn. */
static void leave_waiting(im_window *w) {
    part_count = 0;
    w->event(w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '4'});
    TEST(part_count > 0);
}

/* Nothing but the asked part may reach the window, and no memory for the background changes no pixel. */
static size_t background_size;
static int spared; /* the layer of a translucent window has the same size and comes first */
static void *refuse_background(void *ctx, size_t bytes) {
    return bytes == background_size && --spared < 0 ? NULL : allocate(ctx, bytes);
}
static void kept_background(im_window *w, im_canvas *kept, im_canvas *fresh) {
    Calculator *a = w->user;
    int count = kept->width * kept->height;
    part_count = 0;
    redraw(w, kept, fresh, true);
    for (int i = 0; i < count; i++) kept->pixels[i] = 0xff123456;
    parts[0] = (im_dirty_rect){30, 300, 130, 360};
    kept->full_redraw = false;
    kept->dirty_rects = parts;
    kept->dirty_count = 1;
    w->paint(w, kept);
    int outside = 0, inside = 0;
    for (int i = 0; i < count; i++) {
        int x = i % kept->width, y = i / kept->width;
        bool in = x >= 30 && x < 130 && y >= 300 && y < 360;
        if (in) inside += kept->pixels[i] != fresh->pixels[i];
        else outside += kept->pixels[i] != 0xff123456;
    }
    TEST(!outside && !inside);
    bool gradient = w->active && a->theme != FOLLOW_SYSTEM; /* contrast and an inactive window are plain */
    kept->full_redraw = true;
    allocate = a->host.alloc;
    background_size = (size_t)count * sizeof(uint32_t);
    for (int failing = 1; failing >= 0; failing--) {
        calculator_background_free(&a->background, im_host_allocator(&a->host));
        spared = a->background.through;
        if (failing) a->host.alloc = refuse_background;
        w->paint(w, kept);
        a->host.alloc = allocate;
        TEST(!a->failed && !a->background.pixels == (failing || !gradient));
        int wrong = 0;
        for (int i = 0; i < count; i++) wrong += kept->pixels[i] != fresh->pixels[i];
        TEST(!wrong);
    }
    /* Without the layer too, the window is opaque and still drawn. */
    bool through = a->background.through;
    calculator_background_free(&a->background, im_host_allocator(&a->host));
    spared = 0;
    a->host.alloc = refuse_background;
    w->paint(w, kept);
    a->host.alloc = allocate;
    int clear = 0;
    for (int i = 0; i < count; i++) clear += w->backdrop_active && kept->pixels[i] >> 24 != 255;
    TEST(!a->failed && !a->background.through && !clear);
    w->paint(w, kept);
    TEST(a->background.through == through && a->background.mixed == through);
}

static bool take_size(im_window *w, int width, int height) { return (void)w, (void)width, (void)height, true; }

/* A larger and a smaller window at the same scale. Windows gives it new pixels and draws them all. */
static void resized(im_window *w, const im_canvas *usual) {
    const int sizes[][2] = {{100, 140}, {70, 0}, {0, 90}};
    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        im_canvas kept = {.width = usual->width, .height = usual->height, .scale = usual->scale}, fresh;
        kept.width += (int)((float)sizes[i][0] * usual->scale);
        kept.height += (int)((float)sizes[i][1] * usual->scale);
        size_t size = (size_t)kept.width * kept.height * sizeof(uint32_t);
        fresh = kept;
        kept.pixels = im_alloc(size);
        fresh.pixels = im_alloc(size);
        TEST(kept.pixels && fresh.pixels);
        if (kept.pixels && fresh.pixels) {
            leave_waiting(w);
            compare_new(w, &kept, &fresh);
            for (int key = 13; key <= 14; key++) aimed(w, &kept, &fresh, key, IM_POINTER_MOVE);
            aimed(w, &kept, &fresh, 14, IM_POINTER_DOWN);
            aimed(w, &kept, &fresh, 14, IM_POINTER_UP);
            /* The mouse rests on 7 while a finger goes from 9 straight to 1: never three keys in one picture. */
            aimed(w, &kept, &fresh, 13, IM_POINTER_MOVE);
            const int steps[] = {15, 21, 21};
            const im_event_kind kinds[] = {IM_TOUCH_DOWN, IM_TOUCH_MOVE, IM_TOUCH_UP};
            for (int step = 0; step < 3; step++) {
                PadRect r;
                TEST(calculator_bounds(w->user, steps[step], &r));
                fed(w, &kept, &fresh, (im_event){.kind = kinds[step], .pointer_kind = IM_POINTER_KIND_TOUCH,
                    .pointer_id = 7, .x = r.x + r.w / 2, .y = r.y + r.h / 2});
                TEST(((Calculator *)w->user)->hover == (step ? NO_CONTROL : 13));
            }
            TEST(((Calculator *)w->user)->down == NO_CONTROL);
        }
        im_free(kept.pixels);
        im_free(fresh.pixels);
    }
}

/* Both pictures of a comparison come from one painter, so the look of a press is held to the design here: 97 percent of
   the size and 86 percent of the brightness. An inactive window has one flat colour behind its keys. */
static void pressed_look(im_window *w, im_canvas *canvas) {
    Calculator *a = w->user;
    PadRect r;
    TEST(calculator_bounds(a, 14, &r));
    const uint32_t *row = canvas->pixels + (size_t)(r.y + r.h / 2) * canvas->width + r.x;
    canvas->full_redraw = true;
    im_event e = {.kind = IM_POINTER_MOVE, .pointer_kind = IM_POINTER_KIND_MOUSE, .x = r.x + r.w / 2,
                  .y = r.y + r.h / 2};
    w->event(w, &e);
    w->paint(w, canvas);
    int less = r.w * 3 / 200; /* what each side loses of the width */
    uint32_t around = row[-12], hover = row[less + 9];
    TEST(less >= 3 && row[1] == hover && hover != around && row[r.w - 2] == hover);
    e.kind = IM_POINTER_DOWN;
    e.mouse_button = IM_MOUSE_BUTTON_PRIMARY;
    w->event(w, &e);
    w->paint(w, canvas);
    uint32_t down = row[less + 9];
    TEST(row[less - 2] == around && row[r.w - less + 1] == around && row[less + 2] == down && down != around);
    for (int shift = 0; shift < 24; shift += 8) {
        int difference = (int)(down >> shift & 255) * 100 - (int)(hover >> shift & 255) * 86;
        TEST(difference >= -150 && difference <= 150);
    }
    e.kind = IM_POINTER_CANCEL;
    w->event(w, &e);
}

/* Every input of a person. Each is compared with a whole redraw. */
/* What a person does in the open menu draws the menu alone, and what changes nothing draws nothing. */
static void in_menu(im_window *w, im_canvas *kept, im_canvas *fresh, bool plain) {
    Calculator *a = w->user;
    im_rect box = a->result_menu->menu.levels[0]->bounds;
    int x = (int)((int64_t)(box.left + box.right) / 2 * a->dpi / 96 / IM_ONE);
    int y = (int)((int64_t)(box.top + box.bottom) / 2 * a->dpi / 96 / IM_ONE);
    im_event e = {.kind = IM_POINTER_MOVE, .pointer_kind = IM_POINTER_KIND_MOUSE, .x = x, .y = y};
    int before_it = whole;
    TEST(fed(w, kept, fresh, e) > 0 || plain);
    e.x++;
    TEST(fed(w, kept, fresh, e) == 0);
    e.kind = IM_POINTER_DOWN;
    e.mouse_button = IM_MOUSE_BUTTON_PRIMARY;
    TEST(fed(w, kept, fresh, e) > 0);
    e.kind = IM_POINTER_CANCEL;
    fed(w, kept, fresh, e);
    e.kind = IM_POINTER_MOVE;
    e.mouse_button = IM_MOUSE_BUTTON_NONE;
    fed(w, kept, fresh, e);
    e.x = e.y = 1; /* out of it, over the page */
    TEST(fed(w, kept, fresh, e) > 0);
    e.x++;
    TEST(fed(w, kept, fresh, e) == 0 && a->hover == NO_CONTROL);
    const int keys[] = {40, 38, 36, 35, 40};
    for (int i = 0; i < 5; i++) {
        part_count = 0;
        im_event down = {.kind = IM_KEY_DOWN, .key = keys[i], .mods = i == 4 ? IM_MOD_ALT : 0};
        TEST(w->event(w, &down) && part_count == 1);
        TEST(redraw(w, kept, fresh, true) <= KEY_SHARE);
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = keys[i]});
    }
    TEST(menu_open(a) && whole == before_it);
}

static void inputs(im_window *w, im_canvas *kept, im_canvas *fresh, bool plain) {
    Calculator *a = w->user;
    whole = 0;
    for (int i = 0; i <= HISTORY; i++) {
        if (i > calculator_last_key(a) && i < RESULT) continue;
        if ((i == SCI_UNDO || i == SCI_REDO) && a->page != SCIENTIFIC_PAGE) continue;
        aimed(w, kept, fresh, i, IM_POINTER_MOVE);
        TEST(aimed(w, kept, fresh, i, IM_POINTER_MOVE) == 0);
    }
    /* Neighbouring keys: the keys alone, then a press, and a digit with its number. */
    aimed(w, kept, fresh, 13, IM_POINTER_MOVE);
    aimed(w, kept, fresh, 14, IM_POINTER_MOVE);
    TEST(aimed(w, kept, fresh, 14, IM_POINTER_DOWN) <= ONE_KEY_SHARE);
    aimed(w, kept, fresh, 14, IM_POINTER_UP);
    /* What is described changes with what is drawn. */
    TEST(!txt_eq(a->shown, "0"));
    aimed(w, kept, fresh, 13, IM_POINTER_MOVE);
    uint32_t rest = a->body[a->readouts + 14].fill;
    aimed(w, kept, fresh, 14, IM_POINTER_MOVE);
    TEST(plain || rest != a->body[a->readouts + 14].fill);
    /* A press that is cancelled, touch and pen, and several inputs before one picture. */
    aimed(w, kept, fresh, 14, IM_POINTER_DOWN);
    fed(w, kept, fresh, (im_event){.kind = IM_POINTER_CANCEL, .pointer_kind = IM_POINTER_KIND_MOUSE});
    TEST(a->down == NO_CONTROL);
    PadRect digit;
    TEST(calculator_bounds(a, 14, &digit));
    im_event contact = {.pointer_id = 7, .x = digit.x + 9, .y = digit.y + 9};
    for (int kind = 0; kind < 2; kind++) {
        contact.pointer_kind = kind ? IM_POINTER_KIND_PEN : IM_POINTER_KIND_TOUCH;
        contact.kind = IM_TOUCH_DOWN;
        fed(w, kept, fresh, contact);
        contact.kind = IM_TOUCH_CANCEL;
        fed(w, kept, fresh, contact);
    }
    part_count = 0;
    for (const char *several = "7+8"; *several; several++)
        w->event(w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = (uint32_t)*several});
    TEST(redraw(w, kept, fresh, true) <= NUMBER_SHARE); /* the same readouts, so they are drawn once */
    TEST(txt_eq(a->shown, "8"));
    /* A press takes the focus from the result. */
    a->focus = RESULT;
    part_count = 0;
    redraw(w, kept, fresh, true);
    aimed(w, kept, fresh, 14, IM_POINTER_MOVE);
    int between = aimed(w, kept, fresh, 13, IM_POINTER_MOVE); /* the keys alone, whatever has the focus */
    TEST(a->focus == RESULT && between > 0 && between <= KEY_SHARE);
    aimed(w, kept, fresh, 14, IM_POINTER_MOVE);
    aimed(w, kept, fresh, 14, IM_POINTER_DOWN);
    TEST(a->focus != RESULT);
    fed(w, kept, fresh, (im_event){.kind = IM_POINTER_CANCEL, .pointer_kind = IM_POINTER_KIND_MOUSE});
    typed(w, kept, fresh, "9\b");
    /* Every control by mouse, finger and pen, also those that end in an error and the next one that ends it. */
    for (int device = 0; device < 3; device++)
        for (int i = 0; i <= HISTORY; i++) {
            if (i > calculator_last_key(a) && i < RESULT) continue;
            if ((i == SCI_UNDO || i == SCI_REDO) && a->page != SCIENTIFIC_PAGE) continue;
            pressed_by(w, kept, fresh, i, device);
            if (i == HISTORY && a->pane.open) pressed_by(w, kept, fresh, HISTORY, device);
            if (i != PAGE_ACTION) continue;
            TEST(a->page == SMALL_PAGE);
            pressed_by(w, kept, fresh, i, device);
            TEST(a->page == STANDARD_PAGE);
        }
    /* What changes nothing draws no more than the number: a clear or Backspace on 0 and a digit too many. A key that is
       off draws nothing at all. */
    typed(w, kept, fresh, "\033\033\b12345678901234567890");
    typed(w, kept, fresh, "\0331/0=");
    TEST(!calculator_enabled(a, 11));
    aimed(w, kept, fresh, 11, IM_POINTER_MOVE);
    TEST(aimed(w, kept, fresh, 11, IM_POINTER_DOWN) == 0 && aimed(w, kept, fresh, 11, IM_POINTER_UP) == 0);
    /* Long numbers with their scroll, an error and its end, and focus on each control. */
    typed(w, kept, fresh, "\0331234567890123456789+2-3*4\0331/0=5\0331/3=");
    int steps[] = {37, 37, 39, 36, 35, 9, 9, 9, 9, 9, 39, 9, 40, 40, 39, 38};
    for (size_t i = 0; i < sizeof steps / sizeof *steps; i++) {
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = steps[i]});
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = steps[i]});
    }
    /* A notice comes and goes through the timer, and a held digit repeats. */
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = 'C', .mods = IM_MOD_CTRL});
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = 'C'});
    TEST(a->notice != NULL);
    clock_ms += 1300;
    part_count = 0;
    calculator_tick(w);
    TEST(!a->notice && redraw(w, kept, fresh, false) <= NUMBER_SHARE);
    aimed(w, kept, fresh, 14, IM_POINTER_DOWN);
    clock_ms += 500;
    part_count = 0;
    calculator_tick(w);
    TEST(a->repeated && part_count == 1 && redraw(w, kept, fresh, false) <= NUMBER_SHARE);
    aimed(w, kept, fresh, 14, IM_POINTER_UP);
    /* Windows can ask for a part itself, also below an open menu. */
    a->focus = RESULT;
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = 0x5d});
    TEST(a->result_menu && a->result_menu->menu.depth);
    parts[0] = (im_dirty_rect){37, 91, 301, 333};
    part_count = 1;
    redraw(w, kept, fresh, false);
    in_menu(w, kept, fresh, plain);
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = 27});
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = 27});
    fed(w, kept, fresh, (im_event){.kind = IM_POINTER_LEAVE, .pointer_kind = IM_POINTER_KIND_MOUSE});
    a->focus = NO_CONTROL;
    /* Another page and back. */
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = '2', .mods = IM_MOD_ALT});
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = '2'});
    TEST(a->page != STANDARD_PAGE);
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = '1', .mods = IM_MOD_ALT});
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = '1'});
    TEST(a->page == STANDARD_PAGE);
    /* Only a menu that opens and closes, a page and back, history pane opened and closed by 3 devices, and 3 times the small window and back. */
    TEST(whole == 16);
}

/* The small window draws no more than it has to either, and the keys it leaves out work from the keyboard. */
static void small_inputs(im_window *w, im_canvas *kept, im_canvas *fresh, bool plain) {
    Calculator *a = w->user;
    part_count = 0;
    redraw(w, kept, fresh, true);
    TEST(!part_count);
    whole = 0;
    int count = pad_count(PAD_SMALL);
    for (int i = 0; i <= count; i++) {
        int control = i == count ? RESULT : i;
        aimed(w, kept, fresh, control, IM_POINTER_MOVE);
        TEST(aimed(w, kept, fresh, control, IM_POINTER_MOVE) == 0);
    }
    for (int device = 0; device < 3; device++)
        for (int i = 0; i <= count; i++) pressed_by(w, kept, fresh, i == count ? RESULT : i, device);
    typed(w, kept, fresh, "\0331234567890123456789+2-3*4\0331/0=5\0331/3=\03350%\b9");
    for (int i = 0; i < count + 4; i++) {
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = 9});
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = 9});
    }
    a->focus = 0;
    part_count = 0;
    redraw(w, kept, fresh, true);
    int steps[] = {39, 39, 40, 40, 37, 38, 40, 40, 40, 40};
    for (size_t i = 0; i < sizeof steps / sizeof *steps; i++) {
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = steps[i]});
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = steps[i]});
        TEST(a->focus >= 0 && a->focus < count);
    }
    /* A number that is too long gets smaller, and then it moves. */
    a->focus = NO_CONTROL;
    part_count = 0;
    redraw(w, kept, fresh, true);
    typed(w, kept, fresh, "\0331/3=");
    TEST(a->overflow > 0 && a->scroll == a->overflow); /* a result shows its first digits */
    const struct { int key; bool start, end; } moves[] = {{39, false, false}, {36, true, false}, {37, true, false},
                                                          {35, false, true}};
    for (size_t i = 0; i < sizeof moves / sizeof *moves; i++) {
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = moves[i].key});
        fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = moves[i].key});
        TEST((a->scroll == a->overflow) == moves[i].start && (a->scroll == 0) == moves[i].end);
    }
    TEST(!whole && a->page == SMALL_PAGE);
    a->focus = RESULT;
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = 0x5d});
    TEST(menu_open(a));
    in_menu(w, kept, fresh, plain);
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_DOWN, .key = 27});
    fed(w, kept, fresh, (im_event){.kind = IM_KEY_UP, .key = 27});
    TEST(whole == 2 && a->page == SMALL_PAGE); /* only the menu that opens and closes */
}

/* Light, dark or contrast. */
static void dress(im_window *w, int theme) {
    im_appearance_defaults(&system_style);
    system_style.transparency_enabled = true;
    ((Calculator *)w->user)->theme = theme == 0 ? FORCE_LIGHT : theme == 1 ? FORCE_DARK : FOLLOW_SYSTEM;
    if (theme == 2) TEST(contrast(NULL, &system_style) == IM_HOST_OK);
}

/* Other text, other colours, another backdrop and another activation at the same size, each with a part waiting. */
static void changes(im_window *w, im_canvas *kept, im_canvas *fresh, int theme) {
    for (int i = 1; i <= 3; i++) {
        leave_waiting(w);
        dress(w, (theme + i) % 3);
        change(w, kept, fresh, IM_THEME_CHANGED);
    }
    for (int back = 0; back < 2; back++) {
        leave_waiting(w);
        w->backdrop_active = !w->backdrop_active;
        change(w, kept, fresh, IM_THEME_CHANGED);
    }
    for (int large = 1; large >= 0; large--) {
        leave_waiting(w);
        system_style.text_scale_percent = large ? 200 : 100;
        change(w, kept, fresh, IM_THEME_CHANGED);
    }
    for (int back = 0; back < 2; back++) {
        leave_waiting(w);
        system_style.transparency_enabled = back;
        change(w, kept, fresh, IM_THEME_CHANGED);
        leave_waiting(w);
        w->active = !w->active;
        change(w, kept, fresh, IM_WINDOW_ACTIVE_CHANGED);
    }
}

/* The first picture of a new window is the whole keypad: it equals the next whole one, each control has ink, and
   nothing is asked for to finish it. */
static void first_picture(im_window *w, im_canvas *kept, im_canvas *fresh) {
    part_count = 0;
    redraw(w, kept, fresh, true);
    TEST(!part_count);
    int seen = 0;
    for (int i = 0; i <= RESULT; i++) {
        PadRect r;
        if (!calculator_enabled(w->user, i) || !calculator_bounds(w->user, i, &r)) continue;
        int least = 255, most = 0;
        int edge = r.h / 6; /* the border and the round corners are no ink */
        for (int y = r.y + edge; y < r.y + r.h - edge; y++)
            for (int x = r.x + edge; x < r.x + r.w - edge; x++) {
                int green = kept->pixels[y * kept->width + x] >> 8 & 255;
                if (green < least) least = green;
                if (green > most) most = green;
            }
        TEST(most - least >= 40);
        seen++;
    }
    TEST(seen >= 24);
}

static bool mem_redraw_mon(unsigned index, im_monitor *out) {
    if (index != 0 || !out) return false;
    *out = (im_monitor){.x = 0, .y = 0, .width = 1920, .height = 1080, .refresh_hz = 60};
    return true;
}

static im_number_format regional;
static im_host_result read_region(void *ctx, im_number_format *out);

static bool s33_sched_fail(im_window *w, uint32_t delay) {
    (void)w;
    (void)delay;
    return false;
}

static uint32_t s33_now_ms(void *ctx) {
    (void)ctx;
    return clock_ms;
}

/* Redraw check for Scientific live preview across appearance, change, suppression, scroll,
 * toggle, DEG/RAD, regional format, grouping, notice expiry, and Equals commit. */
static void scientific_live_preview_redraw_check(int theme, int scale) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.appearance = appearance;
    a.host.now_ms = s33_now_ms;
    a.schedule = schedule;
    a.invalidate = collect;
    dress(&w, theme);
    a.dpi = 96 * scale / 100;
    a.width = (pages[SCIENTIFIC_PAGE].width * scale + 50) / 100;
    a.height = (pages[SCIENTIFIC_PAGE].height * scale + 50) / 100;
    im_canvas kept = {.width = a.width, .height = a.height, .scale = (float)scale / 100};
    size_t sz = (size_t)kept.width * kept.height * sizeof(uint32_t);
    kept.pixels = im_alloc(sz);
    im_canvas fresh = kept;
    fresh.pixels = im_alloc(sz);
    TEST(kept.pixels && fresh.pixels);
    if (kept.pixels && fresh.pixels) {
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        part_count = 0;
        kept.full_redraw = true;
        w.paint(&w, &kept);
        kept.full_redraw = false;
        /* Appearance */
        part_count = 0;
        type(&w, "2+3");
        TEST(txt_eq(a.expression, "= 5"));
        redraw(&w, &kept, &fresh, true);
        /* Equal-length value change */
        part_count = 0;
        key(&w, 8, 0);
        type(&w, "4");
        TEST(txt_eq(a.expression, "= 6"));
        redraw(&w, &kept, &fresh, true);
        /* Incomplete disappearance */
        part_count = 0;
        key(&w, 8, 0);
        TEST(a.expression[0] == 0);
        redraw(&w, &kept, &fresh, true);
        /* Correction recovery */
        part_count = 0;
        type(&w, "5");
        TEST(txt_eq(a.expression, "= 7"));
        redraw(&w, &kept, &fresh, true);
        /* Clipped long preview scroll (wide regional grouping overflows at minimum 11 DIP) */
        im_number_format_default(&regional);
        regional.primary_group = 1;
        regional.secondary_group = 1;
        txt_set(regional.grouping_sep, sizeof regional.grouping_sep, " , ");
        a.host.number_format = read_region;
        w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
        key(&w, 27, 0);
        type(&w, "-12345678901234567890123456789012-1");
        part_count = 0;
        kept.full_redraw = true;
        w.paint(&w, &kept);
        kept.full_redraw = false;
        TEST(a.preview_overflow > 0);
        part_count = 0;
        key(&w, 39, IM_MOD_CTRL | IM_MOD_SHIFT);
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        key(&w, 37, IM_MOD_CTRL | IM_MOD_SHIFT);
        redraw(&w, &kept, &fresh, true);
        im_number_format_default(&regional);
        w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
        a.host.number_format = NULL;
        part_count = 0;
        kept.full_redraw = true;
        w.paint(&w, &kept);
        kept.full_redraw = false;
        /* Grouping toggle */
        part_count = 0;
        calculator_set_grouping(&w, false);
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        calculator_set_grouping(&w, true);
        redraw(&w, &kept, &fresh, true);
        /* Disable and re-enable */
        part_count = 0;
        calculator_set_live_preview(&w, false);
        TEST(a.expression[0] == 0);
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        calculator_set_live_preview(&w, true);
        TEST(a.expression[0] != 0);
        redraw(&w, &kept, &fresh, true);
        /* DEG/RAD flip */
        part_count = 0;
        key(&w, 27, 0);
        type(&w, "sin(30)");
        TEST(txt_eq(a.expression, "= 0.5"));
        redraw(&w, &kept, &fresh, true);
        PadRect ar;
        TEST(calculator_bounds(&a, PAGE_ACTION, &ar));
        part_count = 0;
        w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                .pointer_id = 1, .x = ar.x + ar.w / 2, .y = ar.y + ar.h / 2});
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                .pointer_id = 1, .x = ar.x + ar.w / 2, .y = ar.y + ar.h / 2});
        TEST(a.sci.angle == ANGLE_RAD && !txt_eq(a.expression, "= 0.5"));
        redraw(&w, &kept, &fresh, true);
        /* Notice show and expiry (COPIED and COPY_FAILED) */
        part_count = 0;
        calculator_message(&w, COPIED, "Copied");
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        clock_ms += 1000;
        w.tick(&w);
        TEST(!a.notice && a.expression[0] != 0);
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        calculator_message(&w, COPY_FAILED, "Copy failed");
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        clock_ms += 1500;
        w.tick(&w);
        TEST(!a.notice && a.expression[0] != 0);
        redraw(&w, &kept, &fresh, true);
        /* Equals commit */
        part_count = 0;
        type(&w, "=");
        TEST(a.sci.finished);
        redraw(&w, &kept, &fresh, true);
    }
    im_free(kept.pixels);
    im_free(fresh.pixels);
    calculator_free(&a);
}


/* Redraw check for docked Memory pane per-entry arithmetic reveal, focus, update, undo, and error disable. */
static void memory_arith_redraw_check(int theme, int scale) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.appearance = appearance;
    a.host.now_ms = test_time;
    a.schedule = schedule;
    a.invalidate = collect;
    a.get_monitor = mem_redraw_mon;
    dress(&w, theme);
    a.dpi = 96 * scale / 100;
    a.width = 720 * scale / 100;
    a.height = 500 * scale / 100;
    im_canvas kept = {.width = a.width, .height = a.height, .scale = (float)scale / 100};
    size_t sz = (size_t)kept.width * kept.height * sizeof(uint32_t);
    kept.pixels = im_alloc(sz);
    im_canvas fresh = kept;
    fresh.pixels = im_alloc(sz);
    TEST(kept.pixels && fresh.pixels);
    if (kept.pixels && fresh.pixels) {
        Num n10 = num_from_i64(10);
        TEST(memory_write_places(a.calc.memory, MEM_STORE, 0, &n10, 0) == CALC_OK);
        num_free(&n10);
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        a.pane.open = true;
        a.pane.docked = true;
        a.pane.tab = PANE_TAB_MEMORY;
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ENTRY;
        a.pane.focus_index = 0;
        a.pane.actions_index = -1;
        a.pane.focus_entry_id = memory_id(a.calc.memory, 0);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        /* Seed baseline full paint. */
        part_count = 0;
        kept.full_redraw = true;
        w.paint(&w, &kept);
        kept.full_redraw = false;
        type(&w, "2");
        redraw(&w, &kept, &fresh, true);
        /* Step 1: Left from entry reveals action strip on Remove. */
        w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 37});
        w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 37});
        redraw(&w, &kept, &fresh, true);
        /* Step 2: Left x3 moves focus to Copy, M-, M+. */
        for (int k = 0; k < 3; k++) {
            w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 37});
            w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 37});
            redraw(&w, &kept, &fresh, true);
        }
        /* Step 3: Enter runs M+ updating memory entry. */
        w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 13});
        w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 13});
        redraw(&w, &kept, &fresh, true);
        /* Step 4: Ctrl+Z undoes memory update. */
        w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL});
        w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Z'});
        redraw(&w, &kept, &fresh, true);
        /* Step 5: Scientific error (1/0=) disables M+/M- while strip stays visible. */
        a.pane.has_focus = false;
        a.pane.focus_part = PANE_PART_NONE;
        a.pane.actions_index = 0;
        part_count = 0;
        kept.full_redraw = true;
        w.paint(&w, &kept);
        kept.full_redraw = false;
        w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
        w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 27});
        type(&w, "1/0=");
        TEST(side_pane_memory_arith_disabled(&a));
        redraw(&w, &kept, &fresh, true);
        /* Step 6: Esc clears error and re-enables M+/M- while strip stays visible. */
        w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
        w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 27});
        TEST(!side_pane_memory_arith_disabled(&a));
        redraw(&w, &kept, &fresh, true);
    }
    im_free(kept.pixels);
    im_free(fresh.pixels);
    calculator_free(&a);
}


static void partial_redraw(int theme) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.appearance = appearance;
    a.host.now_ms = test_time;
    a.schedule = schedule;
    a.invalidate = collect;
    a.set_minimum = a.set_client = take_size;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    const int scales[] = {100, 125, 200, 300, 150};
    int before = failures;
    /* With and without the backdrop, active and inactive, each at every scale. */
    for (int look = 0; look < 20 && failures == before; look++) {
        int scale = scales[look % 5];
        im_canvas kept = {.width = 320 * scale / 100, .height = (481 * scale + 50) / 100, .scale = (float)scale / 100};
        size_t size = (size_t)kept.width * kept.height * sizeof(uint32_t);
        kept.pixels = im_alloc(size);
        im_canvas fresh = kept;
        fresh.pixels = im_alloc(size);
        TEST(kept.pixels && fresh.pixels);
        if (kept.pixels && fresh.pixels) {
            dress(&w, theme);
            w.backdrop_active = !(look / 5 & 1);
            w.active = look / 5 < 2;
            if (look) change(&w, &kept, &fresh, look % 5 ? IM_DPI_CHANGED : IM_THEME_CHANGED);
            else first_picture(&w, &kept, &fresh);
            inputs(&w, &kept, &fresh, theme == 2);
            kept_background(&w, &kept, &fresh);
            changes(&w, &kept, &fresh, theme);
            if (!w.active && !w.backdrop_active && scale == 300 && theme < 2) pressed_look(&w, &kept);
            resized(&w, &kept);
            leave_waiting(&w); /* and back to the usual size */
            compare_new(&w, &kept, &fresh);
            leave_waiting(&w); /* for the next look */
        }
        im_free(kept.pixels);
        im_free(fresh.pixels);
    }
    calculator_free(&a);
    memory_arith_redraw_check(theme, 100);
    memory_arith_redraw_check(theme, 200);
    scientific_live_preview_redraw_check(theme, 100);
    scientific_live_preview_redraw_check(theme, 200);
    {
        /* §36: partial-vs-full redraw parity across Scientific diagnostic error entry, angle clear, and undo. */
        Calculator ea;
        im_window ew;
        if (calculator_init(&ea, &ew)) {
            ea.host.appearance = appearance;
            ea.host.now_ms = s33_now_ms;
            ea.schedule = schedule;
            ea.invalidate = collect;
            dress(&ew, theme);
            ea.dpi = 96;
            ea.width = pages[SCIENTIFIC_PAGE].width;
            ea.height = pages[SCIENTIFIC_PAGE].height;
            im_canvas kept = {.width = ea.width, .height = ea.height, .scale = 1.0f};
            size_t sz = (size_t)kept.width * kept.height * sizeof(uint32_t);
            kept.pixels = im_alloc(sz);
            im_canvas fresh = kept;
            fresh.pixels = im_alloc(sz);
            if (kept.pixels && fresh.pixels) {
                TEST(calculator_switch(&ew, SCIENTIFIC_PAGE));
                kept.full_redraw = true;
                ew.paint(&ew, &kept);
                kept.full_redraw = false;
                part_count = 0;
                type(&ew, "sin(30+)+2^3");
                part_count = 0;
                kept.full_redraw = true;
                ew.paint(&ew, &kept);
                kept.full_redraw = false;
                part_count = 0;
                key(&ew, 13, 0);
                TEST(txt_eq(ea.shown, "Enter a number after +"));
                TEST(part_count > 0);
                redraw(&ew, &kept, &fresh, true);
                part_count = 0;
                key(&ew, 37, 0);
                TEST(!ea.sci.error && ea.sci.error_diag.kind == SCI_DIAG_NONE);
                TEST(part_count > 0);
                redraw(&ew, &kept, &fresh, true);
                part_count = 0;
                key(&ew, 'Z', IM_MOD_CTRL);
                TEST(ea.sci.error == CALC_SYNTAX && txt_eq(ea.shown, "Enter a number after +"));
                TEST(part_count > 0);
                redraw(&ew, &kept, &fresh, true);
                part_count = 0;
                {
                    PadRect ar;
                    TEST(calculator_bounds(&ea, PAGE_ACTION, &ar));
                    bool hd = ew.event(&ew, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                                        .pointer_id = 7, .x = ar.x + ar.w / 2, .y = ar.y + ar.h / 2});
                    TEST(part_count > 0);
                    redraw(&ew, &kept, &fresh, hd);
                    part_count = 0;
                    bool hu = ew.event(&ew, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                                        .pointer_id = 7, .x = ar.x + ar.w / 2, .y = ar.y + ar.h / 2});
                    TEST(!ea.sci.error && ea.sci.error_diag.kind == SCI_DIAG_NONE);
                    redraw(&ew, &kept, &fresh, hu);
                }
            }
            im_free(kept.pixels);
            im_free(fresh.pixels);
            calculator_free(&ea);
        } else {
            TEST(false);
        }
    }
    {
        /* §37: partial-vs-full redraw parity for Programmer Keypad and Bits isolated carry changes and wrap reflow. */
        Calculator pa;
        im_window pw;
        if (calculator_init(&pa, &pw)) {
            pa.host.appearance = appearance;
            pa.host.now_ms = s33_now_ms;
            pa.schedule = schedule;
            pa.invalidate = collect;
            pa.set_minimum = pa.set_client = take_size;
            dress(&pw, theme);
            system_style.text_scale_percent = 100;
            pa.dpi = 96;
            pa.width = pages[PROGRAMMER_PAGE].width;
            pa.height = pages[PROGRAMMER_PAGE].height;
            im_canvas kept = {.width = pa.width, .height = pa.height, .scale = 1.0f};
            size_t sz = (size_t)kept.width * kept.height * sizeof(uint32_t);
            kept.pixels = im_alloc(sz);
            im_canvas fresh = kept;
            fresh.pixels = im_alloc(sz);
            if (kept.pixels && fresh.pixels) {
                TEST(calculator_switch(&pw, PROGRAMMER_PAGE));
                key(&pw, 116, 0); /* HEX */
                for (int fi = 0; fi < 3; fi++) key(&pw, 113, 0); /* BYTE */
                click(&pw, PROG_SIGNED); /* Unsigned */
                kept.full_redraw = true;
                pw.paint(&pw, &kept);
                kept.full_redraw = false;
                /* 0 -> FF+1= gives value 0 and Carry 1 (isolated carry change from initial 0 / Carry 0). */
                part_count = 0;
                type(&pw, "FF+1=");
                TEST(pa.prog.value == 0 && pa.prog.carry);
                redraw(&pw, &kept, &fresh, true);
                /* C gives value 0 and Carry 0 (same displayed result 0, carry changes 1 -> 0). */
                part_count = 0;
                key(&pw, 27, 0);
                TEST(pa.prog.value == 0 && !pa.prog.carry);
                redraw(&pw, &kept, &fresh, true);
                /* F3 and F4 persistent shift/rotate mode toggles match full paint pixel-for-pixel. */
                part_count = 0;
                key(&pw, 114, 0); /* F3 -> ASR */
                TEST(pa.prog_ui.shift_arithmetic && !pa.prog_ui.rotate_carry);
                redraw(&pw, &kept, &fresh, true);
                part_count = 0;
                key(&pw, 115, 0); /* F4 -> RCL/RCR */
                TEST(pa.prog_ui.shift_arithmetic && pa.prog_ui.rotate_carry);
                redraw(&pw, &kept, &fresh, true);
                part_count = 0;
                key(&pw, 114, 0); /* F3 -> » */
                TEST(!pa.prog_ui.shift_arithmetic && pa.prog_ui.rotate_carry);
                redraw(&pw, &kept, &fresh, true);
                part_count = 0;
                key(&pw, 115, 0); /* F4 -> ROL/ROR */
                TEST(!pa.prog_ui.shift_arithmetic && !pa.prog_ui.rotate_carry);
                redraw(&pw, &kept, &fresh, true);
                /* Bits view isolated carry change: FF+1= -> 0, Carry 1, then C -> 0, Carry 0. */
                click(&pw, PROG_VIEW_BITS);
                part_count = 0;
                type(&pw, "FF+1=");
                TEST(pa.prog_ui.bits_view && pa.prog.value == 0 && pa.prog.carry);
                redraw(&pw, &kept, &fresh, true);
                part_count = 0;
                key(&pw, 27, 0);
                TEST(pa.prog.value == 0 && !pa.prog.carry);
                redraw(&pw, &kept, &fresh, true);
                im_free(kept.pixels);
                im_free(fresh.pixels);
            } else {
                TEST(false);
                im_free(kept.pixels);
                im_free(fresh.pixels);
            }
            /* Wrap transition 100% <-> 200% text scale with Carry 1 retained. */
            system_style.text_scale_percent = 200;
            pa.height = pages[PROGRAMMER_PAGE].height + programmer_extra_height_for(&pa, 400, 200) + 120;
            im_canvas kw = {.width = pa.width, .height = pa.height, .scale = 1.0f, .full_redraw = true};
            kw.pixels = im_alloc((size_t)kw.width * kw.height * sizeof(uint32_t));
            im_canvas fw = kw;
            fw.pixels = im_alloc((size_t)fw.width * fw.height * sizeof(uint32_t));
            if (kw.pixels && fw.pixels) {
                pw.event(&pw, &(im_event){.kind = IM_THEME_CHANGED});
                pw.paint(&pw, &kw);
                kw.full_redraw = false;
                part_count = 0;
                type(&pw, "FF+1=");
                TEST(pa.prog.value == 0 && pa.prog.carry);
                redraw(&pw, &kw, &fw, true);
                part_count = 0;
                key(&pw, 27, 0);
                TEST(pa.prog.value == 0 && !pa.prog.carry);
                redraw(&pw, &kw, &fw, true);
            } else {
                TEST(false);
            }
            im_free(kw.pixels);
            im_free(fw.pixels);
            system_style.text_scale_percent = 100;
            calculator_free(&pa);
        } else {
            TEST(false);
        }
    }
    reads = writes = 0;
    clock_ms = 0;
    TEST(calc_live_bytes() == 0);
}

/* The same for the small window. */
static void partial_small(int theme) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.appearance = appearance;
    a.host.now_ms = test_time;
    a.schedule = schedule;
    a.invalidate = collect;
    a.set_minimum = a.set_client = take_size;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    const int scales[] = {100, 125, 150, 200, 300};
    int before = failures;
    TEST(calculator_switch(&w, SMALL_PAGE));
    for (int look = 0; look < 5 && failures == before; look++) {
        int scale = scales[look];
        im_canvas kept = {.width = 248 * scale / 100, .height = (305 * scale + 50) / 100, .scale = (float)scale / 100};
        size_t size = (size_t)kept.width * kept.height * sizeof(uint32_t);
        kept.pixels = im_alloc(size);
        im_canvas fresh = kept;
        fresh.pixels = im_alloc(size);
        TEST(kept.pixels && fresh.pixels);
        dress(&w, theme);
        w.backdrop_active = look & 1;
        w.active = look < 3;
        if (kept.pixels && fresh.pixels) small_inputs(&w, &kept, &fresh, theme == 2);
        im_free(kept.pixels);
        im_free(fresh.pixels);
    }
    calculator_free(&a);
    TEST(calc_live_bytes() == 0);
}

/* A number on the display, a page, and one place that has the focus or none; then the number is wider than the display,
   or the mouse holds = down. A held number is left out: it repeats, and any key ends that. */
static void ready(im_window *w, Page page, int focus, int state) {
    bool wide = state == 1;
    Calculator *a = w->user;
    calculator_cancel(a);
    if (a->pane.open) {
        side_pane_toggle(w);
        if (!w->state) a->width = (pages[a->page].width * a->dpi + 48) / 96;
    }
    if (a->page != page) TEST(calculator_switch(w, page));
    std_key(&a->calc, STD_KEY_C);
    std_key(&a->calc, STD_KEY_1);
    std_key(&a->calc, STD_KEY_2);
    std_key(&a->calc, STD_KEY_MS);
    a->focus = focus;
    a->overflow = wide ? 100000 : 0;
    a->scroll = wide ? 50000 : 0;
    a->command = NO_CONTROL;
    a->notice = NULL;
    if (state == 2) point(w, pad_count(standard_pad(a)) - 1, IM_POINTER_DOWN); /* = */
    a->focus = focus;
}

/* Whether this input changes anything on any page, with the focus on any control or on none. That the window took it
   says nothing: on a page that has no buttons yet it takes a key and does nothing with it. */
static bool acts(im_window *w, im_event e) {
    Calculator *a = w->user;
    enum { PLACES = HISTORY - NO_CONTROL + 1 };
    for (int i = 0; i < PAGE_COUNT * PLACES * 3; i++) {
        Page page = (Page)((STANDARD_PAGE + i / (PLACES * 3)) % PAGE_COUNT);
        if (page == SCIENTIFIC_PAGE || page == PROGRAMMER_PAGE) continue;
        int place = NO_CONTROL + i / 3 % PLACES;
        bool own = page == STANDARD_PAGE || page == SMALL_PAGE; /* the two with buttons and a result */
        if (!own && (i % 3 || (place != NO_CONTROL && place < MODE))) continue;
        if (page == SMALL_PAGE && place >= pad_count(PAD_SMALL) && place != RESULT && place != PAGE_ACTION) continue;
        if (i % 3 == 2 && e.mods) continue; /* Esc and Backspace let go with Shift, Ctrl and Alt too */
        ready(w, page, place, i % 3);
        int focus = a->focus, down = a->down, copies = writes, pastes = reads;
        bool pane = a->pane.open;
        im_fixed scroll = a->scroll;
        unsigned revision = a->revision, angle = (unsigned)a->sci.angle;
        w->event(w, &e);
        bool seen = focus != a->focus || down != a->down || scroll != a->scroll ||
                    revision != a->revision || a->notice || a->page != page || a->command != NO_CONTROL ||
                    menu_open(a) || pane != a->pane.open || copies != writes ||
                    pastes != reads || angle != (unsigned)a->sci.angle;
        if (e.kind == IM_KEY_DOWN) w->event(w, &(im_event){.kind = IM_KEY_UP, .key = e.key});
        if (seen) return true;
    }
    if (e.kind == IM_KEY_DOWN) {
        ready(w, STANDARD_PAGE, NO_CONTROL, 0);
        a->width = 560;
        key(w, 'H', IM_MOD_ALT);
        a->pane.tab = PANE_TAB_MEMORY;
        side_pane_sync_layout(w);
        int cx = (int)(((int64_t)(a->pane.clear_rect.left + a->pane.clear_rect.right) / 2) * a->dpi / (96 * IM_ONE));
        int cy = (int)(((int64_t)(a->pane.clear_rect.top + a->pane.clear_rect.bottom) / 2) * a->dpi / (96 * IM_ONE));
        w->event(w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = cx, .y = cy});
        w->event(w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = cx, .y = cy});
        int before = a->calc.memory->count;
        w->event(w, &e);
        bool restored = a->calc.memory->count != before;
        w->event(w, &(im_event){.kind = IM_KEY_UP, .key = e.key});
        if (restored) return true;
    }
    return false;
}

/* Every key there is with each of Shift, Ctrl and Alt, and every character. The Windows key is Windows'
   own. What does something is a key of a button, which engine_tests.c holds to docs/guide/keys.md, or one that this
   page names for the window, and all of those do. */
static bool paint_at(im_window *w, int percent);

static void guide_window_keys(void) {
    static const struct { int key; uint32_t mods; } named[] = {GUIDE_WINDOW};
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.schedule = schedule;
    a.host.clipboard_set_utf8 = write_text;
    a.host.clipboard_get_utf8 = read_text;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    txt_set(clipboard, sizeof clipboard, "7");
    int copies = writes, pastes = reads;
    TEST(sizeof named / sizeof *named >= 21);
    for (int code = 1; code < 256; code++)
        for (uint32_t mods = 0; mods < 8; mods++) {
            bool window = false;
            for (size_t i = 0; i < sizeof named / sizeof *named; i++)
                if (named[i].key == code && named[i].mods == mods) window = true;
            bool button = pad_input(PAD_STD, false, (uint32_t)code, mods) >= 0;
            bool does = acts(&w, (im_event){.kind = IM_KEY_DOWN, .key = code, .mods = mods});
            if ((code == 'Y' && mods == IM_MOD_CTRL) || (code == 'Z' && mods == (IM_MOD_CTRL | IM_MOD_SHIFT))) {
                TEST(window && !does);
                TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
                type(&w, "1");
                key(&w, 'Z', IM_MOD_CTRL);
                TEST(!txt_eq(a.sci.text, "1") && scientific_can_redo(&a));
                key(&w, code, mods);
                TEST(txt_eq(a.sci.text, "1") && !scientific_can_redo(&a));
                key(&w, 27, 0);
                scientific_free_undo(&a);
                TEST(calculator_switch(&w, STANDARD_PAGE));
                continue;
            }
            if (mods == (IM_MOD_CTRL | IM_MOD_SHIFT) && (code == 35 || code == 36 || code == 37 || code == 39)) {
                TEST(window && !does);
                im_number_format saved_reg = regional;
                Calculator pa;
                im_window pw;
                TEST(calculator_init(&pa, &pw));
                pa.host.appearance = appearance;
                pa.host.now_ms = test_time;
                pa.host.number_format = read_region;
                pa.schedule = schedule;
                pa.invalidate = collect;
                im_number_format_default(&regional);
                regional.primary_group = 1;
                regional.secondary_group = 1;
                txt_set(regional.grouping_sep, sizeof regional.grouping_sep, " , ");
                TEST(calculator_switch(&pw, SCIENTIFIC_PAGE));
                pw.event(&pw, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
                type(&pw, "-12345678901234567890123456789012-1");
                TEST(paint_at(&pw, 100) && pa.preview_overflow > 0);
                if (code == 36 || code == 39) pa.preview_scroll = (code == 36) ? 0 : pa.preview_overflow;
                else pa.preview_scroll = (code == 35) ? pa.preview_overflow : 0;
                im_fixed before = pa.preview_scroll;
                key(&pw, code, mods);
                TEST(pa.preview_scroll != before);
                calculator_free(&pa);
                regional = saved_reg;
                continue;
            }
            if (does != (window || button)) {
                im_text out = {0};
                im_add(&out, does ? "a key that the guide does not name: " : "a key of the guide that does nothing: ");
                im_add_number(&out, (unsigned)code, 1);
                im_add(&out, " with ");
                im_add_number(&out, mods, 1);
                im_add(&out, "\n");
                im_print(out.data);
                im_text_free(&out);
            }
            TEST(does == (window || button));
            if (mods & IM_MOD_ALT) continue; /* Windows' own menus */
            bool typed = pad_input(PAD_STD, true, (uint32_t)code, mods) >= 0;
            TEST(acts(&w, (im_event){.kind = IM_TEXT_INPUT, .codepoint = (uint32_t)code, .mods = mods}) == typed);
        }
    writes = copies;
    reads = pastes;
    calculator_free(&a);
    reads = writes = 0;
    clock_ms = 0;
    TEST(calc_live_bytes() == 0);
}

static uint32_t first_deadline;
static int due_ticks;
static void erase_tick(im_window *w) {
    Calculator *a = w->user;
    uint32_t before = im_host_now_ms(&a->host);
    uint32_t deadline = a->repeat_at;
    calculator_tick(w);
    if (a->down != NO_CONTROL && deadline == a->repeat_at) {
        TEST((int32_t)(before - deadline) < 0 && w->frame_timer_active);
        return;
    }
    const char *steps[] = {"12", "1", "0", "7", "77", "777"};
    TEST(a->repeated && txt_eq(a->shown, steps[due_ticks]));
    TEST((int32_t)(im_host_now_ms(&a->host) - first_deadline) >= 0);
    due_ticks++;
    first_deadline = before + 75;
    if (due_ticks == 3) {
        point(w, 8, IM_POINTER_UP);
        TEST(txt_eq(a->shown, "0"));
        first_deadline = im_host_now_ms(&a->host) + 450;
        point(w, 13, IM_POINTER_DOWN);
    }
    if (due_ticks < 6 && w->frame_timer_active) return;
    point(w, 13, IM_POINTER_UP);
    TEST(due_ticks == 6 && txt_eq(a->shown, "777"));
    TEST(im_window_close(w));
}

static int recovery, attempts;
static bool refuse_caption_once(im_window *w, int height, im_caption_test hit) {
    if (!attempts++) return false;
    return im_window_set_caption(w, height, hit);
}

static void recovery_paint(im_window *w, im_canvas *canvas) {
    Calculator *a = w->user;
    /* Installation requests a full frame. Test key damage on the settled client. */
    if (!a->caption_ready) {
        calculator_paint(w, canvas);
        TEST(!a->failed);
        if (!a->caption_ready) TEST(a->caption_retry && w->pending_count > 0);
        return;
    }
    im_allocator saved = a->key_alloc;
    if (!recovery) a->key_alloc = (im_allocator){0};
    calculator_paint(w, canvas);
    a->key_alloc = saved;
    if (!recovery) TEST(a->key_failed && w->pending_count > 0);
    else TEST(!a->key_failed);
    recovery++;
}

static void live_erase(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.set_caption = refuse_caption_once;
    w.paint = recovery_paint;
    w.tick = erase_tick;
    TEST(im_window_open(&w, false));
    if (w.state) {
        point(&w, 13, IM_POINTER_DOWN);
        TEST(w.frame_timer_active);
        point(&w, 13, IM_POINTER_CANCEL);
        TEST(!w.frame_timer_active);
        type(&w, "123");
        first_deadline = im_host_now_ms(&a.host) + 450;
        point(&w, 8, IM_POINTER_DOWN);
        TEST(a.down == 8 && w.frame_timer_active);
        if (w.frame_timer_active) TEST(im_window_run_loop());
        TEST(attempts == 2 && a.caption_ready && !a.caption_retry && !a.failed);
        TEST(recovery >= 2 && !a.key_failed);
        if (w.state) im_window_close(&w);
        TEST(txt_eq(a.shown, "777"));
    }
    calculator_free(&a);
}


static void erase_paint(im_window *w) {
    Calculator *a = w->user;
    a->host.appearance = appearance;
    a->host.transparency_enabled = transparency;
    im_appearance_defaults(&system_style);
    for (int scale = 1; scale <= 3; ++scale) {
        im_canvas c = {.width = 320 * scale, .height = 481 * scale, .scale = scale};
        c.pixels = im_alloc((size_t)c.width * c.height * 4);
        TEST(c.pixels != NULL);
        if (!c.pixels) return;
        a->focus = NO_CONTROL;
        a->hover = NO_CONTROL;
        a->theme = FORCE_DARK;
        w->active = true;
        system_style.transparency_enabled = false;
        w->paint(w, &c);
        if (scale == 1) check_background(&c, false, false, false);
        PadRect r;
        TEST(calculator_bounds(a, 8, &r));
        TEST(colored(&c, 265 * scale, 206 * scale, 20 * scale, false) > 12 * scale * scale);
        int edge = (r.y + r.h / 2) * c.width + r.x;
        uint32_t rest = c.pixels[edge], face = c.pixels[edge + 10 * scale];
        a->focus = 8;
        w->paint(w, &c);
        if (scale == 1 && im_has_argument(L"--frames"))
            TEST(im_write("erase-focus.raw", c.pixels, 320 * 481 * 4, false, "frame") == IM_OK);
        TEST(c.pixels[edge - 2 * scale] != rest && c.pixels[edge] == rest);
        TEST(near_colour(c.pixels[edge - 2 * scale], 0xffffff));
        a->theme = FORCE_LIGHT;
        w->paint(w, &c);
        TEST(near_colour(c.pixels[edge - 2 * scale], 0x1a1a1a));
        a->theme = FORCE_DARK;
        point(w, 8, IM_POINTER_MOVE);
        w->paint(w, &c);
        uint32_t hover = c.pixels[edge + 10 * scale];
        if (scale == 1 && im_has_argument(L"--frames"))
            TEST(im_write("erase-hover.raw", c.pixels, 320 * 481 * 4, false, "frame") == IM_OK);
        TEST(hover != face);
        point(w, 8, IM_POINTER_DOWN);
        w->paint(w, &c);
        if (scale == 1 && im_has_argument(L"--frames"))
            TEST(im_write("erase-press.raw", c.pixels, 320 * 481 * 4, false, "frame") == IM_OK);
        TEST(c.pixels[edge + 10 * scale] != hover);
        point(w, 8, IM_POINTER_CANCEL);
        a->hover = NO_CONTROL;
        system_style.palette.theme = IM_CONTRAST;
        system_style.palette.slot[IM_SLOT_COLOR_BUTTON_FACE] = 0xff000000;
        system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = 0xffffffff;
        w->paint(w, &c);
        TEST(colored(&c, 265 * scale, 206 * scale, 20 * scale, false) > 12 * scale * scale);
        im_appearance_defaults(&system_style);
        if (scale == 1 && im_has_argument(L"--frames"))
            TEST(im_write("erase-contrast.raw", c.pixels, 320 * 481 * 4, false, "frame") == IM_OK);
        im_allocator saved = a->key_alloc;
        a->key_alloc = (im_allocator){0};
        w->paint(w, &c);
        TEST(a->key_failed && !a->failed);
        a->key_alloc = saved;
        w->paint(w, &c);
        TEST(!a->key_failed && !a->failed && colored(&c, 265 * scale, 206 * scale, 20 * scale, false) > 12);
        im_free(c.pixels);
    }
}

static void route_key(im_window *w, int index, int route) {
    Calculator *a = w->user;
    if (route == 0) click(w, index);
    if (route == 1) {
        point(w, index, IM_TOUCH_DOWN);
        point(w, index, IM_TOUCH_UP);
    }
    if (route == 2) {
        int shortcut = pad_key(PAD_STD, index)->shortcut;
        if (index < 5) key(w, "LRPQM"[index], IM_MOD_CTRL);
        else if (shortcut == PAD_F9) key(w, 120, 0);
        else if (shortcut == 127) key(w, 46, 0);
        else if (shortcut == 8 || shortcut == 27) key(w, shortcut, 0);
        else type(w, (char[]){(char)shortcut, 0});
    }
    if (route == 3) {
        a->focus = index;
        key(w, 13, 0);
    }
}

static void sequence(im_window *w, int route, const char *keys) {
    while (*keys) {
        char code = *keys++;
        if (route == 2 && code >= 32 && code < 127) {
            type(w, (char[]){code, 0});
            continue;
        }
        int index = pad_lookup(PAD_STD, code);
        TEST(index >= 0);
        if (index < 0) return;
        route_key(w, index, route);
    }
}

static unsigned readout_pixels(im_canvas *c, int dpi, bool light) {
    unsigned fingerprint = 0;
    int inset = (9 * dpi + 48) / 96 + (7 * dpi + 48) / 96;
    for (int y = dpi; y < (154 * dpi + 48) / 96; y++)
        for (int x = 0; x < c->width; x++) {
            uint32_t pixel = c->pixels[y * c->width + x];
            if (x < inset || x >= c->width - inset)
                TEST(((pixel & 255) > 128) == light);
            else if (y < (151 * dpi + 48) / 96) /* Exclude the scrollbar. */
                fingerprint = 31 * fingerprint + pixel;
        }
    return fingerprint;
}

/* The picture across the middle of the upper and the left edge of a control, where its ring is. */
static void edges(const Calculator *a, const im_canvas *c, int index, unsigned out[18]) {
    PadRect r = {0};
    TEST(calculator_bounds(a, index, &r));
    for (int i = 0; i < 9; i++) {
        int x = r.x + i - 4, y = r.y + i - 4;
        out[i] = y < 0 ? 0 : c->pixels[y * c->width + r.x + r.w / 2];
        out[i + 9] = x < 0 ? 0 : c->pixels[(r.y + r.h / 2) * c->width + x];
    }
}

/* Tab chooses every control that can be pressed once, and each has a ring while it is chosen. */
static void tab_walk(im_window *w, im_canvas *c) {
    Calculator *a = w->user;
    unsigned before[HISTORY + 1][18] = {0}, now[18];
    bool seen[HISTORY + 1] = {false};
    int count = 0;
    a->focus = NO_CONTROL;
    w->paint(w, c);
    for (int i = 0; i <= HISTORY; i++) {
        if (!calculator_enabled(a, i)) continue;
        edges(a, c, i, before[i]);
        count++;
    }
    TEST(count > 20);
    for (int i = 0; i < count; i++) {
        key(w, 9, 0);
        int at = a->focus;
        TEST(at >= 0 && at <= HISTORY && calculator_enabled(a, at) && !seen[at]);
        if (at < 0 || at > HISTORY) return;
        seen[at] = true;
        w->paint(w, c);
        edges(a, c, at, now);
        int upper = 0, left = 0;
        for (int p = 0; p < 9; p++) {
            upper += now[p] != before[at][p];
            left += now[p + 9] != before[at][p + 9];
        }
        TEST(upper && left);
    }
    a->focus = NO_CONTROL;
}

static void fitting(bool light) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    w.active = true;
    a.host.appearance = appearance;
    im_appearance_defaults(&system_style);
    system_style.transparency_enabled = false;
    for (int scale = 0; scale < 5; scale++) {
        int dpi = (int[]){96, 120, 144, 192, 288}[scale];
        int width = (320 * dpi + 48) / 96;
        im_canvas c = {.width = width, .height = (481 * dpi + 48) / 96, .scale = (float)dpi / 96.0f};
        c.pixels = im_alloc((size_t)width * 2 * c.height * 4);
        TEST(c.pixels != NULL);
        if (!c.pixels) break;
        a.theme = light ? FORCE_LIGHT : FORCE_DARK;
        key(&w, 27, 0);
        type(&w, "123456789012345");
        im_text_style style = calculator_style(&a, 600, true);
        static const im_opentype_feature digits = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
        style.features = &digits;
        style.feature_count = 1;
        style.letter_spacing = -(dpi * IM_ONE / 96);
        style.font_size = ((43 * dpi + 48) / 96) * IM_ONE;
        im_text_layout layout;
        if (!im_text_layout_build(&layout, im_host_allocator(&a.host), a.shown, txt_len(a.shown), &style)) {
            TEST(false);
            break;
        }
        c.width = (layout.width + IM_ONE - 1) / IM_ONE + 2 * ((9 * dpi + 48) / 96 + (7 * dpi + 48) / 96);
        im_text_layout_destroy(&layout);
        TEST(c.width > width && c.width <= 2 * width);
        if (c.width <= width || c.width > 2 * width) break;
        w.paint(&w, &c);
        TEST(a.body[0].control == RESULT && a.body[0].size == style.font_size / IM_ONE);
        c.width--;
        w.paint(&w, &c);
        TEST(a.body[0].size == (42 * dpi + 48) / 96 && !a.overflow);
        c.width = width;
        type(&w, "67890123456789012");
        key(&w, 120, 0);
        type(&w, "*1.0000000000000000000000000000000=");
        TEST(txt_eq(a.shown, "−12,345,678,901,234,567,890,123,456,789,012.0000000000000000000000000000000"));
        w.paint(&w, &c);
        TEST(a.body[1].size == (15 * dpi + 48) / 96 && a.overflow > 0 && a.scroll == a.overflow);
        if (!scale && im_has_argument(L"--frames"))
            TEST(im_write(light ? "long-light.raw" : "long-dark.raw", c.pixels, width * c.height * 4,
                          false, "frame") == IM_OK);
        key(&w, 35, 0);
        w.paint(&w, &c);
        unsigned end = readout_pixels(&c, dpi, light);
        key(&w, 36, 0);
        w.paint(&w, &c);
        unsigned start = readout_pixels(&c, dpi, light);
        TEST(a.scroll == a.overflow && start != end);
        key(&w, 39, 0);
        w.paint(&w, &c);
        unsigned middle = readout_pixels(&c, dpi, light);
        TEST(middle != start && middle != end && a.scroll < a.overflow && a.scroll > 0);
        key(&w, 35, 0);
        w.paint(&w, &c);
        TEST(!a.scroll && end == readout_pixels(&c, dpi, light));
        key(&w, 36, 0);
        key(&w, 8, 0);
        TEST(!a.scroll);
        key(&w, 27, 0);
        tab_walk(&w, &c);
        type(&w, "2");
        PadRect plus, times;
        TEST(calculator_bounds(&a, 24, &plus) && calculator_bounds(&a, 16, &times));
        int p = (plus.y + plus.h / 2) * width + plus.x;
        int m = (times.y + times.h / 2) * width + times.x;
        unsigned ring = light ? 0x006a86 : 0x6be4fb;
        w.paint(&w, &c);
        unsigned interior = c.pixels[p + 9];
        type(&w, "+");
        w.paint(&w, &c);
        TEST(c.pixels[p + 9] == interior);
        TEST(near_colour(c.pixels[p], ring) && !near_colour(c.pixels[m], ring));
        if (!scale && im_has_argument(L"--frames"))
            TEST(im_write(light ? "waiting-light.raw" : "waiting-dark.raw", c.pixels, width * c.height * 4,
                          false, "frame") == IM_OK);
        type(&w, "*");
        w.paint(&w, &c);
        TEST(!near_colour(c.pixels[p], ring) && near_colour(c.pixels[m], ring));
        type(&w, "3");
        w.paint(&w, &c);
        TEST(!near_colour(c.pixels[m], ring) && !a.failed);
        if (!scale) {
            type(&w, "=+");
            system_style.palette.theme = IM_CONTRAST;
            system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = 0xffef1201;
            w.paint(&w, &c);
            TEST(near_colour(c.pixels[p], 0xef1201) && !near_colour(c.pixels[m], 0xef1201));
            type(&w, "*");
            w.paint(&w, &c);
            TEST(!near_colour(c.pixels[p], 0xef1201) && near_colour(c.pixels[m], 0xef1201));
            im_appearance_defaults(&system_style);
            system_style.transparency_enabled = false;
            key(&w, 27, 0);
            w.paint(&w, &c);
            TEST(!near_colour(c.pixels[p], ring));
            type(&w, "0/0=");
            w.paint(&w, &c);
            TEST(!a.calc.after_op && txt_eq(a.shown, "Result is undefined"));
            TEST(txt_eq(a.expression, "0 ÷ 0 =") && a.body[1].size <= 26);
            TEST(!a.body[a.body_count - 1].gradient_end);
            TEST(!near_colour(c.pixels[450 * width + 250], 0xffa752));
            if (im_has_argument(L"--frames"))
                TEST(im_write(light ? "error-light.raw" : "error-dark.raw", c.pixels, width * c.height * 4,
                              false, "frame") == IM_OK);
        }
        im_free(c.pixels);
    }
    calculator_free(&a);
}


static im_number_format regional;

static im_host_result read_region(void *ctx, im_number_format *out) {
    (void)ctx;
    *out = regional;
    return IM_HOST_OK;
}

static void interactions(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    for (int route = 0; route < 4; route++) {
        history_clear(&a.history);
        sequence(&w, route, "\033");
        sequence(&w, route, "8*120=24*12=960+288=*1.15=");
        TEST(txt_eq(a.shown, "1,435.20") && txt_eq(a.expression, "1,248 × 1.15 ="));
        const char *lines[] = {"1248 × 1.15", "960 + 288", "24 × 12", "8 × 120"};
        TEST(history_count(&a.history) == 4);
        for (int i = 0; i < 4; i++) {
            const HistoryEntry *entry = history_get(&a.history, i);
            TEST(entry && txt_eq(entry->expression, lines[i]));
        }
        sequence(&w, route, "\033");
        sequence(&w, route, "5+*3");
        if (route == 2) key(&w, 13, 0);
        else sequence(&w, route, "=");
        TEST(txt_eq(a.shown, "15") && txt_eq(a.expression, "5 × 3 ="));
        sequence(&w, route, "=");
        TEST(txt_eq(a.shown, "45") && txt_eq(a.expression, "15 × 3 ="));
        sequence(&w, route, "-6");
        sequence(&w, route, "\177");
        sequence(&w, route, "5=");
        TEST(txt_eq(a.shown, "40") && txt_eq(a.expression, "45 − 5 ="));
        sequence(&w, route, "200+10%=");
        TEST(txt_eq(a.shown, "220"));
        sequence(&w, route, "4r");
        TEST(txt_eq(a.shown, "0.25"));
        sequence(&w, route, "Q");
        TEST(txt_eq(a.shown, "0.0625"));
        sequence(&w, route, "@");
        TEST(txt_eq(a.shown, "0.25"));
        route_key(&w, pad_lookup(PAD_STD, PAD_F9), route);
        TEST(txt_eq(a.shown, "−0.25"));
    }
    key(&w, 27, 0);
    type(&w, "42");
    point(&w, 0, IM_POINTER_DOWN);
    TEST(a.down == NO_CONTROL);
    key(&w, 'M', IM_MOD_CTRL);
    point(&w, 0, IM_POINTER_UP);
    TEST(std_has_memory(&a.calc));
    key(&w, 'L', IM_MOD_CTRL);
    for (int route = 0; route < 4; ++route) {
        sequence(&w, route, "\033");
        sequence(&w, route, "8");
        TEST(!calculator_enabled(&a, 0) && !calculator_enabled(&a, 1));
        route_key(&w, 4, route);
        TEST(calculator_enabled(&a, 0) && calculator_enabled(&a, 1));
        sequence(&w, route, "\033");
        sequence(&w, route, "4");
        route_key(&w, 2, route);
        sequence(&w, route, "\033");
        sequence(&w, route, "3");
        route_key(&w, 3, route);
        sequence(&w, route, "+");
        route_key(&w, 4, route);
        TEST(!a.notice && txt_eq(a.shown, "Unfinished expression") && txt_eq(a.expression, "3 +"));
        route_key(&w, 1, route);
        TEST(txt_eq(a.shown, "9"));
        sequence(&w, route, "=");
        TEST(txt_eq(a.shown, "12"));
        route_key(&w, 0, route);
        TEST(!std_has_memory(&a.calc));
        if (route == 3) TEST(a.focus == 2);
    }
    /* The inactive Standard error must not affect another page's digit spacing. */
    key(&w, 27, 0);
    type(&w, "1/0=");
    TEST(calculator_switch(&w, PROGRAMMER_PAGE));
    type(&w, "12345");
    im_canvas frame = {.width = 400, .height = 589, .scale = 1};
    size_t bytes = 400 * 589 * sizeof *frame.pixels;
    frame.pixels = im_alloc(bytes);
    uint32_t *original = im_alloc(bytes);
    TEST(frame.pixels && original);
    if (frame.pixels && original) {
        w.paint(&w, &frame);
        memcpy(original, frame.pixels, bytes);
        TEST(a.calc.error == CALC_DIV_ZERO && std_key(&a.calc, STD_KEY_C) == CALC_OK);
        w.paint(&w, &frame);
        TEST(!memcmp(original, frame.pixels, bytes) && !a.failed);
    }
    im_free(original);
    im_free(frame.pixels);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(im_host_number_format(&a.host, &regional) == IM_HOST_OK);
    calculator_system_numbers(&a);
    TEST(txt_eq(a.format.decimal_sep, regional.decimal_sep));
    a.host.number_format = read_region;
    im_number_format_default(&regional);
    txt_set(regional.grouping_sep, sizeof regional.grouping_sep, ".");
    txt_set(regional.decimal_sep, sizeof regional.decimal_sep, ",");
    w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
    key(&w, 27, 0);
    type(&w, "1000,5-2001=");
    TEST(txt_eq(a.shown, "−1.000,5") && txt_eq(a.expression, "1.000,5 − 2.001 ="));
    key(&w, 27, 0);
    type(&w, "12345678+1234567,00");
    regional.secondary_group = 2;
    txt_set(regional.grouping_sep, sizeof regional.grouping_sep, " ");
    txt_set(regional.decimal_sep, sizeof regional.decimal_sep, "٫");
    w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
    TEST(txt_eq(a.shown, "12 34 567٫00") && txt_eq(a.expression, "1 23 45 678 +"));
    TEST(txt_eq(a.calc.entry, "1234567.00") && a.calc.pending == STD_OP_ADD);
    regional.secondary_group = 0;
    w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
    TEST(txt_eq(a.shown, "1234 567٫00"));
    regional.primary_group = 0;
    regional.digit_sub = IM_DIGIT_SUB_NATIONAL;
    const char *digits[] = {"٠","١","٢","٣","٤","٥","٦","٧","٨","٩"};
    for (int i = 0; i < 10; i++) txt_set(regional.digits[i], sizeof regional.digits[i], digits[i]);
    w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
    TEST(txt_eq(a.shown, "١٢٣٤٥٦٧٫٠٠") && txt_eq(a.expression, "١٢٣٤٥٦٧٨ +"));
    type(&w, "=");
    TEST(txt_eq(a.shown, "١٣٥٨٠٢٤٥"));
    key(&w, 27, 0);
    for (uint32_t cp = 0x661; cp <= 0x663; cp++) {
        if (cp == 0x662) w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = 0x66b});
        w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = cp});
    }
    TEST(txt_eq(a.shown, "١٫٢٣") && txt_eq(a.calc.entry, "1.23"));
    im_text_style native = calculator_style(&a, 600, true);
    native.font_size = 43 * IM_ONE;
    im_text_layout layout;
    if (im_text_layout_build(&layout, im_host_allocator(&a.host), a.shown, txt_len(a.shown), &native)) {
        TEST(layout.glyph_count == 4);
        for (size_t i = 0; i < layout.glyph_count; i++)
            TEST(layout.glyphs[i].glyph_id && !layout.glyphs[i].missing_cp);
        im_text_layout_destroy(&layout);
    } else TEST(false);
    a.host.number_format = NULL;
    w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
    TEST(txt_eq(a.shown, "1.23"));
    const char *errors[] = {"Cannot divide by zero", "Result is undefined", "Invalid input", "Overflow"};
    for (int i = 0; i < 4; i++) {
        key(&w, 27, 0);
        if (i < 2) type(&w, i ? "0/0=" : "7/0=");
        if (i == 2) {
            type(&w, "9");
            key(&w, 120, 0);
            click(&w, 11);
        }
        if (i == 3) {
            type(&w, "999999999999");
            for (int j = 0; j < 20 && !a.calc.error; j++) type(&w, "Q");
        }
        TEST(txt_eq(a.shown, errors[i]) && !calculator_enabled(&a, RESULT) && !calculator_enabled(&a, 24));
        type(&w, "3+4=");
        TEST(txt_eq(a.shown, "7"));
    }
    calculator_free(&a);
}


static void erase_tests(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.now_ms = test_time;
    a.schedule = schedule;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    type(&w, "123");
    click(&w, RESULT);
    TEST(requested == 900 && a.notice);
    writes = 0;
    clock_ms += 800;
    point(&w, 13, IM_POINTER_DOWN);
    TEST(requested == 100);
    point(&w, 13, IM_POINTER_LEAVE);
    clock_ms += 99;
    w.tick(&w);
    TEST(a.notice && requested == 1);
    clock_ms++;
    w.tick(&w);
    TEST(!a.notice && a.down == NO_CONTROL && txt_eq(a.shown, "123"));
    refuse_frame = true;
    click(&w, 8);
    TEST(requested == 450 && a.down == NO_CONTROL && txt_eq(a.shown, "123"));
    refuse_frame = false;
    point(&w, 8, IM_POINTER_DOWN);
    refuse_frame = true;
    clock_ms += 450;
    w.tick(&w);
    TEST(requested == 75 && a.down == NO_CONTROL && txt_eq(a.shown, "12"));
    point(&w, 8, IM_POINTER_UP);
    refuse_frame = false;
    click(&w, 8);
    TEST(txt_eq(a.shown, "1"));
    for (int digit = 0; digit < 10; digit++) {
        key(&w, 27, 0);
        type(&w, "1");
        int button = pad_lookup(PAD_STD, '0' + digit);
        refuse_once = true;
        point(&w, button, IM_POINTER_DOWN);
        TEST(!refuse_once && a.down == button);
        clock_ms += 449;
        w.tick(&w);
        TEST(txt_eq(a.shown, "1"));
        char entry[] = {'1', '0' + digit, '0' + digit, '0' + digit, 0};
        clock_ms++;
        refuse_once = true;
        w.tick(&w);
        TEST(!refuse_once && a.down == button);
        TEST(txt_len(a.calc.entry) == 2);
        clock_ms += 74;
        w.tick(&w);
        TEST(txt_len(a.calc.entry) == 2);
        clock_ms++;
        w.tick(&w);
        TEST(txt_len(a.calc.entry) == 3);
        clock_ms += 500;
        w.tick(&w);
        w.tick(&w);
        point(&w, button, IM_POINTER_UP);
        TEST(txt_eq(a.calc.entry, entry));
    }
    for (int device = IM_POINTER_KIND_MOUSE; device <= IM_POINTER_KIND_PEN; ++device) {
        bool contact = device != IM_POINTER_KIND_MOUSE;
        im_event press = {.kind = contact ? IM_TOUCH_DOWN : IM_POINTER_DOWN, .x = 45, .y = 310,
                          .pointer_kind = (im_pointer_kind)device, .pointer_id = device,
                          .mouse_button = contact ? IM_MOUSE_BUTTON_NONE : IM_MOUSE_BUTTON_PRIMARY};
        im_event release = press;
        release.kind = contact ? IM_TOUCH_UP : IM_POINTER_UP;
        key(&w, 27, 0);
        w.event(&w, &press);
        TEST(txt_eq(a.shown, "0"));
        w.event(&w, &release);
        TEST(txt_eq(a.shown, "7"));
        w.event(&w, &press);
        clock_ms += 450;
        w.tick(&w);
        TEST(txt_eq(a.shown, "77"));
        im_event other = press;
        other.pointer_id += 10;
        w.event(&w, &other);
        w.event(&w, &release);
        clock_ms += 500;
        w.tick(&w);
        TEST(a.down == NO_CONTROL && txt_eq(a.shown, "77"));
        w.event(&w, &press);
        w.event(&w, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = false});
        clock_ms += 500;
        w.tick(&w);
        w.event(&w, &release);
        TEST(txt_eq(a.shown, "77"));
        refuse_frame = true;
        w.event(&w, &press);
        w.event(&w, &release);
        TEST(txt_eq(a.shown, "77") && a.down == NO_CONTROL);
        refuse_frame = false;
        w.event(&w, &press);
        w.event(&w, &release);
        TEST(txt_eq(a.shown, "777"));
    }
    const int erase = pad_lookup(PAD_STD, 8);
    for (int device = 0; device < 3; ++device) {
        key(&w, 27, 0);
        type(&w, "12345");
        im_event e = {.kind = device != IM_POINTER_KIND_MOUSE ? IM_TOUCH_DOWN : IM_POINTER_DOWN, .x = 270, .y = 210,
                      .pointer_kind = (im_pointer_kind)device, .pointer_id = device,
                      .mouse_button = device ? IM_MOUSE_BUTTON_NONE : IM_MOUSE_BUTTON_PRIMARY};
        clock_ms = UINT32_MAX - 100;
        w.event(&w, &e);
        clock_ms += 449;
        w.tick(&w);
        TEST(txt_eq(a.shown, "12,345"));
        clock_ms++;
        w.tick(&w);
        TEST(txt_eq(a.shown, "1,234"));
        clock_ms += 74;
        w.tick(&w);
        TEST(txt_eq(a.shown, "1,234"));
        clock_ms++;
        w.tick(&w);
        TEST(txt_eq(a.shown, "123"));
        clock_ms += 500;
        w.tick(&w);
        w.tick(&w);
        TEST(txt_eq(a.shown, "12"));
        e.kind = device != IM_POINTER_KIND_MOUSE ? IM_TOUCH_UP : IM_POINTER_UP;
        w.event(&w, &e);
        clock_ms += 100;
        w.tick(&w);
        TEST(txt_eq(a.shown, "12"));
        e.kind = device != IM_POINTER_KIND_MOUSE ? IM_TOUCH_DOWN : IM_POINTER_DOWN;
        w.event(&w, &e);
        e.kind = device != IM_POINTER_KIND_MOUSE ? IM_TOUCH_UP : IM_POINTER_UP;
        w.event(&w, &e);
        TEST(txt_eq(a.shown, "1"));
    }
    key(&w, 27, 0);
    type(&w, "12345");
    point(&w, erase, IM_POINTER_DOWN);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 27, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 27});
    TEST(txt_eq(a.shown, "12,345"));
    point(&w, erase, IM_POINTER_DOWN);
    TEST(w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 16, .mods = IM_MOD_SHIFT}));
    TEST(a.down == NO_CONTROL);
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 16});
    for (int k = 13; k <= 32; k += 19) {
        key(&w, 27, 0);
        type(&w, "123");
        a.focus = erase;
        w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = k});
        w.event(&w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
        w.event(&w, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = true});
        w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = k, .key_repeat = true});
        w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = k});
        w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = k});
        TEST(txt_eq(a.shown, "12"));
        key(&w, k, 0);
        TEST(txt_eq(a.shown, "1"));
    }
    const im_event stops[] = {{.kind = IM_THEME_CHANGED}, {.kind = IM_DPI_CHANGED, .dpi = 144},
                              {.kind = IM_WINDOW_ACTIVE_CHANGED}, {.kind = IM_WINDOW_FOCUS_LOST},
                              {.kind = IM_POINTER_CANCEL}, {.kind = IM_POINTER_LEAVE},
                              {.kind = IM_POINTER_MOVE}, {.kind = IM_KEY_DOWN, .key = 27},
                              {.kind = IM_KEY_DOWN, .key = '9'}, {.kind = IM_TEXT_INPUT, .codepoint = '7'}};
    for (size_t i = 0; i < sizeof stops / sizeof *stops; ++i) {
        for (int repeated = 0; repeated <= 1; ++repeated) {
            key(&w, 27, 0);
            type(&w, "123");
            point(&w, erase, IM_POINTER_DOWN);
            if (repeated) {
                clock_ms += 450;
                w.tick(&w);
            }
            w.event(&w, &stops[i]);
            TEST(a.down == NO_CONTROL && !a.repeat_at);
            if (stops[i].kind == IM_KEY_DOWN)
                w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = stops[i].key});
            clock_ms += 500;
            w.tick(&w);
            point(&w, erase, IM_POINTER_UP);
            TEST(txt_eq(a.shown, stops[i].kind == IM_TEXT_INPUT ? (repeated ? "127" : "1,237")
                                                                : (repeated ? "12" : "123")));
            click(&w, erase);
            TEST(txt_eq(a.shown, stops[i].kind == IM_TEXT_INPUT ? (repeated ? "12" : "123")
                                                                : (repeated ? "1" : "12")));
        }
    }
    key(&w, 27, 0);
    type(&w, "1234");
    point(&w, erase, IM_POINTER_DOWN);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 8});
    type(&w, "\b");
    clock_ms += 500;
    w.tick(&w);
    point(&w, erase, IM_POINTER_UP);
    TEST(txt_eq(a.shown, "123"));
    w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 8});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 8});
    TEST(txt_eq(a.shown, "123"));
    key(&w, 8, 0);
    TEST(txt_eq(a.shown, "12"));
    for (int i = 0; i <= HISTORY && a.focus != erase; ++i) key(&w, 9, 0);
    TEST(a.focus == erase);
    key(&w, 37, 0);
    TEST(a.focus == erase - 1);
    key(&w, 39, 0);
    TEST(a.focus == erase);
    key(&w, 13, 0);
    TEST(a.focus == erase && txt_eq(a.shown, "1"));
    key(&w, 32, 0);
    TEST(a.focus == erase && txt_eq(a.shown, "0"));
    key(&w, 9, 0);
    TEST(a.focus == erase + 1);
    const char *entries[] = {"0", "7", "12.", "12", "8+23", "6+3=", "1/0="};
    const char *edited[] = {"0", "0", "12", "−1", "2", "9", "0"};
    const char *answers[] = {"1", "1", "13", "0", "10", "10", "1"};
    for (int i = 0; i < 7; ++i) {
        key(&w, 27, 0);
        type(&w, entries[i]);
        if (i == 3) key(&w, 120, 0);
        click(&w, erase);
        if (!i) click(&w, erase);
        TEST(txt_eq(a.shown, edited[i]) && !a.calc.error);
        type(&w, i == 4 ? "=" : "+1=");
        TEST(txt_eq(a.shown, answers[i]));
    }
    key(&w, 27, 0);
    type(&w, "12345");
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 8});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 8, .key_repeat = true});
    TEST(txt_eq(a.shown, "123"));
    w.event(&w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 8, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 8});
    TEST(txt_eq(a.shown, "123"));
    key(&w, 8, 0);
    TEST(txt_eq(a.shown, "12"));
    erase_paint(&w);
    calculator_free(&a);
}


static void routing(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    key(&w, 9, 0);
    key(&w, 37, 0);
    TEST(a.focus == HISTORY);
    key(&w, 39, 0);
    TEST(a.focus == MODE);
    for (int i = 0; i < 3; i++)
        key(&w, 9, 0);
    TEST(a.focus == RESULT);
    for (int button = IM_MOUSE_BUTTON_SECONDARY; button <= IM_MOUSE_BUTTON_MIDDLE; ++button) {
        im_event mouse = {.kind = IM_POINTER_DOWN, .mouse_button = (im_mouse_button)button, .x = 24, .y = 50};
        TEST(!w.event(&w, &mouse) && a.down == NO_CONTROL && a.focus == RESULT);
        point(&w, MODE, IM_POINTER_DOWN);
        mouse.kind = IM_POINTER_UP;
        TEST(!w.event(&w, &mouse) && a.down == MODE && a.command == NO_CONTROL);
        point(&w, MODE, IM_POINTER_UP);
        TEST(a.command == MODE);
        a.command = NO_CONTROL;
        a.focus = RESULT;
    }
    point(&w, MODE, IM_POINTER_MOVE);
    TEST(a.hover == MODE);
    w.event(&w, &(im_event){.kind = IM_POINTER_LEAVE});
    TEST(a.hover == NO_CONTROL);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = '8'});
    type(&w, "8");
    key(&w, '2', IM_MOD_ALT);
    w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 144});
    w.event(&w, &(im_event){.kind = IM_POINTER_CANCEL});
    w.event(&w, &(im_event){.kind = IM_TOUCH_CANCEL});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = '8'});
    type(&w, "8");
    TEST(a.sci.finished && txt_eq(a.sci.display, "8"));
    type(&w, "6");
    TEST(txt_eq(a.sci.text, "6"));
    key(&w, 27, 0);
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = '8'});
    key(&w, '1', IM_MOD_ALT);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = '8'});
    key(&w, '2', IM_MOD_ALT);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = '6'});
    type(&w, "6");
    TEST(txt_eq(a.sci.text, "6"));
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = '6'});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = '8'});
    PadRect r;
    TEST(calculator_bounds(&a, PAGE_ACTION, &r));
    im_event touch = {.kind = IM_TOUCH_DOWN, .pointer_id = 43, .x = r.x + 1, .y = r.y + 1};
    w.event(&w, &touch);
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 42});
    TEST(a.down == PAGE_ACTION && a.pointer == 43);
    touch.kind = IM_TOUCH_UP;
    w.event(&w, &touch);
    TEST(a.sci.angle == ANGLE_RAD);
    a.host.appearance = appearance;
    im_appearance_defaults(&system_style);
    system_style.text_scale_percent = 225;
    im_canvas canvas = {.width = 474, .height = 590, .scale = 1, .pixels = im_alloc(474 * 590 * 4)};
    if (canvas.pixels) {
        w.paint(&w, &canvas);
        TEST(a.caption.layout.height == 36 * IM_ONE);
        TEST(a.row.items[0].y >= a.caption.layout.height);
        system_style.accent_title_bars = true;
        w.active = true;
        w.paint(&w, &canvas);
        TEST(a.caption.options.accent_title_bars);
        uint32_t accent = canvas.pixels[12 * 474 + 2];
        system_style.accent_title_bars = false;
        w.paint(&w, &canvas);
        TEST(accent != canvas.pixels[12 * 474 + 2]);
        TEST(a.row.items[2].size > 36 && a.row.items[2].height > 48 * IM_ONE);
        TEST(a.row.items[3].size > 28 && a.row.items[3].height > 36 * IM_ONE);
        TEST(a.row.items[3].x + a.row.items[3].width <= a.row.items[4].x && !a.failed);
        for (int i = 0; i < units_category_count(); ++i) {
            a.category = i;
            TEST(calculator_switch(&w, DATE_PAGE));
            TEST(a.row.items[2].x + a.row.items[2].width <= a.width * IM_ONE);
            TEST(calculator_switch(&w, CONVERTER_PAGE));
            TEST(a.row.items[2].x + a.row.items[2].width <= a.width * IM_ONE);
        }
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        system_style.text_scale_percent = 100;
        w.paint(&w, &canvas);
        TEST(a.row.items[2].size == 18 && a.row.items[3].size == 14);
        TEST(calculator_switch(&w, DATE_PAGE));
        canvas.width = 360;
        w.paint(&w, &canvas);
        TEST(calculator_caption_hit(&w, 105, 32, 192) == IM_CAPTION_ICON);
        TEST(calculator_caption_hit(&w, 137, 32, 192) == IM_CAPTION_DRAG);
        TEST(calculator_switch(&w, SMALL_PAGE));
        canvas.width = 248;
        w.paint(&w, &canvas);
        TEST(!a.caption.options.title && a.caption.layout.height == 32 * IM_ONE);
        TEST(calculator_caption_hit(&w, 24, 16, 96) == IM_CAPTION_ICON);
        TEST(calculator_caption_hit(&w, 80, 16, 96) == IM_CAPTION_DRAG);
        TEST(calculator_caption_hit(&w, 95, 16, 96) == IM_CAPTION_DRAG);
        TEST(calculator_caption_hit(&w, 96, 16, 96) == IM_CAPTION_CONTROL);
        TEST(calculator_caption_hit(&w, 129, 16, 96) == IM_CAPTION_CONTROL);
        TEST(calculator_caption_hit(&w, 131, 16, 96) == IM_CAPTION_CLIENT);
        TEST(calculator_caption_hit(&w, 80, 32, 96) == IM_CAPTION_CLIENT);
        im_free(canvas.pixels);
    } else
        TEST(false);
    calculator_free(&a);
}


static bool refuse_size(im_window *w, int width, int height) {
    (void)w;
    (void)width;
    (void)height;
    return false;
}

static bool refuse_limits(im_window *w, int width, int height) {
    return !width && !height && im_window_set_min_size(w, 0, 0);
}

static void failed_switches(im_window *w) {
    Calculator *a = w->user;
    type(w, "91");
    a->focus = MODE;
    size_t bytes = calc_live_bytes();
    for (int i = 0; i < 4; i++) {
        if (i == 0) calc_fail_allocation(1, true);
        if (i == 1) a->set_minimum = refuse_size;
        if (i == 2) a->set_client = refuse_size;
        if (i == 3) {
            /* The previous requested width can differ from the painted client after a user resize. */
            w->width = 377;
            a->set_minimum = refuse_limits;
        }
        TEST(!calculator_switch(w, SCIENTIFIC_PAGE));
        calc_fail_allocation(0, false);
        a->set_minimum = im_window_set_min_size;
        a->set_client = im_window_set_client_size;
        TEST(w->width == 320 && w->height == 481 && w->min_width == 320 && w->min_height == 481);
        TEST(a->page == STANDARD_PAGE && a->focus == MODE && !a->failed && !a->sci.length);
        TEST(txt_eq(a->calc.entry, "91") && txt_eq(a->shown, "91") && calc_live_bytes() == bytes);
    }
}

static void retry_switches(im_window *w) {
    Calculator *a = w->user;
    TEST(a->focus == MODE && txt_eq(a->shown, "91"));
    key(w, '2', IM_MOD_ALT);
    TEST(a->page == SCIENTIFIC_PAGE && txt_eq(a->sci.display, "91"));
    type(w, "23=");
    a->focus = HISTORY;
    a->set_client = refuse_size;
    TEST(!calculator_switch(w, STANDARD_PAGE));
    a->set_client = im_window_set_client_size;
    TEST(a->focus == HISTORY && a->page == SCIENTIFIC_PAGE && txt_eq(a->calc.entry, "91"));
    TEST(w->width == 474 && w->height == 528 && w->min_width == 474 && w->min_height == 528);
    key(w, '1', IM_MOD_ALT);
    TEST(a->page == STANDARD_PAGE && txt_eq(a->shown, "23"));
}

static int live_step;
static bool track_pages;
static int waiting_ticks;
static bool repainted;

static void live_paint(im_window *w, im_canvas *canvas) {
    calculator_paint(w, canvas);
    repainted = true;
}

static const Page route[] = {STANDARD_PAGE, STANDARD_PAGE, SCIENTIFIC_PAGE, PROGRAMMER_PAGE,
                             DATE_PAGE,     ADD_DATE_PAGE, DATE_PAGE,       CONVERTER_PAGE,
                             SETTINGS_PAGE, SMALL_PAGE,    STANDARD_PAGE};

/* Inspect each real SDK canvas after WM_PAINT, including the rollback before retrying. */
static void live_frame(im_window *w) {
    Calculator *a = w->user;
    const PageSpec *spec = &pages[route[live_step]];
    TEST(a->page == route[live_step] && !a->failed && !w->failed);
    TEST(w->width == spec->width && w->height == spec->height);
    TEST(w->min_width == spec->width && w->min_height == spec->height);
    TEST(w->painted && w->last_width == (spec->width * a->dpi + 48) / 96);
    TEST(w->last_height == (spec->height * a->dpi + 48) / 96);
    TEST(a->width == w->last_width && a->height == w->last_height);
    /* Keep pumping native resize messages until the private desktop driver acknowledges this paint. */
    if (track_pages) {
        if (!waiting_ticks) TEST(im_write("ready", spec->state, txt_len(spec->state), false, "step") == IM_OK);
        if (!failures && im_exists("ready")) {
            if (++waiting_ticks <= 250 && im_window_request_frame(w, 20)) return;
            TEST(false);
        }
        waiting_ticks = 0;
        if (failures) {
            im_window_close(w);
            return;
        }
    }
    if (!live_step) {
        im_text dpi = {0};
        im_add_number(&dpi, a->dpi, 1);
        im_print(dpi.data);
        im_print("\n");
        im_text_free(&dpi);
        failed_switches(w);
        repainted = false;
        im_window_invalidate(w, 0, 0, a->width, a->height);
    } else if (live_step == 1) {
        TEST(repainted);
        retry_switches(w);
        /* Warm up both destinations with the same exact value before measuring. */
        TEST(calculator_switch(w, SCIENTIFIC_PAGE));
        TEST(calculator_switch(w, STANDARD_PAGE));
        size_t bytes = calc_live_bytes();
        int windows = im_window_open_count();
        for (int i = 0; i < 500 && !failures; i++) {
            TEST(calculator_switch(w, SCIENTIFIC_PAGE));
            TEST(calculator_switch(w, STANDARD_PAGE));
            TEST(calc_live_bytes() == bytes && im_window_open_count() == windows);
        }
    }
    if (++live_step == (int)(sizeof route / sizeof *route) || failures) {
        TEST(im_window_close(w));
        return;
    }
    TEST(calculator_switch(w, route[live_step]));
    if (!im_window_request_frame(w, 40)) {
        TEST(false);
        im_window_close(w);
    }
}

static void live_pages(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    w.tick = live_frame;
    w.paint = live_paint;
    TEST(im_window_open(&w, false));
    if (w.state) {
        if (im_window_request_frame(&w, 40)) {
            TEST(im_window_run_loop());
            TEST(live_step == (int)(sizeof route / sizeof *route));
        } else {
            TEST(false);
        }
        if (w.state) im_window_close(&w);
    }
    calculator_free(&a);
    TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
}

/* One refusal by Windows. What puts the old window back then succeeds. */
static int refusals;

static int allowed_sizes;
static bool refuse_topmost_once(im_window *w, bool on) {
    return !refusals++ ? false : im_window_set_topmost(w, on);
}

static bool refuse_largest_once(im_window *w, int width, int height) {
    return !refusals++ ? false : im_window_set_max_size(w, width, height);
}

static bool refuse_size_once(im_window *w, int width, int height) {
    return !refusals++ ? false : im_window_set_client_size(w, width, height);
}

static bool refuse_place_once(im_window *w, const im_window_placement *place) {
    return !refusals++ ? false : im_window_set_placement(w, place);
}

static bool refuse_place(im_window *w, const im_window_placement *place) {
    (void)w;
    (void)place;
    refusals++;
    return false;
}

/* One step of the change can fail: its size, its largest size, its order or its place. */
static void refuse_step(Calculator *a, int step) {
    refusals = 0;
    a->set_client = step == 0 ? refuse_size_once : im_window_set_client_size;
    a->set_maximum = step == 1 ? refuse_largest_once : im_window_set_max_size;
    a->set_topmost = step == 2 ? refuse_topmost_once : im_window_set_topmost;
    a->set_place = step == 3 ? refuse_place_once : im_window_set_placement;
}

static bool refuse_later(im_window *w, int width, int height) {
    return allowed_sizes-- == 0 ? false : im_window_set_client_size(w, width, height);
}

static bool in_front;
static bool order(im_window *w, bool on) {
    in_front = on;
    return im_window_set_topmost(w, on);
}

static bool same_place(im_window *w, const im_window_placement *was) {
    im_window_placement now;
    return im_window_get_placement(w, &now) && now.left == was->left && now.top == was->top &&
           now.width == was->width && now.height == was->height && now.state == was->state;
}

/* A sum goes on in the other window exactly as it would have without the change: one of two calculators changes its
   window before each key. */
static void small_goes_on(void) {
    const char *sums[] = {"7+12.5=", "2*3===", "1/3=*3=", "1/0=5+1=", "200+10%=", "9@-4=", "12\b5+\b3=", "0.1+0.2==",
                          "5-8=*"};
    Calculator one, two;
    im_window w, v;
    if (!calculator_init(&one, &w)) {
        TEST(false);
        return;
    }
    if (!calculator_init(&two, &v)) {
        TEST(false);
        calculator_free(&one);
        return;
    }
    one.schedule = two.schedule = schedule;
    one.host.clipboard_set_utf8 = two.host.clipboard_set_utf8 = write_text;
    one.host.clipboard_get_utf8 = two.host.clipboard_get_utf8 = read_text;
    one.clipboard_sequence = two.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    for (size_t i = 0; i < sizeof sums / sizeof *sums; i++) {
        std_key(&one.calc, STD_KEY_C);
        std_key(&two.calc, STD_KEY_C);
        for (const char *at = sums[i]; *at; at++) {
            TEST(calculator_small(&w, one.page == STANDARD_PAGE));
            im_window *both[] = {&w, &v};
            for (int k = 0; k < 2; k++)
                if (*at == '\b') key(both[k], 8, 0);
                else type(both[k], (char[]){*at, 0});
            TEST(txt_eq(one.shown, two.shown) && txt_eq(one.expression, two.expression));
            TEST(one.unfinished == two.unfinished && one.calc.error == two.calc.error);
            char copied[sizeof clipboard];
            txt_set(clipboard, sizeof clipboard, "none");
            key(&w, 'C', IM_MOD_CTRL);
            txt_set(copied, sizeof copied, clipboard);
            txt_set(clipboard, sizeof clipboard, "none");
            key(&v, 'C', IM_MOD_CTRL);
            TEST(txt_eq(copied, clipboard));
        }
    }
    if (one.page == STANDARD_PAGE) TEST(calculator_small(&w, true));
    std_key(&one.calc, STD_KEY_C);
    type(&w, "1/3=");
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "1/3"));
    char was[sizeof one.shown];
    txt_set(was, sizeof was, one.shown);
    txt_set(clipboard, sizeof clipboard, "12 apples");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(one.shown, was) && one.notice);
    /* A button or a key that is held through the change does nothing in the other window. */
    std_key(&one.calc, STD_KEY_C);
    type(&w, "4");
    for (int i = 0; i < 4; i++) {
        bool held = i & 2; /* a key of the keyboard, or a button of the window */
        if (held) w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 8});
        else point(&w, one.page == SMALL_PAGE ? 4 : 19, IM_POINTER_DOWN);
        TEST(held || (one.down != NO_CONTROL && one.repeat_at));
        TEST(calculator_small(&w, i & 1) && one.down == NO_CONTROL && !one.repeat_at);
        txt_set(was, sizeof was, one.shown);
        calculator_tick(&w);
        if (held) {
            w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 8, .key_repeat = true});
            w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 8});
        } else point(&w, one.page == SMALL_PAGE ? 4 : 19, IM_POINTER_UP);
        TEST(txt_eq(one.shown, was));
        type(&w, "56");
    }
    /* So does what is shown in place of a number that cannot be kept yet. */
    std_key(&one.calc, STD_KEY_C);
    type(&w, "5+");
    key(&w, 'M', IM_MOD_CTRL);
    txt_set(was, sizeof was, one.shown);
    TEST(one.unfinished && !calculator_enabled(&one, RESULT));
    for (int i = 0; i < 2; i++)
        TEST(calculator_small(&w, one.page == STANDARD_PAGE) && one.unfinished && txt_eq(one.shown, was) &&
             !calculator_enabled(&one, RESULT));
    calculator_free(&one);
    calculator_free(&two);
    TEST(calc_live_bytes() == 0);
}

/* One press on the middle of a control: 0 with the mouse, 1 with a finger, 2 with a pen. Released outside it does
   nothing. */
static void press_small(im_window *w, int control, int device, bool outside) {
    const im_pointer_kind kinds[] = {IM_POINTER_KIND_MOUSE, IM_POINTER_KIND_TOUCH, IM_POINTER_KIND_PEN};
    PadRect r;
    TEST(calculator_bounds(w->user, control, &r));
    im_event e = {.kind = device ? IM_TOUCH_DOWN : IM_POINTER_DOWN, .pointer_kind = kinds[device],
                  .pointer_id = device ? 7 : 0, .x = r.x + r.w / 2, .y = r.y + r.h / 2,
                  .mouse_button = device ? IM_MOUSE_BUTTON_NONE : IM_MOUSE_BUTTON_PRIMARY};
    w->event(w, &e);
    if (outside) {
        e.x = -20;
        e.kind = device ? IM_TOUCH_MOVE : IM_POINTER_MOVE;
        w->event(w, &e);
    }
    e.kind = device ? IM_TOUCH_UP : IM_POINTER_UP;
    w->event(w, &e);
}

/* Every key of the small window does what its label says, once, and its button goes back. */
static void small_keys(void) {
    static const struct { const char *label, *shows; } does[] = {
        {"CE", "0"}, {"C", "0"}, {"⌫", "2"}, {"÷", "24"}, {"7", "247"}, {"8", "248"}, {"9", "249"}, {"×", "24"},
        {"4", "244"}, {"5", "245"}, {"6", "246"}, {"−", "24"}, {"1", "241"}, {"2", "242"}, {"3", "243"}, {"+", "24"},
        {"±", "−24"}, {"0", "240"}, {".", "24."}, {"=", "60"}};
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.schedule = schedule;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    TEST(calculator_small(&w, true) && pad_count(PAD_SMALL) == (int)(sizeof does / sizeof *does));
    for (int device = 0; device < 3; device++) {
        for (int i = 0; i < pad_count(PAD_SMALL); i++) {
            const PadKey *k = pad_key(PAD_SMALL, i);
            std_key(&a.calc, STD_KEY_C);
            type(&w, "36+24");
            press_small(&w, i, device, true);
            TEST(txt_eq(a.shown, "24") && a.down == NO_CONTROL);
            press_small(&w, i, device, false);
            bool op = k->action >= STD_KEY_ADD && k->action <= STD_KEY_DIVIDE;
            const char *shows = op ? "60" : does[i].shows; /* the next operator finishes 36 + 24 */
            if (!txt_eq(k->label, does[i].label) || !txt_eq(a.shown, shows)) {
                im_print("small key ");
                im_print(k->label);
                im_print(" shows ");
                im_print(a.shown);
                im_print("\n");
            }
            TEST(txt_eq(k->label, does[i].label) && txt_eq(a.shown, shows));
            if (op) TEST((int)a.calc.pending == k->action - STD_KEY_ADD + STD_OP_ADD);
        }
        press_small(&w, PAGE_ACTION, device, true);
        TEST(a.page == SMALL_PAGE);
        press_small(&w, PAGE_ACTION, device, false);
        TEST(a.page == STANDARD_PAGE);
        press_small(&w, PAGE_ACTION, device, true);
        TEST(a.page == STANDARD_PAGE);
        press_small(&w, PAGE_ACTION, device, false);
        TEST(a.page == SMALL_PAGE);
    }
    /* A digit repeats only while it is held. */
    std_key(&a.calc, STD_KEY_C);
    point(&w, 4, IM_POINTER_DOWN);
    TEST(!a.repeated && requested > 400 && requested <= 450);
    for (int i = 0; i < 3; i++) {
        a.repeat_at = im_host_now_ms(&a.host);
        calculator_tick(&w);
        TEST(requested > 50 && requested <= 75);
    }
    point(&w, 4, IM_POINTER_UP);
    TEST(txt_eq(a.shown, "777"));
    /* Tab reaches the button, and Enter and Space press it. */
    for (int i = 0; i < 2; i++) {
        a.focus = NO_CONTROL;
        for (int k = 0; k <= pad_count(PAD_SMALL) + 1 && a.focus != PAGE_ACTION; k++) key(&w, 9, 0);
        TEST(a.focus == PAGE_ACTION);
        key(&w, i ? 32 : 13, 0);
        TEST(a.page == STANDARD_PAGE && a.focus == PAGE_ACTION);
        key(&w, i ? 32 : 13, 0);
        TEST(a.page == SMALL_PAGE && a.focus == PAGE_ACTION);
    }
    /* The caption around it has the measures of the SDK's title bar. */
    im_palette *p = &system_style.palette;
    im_fixed icon = 2 * im_value(p, IM_VALUE_TitleBarIconMargin)[2] + im_value(p, IM_VALUE_TitleBarIconMaxWidth)[0];
    im_fixed drag = im_value(p, IM_VALUE_TitleBarMinDragRegionWidth)[0];
    FirstRow wide = {.width = 400};
    small_row(&wide);
    TEST(wide.items[0].x == (400 - 138 - 40) * IM_ONE && wide.items[0].width == 40 * IM_ONE);
    TEST(a.row.items[0].x == icon + drag);
    /* It takes a press on the whole height of the title bar, and none below or beside it. */
    PadRect back;
    TEST(calculator_bounds(&a, PAGE_ACTION, &back) && back.y == 2 && back.h == 28);
    const struct { int x, y; bool goes; } presses[] = {
        {back.x, 0, true}, {back.x + back.w - 1, 31, true}, {back.x, 32, false}, {back.x - 1, 10, false},
        {back.x + back.w, 10, false}};
    for (size_t i = 0; i < sizeof presses / sizeof *presses; i++) {
        im_event e = {.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = presses[i].x,
                      .y = presses[i].y};
        TEST((calculator_caption_hit(&w, e.x, e.y, 96) == IM_CAPTION_CONTROL) == presses[i].goes);
        w.event(&w, &e);
        e.kind = IM_POINTER_UP;
        w.event(&w, &e);
        TEST((a.page == STANDARD_PAGE) == presses[i].goes && calculator_small(&w, true));
    }
    /* Tab goes the button, the result and the keys, and Shift+Tab the same way back. */
    std_key(&a.calc, STD_KEY_C);
    type(&w, "5");
    a.focus = PAGE_ACTION;
    for (int i = -1; i < pad_count(PAD_SMALL); i++) {
        key(&w, 9, 0);
        TEST(a.focus == (i < 0 ? RESULT : i));
    }
    for (int i = pad_count(PAD_SMALL) - 2; i >= -2; i--) {
        key(&w, 9, IM_MOD_SHIFT);
        TEST(a.focus == (i == -2 ? PAGE_ACTION : i == -1 ? RESULT : i));
    }
    /* The arrows go one key each way, and from an edge to the other end of the row or column, as in Standard. */
    a.focus = 4;
    const struct { int key, to; } arrows[] = {{39, 5}, {40, 9}, {37, 8}, {37, 11}, {38, 7}, {38, 3}, {38, 19}};
    for (size_t i = 0; i < sizeof arrows / sizeof *arrows; i++) {
        key(&w, arrows[i].key, 0);
        TEST(a.focus == arrows[i].to);
    }
    /* A held Backspace repeats as a digit does. */
    a.focus = NO_CONTROL;
    std_key(&a.calc, STD_KEY_C);
    type(&w, "98765");
    point(&w, 2, IM_POINTER_DOWN);
    TEST(requested > 400 && requested <= 450);
    for (int i = 0; i < 3; i++) {
        a.repeat_at = im_host_now_ms(&a.host);
        calculator_tick(&w);
        TEST(requested > 50 && requested <= 75);
    }
    point(&w, 2, IM_POINTER_UP);
    TEST(txt_eq(a.shown, "98"));
    /* What the small window leaves out acts from the keyboard. */
    const struct { const char *typed; int key, mods; const char *shows; } keys[] = {
        {"200+10%", 0, 0, "20"}, {"4r", 0, 0, "0.25"}, {"5q", 0, 0, "25"}, {"9@", 0, 0, "3"},
        {"6", 'M', IM_MOD_CTRL, "6"}, {"1", 'P', IM_MOD_CTRL, "1"}, {"", 'R', IM_MOD_CTRL, "7"},
        {"3", 'Q', IM_MOD_CTRL, "3"}, {"", 'R', IM_MOD_CTRL, "4"}, {"8", 'L', IM_MOD_CTRL, "8"},
        {"7", 0x78, 0, "−7"}, {"7", 0x2e, 0, "0"}};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
        std_key(&a.calc, STD_KEY_C);
        type(&w, keys[i].typed);
        if (keys[i].key) key(&w, keys[i].key, keys[i].mods);
        if (!txt_eq(a.shown, keys[i].shows)) {
            im_print("small key ");
            im_print(keys[i].typed);
            im_print(" shows ");
            im_print(a.shown);
            im_print("\n");
        }
        TEST(txt_eq(a.shown, keys[i].shows));
    }
    TEST(!std_has_memory(&a.calc));
    /* An error stands there until the next digit, and a click on the result copies it. */
    std_key(&a.calc, STD_KEY_C);
    type(&w, "1/0=");
    TEST(a.calc.error && !calculator_enabled(&a, RESULT) && !calculator_enabled(&a, 3));
    type(&w, "5");
    TEST(!a.calc.error && txt_eq(a.shown, "5") && calculator_enabled(&a, 3));
    for (int device = 0; device < 3; device++) {
        txt_set(clipboard, sizeof clipboard, "none");
        press_small(&w, RESULT, device, false);
        TEST(txt_eq(clipboard, "5") && a.notice && txt_eq(a.notice, "Copied"));
    }
    /* The menu of the result copies, and the focus is back where it was. */
    a.focus = RESULT;
    txt_set(clipboard, sizeof clipboard, "none");
    key(&w, 0x5d, 0);
    TEST(menu_open(&a));
    key(&w, 13, 0);
    TEST(!menu_open(&a) && a.focus == RESULT && txt_eq(clipboard, "5"));
    calculator_free(&a);
    TEST(calc_live_bytes() == 0);
}

static bool paint_at(im_window *w, int percent) {
    const PageSpec *spec = &pages[((Calculator *)w->user)->page];
    im_canvas c = {.width = spec->width * percent / 100, .height = (spec->height * percent + 50) / 100,
                   .scale = (float)percent / 100};
    c.pixels = im_alloc((size_t)c.width * c.height * sizeof(uint32_t));
    if (!c.pixels) return false;
    w->paint(w, &c);
    im_free(c.pixels);
    return true;
}

static bool stay_in_front(im_window *w, bool on) {
    return on && im_window_set_topmost(w, on);
}

/* Where Windows refuses the way back too, the window closes and the program ends with an error. */
static void small_ends(void) {
    for (int i = 0; i < 2; i++) {
        Calculator a;
        im_window w;
        im_window_placement place;
        if (!calculator_init(&a, &w)) {
            TEST(false);
            return;
        }
        TEST(im_window_open(&w, false) && calculator_small(&w, true) && calculator_small(&w, false));
        refusals = 0;
        a.set_place = i ? refuse_place_once : refuse_place;
        if (i) a.set_topmost = stay_in_front; /* it would stay in front for ever */
        click(&w, PAGE_ACTION);
        TEST(refusals == 2 - i && a.failed && !im_window_get_placement(&w, &place));
        calculator_free(&a);
        TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
    }
}

static void small_tests(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.clipboard_set_utf8 = write_text;
    a.host.clipboard_get_utf8 = read_text;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    TEST(im_window_open(&w, false));
    if (!w.state) {
        calculator_free(&a);
        return;
    }
    im_window_placement full, small;
    TEST(paint_at(&w, 100)); /* the first picture brings the title bar */
    TEST(im_window_get_placement(&w, &full));
    full.left = full.top = 20; /* every size below fits a screen of 1024 by 768 from here */
    TEST(im_window_set_placement(&w, &full) && im_window_get_placement(&w, &full));
    type(&w, "7+12.");
    click(&w, PAGE_ACTION);
    TEST(a.page == SMALL_PAGE && w.width == 248 && w.height == 305 && !a.notice);
    TEST(im_window_get_placement(&w, &small));
    type(&w, "5");
    TEST(txt_eq(a.shown, "12.5"));
    TEST(im_window_set_client_size(&w, 400, 305) && w.width == 400 && w.height == 305);
    TEST(im_window_set_client_size(&w, 248, 305) && w.width == 248 && w.height == 305);
    TEST(!im_window_set_client_size(&w, 401, 305) && !im_window_set_client_size(&w, 248, 306));
    TEST(!im_window_set_client_size(&w, 247, 305) && !im_window_set_client_size(&w, 248, 304));
    small.left += 40;
    small.top += 30;
    small.width += 24;
    TEST(im_window_set_placement(&w, &small) && im_window_get_placement(&w, &small));
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "12.5"));
    txt_set(clipboard, sizeof clipboard, "30");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.shown, "30"));
    type(&w, "300");
    /* Escape lets go of a held button, closes the menu and clears the sum, and only then does it go back. */
    std_key(&a.calc, STD_KEY_MS);
    int seven = 4;
    TEST(pad_key(PAD_SMALL, seven)->action == STD_KEY_7);
    point(&w, seven, IM_POINTER_DOWN);
    key(&w, 27, 0);
    TEST(a.page == SMALL_PAGE && a.down == NO_CONTROL && txt_eq(a.shown, "300"));
    point(&w, seven, IM_POINTER_UP);
    a.focus = RESULT;
    key(&w, 0x5d, 0);
    TEST(menu_open(&a));
    key(&w, 27, 0);
    TEST(a.page == SMALL_PAGE && !menu_open(&a) && a.focus == RESULT && txt_eq(a.shown, "300"));
    std_key(&a.calc, STD_KEY_C);
    type(&w, "7+12.5");
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 27});
    TEST(a.page == SMALL_PAGE && txt_eq(a.shown, "0") && !a.calc.pending && std_has_memory(&a.calc));
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 27, .key_repeat = true});
    TEST(a.page == SMALL_PAGE); /* holding it goes no further */
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 27});
    key(&w, 'R', IM_MOD_CTRL);
    TEST(txt_eq(a.shown, "307")); /* what = would have shown */
    key(&w, 'L', IM_MOD_CTRL);
    const char *zeros[] = {"5+0", "5-5="}; /* a 0 is shown, but there is something to clear */
    for (int i = 0; i < 2; i++) {
        type(&w, zeros[i]);
        TEST(txt_eq(a.shown, "0"));
        key(&w, 27, 0);
        TEST(a.page == SMALL_PAGE && !a.calc.expression[0] && !a.calc.pending);
    }
    std_key(&a.calc, STD_KEY_C);
    type(&w, "1/0=");
    TEST(a.calc.error);
    key(&w, 27, 0);
    TEST(a.page == SMALL_PAGE && !a.calc.error);
    key(&w, 27, 0);
    TEST(a.page == STANDARD_PAGE && same_place(&w, &full));
    TEST(im_window_set_client_size(&w, 400, 500) && im_window_get_placement(&w, &full));
    /* The keypad of the small window: every key is there, and those it leaves out still work from the keyboard. */
    click(&w, PAGE_ACTION);
    TEST(a.page == SMALL_PAGE && same_place(&w, &small));
    key(&w, 'C', 0);
    a.focus = NO_CONTROL;
    std_key(&a.calc, STD_KEY_C);
    for (int i = 0; pad_key(PAD_SMALL, i); i++)
        if (pad_key(PAD_SMALL, i)->action <= STD_KEY_9) {
            std_key(&a.calc, STD_KEY_C);
            click(&w, i);
            TEST(a.calc.display[0] == '0' + pad_key(PAD_SMALL, i)->action && !a.calc.display[1]);
        }
    std_key(&a.calc, STD_KEY_C);
    type(&w, "50%");
    TEST(!a.notice);
    std_key(&a.calc, STD_KEY_C);
    type(&w, "91");
    /* Each step of the change can fail, in both directions. The window that was there stays, and the next try works. */
    for (int i = 0; i < 4; i++) {
        refuse_step(&a, i);
        click(&w, PAGE_ACTION);
        TEST(refusals);
        refuse_step(&a, -1);
        TEST(a.page == SMALL_PAGE && same_place(&w, &small) && a.notice && txt_eq(a.notice, "Full view failed"));
        TEST(!im_window_set_client_size(&w, 401, 305) && txt_eq(a.shown, "91") && !a.failed);
    }
    click(&w, PAGE_ACTION);
    TEST(a.page == STANDARD_PAGE && same_place(&w, &full) && txt_eq(a.shown, "91"));
    for (int i = 0; i < 8; i++) {
        bool maximized = i >= 4;
        TEST(im_window_set_state(&w, maximized ? IM_WINDOW_MAXIMIZED : IM_WINDOW_NORMAL));
        refuse_step(&a, i % 4);
        click(&w, PAGE_ACTION);
        TEST(refusals);
        refuse_step(&a, -1);
        TEST(a.page == STANDARD_PAGE && a.notice && txt_eq(a.notice, "Keep on top failed"));
        TEST((im_window_get_state(&w) == IM_WINDOW_MAXIMIZED) == maximized);
        if (maximized) TEST(im_window_set_state(&w, IM_WINDOW_NORMAL));
        TEST(same_place(&w, &full) && txt_eq(a.shown, "91") && !a.failed);
        TEST(im_window_set_client_size(&w, 600, 560) && im_window_set_placement(&w, &full));
    }
    /* A maximized window comes back maximized. */
    TEST(im_window_set_state(&w, IM_WINDOW_MAXIMIZED));
    click(&w, PAGE_ACTION);
    TEST(a.page == SMALL_PAGE && im_window_get_state(&w) == IM_WINDOW_NORMAL && same_place(&w, &small));
    click(&w, PAGE_ACTION);
    TEST(im_window_get_state(&w) == IM_WINDOW_MAXIMIZED && im_window_set_state(&w, IM_WINDOW_NORMAL));
    TEST(same_place(&w, &full));
    /* A place that is on no screen any more comes back on one. */
    a.place[1].left = a.place[1].top = 30000;
    click(&w, PAGE_ACTION);
    im_window_placement back;
    TEST(a.page == SMALL_PAGE && im_window_get_placement(&w, &back) && back.left < 20000 && back.top < 20000);
    TEST(back.width == small.width && back.height == small.height);
    /* Minimized, maximized and restored it is still the small one, within its limits. */
    const im_window_state_kind states[] = {IM_WINDOW_MINIMIZED, IM_WINDOW_NORMAL, IM_WINDOW_MAXIMIZED,
                                           IM_WINDOW_NORMAL};
    for (size_t i = 0; i < sizeof states / sizeof *states; i++) {
        TEST(im_window_set_state(&w, states[i]) && a.page == SMALL_PAGE && txt_eq(a.shown, "91"));
        if (states[i] != IM_WINDOW_MINIMIZED) TEST(w.width >= 248 && w.width <= 400 && w.height == 305);
    }
    TEST(same_place(&w, &back) && !im_window_set_client_size(&w, 401, 305));
    /* Another scale keeps both windows whole. */
    for (int i = 0; i < 4; i++) {
        bool small_one = !(i & 1); /* out of each of the two at 150 percent, and once more at 100 */
        TEST(paint_at(&w, i < 2 ? 150 : 100) && a.dpi == (i < 2 ? 144 : 96) && !a.failed);
        TEST((a.page == SMALL_PAGE) == small_one && txt_eq(a.shown, "91"));
        click(&w, PAGE_ACTION);
        TEST(same_place(&w, small_one ? &full : &back));
    }
    click(&w, PAGE_ACTION);
    /* A page that Windows refuses leaves the small window as it was, and says so. */
    for (int i = 0; i < 2; i++) {
        TEST(a.page == STANDARD_PAGE && calculator_small(&w, true));
        allowed_sizes = i; /* the full window is refused, or the page after it */
        a.set_client = refuse_later;
        key(&w, '2', IM_MOD_ALT);
        a.set_client = im_window_set_client_size;
        TEST(a.page == SMALL_PAGE && same_place(&w, &back) && a.notice && txt_eq(a.notice, "Page change failed"));
        TEST(!im_window_set_client_size(&w, 401, 305) && txt_eq(a.shown, "91") && !a.failed);
        TEST(calculator_small(&w, false) && same_place(&w, &full));
    }
    /* Each page opens from the small window at its own size and not in front, with the number Standard hands over. */
    a.set_topmost = order;
    for (int page = STANDARD_PAGE; page <= DATE_PAGE; page++) {
        TEST(calculator_switch(&w, STANDARD_PAGE) && im_window_set_placement(&w, &full));
        std_key(&a.calc, STD_KEY_C);
        type(&w, "91");
        click(&w, PAGE_ACTION);
        TEST(a.page == SMALL_PAGE && in_front);
        key(&w, 'H', IM_MOD_ALT);
        TEST(a.page == SMALL_PAGE && !a.notice);
        key(&w, '1' + page, IM_MOD_ALT);
        TEST((int)a.page == page && !in_front && im_window_set_client_size(&w, 600, 600));
        if (page == SCIENTIFIC_PAGE) TEST(txt_eq(a.sci.display, "91"));
    }
    TEST(im_window_close(&w));
    calculator_free(&a);
    TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
}

static void clipboard_tests(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.clipboard_set_utf8 = write_text;
    a.host.clipboard_get_utf8 = read_text;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    a.host.now_ms = test_time;
    a.schedule = schedule;
    clock_ms = 5000;
    type(&w, "10+23");
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "23") && a.notice && requested == 900);
    clock_ms += 800;
    click(&w, RESULT);
    TEST(a.notice_until == clock_ms + 900);
    key(&w, 13, 0);
    TEST(!a.notice && txt_eq(a.shown, "33"));
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "33"));
    txt_set(clipboard, sizeof clipboard, "1/0");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.notice && txt_eq(a.shown, "33"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "56"));
    key(&w, 27, 0);
    type(&w, "3*99");
    Standard before = a.calc;
    uint32_t count = history_count(&a.history);
    const char *bad[] = {"", "12,34", "00x42", "1//3", "2e-", "1/0", "1 2", "\xff"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        txt_set(clipboard, sizeof clipboard, bad[i]);
        key(&w, 'V', IM_MOD_CTRL);
        TEST(a.notice && !memcmp(&before, &a.calc, sizeof before) && history_count(&a.history) == count);
    }
    txt_set(clipboard, sizeof clipboard, "1/3");
    key(&w, 'V', IM_MOD_CTRL);
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "1/3"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "1") && big_is_one(&a.calc.cur.d));
    key(&w, 27, 0);
    type(&w, "1/0=");
    TEST(a.calc.error);
    int saved = writes;
    a.focus = RESULT;
    key(&w, 0x5d, 0);
    TEST(a.result_menu && a.result_menu->menu.depth && a.result_menu->items[0].disabled);
    key(&w, 13, 0);
    key(&w, 27, 0);
    TEST(a.calc.error && writes == saved);
    key(&w, 'C', IM_MOD_CTRL);
    TEST(writes == saved);
    txt_set(a.format.decimal_sep, sizeof a.format.decimal_sep, ",");
    txt_set(a.format.grouping_sep, sizeof a.format.grouping_sep, ".");
    txt_set(a.format.digits[1], sizeof a.format.digits[1], "١");
    txt_set(clipboard, sizeof clipboard, "-١.234,5");
    key(&w, 'V', IM_MOD_CTRL);
    key(&w, 'C', IM_MOD_CTRL);
    TEST(!a.calc.error && txt_eq(clipboard, "-١234,5"));
    txt_set(clipboard, sizeof clipboard, "1.234");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.calc.display, "1234"));
    txt_set(clipboard, sizeof clipboard, "1.5");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.calc.display, "1.5"));
    key(&w, 46, 0);
    type(&w, "7");
    TEST(txt_eq(a.shown, "7"));
    im_number_format_default(&a.format);
    txt_set(a.format.negative_sign, sizeof a.format.negative_sign, "neg");
    key(&w, 27, 0);
    type(&w, "1/3=");
    txt_set(a.format.decimal_sep, sizeof a.format.decimal_sep, "/");
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "1⁄3"));
    key(&w, 27, 0);
    type(&w, "3*");
    key(&w, 'V', IM_MOD_CTRL);
    key(&w, 13, 0);
    TEST(txt_eq(a.calc.display, "1"));
    txt_set(clipboard, sizeof clipboard, "neg1/5");
    key(&w, 'V', IM_MOD_CTRL);
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "neg1/5") && txt_eq(a.calc.display, "-1.5"));
    im_number_format_default(&a.format);
    key(&w, 27, 0);
    type(&w, "4+");
    txt_set(clipboard, sizeof clipboard, "23");
    key(&w, 'V', IM_MOD_CTRL);
    key(&w, 46, 0);
    TEST(txt_eq(a.shown, "0") && a.calc.pending == STD_OP_ADD);
    type(&w, "2=");
    TEST(txt_eq(a.shown, "6"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "8"));
    Num one = num_from_i64(1);
    Num min = num_make(int_from_i64(1), big_shl(&one.d, NUM_MAX_BITS - 1));
    TEST(!std_paste(&a.calc, &min));
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_len(clipboard) == NUM_MAX_BITS + 1);
    key(&w, 27, 0);
    key(&w, 'V', IM_MOD_CTRL);
    int cmp = 1;
    TEST(!num_cmp(&a.calc.cur, &min, &cmp) && cmp == 0);
    memset(clipboard, '1', sizeof clipboard - 1);
    clipboard[sizeof clipboard - 1] = 0;
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.notice && !num_cmp(&a.calc.cur, &min, &cmp) && cmp == 0);
    num_free(&one);
    num_free(&min);
    key(&w, 27, 0);
    type(&w, "7");
    point(&w, RESULT, IM_TOUCH_DOWN);
    key(&w, 27, 0);
    clock_ms += 501;
    w.tick(&w);
    TEST(!a.result_menu->menu.depth);
    point(&w, RESULT, IM_TOUCH_UP);
    key(&w, 27, 0);
    type(&w, "7");
    point(&w, RESULT, IM_TOUCH_DOWN);
    type(&w, "/0=");
    clock_ms += 501;
    w.tick(&w);
    TEST(a.calc.error && !a.result_menu->menu.depth);
    point(&w, RESULT, IM_TOUCH_UP);
    key(&w, 27, 0);
    type(&w, "7");
    saved = writes;
    int old_reads = reads;
    for (int i = 1; i < PAGE_COUNT; i++) {
        a.page = (Page)i;
        if (expr_page(&a) || a.page == PROGRAMMER_PAGE) continue; /* Small, Scientific, and Programmer copy and paste too. */
        key(&w, 'V', IM_MOD_CTRL);
        key(&w, 'C', IM_MOD_CTRL);
        TEST(reads == old_reads && writes == saved && txt_eq(a.shown, "7"));
    }
    a.page = STANDARD_PAGE;
    a.focus = RESULT;
    key(&w, 0x79, IM_MOD_SHIFT);
    TEST(a.result_menu && a.result_menu->menu.depth == 1 && a.result_menu->menu.levels[0]->menu.keyboard);
    if (a.result_menu && a.result_menu->menu.depth) {
        im_rect box = a.result_menu->menu.levels[0]->bounds;
        TEST(a.result_menu->manager.host == &a.host);
        TEST(box.top == 158 * IM_ONE && box.right == 311 * IM_ONE && box.left > 150 * IM_ONE && box.left < box.right);
    }
    key(&w, 27, 0);
    TEST(a.focus == RESULT && writes == saved && txt_eq(a.shown, "7"));
    key(&w, 0x5d, 0);
    key(&w, 40, 0);
    key(&w, 13, 0);
    TEST(writes == saved + 1 && txt_eq(clipboard, "7"));
    saved = writes;
    point(&w, RESULT, IM_TOUCH_DOWN);
    clock_ms += 500;
    w.tick(&w);
    point(&w, RESULT, IM_TOUCH_UP);
    TEST(a.result_menu && a.result_menu->menu.depth && writes == saved);
    txt_set(clipboard, sizeof clipboard, "old");
    a.notice = NULL;
    {
        im_rect mbox = a.result_menu->menu.levels[0]->bounds;
        int mx = (int)((int64_t)(mbox.left + mbox.right) * a.dpi / (2 * 96 * IM_ONE));
        int my = (int)((int64_t)(mbox.top + mbox.bottom) * a.dpi / (2 * 96 * IM_ONE));
        im_event tap = {.kind = IM_TOUCH_DOWN, .pointer_kind = IM_POINTER_KIND_TOUCH, .pointer_id = 31, .x = mx, .y = my};
        w.event(&w, &tap);
        tap.kind = IM_TOUCH_UP;
        w.event(&w, &tap);
    }
    TEST(a.result_menu && !a.result_menu->menu.depth && writes == saved + 1 &&
         txt_eq(clipboard, "7") && a.notice_kind == COPIED && a.notice && txt_eq(a.notice, "Copied"));
    saved = writes;
    point(&w, RESULT, IM_TOUCH_DOWN);
    clock_ms += 500;
    w.tick(&w);
    point(&w, RESULT, IM_TOUCH_UP);
    TEST(a.result_menu && a.result_menu->menu.depth && writes == saved);
    key(&w, 27, 0);
    TEST(a.result_menu && !a.result_menu->menu.depth && writes == saved);
    PadRect result;
    TEST(calculator_bounds(&a, RESULT, &result));
    im_event pen = {.kind=IM_TOUCH_DOWN, .pointer_kind=IM_POINTER_KIND_PEN, .pointer_id=23,
                    .pointer_valid_mask=IM_POINTER_HAS_PEN_FLAGS, .pen_flags=IM_PEN_FLAG_BARREL,
                    .x=result.x+6, .y=result.y+6};
    w.event(&w, &pen);
    pen.kind = IM_TOUCH_CANCEL;
    w.event(&w, &pen);
    TEST(!a.result_menu->context.secondary);
    pen.kind = IM_TOUCH_DOWN;
    w.event(&w, &pen);
    pen.kind = IM_TOUCH_UP;
    w.event(&w, &pen);
    TEST(a.result_menu && a.result_menu->menu.depth && writes == saved);
    w.event(&w, &(im_event){.kind=IM_THEME_CHANGED});
    TEST(a.result_menu && !a.result_menu->menu.depth);
    for (int scale = 1; scale <= 3; scale += 2) {
        a.width = pages[STANDARD_PAGE].width * scale;
        a.height = pages[STANDARD_PAGE].height * scale;
        a.dpi = 96 * scale;
        a.focus = RESULT;
        key(&w, 0x5d, 0);
        if (a.result_menu && a.result_menu->menu.depth) {
            im_rect box = a.result_menu->menu.levels[0]->bounds;
            TEST(a.result_menu->manager.host == &a.host);
            TEST(box.top == 158 * IM_ONE && box.right == 311 * IM_ONE && box.left > 150 * IM_ONE && box.left < box.right);
        } else {
            TEST(false);
        }
        key(&w, 27, 0);
        PadRect r;
        TEST(calculator_bounds(&a, RESULT, &r));
        im_event right = {.kind=IM_POINTER_DOWN, .mouse_button=IM_MOUSE_BUTTON_SECONDARY,
                          .x=r.x+r.w-1, .y=r.y+2};
        w.event(&w, &right);
        right.kind = IM_POINTER_UP;
        w.event(&w, &right);
        TEST(a.result_menu && a.result_menu->menu.depth);
        if (a.result_menu && a.result_menu->menu.depth) {
            im_rect box = a.result_menu->menu.levels[0]->bounds;
            TEST(box.left >= 0 && box.top >= 0 && box.right <= a.result_menu->menu.work.right &&
                 box.bottom <= a.result_menu->menu.work.bottom);
        }
        click(&w, 8);
        TEST(a.result_menu && !a.result_menu->menu.depth && writes == saved && txt_eq(a.shown, "7"));
    }
    a.clipboard_error = test_clipboard_error;
    test_clip_err = IM_CLIPBOARD_ERR_BUSY;
    for (int paste = 0; paste < 2; paste++) {
        int *attempts = paste ? &reads : &writes;
        int start = *attempts;
        txt_set(clipboard, sizeof clipboard, "42");
        busy_attempts = 100;
        key(&w, paste ? 'V' : 'C', IM_MOD_CTRL);
        TEST(*attempts == start + 1 && clipboard_pending(&a) && !a.notice && txt_eq(a.shown, "7") &&
             txt_eq(clipboard, "42"));
        for (int t = 0; t < 62; t++) {
            clock_ms += 25;
            calculator_tick(&w);
        }
        TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.shown, "7") && txt_eq(clipboard, "42"));
        int after_exhaust = *attempts;
        busy_attempts = 2;
        key(&w, paste ? 'V' : 'C', IM_MOD_CTRL);
        TEST(*attempts == after_exhaust + 1 && clipboard_pending(&a));
        for (int t = 0; t < 2; t++) {
            clock_ms += 25;
            calculator_tick(&w);
        }
        TEST(!clipboard_pending(&a) && *attempts == after_exhaust + 3 &&
             (paste ? txt_eq(a.shown, "42") : txt_eq(clipboard, "7")));
    }
    /* Post-clear publication loss is reported distinctly and never retried. */
    busy = true;
    test_clip_err = IM_CLIPBOARD_ERR_LOST;
    writes = 0;
    key(&w, 'C', IM_MOD_CTRL);
    TEST(writes == 1 && a.notice_kind == COPY_LOST && a.notice &&
         txt_eq(a.notice, "Clipboard cleared; copy failed. Try again."));
    {
        Num lost_val = num_from_i64(42);
        writes = 0;
        a.notice = NULL;
        calculator_copy_value(&w, &lost_val);
        num_free(&lost_val);
        TEST(writes == 1 && a.notice_kind == COPY_LOST && a.notice &&
             txt_eq(a.notice, "Clipboard cleared; copy failed. Try again."));
    }
    /* Preparation failure (OOM) keeps prior clipboard content, uses the ordinary failure message and never retries. */
    test_clip_err = IM_CLIPBOARD_ERR_OUT_OF_MEMORY;
    txt_set(clipboard, sizeof clipboard, "prior-content");
    writes = 0;
    a.notice = NULL;
    key(&w, 'C', IM_MOD_CTRL);
    TEST(writes == 1 && a.notice_kind == COPY_FAILED && a.notice &&
         txt_eq(a.notice, "Copy failed. Try again.") && txt_eq(clipboard, "prior-content"));
    busy = false;
    {
        char got[64] = {0};
        size_t got_len = 0;
        TEST(im_host_clipboard_get_utf8(&a.host, got, sizeof got, &got_len) == IM_HOST_OK &&
             got_len == txt_len("prior-content") && memcmp(got, "prior-content", got_len) == 0);
    }
    test_clip_err = IM_CLIPBOARD_ERR_BUSY;
    busy = false;
    calculator_free(&a);
    reads = writes = 0;
    clock_ms = 0;
}

typedef struct ClipAsyncTestCtx {
    int announce_count;
    int lost_announces;
    char last_announce[64];
    int schedule_calls;
    bool schedule_fail;
    int schedule_fail_count;
} ClipAsyncTestCtx;

static ClipAsyncTestCtx g_ca;

static im_host_result ca_announce(void *ctx, const char *text) {
    (void)ctx;
    g_ca.announce_count++;
    if (text && txt_eq(text, "Clipboard cleared; copy failed. Try again.")) g_ca.lost_announces++;
    txt_set(g_ca.last_announce, sizeof g_ca.last_announce, text ? text : "");
    return IM_HOST_OK;
}

static bool ca_schedule(im_window *w, uint32_t delay) {
    (void)w;
    g_ca.schedule_calls++;
    requested = delay;
    if (g_ca.schedule_fail) return false;
    if (g_ca.schedule_fail_count > 0) {
        g_ca.schedule_fail_count--;
        return false;
    }
    return true;
}

static im_status ca_fail_start_thread(im_thread **thread, void (*routine)(IM_CONTEXT void *), IM_CONTEXT void *ctx) {
    (void)thread;
    (void)routine;
    (void)ctx;
    return IM_ERR_NO_RESOURCES;
}

static im_status ca_fail_cond_wait(im_cond *cond, im_mutex *lock, uint32_t ms) {
    (void)cond;
    (void)lock;
    (void)ms;
    return IM_ERR_NOT_OWNER;
}

typedef struct ClipWorkerGate {
    im_mutex lock;
    im_cond ev;
    bool hold;
    bool ignore_cancel_for_commit;
    bool check_seq;
    int advance_clock_on_get;
    int entered;
    int set_calls;
    int get_calls;
    int published_count;
    bool ret_ok;
    bool commit_val;
    bool publish;
    im_clipboard_error err;
    char lost_text[32];
    char last_set[256];
    char paste_text[256];
} ClipWorkerGate;

static ClipWorkerGate g_cw;
static volatile uint32_t g_cw_clock_bump = 0;
static volatile int32_t g_detach_attempts = 0;

static uint32_t ca_test_time(void *ctx) {
    (void)ctx;
    return clock_ms + __atomic_load_n(&g_cw_clock_bump, __ATOMIC_ACQUIRE);
}

static im_status ca_fail_detach_once(im_thread **thread) {
    if (__atomic_add_fetch(&g_detach_attempts, 1, __ATOMIC_ACQ_REL) == 1) return IM_ERR_NO_RESOURCES;
    return im_thread_detach(thread);
}

static im_clipboard_error cw_last_err(void) {
    return (im_clipboard_error)__atomic_load_n(&g_cw.err, __ATOMIC_ACQUIRE);
}

static bool cw_try_set(im_window *w, const char *text, size_t len, uint32_t expected_seq,
                       const volatile int32_t *cancel, bool *out_committed) {
    (void)w;
    im_mutex_lock(&g_cw.lock);
    g_cw.entered++;
    g_cw.set_calls++;
    im_cond_broadcast(&g_cw.ev);
    while (g_cw.hold) im_cond_wait(&g_cw.ev, &g_cw.lock);
    bool is_lost_job = g_cw.lost_text[0] && text && len == txt_len(g_cw.lost_text) &&
                       memcmp(text, g_cw.lost_text, len) == 0;
    if (is_lost_job) {
        if (out_committed) *out_committed = true;
        __atomic_store_n(&g_cw.err, IM_CLIPBOARD_ERR_LOST, __ATOMIC_RELEASE);
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        return false;
    }
    if (g_cw.check_seq && expected_seq != test_clip_seq) {
        if (out_committed) *out_committed = false;
        __atomic_store_n(&g_cw.err, IM_CLIPBOARD_ERR_CHANGED, __ATOMIC_RELEASE);
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        return false;
    }
    if (!g_cw.ignore_cancel_for_commit && cancel && __atomic_load_n(cancel, __ATOMIC_ACQUIRE)) {
        if (out_committed) *out_committed = false;
        __atomic_store_n(&g_cw.err, IM_CLIPBOARD_ERR_CANCELLED, __ATOMIC_RELEASE);
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        return false;
    }
    if (out_committed) *out_committed = g_cw.commit_val;
    bool ok = g_cw.ret_ok;
    if (ok && g_cw.publish && text && len < sizeof g_cw.last_set) {
        memcpy(g_cw.last_set, text, len);
        g_cw.last_set[len] = 0;
        g_cw.published_count++;
    }
    im_cond_broadcast(&g_cw.ev);
    im_mutex_unlock(&g_cw.lock);
    return ok;
}

static bool cw_try_get(im_window *w, uint32_t expected_seq, size_t max_bytes,
                       char *out, size_t cap, size_t *out_len, const volatile int32_t *cancel) {
    (void)w;
    (void)expected_seq;
    (void)max_bytes;
    (void)cancel;
    im_mutex_lock(&g_cw.lock);
    g_cw.entered++;
    g_cw.get_calls++;
    im_cond_broadcast(&g_cw.ev);
    while (g_cw.hold) im_cond_wait(&g_cw.ev, &g_cw.lock);
    if (g_cw.advance_clock_on_get) {
        __atomic_add_fetch(&g_cw_clock_bump, (uint32_t)g_cw.advance_clock_on_get, __ATOMIC_RELEASE);
        g_cw.advance_clock_on_get = 0;
    }
    bool ok = g_cw.ret_ok;
    if (ok && out && cap > 0) {
        size_t n = txt_len(g_cw.paste_text);
        if (n >= cap) ok = false;
        else {
            memcpy(out, g_cw.paste_text, n + 1);
            if (out_len) *out_len = n;
        }
    }
    im_cond_broadcast(&g_cw.ev);
    im_mutex_unlock(&g_cw.lock);
    return ok;
}

static bool cw_wait_entered(int target, uint32_t timeout_ms) {
    uint32_t loops = timeout_ms / 5u + 1u;
    for (uint32_t i = 0; i < loops; i++) {
        im_mutex_lock(&g_cw.lock);
        bool hit = g_cw.entered >= target;
        im_mutex_unlock(&g_cw.lock);
        if (hit) return true;
        im_thread_sleep_ms(5);
    }
    return false;
}

static void cw_reset(bool hold, bool ret_ok, bool commit_val, bool publish, im_clipboard_error err) {
    im_mutex_lock(&g_cw.lock);
    g_cw.hold = hold;
    g_cw.ignore_cancel_for_commit = false;
    g_cw.check_seq = false;
    g_cw.advance_clock_on_get = 0;
    g_cw.entered = 0;
    g_cw.set_calls = 0;
    g_cw.get_calls = 0;
    g_cw.published_count = 0;
    g_cw.ret_ok = ret_ok;
    g_cw.commit_val = commit_val;
    g_cw.publish = publish;
    __atomic_store_n(&g_cw.err, err, __ATOMIC_RELEASE);
    __atomic_store_n(&g_cw_clock_bump, 0u, __ATOMIC_RELEASE);
    g_cw.lost_text[0] = 0;
    g_cw.last_set[0] = 0;
    im_mutex_unlock(&g_cw.lock);
}

static bool ca_init_stub(Calculator *a, im_window *w) {
    if (!calculator_init(a, w)) return false;
    g_ca = (ClipAsyncTestCtx){0};
    reads = writes = 0;
    busy = false;
    busy_attempts = 0;
    test_clip_err = IM_CLIPBOARD_ERR_BUSY;
    test_clip_seq = 1u;
    clock_ms = 10000;
    requested = 0;
    a->host.clipboard_set_utf8 = write_text;
    a->host.clipboard_get_utf8 = read_text;
    a->host.announce = ca_announce;
    a->host.now_ms = test_time;
    a->clipboard_error = test_clipboard_error;
    a->clipboard_sequence = test_clipboard_sequence;
    a->schedule = ca_schedule;
    a->invalidate = collect;
    return true;
}

static void ca_tick_n(im_window *w, int n, uint32_t step_ms) {
    for (int i = 0; i < n; i++) {
        clock_ms += step_ms;
        w->tick(w);
    }
}

static void clipboard_async_tests(void) {
    g_cw.lock = (im_mutex)IM_MUTEX_INIT;
    g_cw.ev = (im_cond)IM_COND_INIT;

    /* 1. start_seq == 0u refuses copy immediately on attempt 1 without writing or retrying. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        type(&w, "42");
        txt_set(clipboard, sizeof clipboard, "keep");
        test_clip_seq = 0u;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(writes == 0 && !clipboard_pending(&a) && a.notice &&
             txt_eq(a.notice, "Copy failed. Try again.") && txt_eq(clipboard, "keep") &&
             g_ca.announce_count == 1 && txt_eq(g_ca.last_announce, "Copy failed. Try again."));
        test_clip_seq = 1u;
        calculator_free(&a);
    }

    /* 2. Intervening clipboard publication (test_clip_seq++) aborts copy and paste retries cleanly. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        type(&w, "10+5");
        txt_set(clipboard, sizeof clipboard, "old");
        busy_attempts = 10;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && writes == 1);
        txt_set(clipboard, sizeof clipboard, "newer-user-copy");
        test_clip_seq++;
        busy_attempts = 0;
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && writes == 1 && txt_eq(clipboard, "newer-user-copy") &&
             a.notice && txt_eq(a.notice, "Copy failed. Try again."));

        a.notice = NULL;
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && reads == 1);
        txt_set(clipboard, sizeof clipboard, "999");
        test_clip_seq++;
        busy_attempts = 0;
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && reads == 1 && txt_eq(a.shown, "5") &&
             a.calc.pending == STD_OP_ADD && a.notice && txt_eq(a.notice, "Paste unavailable"));
        calculator_free(&a);
    }

    /* 3. Delayed tick past deadline_ms emits ONE terminal notice; extra tick emits zero more. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        type(&w, "77");
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && !a.notice && g_ca.announce_count == 0);
        ca_tick_n(&w, 1, 1600);
        TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Copy failed. Try again."));
        int ann_after = g_ca.announce_count;
        a.notice = NULL;
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && !a.notice && g_ca.announce_count == ann_after);

        busy_attempts = 100;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && !a.notice);
        ca_tick_n(&w, 1, 1600);
        TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Paste unavailable") && txt_eq(a.shown, "77"));
        ann_after = g_ca.announce_count;
        a.notice = NULL;
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && !a.notice && g_ca.announce_count == ann_after);
        calculator_free(&a);
    }

    /* 4. Idle completion + notice expiry + invalidate + exact im_host_announce counts. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        type(&w, "123");
        busy_attempts = 2;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && g_ca.announce_count == 0);
        ca_tick_n(&w, 1, 25);
        TEST(clipboard_pending(&a) && g_ca.announce_count == 0);
        part_count = 0;
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Copied") &&
             txt_eq(clipboard, "123") && g_ca.announce_count == 1 &&
             txt_eq(g_ca.last_announce, "Copied") && part_count > 0);
        part_count = 0;
        ca_tick_n(&w, 1, 900);
        TEST(!a.notice && part_count > 0 && g_ca.announce_count == 1);

        txt_set(clipboard, sizeof clipboard, "456");
        busy_attempts = 2;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && g_ca.announce_count == 1);
        ca_tick_n(&w, 1, 25);
        TEST(clipboard_pending(&a) && g_ca.announce_count == 1);
        part_count = 0;
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && txt_eq(a.shown, "456") &&
             g_ca.announce_count == 2 && txt_eq(g_ca.last_announce, "Pasted") && part_count > 0);
        calculator_free(&a);
    }

    /* 5. Timer failure recovery (initial arm and mid-retry) via clipboard_on_schedule_failed. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        type(&w, "55");
        busy_attempts = 10;
        g_ca.schedule_fail = true;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Copy failed. Try again."));

        g_ca.schedule_fail = false;
        a.notice = NULL;
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        g_ca.schedule_fail_count = 2;
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Paste unavailable"));
        calculator_free(&a);
    }

    /* 6. Worker failure recovery: thread start failure and cond_wait_ms fallback. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.clipboard_set_utf8 = a.default_clip_set;
        a.host.clipboard_get_utf8 = a.default_clip_get;
        a.clipboard_error = cw_last_err;
        cw_reset(false, true, true, true, IM_CLIPBOARD_OK);
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        a.clip_start_thread = ca_fail_start_thread;
        type(&w, "88");
        key(&w, 'C', IM_MOD_CTRL);
        TEST(!clipboard_pending(&a) && calculator_clip_workers_live() == 0 &&
             a.notice && txt_eq(a.notice, "Copy failed. Try again."));

        a.clip_start_thread = im_thread_start;
        a.clip_cond_wait_ms = ca_fail_cond_wait;
        a.notice = NULL;
        cw_reset(true, true, true, true, IM_CLIPBOARD_OK);
        key(&w, 'C', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        bool finished = false;
        for (int i = 0; i < 40 && !finished; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25;
            w.tick(&w);
            finished = !clipboard_pending(&a);
        }
        TEST(finished && a.notice && txt_eq(a.notice, "Copied") && txt_eq(g_cw.last_set, "88"));
        calculator_free(&a);
        for (int i = 0; i < 200 && calculator_clip_workers_live() > 0; i++) im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0);
    }

    /* 7. Irreversible copy commit point (out_committed) on real ClipWorker. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.clipboard_set_utf8 = a.default_clip_set;
        a.host.clipboard_get_utf8 = a.default_clip_get;
        a.clipboard_error = cw_last_err;
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        type(&w, "314");

        /* 7a. Pre-clear cancel (committed=false, ERR_CANCELLED) emits zero Clipboard cleared message. */
        cw_reset(true, false, false, false, IM_CLIPBOARD_ERR_CANCELLED);
        key(&w, 'C', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && a.cancelled_copy != NULL && !a.notice);
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        for (int i = 0; i < 40 && a.cancelled_copy != NULL; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25;
            w.tick(&w);
        }
        TEST(a.cancelled_copy == NULL && !a.notice && txt_eq(a.shown, "314"));

        /* 7b. Post-clear loss (committed=true, ERR_LOST) racing Escape emits distinct cleared notice. */
        cw_reset(true, false, true, false, IM_CLIPBOARD_ERR_LOST);
        g_cw.ignore_cancel_for_commit = true;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && a.cancelled_copy != NULL);
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        for (int i = 0; i < 40 && a.cancelled_copy != NULL; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25;
            w.tick(&w);
        }
        TEST(a.cancelled_copy == NULL && a.notice &&
             txt_eq(a.notice, "Clipboard cleared; copy failed. Try again."));

        /* 7c. Post-clear loss racing deadline emits distinct cleared notice. */
        a.notice = NULL;
        cw_reset(true, false, true, false, IM_CLIPBOARD_ERR_LOST);
        g_cw.ignore_cancel_for_commit = true;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        ca_tick_n(&w, 1, 1600);
        TEST(!clipboard_pending(&a) && a.cancelled_copy != NULL);
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        for (int i = 0; i < 40 && a.cancelled_copy != NULL; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25;
            w.tick(&w);
        }
        TEST(a.cancelled_copy == NULL && a.notice &&
             txt_eq(a.notice, "Clipboard cleared; copy failed. Try again."));

        calculator_free(&a);
        for (int i = 0; i < 200 && calculator_clip_workers_live() > 0; i++) im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0);
    }

    /* 8. Overlapping superseding copy jobs on real ClipWorker deliver only the newest ("333"). */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.clipboard_set_utf8 = a.default_clip_set;
        a.host.clipboard_get_utf8 = a.default_clip_get;
        a.clipboard_error = cw_last_err;
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        cw_reset(true, true, true, true, IM_CLIPBOARD_OK);
        g_cw.check_seq = true;
        calculator_copy_text(&w, "111");
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        calculator_copy_text(&w, "222");
        calculator_copy_text(&w, "333");
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        bool done = false;
        for (int i = 0; i < 60 && !done; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25;
            w.tick(&w);
            done = !clipboard_pending(&a);
        }
        TEST(done && g_cw.published_count == 1 && a.notice && txt_eq(a.notice, "Copied") &&
             txt_eq(g_cw.last_set, "333"));

        /* R1-F1: A -> B -> C where A fails post-clear ERR_LOST while B is also cancelled still reports A's loss. */
        a.notice = NULL;
        g_ca.lost_announces = 0;
        cw_reset(true, true, true, true, IM_CLIPBOARD_OK);
        txt_set(g_cw.lost_text, sizeof g_cw.lost_text, "aaa");
        calculator_copy_text(&w, "aaa");
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        calculator_copy_text(&w, "bbb");
        calculator_copy_text(&w, "ccc");
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        for (int i = 0; i < 60; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25;
            w.tick(&w);
            if (!clipboard_pending(&a) && !a.cancelled_copy) break;
        }
        TEST(g_ca.lost_announces == 1 && !clipboard_pending(&a) && !a.cancelled_copy);

        /* R1-F2: Final paste retry started at 1499 ms that finishes at 1502 ms is discarded past deadline. */
        a.host.now_ms = ca_test_time;
        clock_ms = 10000;
        key(&w, 27, 0);
        type(&w, "55");
        a.notice = NULL;
        cw_reset(false, false, false, false, IM_CLIPBOARD_ERR_BUSY);
        txt_set(g_cw.paste_text, sizeof g_cw.paste_text, "999");
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        im_mutex_lock(&g_cw.lock);
        g_cw.ret_ok = true;
        __atomic_store_n(&g_cw.err, IM_CLIPBOARD_OK, __ATOMIC_RELEASE);
        g_cw.advance_clock_on_get = 3;
        im_mutex_unlock(&g_cw.lock);
        clock_ms = 11499;
        w.tick(&w);
        TEST(!clipboard_pending(&a) && txt_eq(a.shown, "55") &&
             a.notice && txt_eq(a.notice, "Paste unavailable"));
        a.host.now_ms = test_time;
        __atomic_store_n(&g_cw_clock_bump, 0u, __ATOMIC_RELEASE);

        calculator_free(&a);
        for (int i = 0; i < 200 && calculator_clip_workers_live() > 0; i++) im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0);
    }

    /* R1-F3: Copy staging OOM still cancels an older pending paste so it cannot mutate state later. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        type(&w, "55");
        txt_set(clipboard, sizeof clipboard, "999");
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        calc_fail_allocation(1, true);
        key(&w, 'C', IM_MOD_CTRL);
        calc_fail_allocation(0, false);
        TEST(!clipboard_pending(&a));
        busy_attempts = 0;
        ca_tick_n(&w, 1, 25);
        TEST(txt_eq(a.shown, "55"));
        calculator_free(&a);
    }

    /* 9. Full cancellation matrix + extra tick + continued calculation. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));

        /* Focus loss cancels paste. */
        type(&w, "12+");
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        w.event(&w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
        TEST(!clipboard_pending(&a));
        busy_attempts = 0;
        ca_tick_n(&w, 1, 25);
        TEST(txt_eq(a.shown, "12"));

        /* Deactivation cancels copy. */
        busy_attempts = 10;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        w.event(&w, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = false});
        TEST(!clipboard_pending(&a));
        busy_attempts = 0;
        ca_tick_n(&w, 1, 25);

        /* Number format change cancels retry. */
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
        TEST(!clipboard_pending(&a));
        busy_attempts = 0;
        ca_tick_n(&w, 1, 25);

        /* Escape precedence: result menu > held press > pending retry > Clear. */
        key(&w, 27, 0);
        type(&w, "98");
        busy_attempts = 10;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        PadRect rr;
        TEST(calculator_bounds(&a, RESULT, &rr));
        im_event rdn = {.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_SECONDARY,
                        .x = rr.x + rr.w / 2, .y = rr.y + rr.h / 2};
        w.event(&w, &rdn);
        rdn.kind = IM_POINTER_UP;
        w.event(&w, &rdn);
        TEST(a.result_menu && a.result_menu->menu.depth > 0 && clipboard_pending(&a));
        key(&w, 27, 0); /* 1st Esc closes result menu */
        TEST((!a.result_menu || !a.result_menu->menu.depth) && clipboard_pending(&a));
        point(&w, 8, IM_POINTER_DOWN);
        TEST(a.down == 8 && clipboard_pending(&a));
        key(&w, 27, 0); /* 2nd Esc releases held button */
        TEST(a.down == NO_CONTROL && clipboard_pending(&a));
        key(&w, 27, 0); /* 3rd Esc cancels retry without clearing operand */
        TEST(!clipboard_pending(&a) && txt_eq(a.shown, "98"));
        key(&w, 27, 0); /* 4th Esc clears operand */
        TEST(txt_eq(a.shown, "0"));

        /* No-op calculator_switch keeps retry; accepted switch cancels it. */
        type(&w, "64");
        busy_attempts = 10;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        TEST(calculator_switch(&w, STANDARD_PAGE) && clipboard_pending(&a));
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE) && !clipboard_pending(&a));

        /* Accepted calculator_small cancels retry. */
        TEST(calculator_switch(&w, STANDARD_PAGE));
        type(&w, "31");
        busy_attempts = 10;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        TEST(calculator_small(&w, true) && !clipboard_pending(&a));
        TEST(calculator_small(&w, false));

        /* Typing cancels pending paste, but pending copy preserves original snapshot. */
        key(&w, 27, 0);
        type(&w, "5");
        txt_set(clipboard, sizeof clipboard, "999");
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        type(&w, "6");
        TEST(!clipboard_pending(&a) && txt_eq(a.shown, "56"));
        busy_attempts = 0;
        ca_tick_n(&w, 1, 25);
        TEST(txt_eq(a.shown, "56"));

        txt_set(clipboard, sizeof clipboard, "before");
        int w0 = writes;
        busy_attempts = 1;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && writes == w0 + 1);
        type(&w, "7");
        TEST(clipboard_pending(&a) && txt_eq(a.shown, "567"));
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && txt_eq(clipboard, "56") && txt_eq(a.shown, "567"));

        /* Scientific caret move and angle switch cancel pending paste. */
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        key(&w, 27, 0);
        type(&w, "12+");
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        key(&w, 37, 0); /* Left */
        TEST(!clipboard_pending(&a));
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        click(&w, PAGE_ACTION); /* DEG -> RAD */
        TEST(!clipboard_pending(&a));

        /* Programmer base, word size, and signedness changes cancel pending paste. */
        TEST(calculator_switch(&w, PROGRAMMER_PAGE));
        key(&w, 117, 0); /* DEC */
        key(&w, 27, 0);
        type(&w, "10");
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        key(&w, 116, 0); /* HEX */
        TEST(!clipboard_pending(&a));
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        click(&w, PROG_WORD_SIZE);
        key(&w, 40, 0);
        key(&w, 13, 0);
        TEST(!clipboard_pending(&a));
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        click(&w, PROG_SIGNED);
        TEST(!clipboard_pending(&a));

        /* History recall cancels pending paste. */
        TEST(calculator_switch(&w, STANDARD_PAGE));
        history_clear(&a.history);
        key(&w, 27, 0);
        type(&w, "2+3=");
        TEST(history_count(&a.history) == 1);
        a.pane.open = true;
        a.pane.tab = PANE_TAB_HISTORY;
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ENTRY;
        a.pane.focus_index = 0;
        key(&w, 13, 0);
        TEST(!clipboard_pending(&a));
        a.pane.has_focus = false;
        a.pane.open = false;

        /* Newer request supersedes older request. */
        txt_set(clipboard, sizeof clipboard, "77");
        busy_attempts = 10;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && a.clip.paste == false);
        busy_attempts = 1;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && a.clip.paste == true);
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && txt_eq(a.shown, "77"));

        /* Continued calculation works cleanly. */
        type(&w, "+3=");
        TEST(txt_eq(a.shown, "80"));
        calculator_free(&a);
    }

    /* 10. Executable Scientific undo/redo checks after async paste success vs refusal/cancel/OOM. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        key(&w, 27, 0);
        type(&w, "9+9");
        key(&w, 27, 0); /* seed undo */
        type(&w, "2+");
        size_t uc0 = scientific_undo_count(&a), rc0 = scientific_redo_count(&a);
        char top0[SCI_MAX_EXPRESSION + 1];
        TEST(scientific_undo_top(&a) != NULL);
        txt_set(top0, sizeof top0, scientific_undo_top(&a)->text);

        /* Busy timeout refusal leaves undo/redo unchanged. */
        txt_set(clipboard, sizeof clipboard, "7");
        busy_attempts = 100;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        ca_tick_n(&w, 1, 1600);
        TEST(!clipboard_pending(&a) && scientific_undo_count(&a) == uc0 &&
             scientific_redo_count(&a) == rc0 && scientific_undo_top(&a) &&
             txt_eq(scientific_undo_top(&a)->text, top0));

        /* Cancel leaves undo/redo unchanged. */
        busy_attempts = 10;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && scientific_undo_count(&a) == uc0 &&
             scientific_redo_count(&a) == rc0 && scientific_undo_top(&a) &&
             txt_eq(scientific_undo_top(&a)->text, top0));

        /* OOM on paste buffer leaves undo/redo unchanged. */
        busy_attempts = 0;
        calc_fail_allocation(1, true);
        key(&w, 'V', IM_MOD_CTRL);
        calc_fail_allocation(0, false);
        TEST(!clipboard_pending(&a) && scientific_undo_count(&a) == uc0 &&
             scientific_redo_count(&a) == rc0 && scientific_undo_top(&a) &&
             txt_eq(scientific_undo_top(&a)->text, top0));

        /* Async paste success pushes undo; Ctrl+Z restores "2+", Ctrl+Y reapplies "2+(7)". */
        busy_attempts = 1;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a));
        ca_tick_n(&w, 1, 25);
        TEST(!clipboard_pending(&a) && txt_eq(a.sci.text, "2+(7)") &&
             scientific_undo_count(&a) == uc0 + 1);
        key(&w, 'Z', IM_MOD_CTRL);
        TEST(txt_eq(a.sci.text, "2+") && a.sci.caret == 2);
        key(&w, 'Y', IM_MOD_CTRL);
        TEST(txt_eq(a.sci.text, "2+(7)"));
        calculator_free(&a);
    }

    /* 11. Bounded close with wedged external owner returns < 800 ms, releases cleanly, zero leaks. */
    {
        Calculator a;
        im_window w;
        TEST(calculator_init(&a, &w));
        a.clipboard_sequence = test_clipboard_sequence;
        a.clipboard_error = cw_last_err;
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        test_clip_seq = 1u;
        cw_reset(true, false, false, false, IM_CLIPBOARD_ERR_BUSY);
        key(&w, 'V', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        uint64_t t0 = im_host_now_ms(&a.host);
        calculator_free(&a);
        uint64_t close_ms = im_host_now_ms(&a.host) - t0;
        TEST(close_ms < 800);
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        for (int i = 0; i < 200 && calculator_clip_workers_live() > 0; i++) im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0);
    }

    /* R1-F4: Failed detach keeps handle owned and retries on last worker release. */
    {
        Calculator a;
        im_window w;
        TEST(calculator_init(&a, &w));
        __atomic_store_n(&g_detach_attempts, 0, __ATOMIC_RELEASE);
        a.clipboard_sequence = test_clipboard_sequence;
        a.clipboard_error = cw_last_err;
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        a.clip_detach_thread = ca_fail_detach_once;
        test_clip_seq = 1u;
        cw_reset(true, false, false, false, IM_CLIPBOARD_ERR_BUSY);
        key(&w, 'V', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        calculator_free(&a);
        TEST(__atomic_load_n(&g_detach_attempts, __ATOMIC_ACQUIRE) == 1);
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        for (int i = 0; i < 200 &&
             (calculator_clip_workers_live() > 0 || __atomic_load_n(&g_detach_attempts, __ATOMIC_ACQUIRE) < 2);
             i++)
            im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0 && __atomic_load_n(&g_detach_attempts, __ATOMIC_ACQUIRE) == 2);
    }

    im_cond_destroy(&g_cw.ev);
    im_mutex_destroy(&g_cw.lock);
    TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
}

static int test_mon_x = 0, test_mon_w = 1920, test_mon_h = 1080;
static unsigned test_mon_hz = 60;
static bool test_two_monitors = false;
static int test_get_pl_calls = 0;
static int test_fail_get_pl_after = -1;
static int test_refuse_set_pl_after = -1;
static im_window_placement test_pl = {100, 100, 320, 481, 96, IM_WINDOW_NORMAL};
static bool test_refuse_set_pl = false;
static im_window_state_kind test_win_state = IM_WINDOW_NORMAL;
static Calculator *test_pl_app = NULL;
static bool pane_test_monitor(unsigned index, im_monitor *out) {
    if (!out) return false;
    if (index == 0) {
        *out = (im_monitor){.x = test_mon_x, .y = 0, .width = test_mon_w, .height = test_mon_h,
                            .refresh_hz = test_mon_hz, .primary = true};
        return true;
    }
    if (index == 1 && test_two_monitors) {
        *out = (im_monitor){.x = test_mon_x + test_mon_w, .y = 0, .width = 1920, .height = 1080,
                            .refresh_hz = test_mon_hz, .primary = false};
        return true;
    }
    return false;
}
static bool pane_test_get_pl(const im_window *w, im_window_placement *out) {
    (void)w;
    test_get_pl_calls++;
    if (test_fail_get_pl_after >= 0) {
        if (test_fail_get_pl_after == 0) return false;
        test_fail_get_pl_after--;
    }
    if (!out) return false;
    *out = test_pl;
    return true;
}
static bool pane_test_set_pl(im_window *w, const im_window_placement *pl) {
    (void)w;
    if (test_refuse_set_pl_after >= 0) {
        if (test_refuse_set_pl_after == 0) return false;
        test_refuse_set_pl_after--;
    }
    if (test_refuse_set_pl || !pl) return false;
    test_pl = *pl;
    if (test_pl_app) {
        test_pl_app->width = pl->width;
        test_pl_app->height = pl->height;
    }
    return true;
}
static im_window_state_kind pane_test_get_state(const im_window *w) {
    (void)w;
    return test_win_state;
}
static uint32_t pane_now_ms(im_window *w) {
    im_host real_host;
    im_win_host_init(&real_host, w);
    return im_host_now_ms(&real_host);
}
static bool rects_overlap(im_rect a, im_rect b) {
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}
static int px_of_dip(im_fixed dip, int dpi) {
    return (int)(((int64_t)dip * dpi + 48 * IM_ONE) / (96 * IM_ONE));
}
static void add_u64_str(char *buf, size_t cap, uint64_t v) {
    char tmp[32];
    size_t n = 0;
    do tmp[n++] = (char)('0' + v % 10); while (v /= 10);
    size_t i = 0;
    while (n && i + 1 < cap) buf[i++] = tmp[--n];
    buf[i] = 0;
}

static void pane_paint_now(im_window *w) {
    Calculator *a = w->user;
    im_canvas c = {.width = a->width, .height = a->height, .scale = (float)a->dpi / 96.0f,
                   .pixels = im_alloc((size_t)a->width * (size_t)a->height * 4)};
    TEST(c.pixels != NULL);
    if (c.pixels) {
        c.full_redraw = true;
        w->paint(w, &c);
        im_free(c.pixels);
    }
}

static void pane_tests(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.clipboard_get_utf8 = read_text;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_error = test_clipboard_error;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    a.get_monitor = pane_test_monitor;
    a.host.now_ms = test_time;
    a.schedule = schedule;
    im_appearance prev_style = system_style;
    test_mon_x = 0;
    test_mon_w = 1920;
    test_mon_h = 1080;

    /* Toggle docked on wide monitor, auto-grow and restore. */
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked && a.pane.auto_grown && a.width == 560);
    pane_paint_now(&w);
    TEST(!a.failed && a.pane.layout_count >= 4);
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open && a.width == 320);

    /* Manual resize past expected_width clears auto_grown and keeps user width on close. */
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.auto_grown && a.width == 560);
    a.width = 600;
    side_pane_sync_layout(&w);
    TEST(a.pane.docked && !a.pane.auto_grown);
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open && a.width == 600);

    /* Docking threshold boundary: 559 overlays, 560 docks, preserving active tab and scroll. */
    a.width = 320;
    test_mon_w = 320;
    test_mon_h = 481;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && !a.pane.docked && a.width == 320);
    pane_paint_now(&w);
    TEST(!a.failed);
    /* Exclusive overlay hit testing: clicking covered keypad '=' does not mutate display. */
    type(&w, "5+2=");
    TEST(txt_eq(a.shown, "7") && history_count(&a.history) == 1);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 270, .y = 450});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 270, .y = 450});
    TEST(txt_eq(a.shown, "7"));
    /* Escape closes narrow overlay and restores focus to HISTORY. */
    key(&w, 27, 0);
    TEST(!a.pane.open && a.focus == HISTORY);

    /* Recall preserves repeated equals (5+2=, recall 10, = -> 12) and recovers from error. */
    test_mon_w = 1920;
    test_mon_h = 1080;
    a.width = 320;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked);
    key(&w, 27, 0);
    type(&w, "10+0=");
    TEST(history_count(&a.history) == 2);
    key(&w, 27, 0);
    type(&w, "5+2=");
    TEST(txt_eq(a.shown, "7") && history_count(&a.history) == 3);
    /* Entry index 1 is "10"; recall via keyboard Tab -> History -> Memory -> Clear all -> Entry 0 -> Down. */
    a.focus = calculator_last_key(&a);
    key(&w, 9, 0);
    TEST(a.pane.has_focus && a.pane.focus_part == PANE_PART_TAB_HISTORY);
    key(&w, 9, 0);
    TEST(a.pane.focus_part == PANE_PART_TAB_MEMORY);
    key(&w, 9, 0);
    TEST(a.pane.focus_part == PANE_PART_CLEAR_ALL);
    key(&w, 9, 0);
    TEST(a.pane.focus_part == PANE_PART_ENTRY && a.pane.focus_index == 0);
    key(&w, 40, 0);
    TEST(a.pane.focus_index == 1);
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "10"));
    type(&w, "=");
    TEST(txt_eq(a.shown, "12"));

    /* Copy value independent of error / entering / RESULT disabled state. */
    key(&w, 27, 0);
    TEST(!a.pane.has_focus && a.focus == HISTORY);
    key(&w, 27, 0);
    type(&w, "1/0=");
    TEST(a.calc.error == CALC_DIV_ZERO && !calculator_enabled(&a, RESULT));
    int before_w = writes;
    const HistoryEntry *he = history_get(&a.history, 0);
    TEST(he != NULL);
    if (he) calculator_copy_value(&w, &he->exact);
    TEST(writes == before_w + 1 && a.calc.error == CALC_DIV_ZERO && txt_eq(clipboard, "12"));

    /* Memory duplicate with distinct per-entry places, remove by index, Clear all preserves History. */
    key(&w, 27, 0);
    type(&w, "1435.2");
    key(&w, 'M', IM_MOD_CTRL);
    TEST(a.calc.memory->count == 1 && memory_places(a.calc.memory, 0) == 1);
    key(&w, 27, 0);
    type(&w, "1435.20");
    memory_write_places(a.calc.memory, MEM_STORE, 0, &a.calc.cur, 2);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    memory_set_places(a.calc.memory, 0, 2);
    TEST(a.calc.memory->count == 2 && memory_places(a.calc.memory, 0) == 2 && memory_places(a.calc.memory, 1) == 1);
    TEST(memory_remove(a.calc.memory, 0));
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    TEST(a.calc.memory->count == 1 && memory_places(a.calc.memory, 0) == 1);
    uint32_t saved_hist = history_count(&a.history);
    a.pane.tab = PANE_TAB_MEMORY;
    pane_paint_now(&w);
    /* Press Clear all and interrupt with Ctrl+P (M+) before release: mutation generation must cancel. */
    int cx = (int)(((int64_t)(a.pane.clear_rect.left + a.pane.clear_rect.right) / 2) * a.dpi / (96 * IM_ONE));
    int cy = (int)(((int64_t)(a.pane.clear_rect.top + a.pane.clear_rect.bottom) / 2) * a.dpi / (96 * IM_ONE));
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = cx, .y = cy});
    TEST(a.pane.down_part == PANE_PART_CLEAR_ALL);
    key(&w, 'P', IM_MOD_CTRL);
    TEST(a.pane.down_part == PANE_PART_NONE);
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = cx, .y = cy});
    TEST(a.calc.memory->count == 1);
    /* Clean Clear all on Memory preserves History. */
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = cx, .y = cy});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = cx, .y = cy});
    TEST(a.calc.memory->count == 0 && history_count(&a.history) == saved_hist);

    /* Ctrl+Z restores cleared Memory entry (places promoted to 2 by Ctrl+P on 1435.20); key repeat is ignored; removing one History entry also undoes. */
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.calc.memory->count == 1 && memory_places(a.calc.memory, 0) == 2);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL, .key_repeat = true});
    TEST(a.calc.memory->count == 1);
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Z', .mods = IM_MOD_CTRL});
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    TEST(saved_hist > 0);
    key(&w, 46, 0);
    TEST(history_count(&a.history) == saved_hist - 1);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(history_count(&a.history) == saved_hist);

    /* Crossing docking threshold cancels pending action and preserves tab. */
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.down_part = PANE_PART_CLEAR_ALL;
    a.width = 559;
    side_pane_sync_layout(&w);
    TEST(!a.pane.docked && a.pane.down_part == PANE_PART_NONE && a.pane.tab == PANE_TAB_HISTORY);
    a.width = 560;
    side_pane_sync_layout(&w);
    TEST(a.pane.docked && a.pane.tab == PANE_TAB_HISTORY);

    /* Page switches to non-History pages hide pane and restore it on return to Standard. */
    TEST(calculator_switch(&w, SMALL_PAGE));
    TEST(!a.pane.open && a.pane.requested_open);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(a.pane.open);
    TEST(calculator_switch(&w, DATE_PAGE));
    TEST(!a.pane.open && a.pane.requested_open);
    TEST(calculator_switch(&w, SETTINGS_PAGE));
    TEST(!a.pane.open && a.pane.requested_open);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(a.pane.open);

    /* History disabled state and empty Memory paint cleanly. */
    history_set_enabled(&a.history, false);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    pane_paint_now(&w);
    TEST(!a.failed && history_count(&a.history) == 0);
    history_set_enabled(&a.history, true);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);

    /* 1,000 History + 100 Memory bounds paint cleanly (O(visible) virtualization). */
    Num one = num_from_i64(1);
    for (int i = 0; i < HISTORY_CAPACITY + 5; i++)
        TEST(history_add(&a.history, HISTORY_STANDARD, "1+0", "1", &one) == CALC_OK);
    for (int i = 0; i < MEMORY_LIMIT + 5; i++)
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &one) == CALC_OK);
    num_free(&one);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.tab = PANE_TAB_HISTORY;
    pane_paint_now(&w);
    TEST(!a.failed && history_count(&a.history) == HISTORY_CAPACITY);
    TEST(a.pane.vbar.maximum > 0);
    im_fixed before_scroll = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
    TEST(im_scroll_bar_activate(&a.pane.vbar, IM_SCROLL_BAR_LARGE_INCREASE) == 1);
    TEST(a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset > before_scroll);
    im_fixed after_bar = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
    int wx = (int)(((int64_t)(a.pane.list_rect.left + a.pane.list_rect.right) / 2) * a.dpi / (96 * IM_ONE));
    int wy = (int)(((int64_t)(a.pane.list_rect.top + a.pane.list_rect.bottom) / 2) * a.dpi / (96 * IM_ONE));
    w.event(&w, &(im_event){.kind = IM_POINTER_WHEEL, .x = wx, .y = wy, .dy = -120});
    clock_ms += 500;
    w.tick(&w);
    TEST(a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset > after_bar);
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    key(&w, 35, 0);
    pane_paint_now(&w);
    TEST(!a.failed && a.pane.focus_index == HISTORY_CAPACITY - 1 &&
         a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset > 0);
    a.pane.has_focus = false;
    a.pane.tab = PANE_TAB_MEMORY;
    pane_paint_now(&w);
    TEST(!a.failed && a.calc.memory->count == MEMORY_LIMIT);

    /* --- Batch B Finding 19: real placement callbacks, refusal recovery, work-area changes, cancellation, focus --- */
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open);
    test_pl_app = &a;
    test_refuse_set_pl = false;
    test_win_state = IM_WINDOW_NORMAL;
    test_mon_x = 0;
    test_mon_w = 1920;
    test_mon_h = 1080;
    a.width = 320;
    a.height = 481;
    test_pl = (im_window_placement){100, 100, 320, 481, 96, IM_WINDOW_NORMAL};
    a.get_placement = pane_test_get_pl;
    a.set_placement = pane_test_set_pl;
    a.get_state = pane_test_get_state;

    /* Rightward auto-grow + exact restore. */
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked && a.pane.auto_grown && test_pl.left == 100 && test_pl.width == 560);
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open && !a.pane.auto_grown && test_pl.left == 100 && test_pl.width == 320);

    /* Leftward auto-grow near right edge + exact restore. */
    test_mon_w = 800;
    test_pl = (im_window_placement){480, 100, 320, 481, 96, IM_WINDOW_NORMAL};
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked && a.pane.auto_grown && a.pane.shifted_left &&
         test_pl.left == 240 && test_pl.width == 560);
    /* Refused restore on close preserves auto_grown and notifies; subsequent close succeeds. */
    test_refuse_set_pl = true;
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open && a.pane.auto_grown && a.notice != NULL && txt_eq(a.notice, "Could not restore window size"));
    test_refuse_set_pl = false;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked && a.pane.auto_grown);
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open && !a.pane.auto_grown && test_pl.left == 480 && test_pl.width == 320);

    /* Live IM_DISPLAYS_CHANGED / IM_WINDOW_MOVED clamps window and falls back to overlay when monitor shrinks. */
    test_mon_w = 600;
    test_pl = (im_window_placement){30, 100, 320, 481, 96, IM_WINDOW_NORMAL};
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked && test_pl.width == 560);
    test_pl.left = 100; /* protrudes past 600 */
    w.event(&w, &(im_event){.kind = IM_WINDOW_MOVED, .x = test_pl.left, .y = test_pl.top});
    TEST(a.pane.docked && test_pl.left == 40);
    test_mon_w = 400; /* below 560 threshold */
    w.event(&w, &(im_event){.kind = IM_DISPLAYS_CHANGED});
    TEST(!a.pane.docked && !a.pane.auto_grown);
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open);

    /* Off-monitor placement refuses auto-grow and falls back to overlay. */
    test_mon_w = 1920;
    test_pl = (im_window_placement){5000, 100, 320, 481, 96, IM_WINDOW_NORMAL};
    a.width = 320;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && !a.pane.docked && test_pl.width == 320);
    key(&w, 'H', IM_MOD_ALT);

    /* Switch back to non-placement wide mode for gesture/cancel tests. */
    a.get_placement = NULL;
    a.set_placement = NULL;
    a.get_state = NULL;
    test_pl_app = NULL;
    test_mon_w = 1920;
    test_mon_h = 1080;
    a.width = 560;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked);
    a.pane.tab = PANE_TAB_MEMORY;
    pane_paint_now(&w);
    int b_cx = px_of_dip((a.pane.clear_rect.left + a.pane.clear_rect.right) / 2, a.dpi);
    int b_cy = px_of_dip((a.pane.clear_rect.top + a.pane.clear_rect.bottom) / 2, a.dpi);
    int mem_before_cancel = a.calc.memory->count;
    TEST(mem_before_cancel == MEMORY_LIMIT);

    /* Real pointer down + threshold crossing + matching stale release leaves list unchanged. */
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = b_cx, .y = b_cy});
    TEST(a.pane.down_part == PANE_PART_CLEAR_ALL);
    a.width = 559;
    side_pane_sync_layout(&w);
    TEST(!a.pane.docked && a.pane.down_part == PANE_PART_NONE);
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = b_cx, .y = b_cy});
    TEST(a.calc.memory->count == mem_before_cancel);
    a.width = 560;
    side_pane_sync_layout(&w);

    /* Ctrl+Q, Ctrl+M, Ctrl+L cancel pending Clear all and ignore stale release. */
    int cancel_keys[3] = {'Q', 'M', 'L'};
    for (int i = 0; i < 3; i++) {
        if (!a.calc.memory->count) {
            Num v = num_from_i64(7);
            TEST(memory_write(a.calc.memory, MEM_STORE, 0, &v) == CALC_OK);
            num_free(&v);
            calculator_bump_list(&a);
            side_pane_on_list_mutation(&w);
        }
        int before_c = a.calc.memory->count;
        w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = b_cx, .y = b_cy});
        TEST(a.pane.down_part == PANE_PART_CLEAR_ALL);
        key(&w, cancel_keys[i], IM_MOD_CTRL);
        TEST(a.pane.down_part == PANE_PART_NONE);
        w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = b_cx, .y = b_cy});
        if (cancel_keys[i] == 'L') TEST(a.calc.memory->count == 0);
        else TEST(a.calc.memory->count == before_c);
    }

    /* Holding a keypad digit and moving/releasing over open pane cancels press without entering digit. */
    key(&w, 27, 0);
    PadRect d7;
    TEST(calculator_bounds(&a, 13, &d7));
    int d7x = d7.x + d7.w / 2, d7y = d7.y + d7.h / 2;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = d7x, .y = d7y});
    TEST(a.down == 13);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = b_cx, .y = b_cy});
    TEST(a.down == NO_CONTROL);
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = b_cx, .y = b_cy});
    TEST(txt_eq(a.shown, "0"));

    /* Switching between two History-capable pages cancels pending pane press. */
    Num seed = num_from_i64(5);
    TEST(memory_write(a.calc.memory, MEM_STORE, 0, &seed) == CALC_OK);
    num_free(&seed);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = b_cx, .y = b_cy});
    TEST(a.pane.down_part == PANE_PART_CLEAR_ALL);
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    TEST(a.pane.open && a.pane.down_part == PANE_PART_NONE);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(a.pane.open);

    /* Initiating keyboard focus restored on docked Escape (exits focus, stays open) and Alt+H (closes), and on overlay Escape (closes). */
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open);
    a.focus = calculator_last_key(&a);
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked);
    key(&w, 9, 0);
    TEST(a.pane.has_focus);
    key(&w, 27, 0);
    TEST(a.pane.open && !a.pane.has_focus && a.focus == calculator_last_key(&a));
    key(&w, 9, 0);
    TEST(a.pane.has_focus);
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open && a.focus == calculator_last_key(&a));
    /* Narrow overlay Escape closes pane and restores initiating focus. */
    a.width = 320;
    test_mon_w = 320;
    a.focus = calculator_last_key(&a);
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && !a.pane.docked);
    key(&w, 9, 0);
    TEST(a.pane.has_focus);
    key(&w, 27, 0);
    TEST(!a.pane.open && a.focus == calculator_last_key(&a));
    a.width = 560;
    test_mon_w = 1920;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked);
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 2;
    TEST(calculator_switch(&w, DATE_PAGE));
    TEST(!a.pane.open && !a.pane.has_focus);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(a.pane.open && a.pane.has_focus && a.pane.focus_part == PANE_PART_ENTRY && a.pane.focus_index == 2);

    /* --- Batch B Finding 20: distinct eviction identity, wheel/thumb/track/touch scroll, tab preservation, frame budget --- */
    history_clear(&a.history);
    memory_clear(a.calc.memory);
    for (int i = 1; i <= HISTORY_CAPACITY + 1; i++) {
        char num_s[32];
        add_u64_str(num_s, sizeof num_s, (uint64_t)i);
        Num v = num_from_i64(i);
        TEST(history_add(&a.history, HISTORY_STANDARD, num_s, num_s, &v) == CALC_OK);
        num_free(&v);
    }
    TEST(history_count(&a.history) == HISTORY_CAPACITY);
    TEST(txt_eq(history_get(&a.history, 0)->result, "1001") &&
         txt_eq(history_get(&a.history, HISTORY_CAPACITY - 1)->result, "2"));
    for (int i = 1; i <= MEMORY_LIMIT + 1; i++) {
        Num v = num_from_i64(i);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &v) == CALC_OK);
        num_free(&v);
    }
    TEST(a.calc.memory->count == MEMORY_LIMIT);
    char mbuf[32];
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 0, mbuf, sizeof mbuf);
    TEST(txt_eq(mbuf, "101"));
    calculator_format_value(&a.format, memory_get(a.calc.memory, MEMORY_LIMIT - 1), 0, mbuf, sizeof mbuf);
    TEST(txt_eq(mbuf, "2"));
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);

    /* Memory keyboard End / Home / Up / Down navigation. */
    a.pane.tab = PANE_TAB_MEMORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    pane_paint_now(&w);
    key(&w, 35, 0); /* End */
    TEST(a.pane.focus_index == MEMORY_LIMIT - 1);
    key(&w, 38, 0); /* Up */
    TEST(a.pane.focus_index == MEMORY_LIMIT - 2);
    key(&w, 36, 0); /* Home */
    TEST(a.pane.focus_index == 0);
    key(&w, 40, 0); /* Down */
    TEST(a.pane.focus_index == 1);

    /* Wheel notch scaling check on 1,000-entry History (no 4x scroll_div amplification). */
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 0;
    a.pane.tab_scroll[PANE_TAB_HISTORY] = 0;
    pane_paint_now(&w);
    int b_wx = px_of_dip((a.pane.list_rect.left + a.pane.list_rect.right) / 2, a.dpi);
    int b_wy = px_of_dip((a.pane.list_rect.top + a.pane.list_rect.bottom) / 2, a.dpi);
    requested = 0;
    w.event(&w, &(im_event){.kind = IM_POINTER_WHEEL, .x = b_wx, .y = b_wy, .dy = -120});
    TEST(requested > 0);
    clock_ms += 500;
    w.tick(&w);
    int64_t notch_dip = ((int64_t)a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset * (a.pane.scroll_div > 0 ? a.pane.scroll_div : 1)) / IM_ONE;
    TEST(notch_dip > 10 && notch_dip < 150);

    /* Real scrollbar track click & thumb drag via pointer events inside vbar.bounds. */
    im_rect vb = a.pane.vbar.bounds;
    int vbx = px_of_dip((vb.left + vb.right) / 2, a.dpi);
    int vb_top = px_of_dip(vb.top + 8 * IM_ONE, a.dpi);
    int vb_bot = px_of_dip(vb.bottom - 8 * IM_ONE, a.dpi);
    im_fixed before_track = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = vbx, .y = vb_bot});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = vbx, .y = vb_bot});
    TEST(a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset >= before_track);
    /* Thumb drag from top to middle. */
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = vbx, .y = vb_top});
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = vbx, .y = (vb_top + vb_bot) / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = vbx, .y = (vb_top + vb_bot) / 2});

    /* Real touch drag inside -> outside -> release outside and IM_TOUCH_CANCEL clear scroll_touch_active. */
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 11, .x = b_wx, .y = b_wy});
    TEST(a.pane.scroll_touch_active);
    w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_id = 11, .x = b_wx, .y = b_wy - 60});
    w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_id = 11, .x = 5, .y = b_wy - 80});
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 11, .x = 5, .y = b_wy - 80});
    TEST(!a.pane.scroll_touch_active);
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 12, .x = b_wx, .y = b_wy});
    TEST(a.pane.scroll_touch_active);
    w.event(&w, &(im_event){.kind = IM_TOUCH_CANCEL, .pointer_id = 12});
    TEST(!a.pane.scroll_touch_active);

    /* Deep History scroll preserved across switch to empty Memory and back. */
    memory_clear(a.calc.memory);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    key(&w, 35, 0); /* End -> scrolls deeply */
    pane_paint_now(&w);
    im_fixed deep_off = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
    TEST(deep_off > 0);
    int tx_mem = px_of_dip((a.pane.tab_rect[1].left + a.pane.tab_rect[1].right) / 2, a.dpi);
    int ty_mem = px_of_dip((a.pane.tab_rect[1].top + a.pane.tab_rect[1].bottom) / 2, a.dpi);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = tx_mem, .y = ty_mem});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = tx_mem, .y = ty_mem});
    TEST(a.pane.tab == PANE_TAB_MEMORY);
    pane_paint_now(&w);
    int tx_hist = px_of_dip((a.pane.tab_rect[0].left + a.pane.tab_rect[0].right) / 2, a.dpi);
    int ty_hist = px_of_dip((a.pane.tab_rect[0].top + a.pane.tab_rect[0].bottom) / 2, a.dpi);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = tx_hist, .y = ty_hist});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = tx_hist, .y = ty_hist});
    TEST(a.pane.tab == PANE_TAB_HISTORY);
    pane_paint_now(&w);
    TEST(a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset > 0);

    /* Virtualization count + O(log N) BIT heights + real-input moving-viewport timing across 100-300% (Gaps 5 & 6). */
    {
        im_monitor real_mon = {0};
        unsigned hz = (im_window_monitor(0, &real_mon) && real_mon.refresh_hz >= 30) ? real_mon.refresh_hz : 60u;
        test_mon_hz = hz;
        double budget_ms = 1000.0 / (double)hz;
        int saved_dpi = a.dpi, saved_w = a.width, saved_h = a.height;
        im_window_placement saved_pl = test_pl;
        memory_clear(a.calc.memory);
        for (int i = 0; i < MEMORY_LIMIT; i++) {
            Num mv = num_from_i64(1000 + i);
            TEST(memory_write(a.calc.memory, MEM_STORE, 0, &mv) == CALC_OK);
            num_free(&mv);
        }
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        static const int dpis[5] = {96, 144, 192, 240, 288};
        for (int list_i = 0; list_i < 2; list_i++) {
            PaneTab tab = list_i == 0 ? PANE_TAB_HISTORY : PANE_TAB_MEMORY;
            double worst_avg = 0.0, worst_max = 0.0;
            for (int d = 0; d < 5; d++) {
                a.dpi = dpis[d];
                a.width = 560 * a.dpi / 96;
                a.height = 540 * a.dpi / 96;
                test_pl.width = a.width;
                test_pl.height = a.height;
                a.pane.tab = tab;
                a.pane.docked = true;
                a.pane.has_focus = true;
                a.pane.focus_part = PANE_PART_ENTRY;
                a.pane.focus_index = 0;
                key(&w, 36, 0); /* Home: reset scroll to top via keyboard */
                a.pane.has_focus = false;
                a.pane.actions_index = -1;
                im_canvas perf_c = {.width = a.width, .height = a.height, .scale = (float)a.dpi / 96.0f,
                                    .pixels = im_alloc((size_t)a.width * (size_t)a.height * 4)};
                TEST(perf_c.pixels != NULL);
                if (!perf_c.pixels) continue;
                perf_c.full_redraw = true;
                w.paint(&w, &perf_c);
                im_dirty_rect pane_dirty = {
                    px_of_dip(a.pane.bounds.left, a.dpi),
                    px_of_dip(a.pane.bounds.top, a.dpi),
                    px_of_dip(a.pane.bounds.right, a.dpi),
                    px_of_dip(a.pane.bounds.bottom, a.dpi)
                };
                perf_c.full_redraw = false;
                perf_c.dirty_rects = &pane_dirty;
                perf_c.dirty_count = 1;
                uint32_t rb_before = a.pane.prefix_rebuilds;
                uint32_t ops_before = a.pane.height_ops;
                int lx = px_of_dip((a.pane.list_rect.left + a.pane.list_rect.right) / 2, a.dpi);
                int ly = px_of_dip((a.pane.list_rect.top + a.pane.list_rect.bottom) / 2, a.dpi);
                double sum_ms = 0.0, max_ms = 0.0;
                int frames = 0;
                /* 4 real mouse wheel ticks down */
                for (int f = 0; f < 4; f++) {
                    im_fixed off_b = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
                    w.event(&w, &(im_event){.kind = IM_POINTER_WHEEL, .x = lx, .y = ly, .dy = -240});
                    clock_ms += 500;
                    w.tick(&w);
                    im_fixed off_a = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
                    TEST(off_a > off_b);
                    uint32_t ft0 = pane_now_ms(&w);
                    TEST(ft0 > 0);
                    w.paint(&w, &perf_c);
                    uint32_t ft1 = pane_now_ms(&w);
                    TEST(ft1 >= ft0);
                    double dt = (double)(ft1 - ft0);
                    sum_ms += dt;
                    if (dt > max_ms) max_ms = dt;
                    frames++;
                    TEST(a.pane.measure_count > 0 && a.pane.measure_count < 25);
                    TEST(a.pane.layout_count > 0 && a.pane.layout_count < 40);
                }
                /* 2 real scrollbar track clicks (down then up) */
                im_rect inc_r, dec_r, thumb_r;
                if (im_scroll_bar_part_rect(&a.pane.vbar, IM_SCROLL_BAR_LARGE_INCREASE, &inc_r) && inc_r.bottom > inc_r.top) {
                    int bx = px_of_dip((inc_r.left + inc_r.right) / 2, a.dpi);
                    int by = px_of_dip((inc_r.top + inc_r.bottom) / 2, a.dpi);
                    im_fixed off_b = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
                    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = bx, .y = by});
                    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = bx, .y = by});
                    im_fixed off_a = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
                    TEST(off_a > off_b);
                    uint32_t ft0 = pane_now_ms(&w);
                    w.paint(&w, &perf_c);
                    uint32_t ft1 = pane_now_ms(&w);
                    TEST(ft1 >= ft0);
                    double dt = (double)(ft1 - ft0);
                    sum_ms += dt;
                    if (dt > max_ms) max_ms = dt;
                    frames++;
                    TEST(a.pane.measure_count > 0 && a.pane.measure_count < 25);
                    TEST(a.pane.layout_count > 0 && a.pane.layout_count < 40);
                } else {
                    TEST(false);
                }
                if (im_scroll_bar_part_rect(&a.pane.vbar, IM_SCROLL_BAR_LARGE_DECREASE, &dec_r) && dec_r.bottom > dec_r.top) {
                    int bx = px_of_dip((dec_r.left + dec_r.right) / 2, a.dpi);
                    int by = px_of_dip((dec_r.top + dec_r.bottom) / 2, a.dpi);
                    im_fixed off_b = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
                    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = bx, .y = by});
                    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = bx, .y = by});
                    im_fixed off_a = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
                    TEST(off_a < off_b);
                    uint32_t ft0 = pane_now_ms(&w);
                    w.paint(&w, &perf_c);
                    uint32_t ft1 = pane_now_ms(&w);
                    TEST(ft1 >= ft0);
                    double dt = (double)(ft1 - ft0);
                    sum_ms += dt;
                    if (dt > max_ms) max_ms = dt;
                    frames++;
                    TEST(a.pane.measure_count > 0 && a.pane.measure_count < 25);
                    TEST(a.pane.layout_count > 0 && a.pane.layout_count < 40);
                } else {
                    TEST(false);
                }
                /* 4 real scrollbar thumb drags across the track */
                TEST(im_scroll_bar_part_rect(&a.pane.vbar, IM_SCROLL_BAR_THUMB, &thumb_r));
                im_rect vb = a.pane.vbar.bounds;
                int tx = px_of_dip((thumb_r.left + thumb_r.right) / 2, a.dpi);
                int ty = px_of_dip((thumb_r.top + thumb_r.bottom) / 2, a.dpi);
                int span = px_of_dip(vb.bottom - vb.top - (thumb_r.bottom - thumb_r.top) - 32 * IM_ONE, a.dpi);
                if (span < 40) span = 40;
                w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = tx, .y = ty});
                for (int f = 1; f <= 4; f++) {
                    im_fixed off_b = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
                    int ny = ty + (span * f) / 4;
                    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = tx, .y = ny});
                    im_fixed off_a = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
                    TEST(off_a > off_b);
                    uint32_t ft0 = pane_now_ms(&w);
                    w.paint(&w, &perf_c);
                    uint32_t ft1 = pane_now_ms(&w);
                    TEST(ft1 >= ft0);
                    double dt = (double)(ft1 - ft0);
                    sum_ms += dt;
                    if (dt > max_ms) max_ms = dt;
                    frames++;
                    TEST(a.pane.measure_count > 0 && a.pane.measure_count < 25);
                    TEST(a.pane.layout_count > 0 && a.pane.layout_count < 40);
                }
                w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = tx, .y = ty + span});
                TEST(frames == 10);
                double avg_ms = sum_ms / (double)frames;
                if (avg_ms > worst_avg) worst_avg = avg_ms;
                if (max_ms > worst_max) worst_max = max_ms;
                TEST(a.pane.prefix_rebuilds == rb_before);
                TEST(a.pane.height_ops - ops_before <= 4500);
                if (list_i == 0 && d == 0) {
                    /* Changing actions_index across 20 rows (plus pointer hover moves) must do 0 full rebuilds. */
                    uint32_t ops_act = a.pane.height_ops;
                    for (int f = 0; f < 20; f++) {
                        a.pane.actions_index = (f * 37) % 1000;
                        w.paint(&w, &perf_c);
                    }
                    for (int f = 0; f < 6; f++) {
                        int hy = px_of_dip(a.pane.list_rect.top + (24 + f * 60) * IM_ONE, a.dpi);
                        w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = lx, .y = hy});
                        w.paint(&w, &perf_c);
                    }
                    TEST(a.pane.prefix_rebuilds == rb_before);
                    TEST(a.pane.height_ops - ops_act <= 900);
                    a.pane.actions_index = -1;
                    w.paint(&w, &perf_c);
                }
                im_text msg = {0};
                im_add(&msg, list_i == 0 ? "pane hist " : "pane mem ");
                im_add_number(&msg, (unsigned)(dpis[d] * 100 / 96), 1);
                im_add(&msg, "% @");
                im_add_number(&msg, hz, 1);
                im_add(&msg, "Hz budget_ms=");
                im_add_number(&msg, (unsigned)(budget_ms + 0.5), 1);
                im_add(&msg, " avg_ms=");
                im_add_number(&msg, (unsigned)(avg_ms + 0.5), 1);
                im_add(&msg, " max_ms=");
                im_add_number(&msg, (unsigned)(max_ms + 0.5), 1);
                im_add(&msg, "\n");
                im_print(msg.data);
                im_text_free(&msg);
                TEST(avg_ms < budget_ms && max_ms < budget_ms);
                im_free(perf_c.pixels);
            }
            (void)worst_avg; (void)worst_max;
        }
        a.pane.tab = PANE_TAB_HISTORY;
        a.dpi = saved_dpi;
        a.width = saved_w;
        a.height = saved_h;
        test_pl = saved_pl;
        pane_paint_now(&w);
    }
    /* Gap 7: exact post-deletion rendered position, partial-row clipping, bottom clamp & scroll_div boundary (100-300%). */
    {
        int saved_dpi = a.dpi, saved_w = a.width, saved_h = a.height;
        im_window_placement saved_pl = test_pl;
        static const int dpis[5] = {96, 144, 192, 240, 288};
        for (int d = 0; d < 5; d++) {
            a.dpi = dpis[d];
            a.width = 560 * a.dpi / 96;
            a.height = 540 * a.dpi / 96;
            test_pl.width = a.width;
            test_pl.height = a.height;
            a.pane.tab = PANE_TAB_HISTORY;
            a.pane.docked = true;
            a.pane.has_focus = true;
            a.pane.focus_part = PANE_PART_ENTRY;
            a.pane.focus_index = 0;
            a.pane.actions_index = -1;
            im_canvas perf_c = {.width = a.width, .height = a.height, .scale = (float)a.dpi / 96.0f,
                                .pixels = im_alloc((size_t)a.width * (size_t)a.height * 4)};
            TEST(perf_c.pixels != NULL);
            if (!perf_c.pixels) continue;
            perf_c.full_redraw = true;
            /* Reference unclipped strip strictly above list_rect.top at scroll=0. */
            key(&w, 36, 0); /* Home */
            w.paint(&w, &perf_c);
            int top_px = px_of_dip(a.pane.list_rect.top, a.dpi);
            int l_px = px_of_dip(a.pane.list_rect.left, a.dpi);
            int r_px = px_of_dip(a.pane.list_rect.right, a.dpi);
            int strip_h = 3;
            TEST(top_px >= strip_h && r_px > l_px && r_px <= a.width);
            size_t strip_bytes = (size_t)(r_px - l_px) * (size_t)strip_h * 4;
            uint8_t *ref_strip = im_alloc(strip_bytes);
            TEST(ref_strip != NULL);
            if (ref_strip) {
                for (int sy = 0; sy < strip_h; sy++)
                    memcpy(ref_strip + (size_t)sy * (size_t)(r_px - l_px) * 4,
                           (uint8_t *)perf_c.pixels + ((size_t)(top_px - strip_h + sy) * (size_t)a.width + (size_t)l_px) * 4,
                           (size_t)(r_px - l_px) * 4);
            }
            /* Scroll so row 500 is partially clipped at top of list_rect. */
            int64_t base_h = a.pane.cache_base_h;
            TEST(base_h > 0 && history_count(&a.history) > 505);
            char del_val[HISTORY_RESULT_MAX], next_val[HISTORY_RESULT_MAX], next2_val[HISTORY_RESULT_MAX];
            calculator_format_value(&a.format, &history_get(&a.history, 500)->exact,
                                    history_get(&a.history, 500)->places, del_val, sizeof del_val);
            calculator_format_value(&a.format, &history_get(&a.history, 501)->exact,
                                    history_get(&a.history, 501)->places, next_val, sizeof next_val);
            calculator_format_value(&a.format, &history_get(&a.history, 502)->exact,
                                    history_get(&a.history, 502)->places, next2_val, sizeof next2_val);
            int64_t target = 500 * base_h + base_h / 2;
            im_fixed view_target = (im_fixed)(target / (a.pane.scroll_div > 0 ? a.pane.scroll_div : 1));
            (void)im_scroll_view_scroll_to(&a.pane.scroll, 0, view_target, IM_SCROLLER_PAST_POINTS, im_host_now_ms(&a.host));
            a.pane.tab_scroll[PANE_TAB_HISTORY] = target;
            a.pane.focus_part = PANE_PART_ENTRY;
            a.pane.focus_index = 500;
            a.pane.actions_index = 500;
            w.paint(&w, &perf_c);
            im_fixed before_off = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
            im_fixed y500_b = -1, y501_b = -1, y502_b = -1;
            for (int li = 0; li < a.pane.layout_count; li++) {
                if (txt_eq(a.pane.layout_text[li], del_val)) y500_b = a.pane.layout_items[li].y;
                if (txt_eq(a.pane.layout_text[li], next_val)) y501_b = a.pane.layout_items[li].y;
                if (txt_eq(a.pane.layout_text[li], next2_val)) y502_b = a.pane.layout_items[li].y;
            }
            /* Value text starts below list_rect.top by expr_h + 8 - base_h/2; verify row 500 top is above list_rect.top. */
            im_fixed row500_top_b = y500_b - (8 * IM_ONE + (20 * IM_ONE));
            TEST(y500_b >= 0 && y501_b == y500_b + base_h && y502_b == y501_b + base_h);
            TEST(row500_top_b < a.pane.list_rect.top);
            if (ref_strip) {
                for (int sy = 0; sy < strip_h; sy++)
                    TEST(memcmp(ref_strip + (size_t)sy * (size_t)(r_px - l_px) * 4,
                                (uint8_t *)perf_c.pixels + ((size_t)(top_px - strip_h + sy) * (size_t)a.width + (size_t)l_px) * 4,
                                (size_t)(r_px - l_px) * 4) == 0);
            }
            /* Delete row 500 through live pane Delete key. */
            key(&w, 46, 0);
            w.paint(&w, &perf_c);
            im_fixed after_off = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
            TEST(!a.failed && after_off == before_off);
            TEST(txt_eq(history_get(&a.history, 500)->result, next_val));
            im_fixed y500_a = -1, y501_a = -1;
            for (int li = 0; li < a.pane.layout_count; li++) {
                if (txt_eq(a.pane.layout_text[li], next_val)) y500_a = a.pane.layout_items[li].y;
                if (txt_eq(a.pane.layout_text[li], next2_val)) y501_a = a.pane.layout_items[li].y;
            }
            TEST(y500_a == y500_b && y501_a == y501_b);
            if (ref_strip) {
                for (int sy = 0; sy < strip_h; sy++)
                    TEST(memcmp(ref_strip + (size_t)sy * (size_t)(r_px - l_px) * 4,
                                (uint8_t *)perf_c.pixels + ((size_t)(top_px - strip_h + sy) * (size_t)a.width + (size_t)l_px) * 4,
                                (size_t)(r_px - l_px) * 4) == 0);
                im_free(ref_strip);
            }
            /* Bottom-most deletion at max scroll clamps cleanly and keeps predecessor visible inside list_rect. */
            uint32_t cnt_b = history_count(&a.history);
            char prev_last[HISTORY_RESULT_MAX];
            calculator_format_value(&a.format, &history_get(&a.history, cnt_b - 2)->exact,
                                    history_get(&a.history, cnt_b - 2)->places, prev_last, sizeof prev_last);
            key(&w, 35, 0); /* End */
            w.paint(&w, &perf_c);
            key(&w, 46, 0); /* Delete last entry */
            w.paint(&w, &perf_c);
            im_fixed prev_y = -1, prev_h = 0;
            for (int li = 0; li < a.pane.layout_count; li++) {
                if (txt_eq(a.pane.layout_text[li], prev_last)) {
                    prev_y = a.pane.layout_items[li].y;
                    prev_h = a.pane.layout_items[li].height;
                }
            }
            TEST(prev_y >= a.pane.list_rect.top && prev_y + prev_h <= a.pane.list_rect.bottom);
            int64_t max_l_end = a.pane.content_h - (a.pane.list_rect.bottom - a.pane.list_rect.top);
            if (max_l_end < 0) max_l_end = 0;
            int64_t div_end = a.pane.scroll_div > 0 ? a.pane.scroll_div : 1;
            int64_t cur_l_end = (int64_t)a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset * div_end;
            TEST(cur_l_end <= max_l_end + div_end);
            im_free(perf_c.pixels);
        }
        /* Dedicated single-Delete scroll_div 2 -> 1 transition across 100-300% DPI with exact rounding and anchor check. */
        static const int sdiv_dpis[5] = {96, 144, 192, 240, 288};
        for (int sd = 0; sd < 5; sd++) {
            history_clear(&a.history);
            for (int i = 1; i <= 258; i++) {
                char num_s[32];
                add_u64_str(num_s, sizeof num_s, (uint64_t)i);
                Num v = num_from_i64(i);
                TEST(history_add(&a.history, HISTORY_STANDARD, num_s, num_s, &v) == CALC_OK);
                num_free(&v);
            }
            calculator_bump_list(&a);
            side_pane_on_list_mutation(&w);
            a.dpi = sdiv_dpis[sd];
            a.width = 560 * a.dpi / 96;
            a.height = 540 * a.dpi / 96;
            test_pl.width = a.width;
            test_pl.height = a.height;
            a.pane.tab = PANE_TAB_HISTORY;
            a.pane.docked = true;
            a.pane.has_focus = true;
            a.pane.focus_part = PANE_PART_ENTRY;
            a.pane.focus_index = 0;
            a.pane.actions_index = -1;
            pane_paint_now(&w);
            TEST(a.pane.scroll_div == 2);
            int64_t base_h = a.pane.cache_base_h;
            int64_t target = 235 * base_h + base_h / 2;
            im_fixed view_target = (im_fixed)((target + 1) / 2);
            (void)im_scroll_view_scroll_to(&a.pane.scroll, 0, view_target,
                                           IM_SCROLLER_PAST_POINTS, im_host_now_ms(&a.host));
            a.pane.tab_scroll[PANE_TAB_HISTORY] = target;
            a.pane.focus_part = PANE_PART_ENTRY;
            a.pane.focus_index = 235;
            a.pane.actions_index = 235;
            pane_paint_now(&w);
            int64_t log_before = (int64_t)a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset * (int64_t)a.pane.scroll_div;
            char del_val[HISTORY_RESULT_MAX], next_val[HISTORY_RESULT_MAX], next2_val[HISTORY_RESULT_MAX];
            calculator_format_value(&a.format, &history_get(&a.history, 235)->exact,
                                    history_get(&a.history, 235)->places, del_val, sizeof del_val);
            calculator_format_value(&a.format, &history_get(&a.history, 236)->exact,
                                    history_get(&a.history, 236)->places, next_val, sizeof next_val);
            calculator_format_value(&a.format, &history_get(&a.history, 237)->exact,
                                    history_get(&a.history, 237)->places, next2_val, sizeof next2_val);
            im_fixed y_del_b = -1, y_next_b = -1, y_next2_b = -1;
            for (int li = 0; li < a.pane.layout_count; li++) {
                if (txt_eq(a.pane.layout_text[li], del_val)) y_del_b = a.pane.layout_items[li].y;
                if (txt_eq(a.pane.layout_text[li], next_val)) y_next_b = a.pane.layout_items[li].y;
                if (txt_eq(a.pane.layout_text[li], next2_val)) y_next2_b = a.pane.layout_items[li].y;
            }
            TEST(y_del_b >= 0 && y_next_b == y_del_b + base_h && y_next2_b == y_next_b + base_h);
            key(&w, 46, 0); /* Delete row 235 via live pane action: crosses scroll_div 2 -> 1 */
            pane_paint_now(&w);
            TEST(a.pane.scroll_div == 1);
            int64_t log_after = (int64_t)a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset * (int64_t)a.pane.scroll_div;
            int64_t drift = log_after - log_before;
            if (drift < 0) drift = -drift;
            TEST(drift <= 2);
            TEST(txt_eq(history_get(&a.history, 235)->result, next_val));
            im_fixed y_next_a = -1, y_next2_a = -1;
            for (int li = 0; li < a.pane.layout_count; li++) {
                if (txt_eq(a.pane.layout_text[li], next_val)) y_next_a = a.pane.layout_items[li].y;
                if (txt_eq(a.pane.layout_text[li], next2_val)) y_next2_a = a.pane.layout_items[li].y;
            }
            int64_t dy1 = (int64_t)y_next_a - (int64_t)y_del_b;
            int64_t dy2 = (int64_t)y_next2_a - (int64_t)y_next_b;
            if (dy1 < 0) dy1 = -dy1;
            if (dy2 < 0) dy2 = -dy2;
            TEST(y_next_a >= 0 && y_next2_a >= 0 && dy1 <= 2 && dy2 <= 2);
        }
        a.pane.has_focus = false;
        a.dpi = saved_dpi;
        a.width = saved_w;
        a.height = saved_h;
        test_pl = saved_pl;
    }

    /* --- Batch B Finding 21: live UI Copy click, disabled history, cross-mode recall, touch long-press, HC themes, 200% text scale --- */
    history_clear(&a.history);
    Num n10 = num_from_i64(10), n20 = num_from_i64(20), n30 = num_from_i64(30);
    TEST(history_add(&a.history, HISTORY_STANDARD, "10+0", "10", &n10) == CALC_OK);
    TEST(history_add(&a.history, HISTORY_STANDARD, "20+0", "20", &n20) == CALC_OK);
    TEST(history_add(&a.history, HISTORY_STANDARD, "30+0", "30", &n30) == CALC_OK);
    num_free(&n10); num_free(&n20); num_free(&n30);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 0;
    a.pane.tab_scroll[PANE_TAB_HISTORY] = 0;
    a.pane.has_focus = false;
    pane_paint_now(&w);
    /* Row 0 is "30", row 1 is "20": hover row 1 and click its Copy button. */
    int row1_y = px_of_dip(a.pane.list_rect.top + 64 * IM_ONE + 32 * IM_ONE, a.dpi);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = b_wx, .y = row1_y});
    TEST(a.pane.actions_index == 1);
    int copy_x = px_of_dip(a.pane.list_rect.left + 4 * IM_ONE + 16 * IM_ONE, a.dpi);
    int copy_y = px_of_dip(a.pane.list_rect.top + 128 * IM_ONE - 18 * IM_ONE, a.dpi);
    txt_set(clipboard, sizeof clipboard, "");
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    TEST(txt_eq(clipboard, "20"));
    /* Copy during DIV_ZERO writes exact bytes without clearing error; transient busy retries; permanent busy notifies. */
    key(&w, 27, 0);
    type(&w, "1/0=");
    TEST(a.calc.error == CALC_DIV_ZERO);
    txt_set(clipboard, sizeof clipboard, "");
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = b_wx, .y = row1_y});
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    TEST(a.calc.error == CALC_DIV_ZERO && txt_eq(clipboard, "20"));
    txt_set(clipboard, sizeof clipboard, "");
    busy_attempts = 2;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    TEST(clipboard_pending(&a) && a.calc.error == CALC_DIV_ZERO && txt_eq(clipboard, ""));
    for (int t = 0; t < 2; t++) {
        clock_ms += 25;
        calculator_tick(&w);
    }
    busy_attempts = 0;
    TEST(!clipboard_pending(&a) && a.calc.error == CALC_DIV_ZERO && txt_eq(clipboard, "20"));
    a.notice = NULL;
    txt_set(clipboard, sizeof clipboard, "");
    busy = true;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    TEST(clipboard_pending(&a));
    for (int t = 0; t < 62; t++) {
        clock_ms += 25;
        calculator_tick(&w);
    }
    busy = false;
    TEST(!clipboard_pending(&a) && a.calc.error == CALC_DIV_ZERO && a.notice != NULL && txt_eq(clipboard, ""));
    /* Gap 3: Copy while editing preserves entering/shown; exact fraction, regional comma, negative, and 32-digit operand. */
    key(&w, 27, 0);
    type(&w, "987");
    TEST(a.calc.entering && txt_eq(a.shown, "987"));
    txt_set(clipboard, sizeof clipboard, "");
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = b_wx, .y = row1_y});
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = copy_x, .y = copy_y});
    TEST(a.calc.entering && txt_eq(a.shown, "987") && txt_eq(clipboard, "20"));
    {
        im_number_format saved_fmt = a.format;
        Num third = num_make(int_from_big(big_from_u64(1), false), big_from_u64(3));
        Num neg = num_from_decimal_exact("425", 3, true, -1);
        Num big32 = num_from_decimal_exact("12345678901234567890123456789012", 32, false, 0);
        history_clear(&a.history);
        TEST(history_add(&a.history, HISTORY_STANDARD, "big", "big", &big32) == CALC_OK);
        TEST(history_add(&a.history, HISTORY_STANDARD, "-42.5", "-42.5", &neg) == CALC_OK);
        TEST(history_add(&a.history, HISTORY_STANDARD, "1/3", "0.333", &third) == CALC_OK);
        num_free(&third); num_free(&neg); num_free(&big32);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        a.pane.tab = PANE_TAB_HISTORY;
        a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 0;
        a.pane.tab_scroll[PANE_TAB_HISTORY] = 0;
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ACTION_COPY;
        txt_set(a.format.decimal_sep, sizeof a.format.decimal_sep, ",");
        a.pane.focus_index = 0; /* 1/3 exact */
        a.pane.actions_index = 0;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "1/3"));
        a.pane.focus_index = 1; /* -42,5 regional comma */
        a.pane.actions_index = 1;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "-42,5"));
        a.pane.focus_index = 2; /* 32-digit max operand */
        a.pane.actions_index = 2;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "12345678901234567890123456789012"));
        /* Non-ASCII Arabic-Indic regional digits through live pane Copy (History & Memory). */
        a.format.primary_group = 0;
        a.format.digit_sub = IM_DIGIT_SUB_NATIONAL;
        const char *ar_digits[] = {"٠","١","٢","٣","٤","٥","٦","٧","٨","٩"};
        for (int di = 0; di < 10; di++) txt_set(a.format.digits[di], sizeof a.format.digits[di], ar_digits[di]);
        txt_set(a.format.decimal_sep, sizeof a.format.decimal_sep, "٫");
        a.pane.focus_index = 0; /* 1/3 */
        a.pane.actions_index = 0;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "١/٣"));
        a.pane.focus_index = 1; /* -42.5 */
        a.pane.actions_index = 1;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "-٤٢٫٥"));
        a.pane.focus_index = 2; /* 32-digit max */
        a.pane.actions_index = 2;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "١٢٣٤٥٦٧٨٩٠١٢٣٤٥٦٧٨٩٠١٢٣٤٥٦٧٨٩٠١٢"));
        memory_clear(a.calc.memory);
        Num mem_big = num_from_decimal_exact("12345678901234567890123456789012", 32, false, 0);
        Num mem_neg = num_from_decimal_exact("425", 3, true, -1);
        Num mem_third = num_make(int_from_big(big_from_u64(1), false), big_from_u64(3));
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &mem_big) == CALC_OK);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &mem_neg) == CALC_OK);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &mem_third) == CALC_OK);
        num_free(&mem_big); num_free(&mem_neg); num_free(&mem_third);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        a.pane.tab = PANE_TAB_MEMORY;
        a.pane.focus_part = PANE_PART_ACTION_COPY;
        a.pane.focus_index = 0; /* 1/3 */
        a.pane.actions_index = 0;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "١/٣"));
        a.pane.focus_index = 1; /* -42.5 */
        a.pane.actions_index = 1;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "-٤٢٫٥"));
        a.pane.focus_index = 2; /* 32-digit max */
        a.pane.actions_index = 2;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "١٢٣٤٥٦٧٨٩٠١٢٣٤٥٦٧٨٩٠١٢٣٤٥٦٧٨٩٠١٢") && a.calc.entering && txt_eq(a.shown, "987"));
        a.pane.tab = PANE_TAB_HISTORY;
        a.format = saved_fmt;
        a.pane.has_focus = false;
    }

    /* Disabled history ignores new calculations until re-enabled. */
    key(&w, 27, 0);
    history_set_enabled(&a.history, false);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    type(&w, "3+4=");
    TEST(history_count(&a.history) == 0);
    history_set_enabled(&a.history, true);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    type(&w, "3+4=");
    TEST(history_count(&a.history) == 1);

    /* Cross-mode recall (Scientific + Programmer boundary entries) and Memory recall from error (Gap 2). */
    Num ns = num_from_i64(42), np = num_from_i64(99);
    TEST(history_add_scientific(&a.history, "sin(0)+42", "42", &ns, &np, ANGLE_DEG) == CALC_OK);
    HistoryWord hw = {.value = 0x2A, .base = 16, .bits = 64};
    HistoryWord hw_neg = {.value = (uint64_t)-42, .base = 10, .bits = 64, .is_signed = true};
    HistoryWord hw_max = {.value = UINT64_MAX, .base = 16, .bits = 64, .is_signed = false};
    HistoryWord hw_bad = {.value = 0x100, .base = 16, .bits = 8, .is_signed = false};
    TEST(!history_word_valid(hw_bad));
    TEST(history_add_word(&a.history, "MAX", "FFFFFFFFFFFFFFFF", hw_max) == CALC_OK);
    TEST(history_add_word(&a.history, "-42", "-42", hw_neg) == CALC_OK);
    TEST(history_add_word(&a.history, "2A", "2A", hw) == CALC_OK);
    num_free(&ns); num_free(&np);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0; /* Programmer 0x2A = 42 */
    key(&w, 13, 0);
    TEST(!a.failed && txt_eq(a.shown, "42"));
    a.pane.focus_index = 1; /* Programmer signed -42 */
    key(&w, 13, 0);
    TEST(!a.failed && txt_eq(a.shown, "\xE2\x88\x92""42"));
    a.pane.focus_index = 2; /* Programmer UINT64_MAX */
    key(&w, 13, 0);
    TEST(!a.failed && txt_eq(a.shown, "18,446,744,073,709,551,615"));
    /* Invalid HistoryWord refusal via both add API and live pane Recall & Copy handlers. */
    TEST(history_add_word(&a.history, "BAD", "BAD", hw_bad) == CALC_INVALID);
    TEST(history_add_word(&a.history, "CORRUPT", "CORRUPT", hw) == CALC_OK);
    a.history.items[(a.history.first + a.history.count - 1) % HISTORY_CAPACITY]->word = hw_bad;
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.notice = NULL;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    key(&w, 13, 0);
    TEST(a.notice != NULL && a.calc.error == CALC_OK && txt_eq(a.shown, "18,446,744,073,709,551,615"));
    a.notice = NULL;
    txt_set(clipboard, sizeof clipboard, "");
    a.pane.focus_part = PANE_PART_ACTION_COPY;
    a.pane.focus_index = 0;
    a.pane.actions_index = 0;
    key(&w, 13, 0);
    TEST(a.notice != NULL && txt_eq(clipboard, ""));
    TEST(history_remove(&a.history, 0));
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 3; /* Scientific 42 */
    key(&w, 13, 0);
    TEST(!a.failed && txt_eq(a.shown, "42"));
    Num mr_v = num_from_i64(55);
    TEST(memory_write(a.calc.memory, MEM_STORE, 0, &mr_v) == CALC_OK);
    num_free(&mr_v);
    key(&w, 27, 0);
    type(&w, "1/0=");
    TEST(a.calc.error == CALC_DIV_ZERO);
    a.pane.tab = PANE_TAB_MEMORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    key(&w, 13, 0);
    TEST(a.calc.error == CALC_OK && txt_eq(a.shown, "55"));

    /* Touch long-press discovery & suppression: long press entry 0 suppresses release; next tap recalls entry 1. */
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 0;
    a.pane.tab_scroll[PANE_TAB_HISTORY] = 0;
    a.pane.has_focus = false;
    pane_paint_now(&w);
    int row0_y = px_of_dip(a.pane.list_rect.top + 28 * IM_ONE, a.dpi);
    requested = 0;
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 21, .x = b_wx, .y = row0_y});
    TEST(a.pane.touch_holding && requested > 0);
    clock_ms += 550;
    w.tick(&w);
    TEST(a.pane.actions_pinned_touch && a.pane.actions_index == 0 && a.pane.touch_long_fired);
    key(&w, 27, 0);
    type(&w, "9");
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 21, .x = b_wx, .y = row0_y});
    TEST(txt_eq(a.shown, "9")); /* suppressed */
    int tap1_y = px_of_dip(a.pane.list_rect.top + 64 * IM_ONE + 28 * IM_ONE, a.dpi);
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 22, .x = b_wx, .y = tap1_y});
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 22, .x = b_wx, .y = tap1_y});
    TEST(txt_eq(a.shown, "\xE2\x88\x92""42")); /* entry 1 (signed -42) recalled normally */

    /* Four High Contrast themes + selection preservation across IM_THEME_CHANGED. */
    static const uint32_t hc_bg[4] = {0xff202020, 0xfffffaef, 0xff2d323e, 0xff000000};
    static const uint32_t hc_fg[4] = {0xffffffff, 0xff3d3d3d, 0xffb6f6f0, 0xffffffff};
    static const uint32_t hc_hl[4] = {0xff8ee3f0, 0xff903909, 0xffa1bfde, 0xff1aebff};
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 1;
    a.host.appearance = appearance;
    for (int t = 0; t < 4; t++) {
        system_style.palette.theme = IM_CONTRAST;
        system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = hc_bg[t];
        system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = hc_fg[t];
        system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = hc_fg[t];
        system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = hc_hl[t];
        w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
        pane_paint_now(&w);
        TEST(!a.failed && a.pane.tab == PANE_TAB_HISTORY &&
             a.pane.focus_part == PANE_PART_ENTRY && a.pane.focus_index == 1);
    }

    /* 200% text scaling on 240-DIP docked pane: tabs, Clear all, wrapped values and actions do not overlap. */
    system_style = prev_style;
    system_style.text_scale_percent = 200;
    w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
    pane_paint_now(&w);
    TEST(!a.failed);
    TEST(!rects_overlap(a.pane.tab_rect[0], a.pane.clear_rect));
    TEST(!rects_overlap(a.pane.tab_rect[1], a.pane.clear_rect));
    TEST(!rects_overlap(a.pane.tab_rect[0], a.pane.tab_rect[1]));
    int s_cx = px_of_dip((a.pane.clear_rect.left + a.pane.clear_rect.right) / 2, a.dpi);
    int s_cy = px_of_dip((a.pane.clear_rect.top + a.pane.clear_rect.bottom) / 2, a.dpi);
    TEST(history_count(&a.history) > 0);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = s_cx, .y = s_cy});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = s_cx, .y = s_cy});
    TEST(history_count(&a.history) == 0);

    /* Finding 12 & 15: two 14-digit ungrouped Memory values at 200% text scale wrap without overlap. */
    char old_grp[16];
    txt_set(old_grp, sizeof old_grp, a.format.grouping_sep);
    txt_set(a.format.grouping_sep, sizeof a.format.grouping_sep, "");
    memory_clear(a.calc.memory);
    Num mv1 = num_from_i64(12345678901234LL), mv2 = num_from_i64(98765432109876LL);
    TEST(memory_write(a.calc.memory, MEM_STORE, 0, &mv1) == CALC_OK);
    TEST(memory_write(a.calc.memory, MEM_STORE, 0, &mv2) == CALC_OK);
    num_free(&mv1);
    num_free(&mv2);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.tab = PANE_TAB_MEMORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    a.pane.actions_index = 0;
    a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 0;
    a.pane.tab_scroll[PANE_TAB_MEMORY] = 0;
    pane_paint_now(&w);
    int v0 = -1, v1 = -1;
    for (int i = 0; i < a.pane.layout_count; i++) {
        if (txt_eq(a.pane.layout_items[i].name, "98765432109876")) v0 = i;
        else if (txt_eq(a.pane.layout_items[i].name, "12345678901234")) v1 = i;
    }
    TEST(v0 >= 0 && v1 >= 0);
    if (v0 >= 0 && v1 >= 0) {
        RowItem *i0 = &a.pane.layout_items[v0], *i1 = &a.pane.layout_items[v1];
        TEST(i0->height > 56 * IM_ONE && i1->height > 56 * IM_ONE);
        TEST(i0->y + i0->height <= i1->y);
        TEST(i0->x >= a.pane.list_rect.left && i0->x + i0->width <= a.pane.list_rect.right);
        TEST(i1->x >= a.pane.list_rect.left && i1->x + i1->width <= a.pane.list_rect.right);
        im_rect r0 = {i0->x, i0->y, i0->x + i0->width, i0->y + i0->height};
        const RowItem *act = NULL;
        for (int k = 0; k < a.pane.layout_count; k++) {
            if (a.pane.layout_items[k].name && txt_eq(a.pane.layout_items[k].name, "Add to memory entry")) {
                act = &a.pane.layout_items[k];
                break;
            }
        }
        TEST(act != NULL);
        if (act) {
            im_rect act_box = {act->x, act->y, act->x + act->width, act->y + act->height};
            TEST(act_box.left >= a.pane.list_rect.left && act_box.right <= a.pane.list_rect.right);
            TEST(!rects_overlap(r0, act_box));
        }
    }
    txt_set(a.format.grouping_sep, sizeof a.format.grouping_sep, old_grp);

    system_style = prev_style;
    calculator_free(&a);
    reads = writes = 0;
    clock_ms = 0;
    requested = 0;
    TEST(calc_live_bytes() == 0);
}

static void pane_small_tests(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.now_ms = test_time;
    a.schedule = schedule;
    TEST(im_window_open(&w, false));
    if (!w.state) {
        calculator_free(&a);
        return;
    }
    im_window_placement orig_pl = {0};
    int host_pct = 100;
    if (im_window_get_placement(&w, &orig_pl) && orig_pl.dpi > 0)
        host_pct = (int)((orig_pl.dpi * 100 + 48) / 96);
    TEST(paint_at(&w, host_pct));
    /* Position live window near the right edge so opening History shifts it left (Finding 5). */
    im_monitor mon0 = {0};
    bool positioned = im_window_monitor(0, &mon0) && im_window_get_placement(&w, &orig_pl);
    if (positioned && mon0.width >= 600) {
        orig_pl.left = mon0.x + mon0.width - orig_pl.width;
        if (orig_pl.left < mon0.x) orig_pl.left = mon0.x;
        positioned = im_window_set_placement(&w, &orig_pl) && im_window_get_placement(&w, &orig_pl);
    } else {
        positioned = false;
    }
    /* Populate enough history entries to scroll the docked pane. */
    for (int i = 1; i <= 12; i++) {
        type(&w, "1+1=");
    }
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked);
    im_window_placement open_pl = {0};
    if (positioned && im_window_get_placement(&w, &open_pl)) TEST(open_pl.left < orig_pl.left);
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 48 * IM_ONE;
    a.pane.tab_scroll[PANE_TAB_HISTORY] = 48 * IM_ONE;
    pane_paint_now(&w);
    im_fixed saved_scroll = a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset;
    TEST(saved_scroll > 0);
    /* Failed Keep on top keeps Standard open with its docked pane intact. */
    refuse_step(&a, 2);
    click(&w, PAGE_ACTION);
    TEST(refusals);
    refuse_step(&a, -1);
    TEST(a.page == STANDARD_PAGE && a.pane.open && a.pane.requested_open && !a.failed);
    TEST(a.notice && txt_eq(a.notice, "Keep on top failed"));
    /* Live Keep on top hides the pane and ignores Alt+H while compact. */
    click(&w, PAGE_ACTION);
    TEST(a.page == SMALL_PAGE && !a.pane.open && a.pane.requested_open && !a.failed);
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.page == SMALL_PAGE && !a.pane.open && a.pane.requested_open);
    /* Returning restores the pane with preserved tab, scroll, and non-overlapping layout. */
    click(&w, PAGE_ACTION);
    TEST(a.page == STANDARD_PAGE && a.pane.open && a.pane.tab == PANE_TAB_HISTORY && !a.failed);
    pane_paint_now(&w);
    TEST(a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset == saved_scroll);
    TEST(!rects_overlap(a.pane.tab_rect[0], a.pane.clear_rect));
    TEST(!rects_overlap(a.pane.tab_rect[1], a.pane.clear_rect));
    /* Closing the restored pane returns to its original pre-growth position and width (Finding 5). */
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open);
    if (positioned) {
        im_window_placement closed_pl = {0};
        TEST(im_window_get_placement(&w, &closed_pl));
        int dl = closed_pl.left - orig_pl.left;
        int dw = closed_pl.width - orig_pl.width;
        TEST(dl >= -2 && dl <= 2 && dw >= -2 && dw <= 2);
    }
    TEST(im_window_close(&w));
    calculator_free(&a);
    clock_ms = 0;
    TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
}

static void pane_round1_tests(void) {
    im_appearance prev_style = system_style;
    Calculator a;
    im_window w;
    TEST(calculator_init(&a, &w));
    a.host.now_ms = test_time;
    a.host.appearance = appearance;
    a.schedule = schedule;
    a.get_monitor = pane_test_monitor;
    a.get_placement = pane_test_get_pl;
    a.set_placement = pane_test_set_pl;
    a.get_state = pane_test_get_state;
    test_pl_app = &a;
    test_mon_x = 0;
    test_mon_w = 1920;
    test_mon_h = 1080;
    test_two_monitors = false;
    test_win_state = IM_WINDOW_NORMAL;
    test_refuse_set_pl = false;
    test_fail_get_pl_after = -1;
    test_refuse_set_pl_after = -1;
    test_pl = (im_window_placement){100, 100, 320, 481, 96, IM_WINDOW_NORMAL};
    a.width = 320;
    a.height = 481;

    /* Finding 1: Memory undo when full again preserves snapshot and refuses atomically. */
    key(&w, 'H', IM_MOD_ALT);
    a.pane.tab = PANE_TAB_MEMORY;
    memory_clear(a.calc.memory);
    for (int i = 0; i < MEMORY_LIMIT; i++) {
        Num v = num_from_i64(i + 1);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &v) == CALC_OK);
        num_free(&v);
    }
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    key(&w, 46, 0); /* Delete top entry (100) */
    TEST(a.calc.memory->count == MEMORY_LIMIT - 1 && a.pane.undo.active);
    Num extra = num_from_i64(999);
    TEST(memory_write(a.calc.memory, MEM_STORE, 0, &extra) == CALC_OK);
    num_free(&extra);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    TEST(a.calc.memory->count == MEMORY_LIMIT);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Z'});
    TEST(a.calc.memory->count == MEMORY_LIMIT && a.pane.undo.active);
    TEST(a.notice && txt_eq(a.notice, "Could not undo"));
    TEST(memory_remove(a.calc.memory, 0));
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    TEST(side_pane_undo(&w) && a.calc.memory->count == MEMORY_LIMIT && !a.pane.undo.active);

    /* Finding 1 (Clear-all partial overflow): 5 saved + 98 present > 100 refuses atomically. */
    memory_clear(a.calc.memory);
    for (int i = 0; i < 5; i++) {
        Num v = num_from_i64(i + 10);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &v) == CALC_OK);
        num_free(&v);
    }
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.focus_part = PANE_PART_CLEAR_ALL;
    key(&w, 13, 0);
    TEST(a.calc.memory->count == 0 && a.pane.undo.active);
    for (int i = 0; i < 98; i++) {
        Num v = num_from_i64(i + 200);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &v) == CALC_OK);
        num_free(&v);
    }
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    TEST(!side_pane_undo(&w) && a.calc.memory->count == 98 && a.pane.undo.active);
    memory_clear(a.calc.memory);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    TEST(side_pane_undo(&w) && a.calc.memory->count == 5);

    /* Gap 4: Undo after intervening insertion keeps newer entries at index 0 (newest-first) for both Memory and History. */
    {
        char mb[32];
        memory_clear(a.calc.memory);
        Num m10 = num_from_i64(10), m20 = num_from_i64(20);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &m10) == CALC_OK);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        a.pane.tab = PANE_TAB_MEMORY;
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_CLEAR_ALL;
        key(&w, 13, 0); /* Clear [10] */
        TEST(a.calc.memory->count == 0 && a.pane.undo.active);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &m20) == CALC_OK); /* Intervening store 20 */
        num_free(&m10); num_free(&m20);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        TEST(side_pane_undo(&w) && a.calc.memory->count == 2);
        calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 0, mb, sizeof mb);
        TEST(txt_eq(mb, "20"));
        calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 0, mb, sizeof mb);
        TEST(txt_eq(mb, "10"));
        /* MR recalls newest entry (20). */
        key(&w, 'R', IM_MOD_CTRL);
        TEST(txt_eq(a.shown, "20"));

        /* History single-entry Remove + intervening add + Undo -> [40, 30, 20, 10]. */
        history_clear(&a.history);
        Num h10 = num_from_i64(10), h20 = num_from_i64(20), h30 = num_from_i64(30), h40 = num_from_i64(40);
        TEST(history_add(&a.history, HISTORY_STANDARD, "10", "10", &h10) == CALC_OK);
        TEST(history_add(&a.history, HISTORY_STANDARD, "20", "20", &h20) == CALC_OK);
        TEST(history_add(&a.history, HISTORY_STANDARD, "30", "30", &h30) == CALC_OK);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        a.pane.tab = PANE_TAB_HISTORY;
        a.pane.focus_part = PANE_PART_ENTRY;
        a.pane.focus_index = 1; /* 20 */
        key(&w, 46, 0); /* Delete 20 -> [30, 10] */
        TEST(history_count(&a.history) == 2 && a.pane.undo.active);
        TEST(history_add(&a.history, HISTORY_STANDARD, "40", "40", &h40) == CALC_OK); /* [40, 30, 10] */
        num_free(&h10); num_free(&h20); num_free(&h30); num_free(&h40);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        TEST(side_pane_undo(&w) && history_count(&a.history) == 4);
        TEST(txt_eq(history_get(&a.history, 0)->result, "40"));
        TEST(txt_eq(history_get(&a.history, 1)->result, "30"));
        TEST(txt_eq(history_get(&a.history, 2)->result, "20"));
        TEST(txt_eq(history_get(&a.history, 3)->result, "10"));

        /* History Clear all + intervening add 50 + Undo -> 50 stays at index 0 ahead of [40, 30, 20, 10]. */
        a.pane.focus_part = PANE_PART_CLEAR_ALL;
        key(&w, 13, 0);
        TEST(history_count(&a.history) == 0 && a.pane.undo.active);
        Num h50 = num_from_i64(50);
        TEST(history_add(&a.history, HISTORY_STANDARD, "50", "50", &h50) == CALC_OK);
        num_free(&h50);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        TEST(side_pane_undo(&w) && history_count(&a.history) == 5);
        TEST(txt_eq(history_get(&a.history, 0)->result, "50"));
        TEST(txt_eq(history_get(&a.history, 1)->result, "40"));
        /* Restore 5 memory items expected by Finding 2 immediately below. */
        memory_clear(a.calc.memory);
        for (int i = 0; i < 5; i++) {
            Num rv = num_from_i64(i + 10);
            TEST(memory_write(a.calc.memory, MEM_STORE, 0, &rv) == CALC_OK);
            num_free(&rv);
        }
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        a.pane.tab = PANE_TAB_MEMORY;
    }

    /* Finding 2: OOM while snapshotting undo aborts Remove and Clear all. */
    a.notice = NULL;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    calc_fail_allocation(1, true);
    key(&w, 46, 0);
    calc_fail_allocation(0, false);
    TEST(a.calc.memory->count == 5 && a.notice && txt_eq(a.notice, "Out of memory"));
    a.notice = NULL;
    a.pane.focus_part = PANE_PART_CLEAR_ALL;
    calc_fail_allocation(1, true);
    key(&w, 13, 0);
    calc_fail_allocation(0, false);
    TEST(a.calc.memory->count == 5 && a.notice && txt_eq(a.notice, "Out of memory"));

    /* Finding 4: Ordinary calculator keys work while pane has focus. */
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_TAB_HISTORY;
    key(&w, 27, 0); /* escape clears pane focus; re-focus explicitly for typing test */
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_TAB_HISTORY;
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = '5'});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '5'});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = '5'});
    TEST(txt_eq(a.shown, "5"));

    /* Finding 3: Touch cancel reaches SDK scroll gesture and clears scroll_touch_active. */
    history_clear(&a.history);
    for (int i = 0; i < 20; i++) {
        Num v = num_from_i64(i + 1);
        TEST(history_add(&a.history, HISTORY_STANDARD, "1+1", "2", &v) == CALC_OK);
        num_free(&v);
    }
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    pane_paint_now(&w);
    int tx = px_of_dip((a.pane.list_rect.left + a.pane.list_rect.right) / 2, a.dpi);
    int ty = px_of_dip(a.pane.list_rect.top + 40 * IM_ONE, a.dpi);
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 31, .x = tx, .y = ty});
    w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_id = 31, .x = tx, .y = ty - 24});
    TEST(a.pane.scroll_touch_active);
    w.event(&w, &(im_event){.kind = IM_TOUCH_CANCEL, .pointer_id = 31, .x = tx, .y = ty - 24});
    TEST(!a.pane.scroll_touch_active && a.pane.scroll.gesture.active_count == 0);

    /* Finding 6: Moving a shifted pane to another monitor never jumps back on close. */
    if (a.pane.open) key(&w, 'H', IM_MOD_ALT);
    test_two_monitors = true;
    test_pl = (im_window_placement){1600, 100, 320, 481, 96, IM_WINDOW_NORMAL};
    a.width = 320;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked && a.pane.auto_grown && a.pane.shifted_left);
    test_pl.left = 2100;
    test_get_pl_calls = 0;
    w.event(&w, &(im_event){.kind = IM_WINDOW_MOVED});
    /* Finding 9: env event dispatched once (not twice). */
    TEST(test_get_pl_calls == 1);
    TEST(!a.pane.shifted_left);
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open && test_pl.width == 320 && test_pl.left == 2100);
    test_two_monitors = false;

    /* Finding 7: Work-area contraction forces overlay; expansion retries docked growth. */
    test_pl = (im_window_placement){100, 100, 320, 481, 96, IM_WINDOW_NORMAL};
    a.width = 320;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked && test_pl.width == 560);
    test_mon_w = 480;
    w.event(&w, &(im_event){.kind = IM_DISPLAYS_CHANGED});
    TEST(a.pane.open && !a.pane.docked && test_pl.width == 320);
    test_mon_w = 1920;
    w.event(&w, &(im_event){.kind = IM_DISPLAYS_CHANGED});
    TEST(a.pane.open && a.pane.docked && test_pl.width == 560);
    key(&w, 'H', IM_MOD_ALT);

    /* Finding 8: Refused rollback after failed readback keeps overlay forced and notifies. */
    test_pl = (im_window_placement){100, 100, 320, 481, 96, IM_WINDOW_NORMAL};
    a.width = 320;
    a.notice = NULL;
    test_fail_get_pl_after = 1;
    test_refuse_set_pl_after = 1;
    key(&w, 'H', IM_MOD_ALT);
    test_fail_get_pl_after = -1;
    test_refuse_set_pl_after = -1;
    TEST(a.pane.open && !a.pane.docked && a.pane.force_overlay);
    TEST(a.notice && txt_eq(a.notice, "Could not restore window size"));
    pane_paint_now(&w);
    TEST(!a.pane.docked);
    key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.force_overlay);

    /* Finding 16: Partially visible wrapped action row stays visible and hit-testable. */
    test_pl = (im_window_placement){100, 100, 560, 481, 96, IM_WINDOW_NORMAL};
    a.width = 560;
    history_clear(&a.history);
    Num big = num_from_i64(12345678901234567LL);
    char long_expr[256];
    txt_set(long_expr, sizeof long_expr, "12345678901234567890+12345678901234567890+12345678901234567890");
    for (int i = 0; i < 12; i++) TEST(history_add(&a.history, HISTORY_STANDARD, "1+1", "2", &big) == CALC_OK);
    TEST(history_add(&a.history, HISTORY_STANDARD, long_expr, "12345678901234567", &big) == CALC_OK);
    num_free(&big);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    key(&w, 'H', IM_MOD_ALT);
    a.pane.tab = PANE_TAB_HISTORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.actions_index = 0;
    a.pane.focus_index = 0;
    a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 0;
    a.pane.tab_scroll[PANE_TAB_HISTORY] = 0;
    pane_paint_now(&w);
    im_fixed row0_h = (im_fixed)((int64_t)a.pane.cache_base_h + a.pane.row_delta[0]);
    TEST(row0_h > 80 * IM_ONE);
    a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 72 * IM_ONE;
    a.pane.tab_scroll[PANE_TAB_HISTORY] = 72 * IM_ONE;
    pane_paint_now(&w);
    int act_x = px_of_dip(a.pane.list_rect.left + 4 * IM_ONE + 16 * IM_ONE, a.dpi);
    int act_y = px_of_dip(a.pane.list_rect.top + (row0_h - 72 * IM_ONE) - 18 * IM_ONE, a.dpi);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = act_x, .y = act_y});
    TEST(a.pane.down_part == PANE_PART_ACTION_COPY && a.pane.down_index == 0);
    w.event(&w, &(im_event){.kind = IM_POINTER_CANCEL, .pointer_id = 0});

    /* Finding 17: Live text-scale change rebuilds a.row.min_width before side_pane_sync_layout decides docking. */
    a.width = 550;
    test_pl.width = 550;
    a.pane.docked = true;
    a.row.text_scale = 100;
    a.row.min_width = 300;
    system_style.text_scale_percent = 200;
    a.pane.scroll.scroller.axis[IM_SCROLLER_Y].offset = 0;
    a.pane.tab_scroll[PANE_TAB_HISTORY] = 0;
    pane_paint_now(&w);
    TEST(a.row.text_scale == 200 && a.row.min_width >= 320 && !a.pane.docked && a.row.width == 550);

    system_style = prev_style;
    test_pl_app = NULL;
    calculator_free(&a);
    reads = writes = 0;
    clock_ms = 0;
    requested = 0;
    TEST(calc_live_bytes() == 0);
}

static bool iso_path(char *out, size_t cap, const char *dir, const char *name) {
    size_t dn = txt_len(dir), nn = txt_len(name);
    if (!dn || dn + 1 + nn + 1 > cap) return false;
    memcpy(out, dir, dn);
    char sep = '\\';
    out[dn] = sep;
    memcpy(out + dn + 1, name, nn + 1);
    return true;
}

static bool iso_write(const char *dir, const char *name, const char *unique) {
    char p[512];
    return iso_path(p, sizeof p, dir, name) && im_write(p, "ok", 2, true, unique) == IM_OK;
}

static bool iso_wait(const im_host *host, const char *dir, const char *name, uint64_t timeout_ms) {
    char p[512];
    if (!iso_path(p, sizeof p, dir, name)) return false;
    uint64_t start = im_host_now_ms(host);
    while (!im_exists(p)) {
        if (im_host_now_ms(host) - start >= timeout_ms) return false;
        im_thread_sleep_ms(10);
    }
    return true;
}

static bool iso_clipboard_is(im_window *w, const char *want) {
    char *got = NULL;
    size_t len = 0;
    bool ok = im_clipboard_get_text(w, &got, &len) && got && len == txt_len(want) && txt_eq(got, want);
    im_clipboard_free(got);
    return ok;
}

static uint64_t pump_until_clip_done(im_window *w, uint64_t timeout_ms) {
    Calculator *a = w->user;
    uint64_t start = im_host_now_ms(&a->host);
    while (clipboard_pending(a)) {
        uint64_t elapsed = im_host_now_ms(&a->host) - start;
        if (elapsed >= timeout_ms) break;
        im_thread_sleep_ms(10);
        w->tick(w);
    }
    return im_host_now_ms(&a->host) - start;
}

typedef struct Step12State {
    void (*orig_tick)(im_window *);
    const char *sync_dir;
    int phase;
    uint64_t start_ms;
    uint64_t op_start;
} Step12State;

static Step12State g_s12;

static void step12_tick(im_window *w) {
    Calculator *a = w->user;
    if (g_s12.orig_tick) g_s12.orig_tick(w);
    uint64_t now = im_host_now_ms(&a->host);
    if (now - g_s12.start_ms >= 25000) {
        TEST(false);
        im_window_close(w);
        return;
    }
    char p[512];
    if (g_s12.phase == 0) {
        TEST(iso_write(g_s12.sync_dir, "req-12", "r12"));
        g_s12.phase = 1;
    } else if (g_s12.phase == 1) {
        if (iso_path(p, sizeof p, g_s12.sync_dir, "ack-12") && im_exists(p)) {
            key(w, 27, 0);
            type(w, "77");
            TEST(iso_write(g_s12.sync_dir, "req-12-hold", "r12h"));
            g_s12.phase = 2;
        }
    } else if (g_s12.phase == 2) {
        if (iso_path(p, sizeof p, g_s12.sync_dir, "ack-12-hold") && im_exists(p)) {
            key(w, 'C', IM_MOD_CTRL);
            TEST(clipboard_pending(a) && !a->notice && !clipboard_pending_indicator(a));
            key(w, 27, 0); /* Esc cancels busy retry < 250 ms without clearing or announcing. */
            TEST(!clipboard_pending(a) && !a->notice && !clipboard_pending_indicator(a) && txt_eq(a->shown, "77"));
            g_s12.phase = 3;
        }
    } else if (g_s12.phase == 3) {
        if (iso_path(p, sizeof p, g_s12.sync_dir, "rel-12-hold") && im_exists(p)) {
            TEST(iso_clipboard_is(w, "hold-esc"));
            TEST(iso_write(g_s12.sync_dir, "req-12-pending-copy", "r12c"));
            g_s12.phase = 4;
        }
    } else if (g_s12.phase == 4) {
        if (iso_path(p, sizeof p, g_s12.sync_dir, "ack-12-pending-copy") && im_exists(p)) {
            key(w, 'C', IM_MOD_CTRL);
            TEST(clipboard_pending(a) && !clipboard_pending_indicator(a));
            g_s12.op_start = now;
            g_s12.phase = 5;
        }
    } else if (g_s12.phase == 5) {
        if (now - g_s12.op_start >= 300) {
            const char *ind = clipboard_pending_indicator(a);
            TEST(clipboard_pending(a) && ind && txt_eq(ind, "Copying\xe2\x80\xa6 Press Esc to cancel"));
            key(w, 27, 0);
            TEST(!clipboard_pending(a) && txt_eq(a->shown, "77"));
            g_s12.phase = 6;
        }
    } else if (g_s12.phase == 6) {
        if (!a->cancelled_copy && iso_path(p, sizeof p, g_s12.sync_dir, "rel-12-pending-copy") && im_exists(p)) {
            TEST(a->notice && txt_eq(a->notice, "Copy cancelled"));
            TEST(iso_clipboard_is(w, "hold-copy"));
            TEST(iso_write(g_s12.sync_dir, "req-12-pending-paste", "r12p"));
            g_s12.phase = 7;
        }
    } else if (g_s12.phase == 7) {
        if (iso_path(p, sizeof p, g_s12.sync_dir, "ack-12-pending-paste") && im_exists(p)) {
            key(w, 'V', IM_MOD_CTRL);
            TEST(clipboard_pending(a) && !clipboard_pending_indicator(a));
            g_s12.op_start = now;
            g_s12.phase = 8;
        }
    } else if (g_s12.phase == 8) {
        if (now - g_s12.op_start >= 300) {
            const char *ind = clipboard_pending_indicator(a);
            TEST(clipboard_pending(a) && ind && txt_eq(ind, "Pasting\xe2\x80\xa6 Press Esc to cancel"));
            key(w, 27, 0);
            TEST(!clipboard_pending(a) && txt_eq(a->shown, "77") &&
                 a->notice && txt_eq(a->notice, "Paste cancelled"));
            g_s12.phase = 9;
        }
    } else if (g_s12.phase == 9) {
        if (iso_path(p, sizeof p, g_s12.sync_dir, "rel-12-pending-paste") && im_exists(p)) {
            TEST(iso_clipboard_is(w, "hold-paste"));
            key(w, 'C', IM_MOD_CTRL);
            g_s12.phase = 10;
        }
    } else if (g_s12.phase == 10) {
        if (!clipboard_pending(a)) {
            TEST(a->notice && txt_eq(a->notice, "Copied") && iso_clipboard_is(w, "77"));
            key(w, 27, 0);
            key(w, 'V', IM_MOD_CTRL);
            g_s12.phase = 11;
        }
    } else if (g_s12.phase == 11) {
        if (!clipboard_pending(a)) {
            TEST(txt_eq(a->shown, "77"));
            TEST(iso_write(g_s12.sync_dir, "done-12", "d12"));
            g_s12.phase = 12;
        }
    } else if (g_s12.phase == 12) {
        if (iso_path(p, sizeof p, g_s12.sync_dir, "ok-12") && im_exists(p)) {
            im_window_close(w);
            return;
        }
    }
    if (a->schedule) a->schedule(w, 15);
}

static char g_s40_anns[16][80];
static int g_s40_ann_count;

static im_host_result s40_announce(void *ctx, const char *text) {
    (void)ctx;
    if (g_s40_ann_count < 16)
        txt_set(g_s40_anns[g_s40_ann_count], sizeof g_s40_anns[0], text ? text : "");
    g_s40_ann_count++;
    return ca_announce(ctx, text);
}

static bool g_s40_hold_get;

static bool s40_try_get_hold(im_window *w, uint32_t expected_seq, size_t max_bytes,
                             char *out, size_t cap, size_t *out_len, const volatile int32_t *cancel) {
    (void)w;
    (void)expected_seq;
    (void)max_bytes;
    (void)out;
    (void)cap;
    (void)out_len;
    (void)cancel;
    im_mutex_lock(&g_cw.lock);
    while (g_s40_hold_get) im_cond_wait(&g_cw.ev, &g_cw.lock);
    im_mutex_unlock(&g_cw.lock);
    return false;
}

static void clipboard_isolated_tests(const char *sync_dir) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    TEST(im_window_open(&w, false));
    if (!w.state) {
        calculator_free(&a);
        return;
    }
    uint64_t bench_max_dispatch = 0, bench_max_input = 0;

    /* Step 1: real 1s hold during Ctrl+C returns fast, stays responsive, survives retry, publishes 1/3. */
    type(&w, "1/3=");
    TEST(iso_write(sync_dir, "req-1", "r1") && iso_wait(&a.host, sync_dir, "ack-1", 10000));
    uint64_t t0 = im_host_now_ms(&a.host);
    key(&w, 'C', IM_MOD_CTRL);
    uint64_t d_disp = im_host_now_ms(&a.host) - t0;
    if (d_disp > bench_max_dispatch) bench_max_dispatch = d_disp;
    TEST(d_disp < 50 && clipboard_pending(&a) && !a.notice);
    uint64_t t_in = im_host_now_ms(&a.host);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = 120, .y = 220});
    uint64_t d_in = im_host_now_ms(&a.host) - t_in;
    if (d_in > bench_max_input) bench_max_input = d_in;
    TEST(d_in < 50 && clipboard_pending(&a));
    uint64_t dt = pump_until_clip_done(&w, 5000);
    TEST(dt >= 850 && dt < 5000 && !clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Copied"));
    TEST(iso_clipboard_is(&w, "1/3") && iso_wait(&a.host, sync_dir, "rel-1", 10000));

    /* Step 2: real 1s hold during Ctrl+V returns fast, stays responsive, survives retry, finishes 10+42.25. */
    key(&w, 27, 0);
    type(&w, "10+");
    TEST(iso_write(sync_dir, "req-2", "r2") && iso_wait(&a.host, sync_dir, "ack-2", 10000));
    t0 = im_host_now_ms(&a.host);
    key(&w, 'V', IM_MOD_CTRL);
    d_disp = im_host_now_ms(&a.host) - t0;
    if (d_disp > bench_max_dispatch) bench_max_dispatch = d_disp;
    TEST(d_disp < 50 && clipboard_pending(&a) && !a.notice);
    t_in = im_host_now_ms(&a.host);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = 120, .y = 220});
    d_in = im_host_now_ms(&a.host) - t_in;
    if (d_in > bench_max_input) bench_max_input = d_in;
    TEST(d_in < 50 && clipboard_pending(&a));
    dt = pump_until_clip_done(&w, 5000);
    key(&w, 13, 0);
    TEST(dt >= 850 && dt < 5000 && !clipboard_pending(&a) && txt_eq(a.shown, "52.25"));
    TEST(iso_wait(&a.host, sync_dir, "rel-2", 10000));

    /* Step 3: real 2.5s hold exhausts copy retries, keeps prior text, then recovers. */
    key(&w, 27, 0);
    type(&w, "77");
    TEST(iso_write(sync_dir, "req-3", "r3") && iso_wait(&a.host, sync_dir, "ack-3", 10000));
    t0 = im_host_now_ms(&a.host);
    key(&w, 'C', IM_MOD_CTRL);
    d_disp = im_host_now_ms(&a.host) - t0;
    if (d_disp > bench_max_dispatch) bench_max_dispatch = d_disp;
    TEST(d_disp < 50 && clipboard_pending(&a) && !a.notice);
    dt = pump_until_clip_done(&w, 5000);
    TEST(dt >= 1400 && dt < 5000 && !clipboard_pending(&a) && a.notice &&
         txt_eq(a.notice, "Copy failed. Try again."));
    TEST(iso_wait(&a.host, sync_dir, "rel-3", 10000) && iso_clipboard_is(&w, "keep-me"));
    key(&w, 'C', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Copied") && iso_clipboard_is(&w, "77"));

    /* Step 4: real 2.5s hold exhausts paste retries, keeps operand, then recovers. */
    key(&w, 27, 0);
    type(&w, "10+5");
    TEST(iso_write(sync_dir, "req-4", "r4") && iso_wait(&a.host, sync_dir, "ack-4", 10000));
    t0 = im_host_now_ms(&a.host);
    key(&w, 'V', IM_MOD_CTRL);
    d_disp = im_host_now_ms(&a.host) - t0;
    if (d_disp > bench_max_dispatch) bench_max_dispatch = d_disp;
    TEST(d_disp < 50 && clipboard_pending(&a) && !a.notice);
    dt = pump_until_clip_done(&w, 5000);
    TEST(dt >= 1400 && dt < 5000 && !clipboard_pending(&a) && a.notice &&
         txt_eq(a.notice, "Paste unavailable"));
    TEST(txt_eq(a.shown, "5") && a.calc.pending == STD_OP_ADD);
    TEST(iso_wait(&a.host, sync_dir, "rel-4", 10000));
    key(&w, 'V', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "109"));

    /* Step 5: empty clipboard fails paste cleanly and preserves pending state. */
    key(&w, 27, 0);
    type(&w, "10+5");
    TEST(iso_write(sync_dir, "req-5", "r5") && iso_wait(&a.host, sync_dir, "ack-5", 10000));
    key(&w, 'V', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    TEST(a.notice && txt_eq(a.notice, "Paste unavailable") && txt_eq(a.shown, "5") &&
         a.calc.pending == STD_OP_ADD);

    /* Step 6: non-text clipboard format fails paste cleanly, then copy/paste recovers. */
    TEST(iso_write(sync_dir, "req-6", "r6") && iso_wait(&a.host, sync_dir, "ack-6", 10000));
    key(&w, 'V', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    TEST(a.notice && txt_eq(a.notice, "Paste unavailable") && txt_eq(a.shown, "5") &&
         a.calc.pending == STD_OP_ADD);
    key(&w, 'C', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    TEST(a.notice && txt_eq(a.notice, "Copied") && iso_clipboard_is(&w, "5"));
    key(&w, 27, 0);
    key(&w, 'V', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    TEST(txt_eq(a.shown, "5"));

    /* Step 7: Programmer real Win32 clipboard round-trip (Ctrl+C/V, RESULT click, DEC row, History copy). */
    TEST(calculator_switch(&w, PROGRAMMER_PAGE));
    key(&w, 116, 0); /* HEX */
    key(&w, 27, 0);
    history_clear(&a.history);
    type(&w, "FF00|2A=");
    TEST(a.prog.value == 0xFF2Au);
    key(&w, 'C', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    TEST(a.notice && txt_eq(a.notice, "Copied") && iso_clipboard_is(&w, "FF2A"));
    key(&w, 27, 0);
    key(&w, 'V', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    TEST(a.prog.value == 0xFF2Au);
    click(&w, RESULT);
    pump_until_clip_done(&w, 3000);
    TEST(a.notice && txt_eq(a.notice, "Copied") && iso_clipboard_is(&w, "FF2A"));
    TEST(programmer_copy_base_row(&w, 10));
    pump_until_clip_done(&w, 3000);
    TEST(a.notice && txt_eq(a.notice, "Copied") && iso_clipboard_is(&w, "65322"));
    key(&w, 117, 0); /* DEC active */
    a.pane.open = true;
    a.pane.tab = PANE_TAB_HISTORY;
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ACTION_COPY;
    a.pane.focus_index = 0;
    a.pane.actions_index = 0;
    key(&w, 13, 0);
    pump_until_clip_done(&w, 3000);
    TEST(a.notice && txt_eq(a.notice, "Copied") && iso_clipboard_is(&w, "FF2A"));
    a.pane.has_focus = false;
    a.pane.open = false;

    /* Step 8: slow WM_DESTROYCLIPBOARD (250 ms) never stalls UI dispatch. */
    TEST(calculator_switch(&w, STANDARD_PAGE));
    key(&w, 27, 0);
    type(&w, "12345");
    TEST(iso_write(sync_dir, "req-8", "r8") && iso_wait(&a.host, sync_dir, "ack-8", 10000));
    t0 = im_host_now_ms(&a.host);
    key(&w, 'C', IM_MOD_CTRL);
    d_disp = im_host_now_ms(&a.host) - t0;
    if (d_disp > bench_max_dispatch) bench_max_dispatch = d_disp;
    TEST(d_disp < 50);
    t_in = im_host_now_ms(&a.host);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = 120, .y = 220});
    d_in = im_host_now_ms(&a.host) - t_in;
    if (d_in > bench_max_input) bench_max_input = d_in;
    TEST(d_in < 50);
    uint64_t dt_done = pump_until_clip_done(&w, 5000);
    TEST(dt_done >= 200 && iso_wait(&a.host, sync_dir, "rel-8", 5000) &&
         !clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Copied") && iso_clipboard_is(&w, "12345"));

    /* Step 8b: slow WM_DESTROYCLIPBOARD (550 ms) + Esc after 250 ms cue reports ONLY "Copied" (no premature "Copy cancelled"). */
    key(&w, 27, 0);
    type(&w, "54321");
    TEST(iso_write(sync_dir, "req-8b", "r8b") && iso_wait(&a.host, sync_dir, "ack-8b", 10000));
    im_host_result (*orig_announce)(void *, const char *) = a.host.announce;
    g_s40_ann_count = 0;
    a.host.announce = s40_announce;
    key(&w, 'C', IM_MOD_CTRL);
    TEST(clipboard_pending(&a));
    uint64_t s8b_start = im_host_now_ms(&a.host);
    while (clipboard_pending(&a) && !clipboard_pending_indicator(&a) &&
           im_host_now_ms(&a.host) - s8b_start < 2000) {
        im_thread_sleep_ms(10);
        w.tick(&w);
    }
    TEST(clipboard_pending(&a) && clipboard_pending_indicator(&a) != NULL &&
         g_s40_ann_count == 1 &&
         txt_eq(g_s40_anns[0], "Copying\xe2\x80\xa6 Press Esc to cancel"));
    key(&w, 27, 0);
    TEST(!clipboard_pending(&a));
    /* Must NOT have emitted "Copy cancelled" while the worker copy is still in flight. */
    for (int i = 0; i < g_s40_ann_count; i++) TEST(!txt_eq(g_s40_anns[i], "Copy cancelled"));
    uint64_t s8b_wait = im_host_now_ms(&a.host);
    while (a.cancelled_copy != NULL && im_host_now_ms(&a.host) - s8b_wait < 5000) {
        im_thread_sleep_ms(10);
        w.tick(&w);
    }
    a.host.announce = orig_announce;
    TEST(!a.cancelled_copy && iso_wait(&a.host, sync_dir, "rel-8b", 5000) &&
         a.notice && txt_eq(a.notice, "Copied") && iso_clipboard_is(&w, "54321") &&
         g_s40_ann_count == 2 &&
         txt_eq(g_s40_anns[0], "Copying\xe2\x80\xa6 Press Esc to cancel") &&
         txt_eq(g_s40_anns[1], "Copied"));

    /* Step 9: delayed WM_RENDERFORMAT (1800 ms) never stalls UI dispatch; deadline discards, retry recovers. */
    key(&w, 27, 0);
    type(&w, "10+");
    TEST(iso_write(sync_dir, "req-9", "r9") && iso_wait(&a.host, sync_dir, "ack-9", 10000));
    t0 = im_host_now_ms(&a.host);
    key(&w, 'V', IM_MOD_CTRL);
    d_disp = im_host_now_ms(&a.host) - t0;
    if (d_disp > bench_max_dispatch) bench_max_dispatch = d_disp;
    TEST(d_disp < 50 && clipboard_pending(&a));
    t_in = im_host_now_ms(&a.host);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = 120, .y = 220});
    d_in = im_host_now_ms(&a.host) - t_in;
    if (d_in > bench_max_input) bench_max_input = d_in;
    TEST(d_in < 50 && clipboard_pending(&a));
    pump_until_clip_done(&w, 5000);
    TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Paste unavailable"));
    TEST(iso_wait(&a.host, sync_dir, "rel-9", 10000));
    key(&w, 'V', IM_MOD_CTRL);
    pump_until_clip_done(&w, 3000);
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "898"));

    /* Step 10: oversized 2 MB clipboard payload refused cleanly without crash or UI stall. */
    TEST(iso_write(sync_dir, "req-10", "r10") && iso_wait(&a.host, sync_dir, "ack-10", 10000));
    t0 = im_host_now_ms(&a.host);
    key(&w, 'V', IM_MOD_CTRL);
    d_disp = im_host_now_ms(&a.host) - t0;
    if (d_disp > bench_max_dispatch) bench_max_dispatch = d_disp;
    TEST(d_disp < 50);
    t_in = im_host_now_ms(&a.host);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = 120, .y = 220});
    d_in = im_host_now_ms(&a.host) - t_in;
    if (d_in > bench_max_input) bench_max_input = d_in;
    TEST(d_in < 50);
    pump_until_clip_done(&w, 3000);
    TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Paste unavailable") && txt_eq(a.shown, "898"));

    /* Step 11: malformed CF_UNICODETEXT surrogate refused cleanly without crash or UI stall. */
    TEST(iso_write(sync_dir, "req-11", "r11") && iso_wait(&a.host, sync_dir, "ack-11", 10000));
    t0 = im_host_now_ms(&a.host);
    key(&w, 'V', IM_MOD_CTRL);
    d_disp = im_host_now_ms(&a.host) - t0;
    if (d_disp > bench_max_dispatch) bench_max_dispatch = d_disp;
    TEST(d_disp < 50);
    t_in = im_host_now_ms(&a.host);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = 120, .y = 220});
    d_in = im_host_now_ms(&a.host) - t_in;
    if (d_in > bench_max_input) bench_max_input = d_in;
    TEST(d_in < 50);
    pump_until_clip_done(&w, 3000);
    TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Paste unavailable") && txt_eq(a.shown, "898"));

    /* Step 12: rolled-back calculator_small keeps pending retry, then real IUIAutomation5 check. */
    key(&w, 27, 0);
    type(&w, "41");
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_error = test_clipboard_error;
    test_clip_err = IM_CLIPBOARD_ERR_BUSY;
    busy_attempts = 10;
    refusals = 0;
    a.set_maximum = refuse_largest_once;
    key(&w, 'C', IM_MOD_CTRL);
    TEST(clipboard_pending(&a));
    TEST(!calculator_small(&w, true) && clipboard_pending(&a) && a.page == STANDARD_PAGE);
    a.set_maximum = im_window_set_max_size;
    a.host.clipboard_set_utf8 = a.default_clip_set;
    a.clipboard_error = im_clipboard_last_error;
    a.clipboard_sequence = im_clipboard_sequence;
    busy_attempts = 0;
    clipboard_cancel(&a);

    g_s12 = (Step12State){.orig_tick = w.tick, .sync_dir = sync_dir, .phase = 0,
                          .start_ms = im_host_now_ms(&a.host)};
    w.tick = step12_tick;
    if (a.schedule) a.schedule(&w, 15);
    TEST(im_window_run_loop());

    {
        char summary[160];
        size_t n = 0;
        const char *p1 = "BENCH: clipboard_isolated max_dispatch_ms=";
        const char *p2 = " max_input_ms=";
        while (*p1 && n < sizeof summary - 1) summary[n++] = *p1++;
        n += txt_from_u64(summary + n, sizeof summary - n, bench_max_dispatch);
        while (*p2 && n < sizeof summary - 1) summary[n++] = *p2++;
        n += txt_from_u64(summary + n, sizeof summary - n, bench_max_input);
        summary[n++] = '\n';
        summary[n] = 0;
        im_print(summary);
    }
    calculator_free(&a);
    TEST(calculator_clip_workers_live() == 0 && calc_live_bytes() == 0 && im_window_open_count() == 0);
}

static bool s40_paint_canvas(im_window *w, uint32_t **out_px, int *out_w, int *out_h) {
    Calculator *a = w->user;
    uint32_t *px = calc_alloc((size_t)a->width * (size_t)a->height * 4u);
    if (!px) return false;
    im_canvas cv = {.width = a->width, .height = a->height, .scale = (float)a->dpi / 96.0f, .pixels = px};
    w->paint(w, &cv);
    *out_px = px;
    *out_w = a->width;
    *out_h = a->height;
    return !a->failed;
}

static int s40_count_ink(const uint32_t *px, int w, int h, int x0, int y0, int x1, int y1, uint32_t target_rgb) {
    int hits = 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            uint32_t c = px[y * w + x] & 0x00ffffffu;
            int dr = (int)((c >> 16) & 255) - (int)((target_rgb >> 16) & 255);
            int dg = (int)((c >> 8) & 255) - (int)((target_rgb >> 8) & 255);
            int db = (int)(c & 255) - (int)(target_rgb & 255);
            if (dr < 0) dr = -dr;
            if (dg < 0) dg = -dg;
            if (db < 0) db = -db;
            if (dr <= 48 && dg <= 48 && db <= 48) hits++;
        }
    }
    return hits;
}

static int s40_diff_px(const uint32_t *a, const uint32_t *b, int w, int h, int x0, int y0, int x1, int y1) {
    int diffs = 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if ((a[y * w + x] & 0x00ffffffu) != (b[y * w + x] & 0x00ffffffu)) diffs++;
    return diffs;
}

static const RowItem *s40_find_body_item(const Calculator *a, const char *want) {
    for (int i = 0; i < a->body_count; i++)
        if (a->body[i].text && txt_eq(a->body[i].text, want)) return &a->body[i];
    return NULL;
}

static bool s40_find_body_text(const Calculator *a, const char *want) {
    return s40_find_body_item(a, want) != NULL;
}

/* Verify pending indicator is visibly painted (actual ink delta against baseline) and unclipped at rendered size. */
static void s40_verify_pending_render(im_window *w, const char *want, bool cancel_after) {
    Calculator *a = w->user;
    uint32_t *px_p = NULL, *px_b = NULL;
    int pw = 0, ph = 0;
    TEST(s40_paint_canvas(w, &px_p, &pw, &ph));
    const RowItem *item = s40_find_body_item(a, want);
    TEST(item != NULL && item->size > 0);
    int ix0 = item->x / IM_ONE;
    int iy0 = item->y / IM_ONE;
    int ix1 = (item->x + item->width) / IM_ONE;
    int iy1 = (item->y + item->height) / IM_ONE;
    int inset = (9 * a->dpi + 48) / 96;
    int space = (item->width / IM_ONE) - 2 * inset;
    im_text_style style = calculator_style(a, 400, true);
    style.font_size = item->size * IM_ONE;
    im_text_layout layout = {0};
    TEST(im_text_layout_build(&layout, im_host_allocator(&a->host), want, txt_len(want), &style));
    TEST(layout.glyph_count >= 20 && layout.width <= space * IM_ONE && layout.height <= item->height);
    im_text_layout_destroy(&layout);
    clipboard_cancel(a);
    TEST(s40_paint_canvas(w, &px_b, &pw, &ph));
    TEST(!s40_find_body_text(a, want));
    TEST(s40_diff_px(px_p, px_b, pw, ph, ix0, iy0, ix1, iy1) > 15);
    calc_free(px_p);
    calc_free(px_b);
    (void)cancel_after;
}

typedef struct {
    Page page;
    int width;
    int height;
    bool small_mode;
    bool live_preview;
    bool bits_view;
    const char *input;
} S40ViewSpec;

/* Canonical pending-indicator view table for D01 T02 s40.
 * Inside (verified across copy+paste x DPI 96..288 x text_scale 100..225% = 224 proofs + 4 HC palettes + Windows captures):
 *   SMALL_PAGE (Keep on top), STANDARD_PAGE, SCIENTIFIC_PAGE (normal, live preview, error), PROGRAMMER_PAGE (Keypad, Bits).
 * Outside (with reason):
 *   - DATE_PAGE, ADD_DATE_PAGE, CONVERTER_PAGE, SETTINGS_PAGE: no calculator expression/notice readout line and clipboard retry does not apply.
 *   - scientific-edit (empty/no-preview editing): shares the identical expr_rect draw path with SCIENTIFIC_PAGE normal.
 *   - programmer-carry and programmer-shift: share the identical programmer_paint expression-line path with PROGRAMMER_PAGE Keypad.
 *   - Pointer/touch cancel control inside readout: D01 T02 s46.
 *   - Cause-specific clipboard paste refusal notices: D01 T02 s41.
 *   - Full screen-reader audit: D01 T02 s23.
 */
static const Page kS40NonReadoutPages[] = {DATE_PAGE, ADD_DATE_PAGE, CONVERTER_PAGE, SETTINGS_PAGE};

static const S40ViewSpec kS40Views[7] = {
    {SMALL_PAGE, 248, 305, true, false, false, "77"},
    {STANDARD_PAGE, 320, 481, false, false, false, "77"},
    {SCIENTIFIC_PAGE, 320, 500, false, false, false, "2+3="},
    {SCIENTIFIC_PAGE, 320, 500, false, true, false, "1+2+3+4+5+6+7+8+9+10"},
    {SCIENTIFIC_PAGE, 320, 500, false, false, false, "sin(30+)+2^3="},
    {PROGRAMMER_PAGE, 320, 565, false, false, false, "FF"},
    {PROGRAMMER_PAGE, 320, 565, false, false, true, "FF"},
};

static void s40_setup_view(im_window *w, int idx, int *base_w, int *base_h) {
    Calculator *a = w->user;
    const S40ViewSpec *v = &kS40Views[idx];
    a->dpi = 96;
    a->row.text_scale = 100;
    if (a->page == SMALL_PAGE && !v->small_mode) TEST(calculator_small(w, false));
    if (v->small_mode) {
        if (a->page != STANDARD_PAGE && a->page != SMALL_PAGE) TEST(calculator_switch(w, STANDARD_PAGE));
        if (a->page != SMALL_PAGE) TEST(calculator_small(w, true));
        *base_w = v->width;
        *base_h = v->height;
    } else {
        TEST(calculator_switch(w, v->page));
        *base_w = pages[v->page].width;
        *base_h = pages[v->page].height;
    }
    a->width = *base_w;
    a->height = *base_h;
    key(w, 27, 0);
    if (v->page == SCIENTIFIC_PAGE) a->live_preview = v->live_preview;
    if (v->page == PROGRAMMER_PAGE) click(w, v->bits_view ? PROG_VIEW_BITS : PROG_VIEW_KEYS);
    type(w, v->input);
    if (idx == 2) TEST(a->sci.finished && !a->sci.error);
    else if (idx == 3) TEST(!a->sci.finished && !a->sci.error && a->expression[0]);
    else if (idx == 4) TEST(a->sci.error != 0 && a->sci.has_error_pos);
}

static void clipboard_pending_indicator_tests(void) {
    static const char *const kCopyCue = "Copying\xe2\x80\xa6 Press Esc to cancel";
    static const char *const kPasteCue = "Pasting\xe2\x80\xa6 Press Esc to cancel";
    static const char *const kLossMsg = "Clipboard cleared; copy failed. Try again.";
    static const uint32_t hc_pal[4][4] = {
        {0xFF000000u, 0xFFFFFFFFu, 0xFF00FFFFu, 0xFF1AEBFFu},
        {0xFF202020u, 0xFFFFFFFFu, 0xFFFFEE32u, 0xFF8EE3F0u},
        {0xFF2D3236u, 0xFFFFFFFFu, 0xFFA6E3A1u, 0xFFA1BFDEu},
        {0xFFFFFFFFu, 0xFF000000u, 0xFF37006Eu, 0xFF37006Eu},
    };

    /* 1. Threshold 249 ms NULL vs 250 ms non-NULL, single announce, wrap-safe tick math, silent <250 vs Esc cancel >=250. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.announce = s40_announce;
        g_s40_ann_count = 0;
        type(&w, "123");
        clock_ms = 0xFFFFFF00u; /* force uint32_t wrap-around across 250 ms */
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && !clipboard_pending_indicator(&a) && g_s40_ann_count == 0);
        uint32_t dl = 0;
        TEST(clipboard_next_deadline_ms(&a, clock_ms, &dl) && dl <= CLIP_RETRY_INTERVAL_MS);
        clock_ms += 249u;
        w.tick(&w);
        TEST(clipboard_pending(&a) && !clipboard_pending_indicator(&a) && g_s40_ann_count == 0);
        clock_ms += 1u; /* exact 250 ms after wrap */
        w.tick(&w);
        TEST(clipboard_pending(&a) && clipboard_pending_indicator(&a) &&
             txt_eq(clipboard_pending_indicator(&a), kCopyCue) &&
             g_s40_ann_count == 1 && txt_eq(g_s40_anns[0], kCopyCue));
        /* Repeated ticks must NOT re-announce. */
        clock_ms += 25u;
        w.tick(&w);
        clock_ms += 25u;
        w.tick(&w);
        TEST(g_s40_ann_count == 1 && txt_eq(clipboard_pending_indicator(&a), kCopyCue));
        /* Esc after 250 ms emits "Copy cancelled" and preserves operand "123". */
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && !clipboard_pending_indicator(&a) && txt_eq(a.shown, "123") &&
             a.notice && txt_eq(a.notice, "Copy cancelled") &&
             g_s40_ann_count == 2 && txt_eq(g_s40_anns[1], "Copy cancelled"));
        clock_ms += 900u;
        w.tick(&w);
        TEST(!a.notice);

        /* Fast < 250 ms cancel is silent and preserves operand. */
        g_s40_ann_count = 0;
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 100u;
        w.tick(&w);
        TEST(clipboard_pending(&a) && !clipboard_pending_indicator(&a));
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && !a.notice && g_s40_ann_count == 0 && txt_eq(a.shown, "123"));

        /* Paste >= 250 ms shows Pasting cue and Esc emits "Paste cancelled" preserving operand. */
        g_s40_ann_count = 0;
        busy_attempts = 100;
        key(&w, 'V', IM_MOD_CTRL);
        clock_ms += 249u;
        w.tick(&w);
        TEST(!clipboard_pending_indicator(&a) && g_s40_ann_count == 0);
        clock_ms += 1u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) && txt_eq(clipboard_pending_indicator(&a), kPasteCue) &&
             g_s40_ann_count == 1 && txt_eq(g_s40_anns[0], kPasteCue));
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && !clipboard_pending_indicator(&a) && txt_eq(a.shown, "123") &&
             a.notice && txt_eq(a.notice, "Paste cancelled") &&
             g_s40_ann_count == 2 && txt_eq(g_s40_anns[1], "Paste cancelled"));

        /* Supersession resets 250 ms delay cleanly. */
        clock_ms += 900u;
        w.tick(&w);
        g_s40_ann_count = 0;
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) && g_s40_ann_count == 1);
        key(&w, 'C', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && !clipboard_pending_indicator(&a));
        clock_ms += 249u;
        w.tick(&w);
        TEST(!clipboard_pending_indicator(&a));
        clock_ms += 1u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) && g_s40_ann_count == 2);

        /* Terminal timeout, focus loss, deactivation, page switch, and schedule failure clear cue. */
        clock_ms += 1600u;
        w.tick(&w);
        TEST(!clipboard_pending(&a) && !clipboard_pending_indicator(&a));
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) != NULL);
        w.event(&w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
        TEST(!clipboard_pending(&a) && !clipboard_pending_indicator(&a));
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        w.event(&w, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED, .active = false});
        TEST(!clipboard_pending(&a) && !clipboard_pending_indicator(&a));
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        TEST(!clipboard_pending(&a) && !clipboard_pending_indicator(&a));
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
        TEST(!clipboard_pending(&a) && !clipboard_pending_indicator(&a));
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        clipboard_on_schedule_failed(&w);
        TEST(!clipboard_pending(&a) && !clipboard_pending_indicator(&a));
        calculator_free(&a);
    }

    /* 2. Notice overlap: 500 ms INFO cap, deferred single announce, and Esc during overlap. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.announce = s40_announce;
        g_s40_ann_count = 0;
        clock_ms = 5000u;
        type(&w, "42");
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        calculator_notify(&w, "Temp info");
        TEST(clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Temp info") &&
             a.notice_until == 5500u);
        clock_ms = 5250u;
        w.tick(&w);
        /* Indicator is shown logically, occluded by Temp info, so NOT yet announced. */
        TEST(a.clip.indicator_shown && !a.clip.indicator_announced && g_s40_ann_count == 1);
        clock_ms = 5500u;
        w.tick(&w);
        /* Notice expires at 500 ms -> pending cue resumes visually and announces ONCE. */
        TEST(!a.notice && clipboard_pending_indicator(&a) && a.clip.indicator_announced &&
             g_s40_ann_count == 2 && txt_eq(g_s40_anns[1], kCopyCue));
        clock_ms = 5525u;
        w.tick(&w);
        TEST(g_s40_ann_count == 2);
        /* Overlapping INFO after announcement does NOT cause a duplicate announce on expiry. */
        calculator_notify(&w, "Second info");
        TEST(a.notice_until == 6025u);
        clock_ms = 6025u;
        w.tick(&w);
        TEST(!a.notice && clipboard_pending_indicator(&a) && g_s40_ann_count == 3 &&
             txt_eq(g_s40_anns[2], "Second info"));
        /* Esc during overlap cancels cleanly preserving operand. */
        calculator_notify(&w, "Third info");
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && txt_eq(a.shown, "42"));
        calculator_free(&a);
    }

    /* 3. Finding 1: irreversible committed && ok copy racing Esc reports "Copied" with clipboard read-back. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.now_ms = ca_test_time;
        a.host.announce = s40_announce;
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        a.clipboard_error = cw_last_err;
        a.clip_start_thread = im_thread_start;
        a.clip_detach_thread = im_thread_detach;
        a.clip_cond_wait_ms = im_cond_wait_ms;
        g_s40_ann_count = 0;
        clock_ms = 10000u;
        type(&w, "888");
        cw_reset(true, true, true, true, IM_CLIPBOARD_OK);
        g_cw.ignore_cancel_for_commit = true;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) != NULL && g_s40_ann_count == 1);
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && !a.notice && g_s40_ann_count == 1);
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        bool saw_copied = false;
        for (int i = 0; i < 60 && !saw_copied; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25u;
            w.tick(&w);
            saw_copied = a.notice && txt_eq(a.notice, "Copied");
        }
        TEST(saw_copied && txt_eq(g_cw.last_set, "888") &&
             g_s40_ann_count == 2 && txt_eq(g_s40_anns[0], kCopyCue) &&
             txt_eq(g_s40_anns[1], "Copied"));
        calculator_free(&a);
        for (int i = 0; i < 200 && calculator_clip_workers_live() > 0; i++) im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0);
    }

    /* 3b. Finding 1: worker clean pre-clear cancel waits until worker finishes to emit "Copy cancelled" once. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.now_ms = ca_test_time;
        a.host.announce = s40_announce;
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        a.clipboard_error = cw_last_err;
        a.clip_start_thread = im_thread_start;
        a.clip_detach_thread = im_thread_detach;
        a.clip_cond_wait_ms = im_cond_wait_ms;
        g_s40_ann_count = 0;
        clock_ms = 12000u;
        type(&w, "555");
        cw_reset(true, false, false, false, IM_CLIPBOARD_ERR_CANCELLED);
        key(&w, 'C', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) != NULL && g_s40_ann_count == 1);
        key(&w, 27, 0);
        TEST(!clipboard_pending(&a) && !a.notice && g_s40_ann_count == 1);
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        for (int i = 0; i < 60 && a.cancelled_copy != NULL; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25u;
            w.tick(&w);
        }
        TEST(!a.cancelled_copy && a.notice && txt_eq(a.notice, "Copy cancelled") &&
             g_s40_ann_count == 2 && txt_eq(g_s40_anns[0], kCopyCue) &&
             txt_eq(g_s40_anns[1], "Copy cancelled"));
        calculator_free(&a);
        for (int i = 0; i < 200 && calculator_clip_workers_live() > 0; i++) im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0);
    }

    /* 3c. Finding 2: superseding Ctrl+V does NOT discard irreversible "Copied" from delayed copy. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.now_ms = ca_test_time;
        a.host.announce = s40_announce;
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        a.clipboard_error = cw_last_err;
        a.clip_start_thread = im_thread_start;
        a.clip_detach_thread = im_thread_detach;
        a.clip_cond_wait_ms = im_cond_wait_ms;
        g_s40_ann_count = 0;
        clock_ms = 14000u;
        type(&w, "888");
        cw_reset(true, true, true, true, IM_CLIPBOARD_OK);
        g_cw.ignore_cancel_for_commit = true;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        /* Supersede with paste held independently so copy completes while paste stays active. */
        im_mutex_lock(&g_cw.lock);
        g_s40_hold_get = true;
        im_mutex_unlock(&g_cw.lock);
        a.clip_try_get = s40_try_get_hold;
        key(&w, 'V', IM_MOD_CTRL);
        TEST(clipboard_pending(&a) && a.clip.paste);
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        bool saw_copied = false;
        for (int i = 0; i < 60 && !saw_copied; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25u;
            w.tick(&w);
            saw_copied = a.notice && txt_eq(a.notice, "Copied");
        }
        TEST(saw_copied && txt_eq(g_cw.last_set, "888") && clipboard_pending(&a) && a.clip.paste &&
             g_s40_ann_count == 1 && txt_eq(g_s40_anns[0], "Copied"));
        /* Capped at 500 ms because a replacement paste is pending. */
        TEST((uint32_t)(a.notice_until - clock_ms) <= 500u);
        im_mutex_lock(&g_cw.lock);
        g_s40_hold_get = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        clipboard_cancel(&a);
        calculator_free(&a);
        for (int i = 0; i < 200 && calculator_clip_workers_live() > 0; i++) im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0);
    }

    /* 4. Finding 4: late IM_CLIPBOARD_ERR_LOST survives same-tick replacement to painted pixels + 1200 ms + order. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        a.host.now_ms = ca_test_time;
        a.host.announce = s40_announce;
        a.clip_try_set = cw_try_set;
        a.clip_try_get = cw_try_get;
        a.clipboard_error = cw_last_err;
        a.clip_start_thread = im_thread_start;
        a.clip_detach_thread = im_thread_detach;
        a.clip_cond_wait_ms = im_cond_wait_ms;
        g_s40_ann_count = 0;
        clock_ms = 20000u;
        type(&w, "321");
        cw_reset(true, true, true, true, IM_CLIPBOARD_OK);
        txt_set(g_cw.lost_text, sizeof g_cw.lost_text, "321");
        calculator_copy_text(&w, "321");
        TEST(cw_wait_entered(1, 2000) && clipboard_pending(&a));
        calculator_copy_text(&w, "654");
        im_mutex_lock(&g_cw.lock);
        g_cw.hold = false;
        im_cond_broadcast(&g_cw.ev);
        im_mutex_unlock(&g_cw.lock);
        for (int i = 0; i < 60; i++) {
            im_thread_sleep_ms(5);
            clock_ms += 25u;
            w.tick(&w);
            if (!clipboard_pending(&a) && !a.cancelled_copy) break;
        }
        TEST(a.notice && txt_eq(a.notice, kLossMsg) && a.notice_kind == COPY_LOST);
        TEST(g_s40_ann_count >= 2 && txt_eq(g_s40_anns[0], kLossMsg) && txt_eq(g_s40_anns[1], "Copied"));
        uint32_t expiry = a.notice_until;
        uint32_t *px_loss = NULL;
        int pw = 0, ph = 0;
        TEST(s40_paint_canvas(&w, &px_loss, &pw, &ph));
        TEST(s40_find_body_text(&a, kLossMsg) && !a.clip_loss_unpainted);
        /* Verify critical warning ink actually painted in expr_rect (y=72..96). */
        uint32_t crit = im_brush_over(&a.caption.options.palette, IM_BRUSH_SystemFillColorCritical, 0, 0, IM_ONE);
        TEST(s40_count_ink(px_loss, pw, ph, 9, 72, pw - 9, 96, crit) > 10);
        calc_free(px_loss);
        /* Remains visible through 1199 ms and clears at 1200 ms. */
        clock_ms = expiry - 1u;
        w.tick(&w);
        TEST(a.notice && txt_eq(a.notice, kLossMsg));
        clock_ms = expiry;
        w.tick(&w);
        TEST(!a.notice);
        calculator_free(&a);
        for (int i = 0; i < 200 && calculator_clip_workers_live() > 0; i++) im_thread_sleep_ms(10);
        TEST(calculator_clip_workers_live() == 0);
    }

    /* 4b. Findings 3 & 4: active COPY_LOST survives immediate Ctrl+C/Ctrl+V restart and successful paste until painted + 1200 ms. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        clock_ms = 25000u;
        type(&w, "12");
        busy = true;
        test_clip_err = IM_CLIPBOARD_ERR_LOST;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(a.notice_kind == COPY_LOST && a.notice && txt_eq(a.notice, kLossMsg) && a.clip_loss_unpainted);
        uint32_t expiry = a.notice_until;
        /* Immediate Ctrl+C retry must NOT clear COPY_LOST before paint+expiry. */
        busy_attempts = 10;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(a.notice_kind == COPY_LOST && a.notice && txt_eq(a.notice, kLossMsg) && a.clip_loss_unpainted);
        clipboard_cancel(&a);
        /* Immediate successful Ctrl+V paste updates operand "777" while preserving COPY_LOST. */
        busy = false;
        busy_attempts = 0;
        txt_set(clipboard, sizeof clipboard, "777");
        key(&w, 'V', IM_MOD_CTRL);
        TEST(txt_eq(a.shown, "777") && a.notice_kind == COPY_LOST &&
             a.notice && txt_eq(a.notice, kLossMsg) && a.clip_loss_unpainted);
        uint32_t *px = NULL;
        int pw = 0, ph = 0;
        TEST(s40_paint_canvas(&w, &px, &pw, &ph));
        TEST(!a.clip_loss_unpainted && a.notice_kind == COPY_LOST);
        calc_free(px);
        clock_ms = expiry - 1u;
        w.tick(&w);
        TEST(a.notice_kind == COPY_LOST && a.notice && txt_eq(a.notice, kLossMsg));
        clock_ms = expiry;
        w.tick(&w);
        TEST(!a.notice);
        test_clip_err = IM_CLIPBOARD_ERR_BUSY;
        busy = false;
        calculator_free(&a);
    }

    /* 5. Finding 2: Scientific hidden EXPR_ROW targets suppressed across pointer/pen/touch + drag cancel at 250 ms. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        clock_ms = 30000u;
        type(&w, "1+2+3+4+5+6+7+8+9+10+11+12+13+14+15+16+17+18+19+20+21+22");
        uint32_t *p0 = NULL;
        int pw = 0, ph = 0;
        TEST(s40_paint_canvas(&w, &p0, &pw, &ph));
        calc_free(p0);
        /* Overflowing preview: start drag, let pending cue appear at 250 ms -> cancels drag & suppresses hit. */
        a.preview_overflow = 80 * IM_ONE;
        PadRect er = {0};
        TEST(calculator_bounds(&a, EXPR_ROW, &er));
        int ex = er.x + er.w / 2, ey = er.y + er.h / 2;
        im_fixed scroll0 = a.preview_scroll;
        w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 5, .x = ex, .y = ey,
                                .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
        TEST(a.preview_dragging);
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) && !a.preview_dragging);
        PadRect dummy = {0};
        TEST(!calculator_bounds(&a, EXPR_ROW, &dummy) && !calculator_enabled(&a, EXPR_ROW));
        for (int pt = 0; pt < 3; pt++) {
            im_event_kind dk = pt == 2 ? IM_TOUCH_DOWN : IM_POINTER_DOWN;
            im_event_kind mk = pt == 2 ? IM_TOUCH_MOVE : IM_POINTER_MOVE;
            im_event_kind uk = pt == 2 ? IM_TOUCH_UP : IM_POINTER_UP;
            im_pointer_kind pk = pt == 0 ? IM_POINTER_KIND_MOUSE : pt == 1 ? IM_POINTER_KIND_PEN : IM_POINTER_KIND_TOUCH;
            w.event(&w, &(im_event){.kind = dk, .pointer_id = 6 + pt, .x = ex, .y = ey, .pointer_kind = pk,
                                    .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
            w.event(&w, &(im_event){.kind = mk, .pointer_id = 6 + pt, .x = ex + 40, .y = ey, .pointer_kind = pk});
            w.event(&w, &(im_event){.kind = uk, .pointer_id = 6 + pt, .x = ex + 40, .y = ey, .pointer_kind = pk,
                                    .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
        }
        TEST(a.preview_scroll == scroll0 && !a.preview_dragging);
        /* Finding 10: Ctrl+Shift+Home/End/Left/Right must NOT scroll hidden live preview during pending cue. */
        key(&w, 36, IM_MOD_CTRL | IM_MOD_SHIFT);
        key(&w, 35, IM_MOD_CTRL | IM_MOD_SHIFT);
        key(&w, 37, IM_MOD_CTRL | IM_MOD_SHIFT);
        key(&w, 39, IM_MOD_CTRL | IM_MOD_SHIFT);
        TEST(a.preview_scroll == scroll0);
        /* Finding 5: Scientific Undo tooltip takes Escape precedence over pending clipboard retry. */
        {
            PadRect ub = {0};
            TEST(calculator_bounds(&a, SCI_UNDO, &ub));
            int ux = ub.x + ub.w / 2, uy = ub.y + ub.h / 2;
            w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .pointer_id = 12, .x = ux, .y = uy,
                                    .pointer_kind = IM_POINTER_KIND_MOUSE});
            clock_ms += IM_TOOLTIP_DEFAULT_INITIAL_DELAY_MS;
            w.tick(&w);
            TEST(a.sci_tip.tip.is_open && clipboard_pending_indicator(&a) != NULL);
            key(&w, 27, 0);
            TEST(!a.sci_tip.tip.is_open && clipboard_pending(&a) && clipboard_pending_indicator(&a) != NULL);
            key(&w, 27, 0);
            TEST(!clipboard_pending(&a) && a.notice && txt_eq(a.notice, "Copy cancelled"));
        }

        /* Error state: caret/error untouched on pointer/pen/touch over pending cue, restored after cancel. */
        key(&w, 27, 0);
        type(&w, "sin(30+)+2^3=");
        TEST(a.sci.error != 0 && a.sci.has_error_pos);
        size_t err_caret = a.sci.caret, err_pos = a.sci.error_pos;
        int err_code = a.sci.error;
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) && !calculator_enabled(&a, EXPR_ROW));
        {
            uint32_t *pe = NULL, *pb = NULL;
            TEST(s40_paint_canvas(&w, &pe, &pw, &ph));
            const RowItem *item = s40_find_body_item(&a, kCopyCue);
            TEST(item != NULL && item->size > 0);
            int ix0 = item->x / IM_ONE, iy0 = item->y / IM_ONE;
            int ix1 = (item->x + item->width) / IM_ONE, iy1 = (item->y + item->height) / IM_ONE;
            int inset = (9 * a.dpi + 48) / 96;
            int space = (item->width / IM_ONE) - 2 * inset;
            im_text_style st = calculator_style(&a, 400, true);
            st.font_size = item->size * IM_ONE;
            im_text_layout lay = {0};
            TEST(im_text_layout_build(&lay, im_host_allocator(&a.host), kCopyCue, txt_len(kCopyCue), &st));
            TEST(lay.glyph_count >= 20 && lay.width <= space * IM_ONE && lay.height <= item->height);
            im_text_layout_destroy(&lay);
            w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 9, .x = 80, .y = 82,
                                    .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
            w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 9, .x = 80, .y = 82,
                                    .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
            TEST(a.sci.error == err_code && a.sci.caret == err_caret && a.sci.error_pos == err_pos);
            key(&w, 27, 0);
            TEST(!clipboard_pending(&a) && a.sci.error == err_code && a.sci.caret == err_caret && a.sci.error_pos == err_pos);
            a.notice = NULL;
            TEST(s40_paint_canvas(&w, &pb, &pw, &ph));
            TEST(s40_diff_px(pe, pb, pw, ph, ix0, iy0, ix1, iy1) > 15);
            calc_free(pe);
            calc_free(pb);
        }

        /* Finding 9: interrupting error-hint drag at 250 ms clears down == RESULT so release does not clear error. */
        a.overflow = 80 * IM_ONE;
        PadRect rb = {0};
        TEST(calculator_bounds(&a, RESULT, &rb));
        int rx = rb.x + rb.w / 2, ry = rb.y + rb.h / 2;
        busy_attempts = 100;
        key(&w, 'V', IM_MOD_CTRL);
        w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 15, .x = rx, .y = ry,
                                .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
        TEST(a.hint_dragging && a.down == RESULT);
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) != NULL && !a.hint_dragging && a.down == NO_CONTROL);
        w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 15, .x = rx, .y = ry,
                                .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
        TEST(a.sci.error == err_code && a.sci.caret == err_caret && a.sci.error_pos == err_pos);
        clipboard_cancel(&a);
        calculator_free(&a);
    }

    /* 6. Finding 3: live operand overflow/shorten/resize/text_scale updates RESULT geometry without stale scroll. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        clock_ms = 40000u;
        uint32_t *p = NULL;
        int pw = 0, ph = 0;
        /* (a) Hidden expression_overflow is preserved while pending indicator hides the expression line. */
        type(&w, "1234567890123456+1234567890123456=");
        TEST(s40_paint_canvas(&w, &p, &pw, &ph));
        im_fixed saved_eo = a.expression_overflow;
        TEST(saved_eo > 0);
        calc_free(p);
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) != NULL);
        TEST(s40_paint_canvas(&w, &p, &pw, &ph));
        TEST(a.expression_overflow == saved_eo && a.overflow >= saved_eo);
        calc_free(p);
        /* (b) Live operand overflow/text_scale/resize/shorten updates RESULT geometry cleanly during pending copy. */
        clipboard_cancel(&a);
        TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
        type(&w, "12");
        busy_attempts = 100;
        key(&w, 'C', IM_MOD_CTRL);
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) != NULL);
        type(&w, "123456789012345678901234567890123456789012345678901234567890");
        TEST(s40_paint_canvas(&w, &p, &pw, &ph));
        im_fixed ov_long = a.overflow;
        TEST(ov_long > 0);
        calc_free(p);
        a.row.text_scale = 200;
        TEST(s40_paint_canvas(&w, &p, &pw, &ph));
        TEST(a.overflow >= ov_long);
        calc_free(p);
        a.row.text_scale = 100;
        a.width = 900;
        TEST(s40_paint_canvas(&w, &p, &pw, &ph));
        TEST(a.overflow < ov_long);
        calc_free(p);
        a.width = pages[SCIENTIFIC_PAGE].width;
        key(&w, 46, 0); /* Delete = CE */
        TEST(s40_paint_canvas(&w, &p, &pw, &ph));
        TEST(a.overflow == 0);
        calc_free(p);
        /* Cancel pending copy and clear notice -> redraw matches clean state. */
        key(&w, 27, 0);
        a.notice = NULL;
        TEST(s40_paint_canvas(&w, &p, &pw, &ph));
        uint32_t *p2 = NULL;
        TEST(s40_paint_canvas(&w, &p2, &pw, &ph));
        TEST(a.expression_overflow == 0 && s40_diff_px(p, p2, pw, ph, 0, 0, pw, ph) == 0);
        calc_free(p);
        calc_free(p2);
        calculator_free(&a);
    }

    /* 7. Redesign pending-view-render-coverage: ONE canonical 7-state table (Small, Standard, Scientific normal,
       Scientific preview, Scientific error, Programmer Keypad, Programmer Bits) across 4 DPIs x 4 text_scales x
       copy/paste (224 proofs), plus real menu/pane entry-point dispatch and all 4 High Contrast palettes. */
    {
        Calculator a;
        im_window w;
        TEST(ca_init_stub(&a, &w));
        clock_ms = 50000u;
        /* Program-derived exhaustiveness guard: every Page in 0..PAGE_COUNT-1 must be covered or explicitly non-readout. */
        {
            uint32_t covered = 0u, non_readout = 0u;
            bool sci_normal = false, sci_preview = false, sci_error = false;
            bool prog_keys = false, prog_bits = false;
            for (size_t vi = 0; vi < sizeof kS40Views / sizeof kS40Views[0]; vi++) {
                const S40ViewSpec *v = &kS40Views[vi];
                covered |= 1u << (unsigned)v->page;
                if (v->page == SCIENTIFIC_PAGE) {
                    if (v->live_preview) sci_preview = true;
                    else if (txt_eq(v->input, "sin(30+)+2^3=")) sci_error = true;
                    else sci_normal = true;
                } else if (v->page == PROGRAMMER_PAGE) {
                    if (v->bits_view) prog_bits = true;
                    else prog_keys = true;
                }
            }
            for (size_t ni = 0; ni < sizeof kS40NonReadoutPages / sizeof kS40NonReadoutPages[0]; ni++)
                non_readout |= 1u << (unsigned)kS40NonReadoutPages[ni];
            uint32_t all_pages = (1u << (unsigned)PAGE_COUNT) - 1u;
            TEST((covered & non_readout) == 0u);
            TEST((covered | non_readout) == all_pages);
            TEST(sci_normal && sci_preview && sci_error && prog_keys && prog_bits);
        }
        static const int dpis[4] = {96, 144, 192, 288};
        static const uint32_t scales[4] = {100, 150, 200, 225};
        for (int vi = 0; vi < (int)(sizeof kS40Views / sizeof kS40Views[0]); vi++) {
            int base_w = 0, base_h = 0;
            s40_setup_view(&w, vi, &base_w, &base_h);
            char prev_snap[256] = {0};
            if (vi == 3) txt_set(prev_snap, sizeof prev_snap, a.expression);
            int se_code = a.sci.error;
            size_t se_caret = a.sci.caret, se_pos = a.sci.error_pos;
            for (int di = 0; di < 4; di++) {
                a.dpi = dpis[di];
                a.width = base_w * dpis[di] / 96;
                a.height = base_h * dpis[di] / 96;
                for (int si = 0; si < 4; si++) {
                    a.row.text_scale = scales[si];
                    for (int op = 0; op < 2; op++) {
                        busy_attempts = 100;
                        key(&w, op ? 'V' : 'C', IM_MOD_CTRL);
                        clock_ms += 250u;
                        w.tick(&w);
                        const char *want = op ? kPasteCue : kCopyCue;
                        TEST(clipboard_pending_indicator(&a) && txt_eq(clipboard_pending_indicator(&a), want));
                        s40_verify_pending_render(&w, want, true);
                        if (di == 0 && si == 0) {
                            if (vi == 3) TEST(!a.sci.finished && !a.sci.error && txt_eq(a.expression, prev_snap));
                            else if (vi == 4) TEST(a.sci.error == se_code && a.sci.caret == se_caret && a.sci.error_pos == se_pos);
                        }
                    }
                }
            }
        }
        a.dpi = 96;
        a.row.text_scale = 100;
        TEST(calculator_switch(&w, PROGRAMMER_PAGE));
        a.width = pages[PROGRAMMER_PAGE].width;
        a.height = pages[PROGRAMMER_PAGE].height;
        click(&w, PROG_VIEW_KEYS);
        key(&w, 27, 0);
        type(&w, "FF");
        /* Gap 2: Programmer base-row Copy dispatched via context menu key (HEX) and right-click (DEC). */
        a.focus = PROG_BASE_HEX;
        key(&w, 0x5d, 0);
        TEST(a.prog_ui.menu && a.prog_ui.menu->menu.depth == 1 &&
             a.prog_ui.menu->kind == PROG_MENU_BASE_COPY && a.prog_ui.menu->copy_base == 16);
        busy_attempts = 100;
        key(&w, 13, 0);
        TEST(clipboard_pending(&a) && (!a.prog_ui.menu || a.prog_ui.menu->menu.depth == 0));
        clock_ms += 250u;
        w.tick(&w);
        TEST(clipboard_pending_indicator(&a) && txt_eq(clipboard_pending_indicator(&a), kCopyCue));
        s40_verify_pending_render(&w, kCopyCue, true);
        {
            PadRect db = {0};
            TEST(calculator_bounds(&a, PROG_BASE_DEC, &db));
            int dx = db.x + db.w / 2, dy = db.y + db.h / 2;
            w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 20, .x = dx, .y = dy,
                                    .pointer_kind = IM_POINTER_KIND_MOUSE,
                                    .mouse_button = IM_MOUSE_BUTTON_SECONDARY});
            w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 20, .x = dx, .y = dy,
                                    .pointer_kind = IM_POINTER_KIND_MOUSE,
                                    .mouse_button = IM_MOUSE_BUTTON_SECONDARY});
            TEST(a.prog_ui.menu && a.prog_ui.menu->menu.depth == 1 &&
                 a.prog_ui.menu->kind == PROG_MENU_BASE_COPY && a.prog_ui.menu->copy_base == 10);
            busy_attempts = 100;
            key(&w, 13, 0);
            TEST(clipboard_pending(&a) && (!a.prog_ui.menu || a.prog_ui.menu->menu.depth == 0));
            clock_ms += 250u;
            w.tick(&w);
            TEST(clipboard_pending_indicator(&a) && txt_eq(clipboard_pending_indicator(&a), kCopyCue));
            s40_verify_pending_render(&w, kCopyCue, true);
        }

        /* History and Memory pane Copy entry paths. */
        TEST(calculator_switch(&w, STANDARD_PAGE));
        key(&w, 27, 0);
        type(&w, "2+3=");
        key(&w, 'M', IM_MOD_CTRL);
        a.pane.open = true;
        for (int tab = 0; tab < 2; tab++) {
            a.pane.tab = tab == 0 ? PANE_TAB_HISTORY : PANE_TAB_MEMORY;
            calculator_bump_list(&a);
            side_pane_on_list_mutation(&w);
            a.pane.has_focus = true;
            a.pane.focus_part = PANE_PART_ACTION_COPY;
            a.pane.focus_index = 0;
            a.pane.actions_index = 0;
            busy_attempts = 100;
            key(&w, 13, 0);
            clock_ms += 250u;
            w.tick(&w);
            TEST(clipboard_pending_indicator(&a) && txt_eq(clipboard_pending_indicator(&a), kCopyCue));
            s40_verify_pending_render(&w, kCopyCue, true);
        }
        a.pane.has_focus = false;
        a.pane.open = false;

        a.dpi = 96;
        a.width = pages[STANDARD_PAGE].width;
        a.height = pages[STANDARD_PAGE].height;
        a.row.text_scale = 100;
        TEST(calculator_switch(&w, STANDARD_PAGE));
        a.host.appearance = appearance;
        a.host.transparency_enabled = transparency;
        for (int hci = 0; hci < 4; hci++) {
            a.theme = FOLLOW_SYSTEM;
            im_appearance_defaults(&system_style);
            system_style.palette.theme = IM_CONTRAST;
            system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = hc_pal[hci][0];
            system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = hc_pal[hci][1];
            system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = hc_pal[hci][2];
            system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = hc_pal[hci][3];
            w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
            busy_attempts = 100;
            key(&w, 'C', IM_MOD_CTRL);
            clock_ms += 250u;
            w.tick(&w);
            uint32_t *px_h = NULL;
            int pw = 0, ph = 0;
            TEST(s40_paint_canvas(&w, &px_h, &pw, &ph));
            TEST(s40_find_body_text(&a, kCopyCue));
            int top = standard_top(&a);
            TEST(s40_count_ink(px_h, pw, ph, 9, top, pw - 9, top + 24, hc_pal[hci][1]) > 15);
            calc_free(px_h);
            clipboard_cancel(&a);
        }
        im_appearance_defaults(&system_style);
        calculator_free(&a);
    }
    clock_ms = 0;
    busy_attempts = 0;
}

static bool big_eq_exact(const Big *x, const Big *y) {
    if (x->err != y->err || x->n != y->n) return false;
    return x->n == 0 || memcmp(x->limbs, y->limbs, (size_t)x->n * sizeof *x->limbs) == 0;
}

static bool num_eq_exact(const Num *x, const Num *y) {
    if (!x || !y) return x == y;
    if (x->n.m.err != y->n.m.err || x->d.err != y->d.err) return false;
    if (big_is_zero(&x->n.m) && big_is_zero(&y->n.m) && big_eq_exact(&x->d, &y->d)) return true;
    return x->n.neg == y->n.neg && big_eq_exact(&x->n.m, &y->n.m) && big_eq_exact(&x->d, &y->d);
}

static bool sci_diag_eq_std(const SciDiagDetail *x, const SciDiagDetail *y) {
    return x->kind == y->kind && x->sub == y->sub && x->expected_argc == y->expected_argc &&
           x->has_span == y->has_span &&
           (!x->has_span || (x->span_start == y->span_start && x->span_end == y->span_end &&
                             x->caret_pos == y->caret_pos)) &&
           txt_eq(x->subject, y->subject);
}

static bool sci_undo_eq(const SciUndo *x, const SciUndo *y) {
    if (!x || !y) return x == y;
    return x->valid == y->valid &&
           x->length == y->length &&
           x->caret == y->caret &&
           x->error_pos == y->error_pos &&
           x->angle == y->angle &&
           x->has_prev_ans == y->has_prev_ans &&
           x->has_error_pos == y->has_error_pos &&
           sci_diag_eq_std(&x->error_diag, &y->error_diag) &&
           x->prev_angle == y->prev_angle &&
           x->error == y->error &&
           x->finished == y->finished &&
           txt_eq(x->text, y->text) &&
           txt_eq(x->display, y->display) &&
           num_eq_exact(&x->ans, &y->ans) &&
           (!x->has_prev_ans || num_eq_exact(&x->prev_ans, &y->prev_ans));
}

static void scientific_undo_redo_tests(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.now_ms = test_time;
    a.host.appearance = appearance;
    im_appearance_defaults(&system_style);
    a.schedule = schedule;
    a.host.clipboard_set_utf8 = write_text;
    a.host.clipboard_get_utf8 = read_text;
    a.clipboard_error = test_clipboard_error;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    a.set_minimum = a.set_client = take_size;
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));

    /* 1. Leak baseline: freeing empty/populated undo stack returns to pre-stack live bytes. */
    scientific_free_undo(&a);
    size_t pre_stack_bytes = calc_live_bytes();
    type(&w, "12+34");
    TEST(a.sci_undo != NULL && calc_live_bytes() > pre_stack_bytes && scientific_undo_count(&a) == 5);
    key(&w, 27, 0);
    scientific_free_undo(&a);
    TEST(a.sci_undo == NULL && calc_live_bytes() == pre_stack_bytes);

    /* 2. Mixed 24+ step sequence: typing, regional input, keypad functions, Ctrl+K pi, multibyte caret,
     *    Backspace/Delete/CE/Clear, Equals (no duplicate History), paste, and Memory recall. */
    history_clear(&a.history);
    type(&w, "9");
    click(&w, 4); /* MS: does not push undo */
    TEST(scientific_undo_count(&a) == 1);
    key(&w, 27, 0);
    im_number_format saved_fmt = a.format;
    static const char *const ar_d[10] = {"٠", "١", "٢", "٣", "٤", "٥", "٦", "٧", "٨", "٩"};
    for (int d = 0; d < 10; d++) txt_set(a.format.digits[d], sizeof a.format.digits[d], ar_d[d]);
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = 0x0662}); /* '٢' -> '2' */
    a.format = saved_fmt;
    type(&w, "+");
    click(&w, 15); /* √( compound insertion (1 undo step) */
    type(&w, "16)");
    TEST(txt_eq(a.sci.text, "2+√(16)"));
    key(&w, 'Z', IM_MOD_CTRL); /* undo ')' */
    key(&w, 'Z', IM_MOD_CTRL); /* undo '6' */
    key(&w, 'Z', IM_MOD_CTRL); /* undo '1' */
    key(&w, 'Z', IM_MOD_CTRL); /* undo '√(' in ONE step (Qalculate! parity) */
    TEST(txt_eq(a.sci.text, "2+"));
    key(&w, 'Y', IM_MOD_CTRL); /* redo '√(' in ONE step */
    TEST(txt_eq(a.sci.text, "2+√("));
    key(&w, 'Z', IM_MOD_CTRL | IM_MOD_SHIFT); /* Ctrl+Shift+Z redo '1' */
    TEST(txt_eq(a.sci.text, "2+√(1"));
    key(&w, 'Z', IM_MOD_CTRL); /* undo '1' */
    key(&w, 'Z', IM_MOD_CTRL); /* undo '√(' */
    TEST(txt_eq(a.sci.text, "2+"));
    size_t c_before_pi = scientific_undo_count(&a);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'K', .mods = IM_MOD_CTRL}); /* pi */
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'K'});
    TEST(txt_eq(a.sci.text, "2+π") && scientific_undo_count(&a) == c_before_pi + 1);
    /* Ordinary caret movement does NOT push undo. */
    size_t c_nav = scientific_undo_count(&a);
    key(&w, 37, 0);
    TEST(scientific_undo_count(&a) == c_nav && a.sci.caret == 2);
    key(&w, 'Z', IM_MOD_CTRL); /* undo Ctrl+K pi in ONE step */
    TEST(txt_eq(a.sci.text, "2+"));
    key(&w, 'Y', IM_MOD_CTRL); /* redo Ctrl+K pi in ONE step, restoring caret=2 */
    TEST(txt_eq(a.sci.text, "2+π") && a.sci.caret == 2);
    key(&w, 35, 0); /* End */
    TEST(a.sci.caret == a.sci.length);
    /* Backspace on multibyte pi is 1 undo step. */
    key(&w, 8, 0);
    TEST(txt_eq(a.sci.text, "2+"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "2+π"));
    /* Paste is 1 undo step. */
    key(&w, 27, 0);
    txt_set(clipboard, sizeof clipboard, "sin(30)+4");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "sin(30)+4"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, ""));
    key(&w, 'Z', IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(txt_eq(a.sci.text, "sin(30)+4"));
    /* Equals + undo/redo does NOT duplicate shared History entry. */
    size_t hc = history_count(&a.history);
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "4.5") && history_count(&a.history) == hc + 1);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(!a.sci.finished && txt_eq(a.sci.text, "sin(30)+4") && history_count(&a.history) == hc + 1);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.finished && txt_eq(a.shown, "4.5") && history_count(&a.history) == hc + 1);

    /* 2b. Uninterrupted 20-step mixed round trip verifying exact undo and redo of every field. */
    {
        typedef struct {
            char text[SCI_MAX_EXPRESSION + 1];
            char shown[sizeof a.shown];
            char display[NUM_TEXT_MAX];
            size_t caret, error_pos;
            Angle angle, prev_angle;
            Num ans, prev_ans;
            bool finished, has_error_pos, has_prev_ans;
            SciDiagDetail error_diag;
            int error;
        } StepSnap;
        static StepSnap steps[21];
        memset(steps, 0, sizeof steps);
        key(&w, 27, 0);
        scientific_free_undo(&a);
        history_clear(&a.history);
        TEST(a.sci.angle == ANGLE_DEG && scientific_undo_count(&a) == 0 && scientific_redo_count(&a) == 0);
        int k = 0;
        #define SAVE_STEP(idx) do { \
            int _si = (idx); \
            txt_set(steps[_si].text, sizeof steps[_si].text, a.sci.text); \
            txt_set(steps[_si].shown, sizeof steps[_si].shown, a.shown); \
            txt_set(steps[_si].display, sizeof steps[_si].display, a.sci.display); \
            steps[_si].caret = a.sci.caret; \
            steps[_si].error_pos = a.sci.error_pos; \
            steps[_si].angle = a.sci.angle; \
            steps[_si].prev_angle = a.sci.prev_angle; \
            steps[_si].ans = num_copy(&a.sci.ans); \
            TEST(num_err(&steps[_si].ans) == CALC_OK); \
            steps[_si].prev_ans = a.sci.has_prev_ans ? num_copy(&a.sci.prev_ans) : (Num){0}; \
            TEST(num_err(&steps[_si].prev_ans) == CALC_OK); \
            steps[_si].finished = a.sci.finished; \
            steps[_si].has_error_pos = a.sci.has_error_pos; \
            steps[_si].error_diag = a.sci.error_diag; \
            steps[_si].has_prev_ans = a.sci.has_prev_ans; \
            steps[_si].error = a.sci.error; \
        } while (0)
        #define CHECK_STEP(idx) do { \
            int _ci = (idx); \
            TEST(txt_eq(a.sci.text, steps[_ci].text) && \
                 txt_eq(a.shown, steps[_ci].shown) && \
                 txt_eq(a.sci.display, steps[_ci].display) && \
                 a.sci.caret == steps[_ci].caret && \
                 a.sci.error_pos == steps[_ci].error_pos && \
                 a.sci.angle == steps[_ci].angle && \
                 a.sci.prev_angle == steps[_ci].prev_angle && \
                 num_eq_exact(&a.sci.ans, &steps[_ci].ans) && \
                 a.sci.has_prev_ans == steps[_ci].has_prev_ans && \
                 (!a.sci.has_prev_ans || num_eq_exact(&a.sci.prev_ans, &steps[_ci].prev_ans)) && \
                 a.sci.finished == steps[_ci].finished && \
                 a.sci.has_error_pos == steps[_ci].has_error_pos && \
                 sci_diag_eq_std(&a.sci.error_diag, &steps[_ci].error_diag) && \
                 a.sci.error == steps[_ci].error); \
        } while (0)
        SAVE_STEP(0);
        type(&w, "2"); SAVE_STEP(++k);
        type(&w, "+"); SAVE_STEP(++k);
        im_number_format rt_fmt = a.format;
        for (int d = 0; d < 10; d++) txt_set(a.format.digits[d], sizeof a.format.digits[d], ar_d[d]);
        w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = 0x0663}); /* '٣' -> '3' */
        a.format = rt_fmt;
        scientific_present(&a);
        SAVE_STEP(++k);
        key(&w, 13, 0); SAVE_STEP(++k); /* 4: Equals -> "5", History[0] = "2+3" DEG */
        TEST(a.sci.finished && txt_eq(a.shown, "5"));
        key(&w, 39, 0); SAVE_STEP(++k); /* 5: Right reopens finished expr with caret at end */
        TEST(!a.sci.finished && txt_eq(a.sci.text, "2+3") && a.sci.caret == 3);
        type(&w, "+"); SAVE_STEP(++k); /* 6 */
        click(&w, 15); SAVE_STEP(++k); /* 7: √( compound insert */
        type(&w, "1"); SAVE_STEP(++k); /* 8 */
        type(&w, "6"); SAVE_STEP(++k); /* 9 */
        w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'K', .mods = IM_MOD_CTRL}); /* 10: π */
        w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'K'});
        SAVE_STEP(++k);
        key(&w, 8, 0); SAVE_STEP(++k); /* 11: Backspace removes π */
        type(&w, "+"); SAVE_STEP(++k); /* 12: "2+3+√(16+" */
        key(&w, 13, 0); SAVE_STEP(++k); /* 13: Equals -> CALC_UNFINISHED */
        TEST(a.sci.error == CALC_UNFINISHED && a.sci.has_error_pos);
        TEST(scientific_click_result(&w, 100)); SAVE_STEP(++k); /* 14: clear error diagnostic */
        TEST(!a.sci.error && !a.sci.has_error_pos);
        key(&w, 27, 0); SAVE_STEP(++k); /* 15: Escape Clear */
        txt_set(clipboard, sizeof clipboard, "sin(90)");
        key(&w, 'V', IM_MOD_CTRL); SAVE_STEP(++k); /* 16: Paste */
        click(&w, PAGE_ACTION); SAVE_STEP(++k); /* 17: DEG -> RAD */
        TEST(a.sci.angle == ANGLE_RAD);
        key(&w, 13, 0); SAVE_STEP(++k); /* 18: Equals in RAD, History[0]="sin(90)" RAD, [1]="2+3" DEG */
        TEST(a.sci.finished && !txt_eq(a.shown, "1") && history_count(&a.history) == 2);
        if (!a.pane.open) key(&w, 'H', IM_MOD_ALT);
        a.pane.tab = PANE_TAB_HISTORY;
        TEST(paint_at(&w, 100));
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ENTRY;
        a.pane.focus_index = 1;
        key(&w, 13, 0); /* 19: recall DEG History entry "2+3" */
        a.pane.has_focus = false;
        if (a.pane.open) key(&w, 'H', IM_MOD_ALT);
        TEST(a.sci.angle == ANGLE_DEG && txt_eq(a.sci.text, "2+3"));
        SAVE_STEP(++k);
        type(&w, "+"); SAVE_STEP(++k); /* 20 */
        TEST(k == 20 && scientific_undo_count(&a) == 20 && scientific_redo_count(&a) == 0);
        for (int i = 19; i >= 0; i--) {
            key(&w, 'Z', IM_MOD_CTRL);
            CHECK_STEP(i);
        }
        TEST(scientific_undo_count(&a) == 0 && scientific_redo_count(&a) == 20);
        for (int i = 1; i <= 20; i++) {
            if (i & 1) key(&w, 'Y', IM_MOD_CTRL);
            else key(&w, 'Z', IM_MOD_CTRL | IM_MOD_SHIFT);
            CHECK_STEP(i);
        }
        TEST(scientific_undo_count(&a) == 20 && scientific_redo_count(&a) == 0);
        for (int i = 0; i <= 20; i++) {
            num_free(&steps[i].ans);
            num_free(&steps[i].prev_ans);
        }
        #undef SAVE_STEP
        #undef CHECK_STEP
        /* Restore finished "sin(30)+4" state expected by block 3. */
        key(&w, 27, 0);
        type(&w, "sin(30)+4");
        key(&w, 13, 0);
    }

    /* 3. Keyboard and pointer reopen of finished expression preserve undo/redo of prev_ans. */
    key(&w, 37, 0); /* Left reopens finished expression */
    TEST(!a.sci.finished && txt_eq(a.sci.text, "sin(30)+4"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.finished && txt_eq(a.shown, "4.5"));
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(!a.sci.finished && txt_eq(a.sci.text, "sin(30)+4"));
    key(&w, 13, 0);
    TEST(a.sci.finished);
    PadRect er;
    TEST(calculator_bounds(&a, EXPR_ROW, &er));
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 1, .x = er.x + 20, .y = er.y + er.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 1, .x = er.x + 20, .y = er.y + er.h / 2});
    TEST(!a.sci.finished);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.finished && txt_eq(a.shown, "4.5"));
    /* Subsequent expression using ans after reopen/undo agrees with restored ans = 4.5. */
    type(&w, "+1");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "5.5"));

    /* 4. DEG/RAD toggle via header button is reversible and updates trig results in both directions. */
    key(&w, 27, 0);
    TEST(a.sci.angle == ANGLE_DEG);
    click(&w, PAGE_ACTION); /* DEG -> RAD */
    TEST(a.sci.angle == ANGLE_RAD);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.angle == ANGLE_DEG);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.angle == ANGLE_RAD);
    key(&w, 'Z', IM_MOD_CTRL);
    type(&w, "sin(90)");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "1"));

    /* 4b. Scientific History recall angle transaction, heading update, rollback on calculator_row failure,
     *     undo/redo, and trig agreement. */
    {
        #define ANGLE_HEADING(app_ptr) ({ \
            const char *_ah = NULL; \
            for (int _ai = 0; _ai < (app_ptr)->row.count; _ai++) { \
                if ((app_ptr)->row.items[_ai].control == PAGE_ACTION) { _ah = (app_ptr)->row.items[_ai].text; break; } \
            } \
            _ah; \
        })
        history_clear(&a.history);
        click(&w, PAGE_ACTION); /* DEG -> RAD */
        TEST(a.sci.angle == ANGLE_RAD && ANGLE_HEADING(&a) && txt_eq(ANGLE_HEADING(&a), "RAD"));
        key(&w, 27, 0);
        type(&w, "sin(90)");
        key(&w, 13, 0);
        TEST(a.sci.finished && !txt_eq(a.shown, "1")); /* History[0] is RAD sin(90) */
        click(&w, PAGE_ACTION); /* RAD -> DEG */
        key(&w, 27, 0);
        type(&w, "5+51");
        key(&w, 'Z', IM_MOD_CTRL); /* "5+5" in DEG with redo="5+51" */
        TEST(a.sci.angle == ANGLE_DEG && txt_eq(a.sci.text, "5+5") &&
             ANGLE_HEADING(&a) && txt_eq(ANGLE_HEADING(&a), "DEG"));
        size_t uc_hr = scientific_undo_count(&a), rc_hr = scientific_redo_count(&a);
        TEST(uc_hr > 0 && rc_hr == 1);
        if (!a.pane.open) key(&w, 'H', IM_MOD_ALT);
        a.pane.tab = PANE_TAB_HISTORY;
        TEST(paint_at(&w, 100));
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ENTRY;
        a.pane.focus_index = 0;
        /* Inject calculator_row failure during History recall; verify full atomic rollback. */
        im_font saved_semi = a.semibold;
        im_font_fallback saved_fb = a.fallback;
        a.semibold = (im_font){0};
        a.fallback = (im_font_fallback){0};
        key(&w, 13, 0);
        a.semibold = saved_semi;
        a.fallback = saved_fb;
        TEST(a.sci.angle == ANGLE_DEG && txt_eq(a.sci.text, "5+5") &&
             ANGLE_HEADING(&a) && txt_eq(ANGLE_HEADING(&a), "DEG") &&
             scientific_undo_count(&a) == uc_hr && scientific_redo_count(&a) == rc_hr &&
             a.notice && txt_eq(a.notice, calc_error_text(CALC_MEMORY)));
        /* Retry History recall with valid fonts; verify RAD heading, undo/redo, and trig results. */
        key(&w, 13, 0);
        a.pane.has_focus = false;
        TEST(a.sci.angle == ANGLE_RAD && txt_eq(a.sci.text, "sin(90)") &&
             ANGLE_HEADING(&a) && txt_eq(ANGLE_HEADING(&a), "RAD") &&
             scientific_redo_count(&a) == 0);
        key(&w, 'Z', IM_MOD_CTRL);
        TEST(a.sci.angle == ANGLE_DEG && txt_eq(a.sci.text, "5+5") &&
             ANGLE_HEADING(&a) && txt_eq(ANGLE_HEADING(&a), "DEG"));
        key(&w, 'Y', IM_MOD_CTRL);
        TEST(a.sci.angle == ANGLE_RAD && txt_eq(a.sci.text, "sin(90)") &&
             ANGLE_HEADING(&a) && txt_eq(ANGLE_HEADING(&a), "RAD"));
        key(&w, 13, 0); /* Evaluate sin(90) in RAD */
        TEST(a.sci.finished && !txt_eq(a.shown, "1"));
        key(&w, 'Z', IM_MOD_CTRL); /* back to unre-evaluated sin(90) RAD */
        key(&w, 'Z', IM_MOD_CTRL); /* back to "5+5" DEG */
        TEST(a.sci.angle == ANGLE_DEG && ANGLE_HEADING(&a) && txt_eq(ANGLE_HEADING(&a), "DEG"));
        if (a.pane.open) key(&w, 'H', IM_MOD_ALT);
        key(&w, 27, 0);
        type(&w, "sin(90)");
        key(&w, 13, 0);
        TEST(a.sci.finished && txt_eq(a.shown, "1"));
        #undef ANGLE_HEADING
    }

    /* 5. Clicking error result clears error reversibly with exact error_pos/has_error_pos restoration. */
    key(&w, 27, 0);
    type(&w, "1+");
    key(&w, 13, 0);
    TEST(a.sci.error == CALC_UNFINISHED && a.sci.has_error_pos && a.sci.error_pos == 2);
    TEST(scientific_click_result(&w, 100));
    TEST(!a.sci.error && !a.sci.has_error_pos);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.error == CALC_UNFINISHED && a.sci.has_error_pos && a.sci.error_pos == 2);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(!a.sci.error && !a.sci.has_error_pos);

    /* 6. Overflow distinction: insertion CALC_OVERFLOW leaves redo untouched; Equals error commits & clears redo. */
    key(&w, 27, 0);
    type(&w, "12");
    key(&w, 'Z', IM_MOD_CTRL); /* redo has "12", text is "1" */
    TEST(scientific_redo_count(&a) == 1);
    a.sci.text[0] = '(';
    for (size_t i = 1; i < SCI_MAX_EXPRESSION; i++) a.sci.text[i] = '1';
    a.sci.text[SCI_MAX_EXPRESSION] = 0;
    a.sci.length = SCI_MAX_EXPRESSION;
    a.sci.caret = SCI_MAX_EXPRESSION;
    scientific_present(&a);
    size_t rc_ov = scientific_redo_count(&a);
    type(&w, "9"); /* insertion overflow: leaves redo untouched */
    TEST(a.notice && txt_eq(a.notice, calc_error_text(CALC_OVERFLOW)) && scientific_redo_count(&a) == rc_ov);
    key(&w, 13, 0); /* Equals on unmatched '(' changes error diagnostic to CALC_OVERFLOW and clears redo */
    TEST(a.sci.error == CALC_OVERFLOW && a.sci.has_error_pos && a.sci.error_pos == SCI_MAX_EXPRESSION &&
         txt_eq(a.shown, calc_error_text(CALC_OVERFLOW)) && scientific_redo_count(&a) == 0);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.error == CALC_OK && !a.sci.has_error_pos && a.sci.length == SCI_MAX_EXPRESSION &&
         a.sci.caret == SCI_MAX_EXPRESSION);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.error == CALC_OVERFLOW && a.sci.has_error_pos && a.sci.error_pos == SCI_MAX_EXPRESSION &&
         txt_eq(a.shown, calc_error_text(CALC_OVERFLOW)));

    /* 7. Branching invalidates redo & exact FIFO eviction at SCI_UNDO_CAP (32). */
    scientific_free_undo(&a);
    key(&w, 27, 0);
    for (int i = 0; i < 35; i++) {
        char ch = (char)('0' + (i % 10));
        w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = (uint32_t)ch});
    }
    TEST(scientific_undo_count(&a) == SCI_UNDO_CAP);
    int undone = 0;
    while (scientific_can_undo(&a)) {
        key(&w, 'Z', IM_MOD_CTRL);
        undone++;
    }
    TEST(undone == SCI_UNDO_CAP && a.sci.length == 3); /* oldest 3 evicted */
    TEST(scientific_redo_count(&a) == SCI_UNDO_CAP);
    type(&w, "9"); /* branching clears redo */
    TEST(scientific_redo_count(&a) == 0);

    /* 8. Page switch: unchanged transfer preserves redo; changed transfer invalidates redo; rejected switch preserves stacks. */
    scientific_free_undo(&a);
    key(&w, 27, 0);
    type(&w, "42");
    key(&w, 13, 0);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE)); /* recalled "ans" = 42 */
    type(&w, "7");
    key(&w, 'Z', IM_MOD_CTRL); /* undo "7", back to recalled "ans" = 42 with redo="7" */
    TEST(a.sci.finished && txt_eq(a.shown, "42") && scientific_redo_count(&a) == 1);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE)); /* unchanged value 42 -> "ans" == "ans" */
    TEST(scientific_redo_count(&a) == 1);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    type(&w, "99");
    size_t uc_sw = scientific_undo_count(&a);
    if (im_window_open(&w, false)) {
        a.set_minimum = refuse_size;
        TEST(!calculator_switch(&w, SCIENTIFIC_PAGE));
        a.set_minimum = take_size;
        TEST(scientific_undo_count(&a) == uc_sw && scientific_redo_count(&a) == 1);
        TEST(im_window_close(&w));
    }
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE)); /* changed value 99 */
    TEST(scientific_redo_count(&a) == 0 && txt_eq(a.shown, "99"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.finished && txt_eq(a.shown, "42"));

    /* 9. OOM failure injection: formatting OOM never blanks a.shown, and capture OOM across both
     *    ans (allocs 1-2) and prev_ans (allocs 3-4) preserves exact state and stack contents on undo/redo/edit. */
    {
        int capture_refused = 0, restore_ok = 0;
        for (int fail = 1; fail <= 12; fail++) {
            key(&w, 27, 0);
            type(&w, "2+3");
            key(&w, 13, 0);
            type(&w, "1");
            TEST(txt_eq(a.sci.text, "1"));
            calc_fail_allocation(fail, true);
            key(&w, 'Z', IM_MOD_CTRL);
            calc_fail_allocation(0, false);
            if (!a.sci.finished) {
                TEST(txt_eq(a.sci.text, "1") && a.notice && txt_eq(a.notice, calc_error_text(CALC_MEMORY)));
                capture_refused++;
            } else {
                TEST(txt_eq(a.shown, "5") && !a.notice);
                restore_ok++;
            }
        }
        TEST(capture_refused > 0 && restore_ok > 0);
    }
    key(&w, 27, 0);
    type(&w, "2+3");
    key(&w, 13, 0);
    type(&w, "+4");
    key(&w, 13, 0); /* sets has_prev_ans = true */
    type(&w, "+");
    key(&w, 'Z', IM_MOD_CTRL); /* restore finished state with has_prev_ans = true and populate redo */
    TEST(scientific_undo_count(&a) > 0 && scientific_redo_count(&a) > 0 && a.sci.has_prev_ans);
    {
        size_t uc_oom = scientific_undo_count(&a), rc_oom = scientific_redo_count(&a);
        SciUndo want_undo = *scientific_undo_top(&a);
        SciUndo want_redo = *scientific_redo_top(&a);
        want_undo.ans = num_copy(&scientific_undo_top(&a)->ans);
        want_undo.prev_ans = want_undo.has_prev_ans ? num_copy(&scientific_undo_top(&a)->prev_ans) : (Num){0};
        want_redo.ans = num_copy(&scientific_redo_top(&a)->ans);
        want_redo.prev_ans = want_redo.has_prev_ans ? num_copy(&scientific_redo_top(&a)->prev_ans) : (Num){0};
        TEST(num_err(&want_undo.ans) == CALC_OK && num_err(&want_undo.prev_ans) == CALC_OK &&
             num_err(&want_redo.ans) == CALC_OK && num_err(&want_redo.prev_ans) == CALC_OK);
        char cur_text[SCI_MAX_EXPRESSION + 1], cur_display[NUM_TEXT_MAX], cur_shown[sizeof a.shown];
        txt_set(cur_text, sizeof cur_text, a.sci.text);
        txt_set(cur_display, sizeof cur_display, a.sci.display);
        txt_set(cur_shown, sizeof cur_shown, a.shown);
        size_t cur_length = a.sci.length, cur_caret = a.sci.caret, cur_error_pos = a.sci.error_pos;
        Angle cur_angle = a.sci.angle, cur_prev_angle = a.sci.prev_angle;
        int cur_error = a.sci.error;
        bool cur_finished = a.sci.finished, cur_has_prev = a.sci.has_prev_ans, cur_has_err_pos = a.sci.has_error_pos;
        SciDiagDetail cur_diag = a.sci.error_diag;
        Num cur_ans = num_copy(&a.sci.ans);
        Num cur_prev_ans = num_copy(&a.sci.prev_ans);
        TEST(num_err(&cur_ans) == CALC_OK && num_err(&cur_prev_ans) == CALC_OK);
        for (int fail = 1; fail <= 4; fail++) {
            for (int op = 0; op < 3; op++) {
                calc_fail_allocation(fail, true);
                if (op == 0) key(&w, 'Z', IM_MOD_CTRL);
                else if (op == 1) key(&w, 'Y', IM_MOD_CTRL);
                else type(&w, "1");
                calc_fail_allocation(0, false);
                TEST(scientific_undo_count(&a) == uc_oom && scientific_redo_count(&a) == rc_oom &&
                     sci_undo_eq(scientific_undo_top(&a), &want_undo) &&
                     sci_undo_eq(scientific_redo_top(&a), &want_redo) &&
                     txt_eq(a.sci.text, cur_text) && txt_eq(a.sci.display, cur_display) &&
                     txt_eq(a.shown, cur_shown) && a.sci.length == cur_length &&
                     a.sci.caret == cur_caret && a.sci.angle == cur_angle &&
                     a.sci.prev_angle == cur_prev_angle && a.sci.error == cur_error &&
                     a.sci.error_pos == cur_error_pos && a.sci.has_error_pos == cur_has_err_pos &&
                     sci_diag_eq_std(&a.sci.error_diag, &cur_diag) &&
                     a.sci.finished == cur_finished && a.sci.has_prev_ans == cur_has_prev &&
                     num_eq_exact(&a.sci.ans, &cur_ans) && num_eq_exact(&a.sci.prev_ans, &cur_prev_ans) &&
                     a.notice && txt_eq(a.notice, calc_error_text(CALC_MEMORY)));
            }
        }
        /* Verify continued recovery and ans calculation after the OOM loop. */
        key(&w, 'Y', IM_MOD_CTRL);
        key(&w, 'Z', IM_MOD_CTRL);
        type(&w, "+1");
        key(&w, 13, 0);
        TEST(a.sci.finished && txt_eq(a.shown, "10"));
        num_free(&cur_ans);
        num_free(&cur_prev_ans);
        num_free(&want_undo.ans);
        num_free(&want_undo.prev_ans);
        num_free(&want_redo.ans);
        num_free(&want_redo.prev_ans);
    }

    /* 10. Shortcut focus and failure matrix: pane-focused Ctrl+Z/Ctrl+Y/Ctrl+Shift+Z, empty-stack fallback,
     *     failed restore (no pane fallback), empty redo, held/repeat guards, and text suppression. */
    key(&w, 27, 0);
    type(&w, "6+7");
    key(&w, 13, 0);
    if (!a.pane.open) key(&w, 'H', IM_MOD_ALT);
    a.pane.tab = PANE_TAB_HISTORY;
    TEST(paint_at(&w, 100));
    TEST(history_count(&a.history) > 0);
    size_t h_before_rm = history_count(&a.history);
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    a.pane.focus_index = 0;
    key(&w, 46, 0); /* Delete removes top history entry; enables pane undo */
    TEST(history_count(&a.history) == h_before_rm - 1);
    /* Populate Scientific undo & redo while pane is open. */
    a.pane.has_focus = false;
    type(&w, "1234");
    key(&w, 'Z', IM_MOD_CTRL);
    key(&w, 'Z', IM_MOD_CTRL); /* text="12", undo has 2+, redo has 2 ("123","1234") */
    TEST(txt_eq(a.sci.text, "12") && scientific_undo_count(&a) >= 2 && scientific_redo_count(&a) == 2);
    /* Unfocused Scientific: held/repeated key-down fires only once and accompanying IM_TEXT_INPUT is eaten. */
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = 0x1a, .mods = IM_MOD_CTRL});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Z'});
    TEST(txt_eq(a.sci.text, "1"));
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Y', .mods = IM_MOD_CTRL});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = 0x19, .mods = IM_MOD_CTRL});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Y', .mods = IM_MOD_CTRL, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Y'});
    TEST(txt_eq(a.sci.text, "12"));
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL | IM_MOD_SHIFT});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = 0x1a, .mods = IM_MOD_CTRL | IM_MOD_SHIFT});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL | IM_MOD_SHIFT, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Z'});
    TEST(txt_eq(a.sci.text, "123"));
    /* Pane focused: unified single history stays owned by SciUndoStack (repeats and text still suppressed). */
    a.pane.has_focus = true;
    size_t rc_pf = scientific_redo_count(&a);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Y', .mods = IM_MOD_CTRL});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Y', .mods = IM_MOD_CTRL, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Y'});
    TEST(txt_eq(a.sci.text, "1234") && scientific_redo_count(&a) == rc_pf - 1);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Z'});
    TEST(txt_eq(a.sci.text, "123") && scientific_redo_count(&a) == rc_pf);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL | IM_MOD_SHIFT});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL | IM_MOD_SHIFT, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '9'});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Z'});
    TEST(txt_eq(a.sci.text, "1234") && scientific_redo_count(&a) == rc_pf - 1);
    /* Failed OOM restore does NOT fall back to pane! */
    a.pane.has_focus = false;
    calc_fail_allocation(1, true);
    key(&w, 'Z', IM_MOD_CTRL);
    calc_fail_allocation(0, false);
    TEST(history_count(&a.history) == h_before_rm - 1 && a.notice && txt_eq(a.notice, calc_error_text(CALC_MEMORY)));
    /* Empty Scientific stack does NOT fall back to pane undo (single unified history). */
    scientific_free_undo(&a);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(history_count(&a.history) == h_before_rm - 1 && !scientific_undo_enabled(&a));
    /* Empty redo is a clean no-op with text suppression. */
    a.skip_text = false;
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Y', .mods = IM_MOD_CTRL});
    TEST(a.skip_text && !scientific_can_redo(&a));
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 'Y'});
    if (a.pane.open) key(&w, 'H', IM_MOD_ALT);

    /* 11. Long expression one-chord compound recovery (insertion, function deletion, paste, MR recall)
     *     and immediate visible caret recovery with continued typing. */
    if (a.pane.open) key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open);
    a.width = pages[SCIENTIFIC_PAGE].width;
    a.height = pages[SCIENTIFIC_PAGE].height;
    a.dpi = 96;
    key(&w, 27, 0);
    type(&w, "42");
    click(&w, 4); /* MS */
    key(&w, 27, 0);
    for (int i = 0; i < 115; i++) type(&w, "1");
    type(&w, "+");
    TEST(a.sci.length == 116 && a.overflow > 0 && a.scroll == 0);
    /* Compound insertion: sin( via keypad (4 bytes, 1 chord undo/redo). */
    click(&w, 5);
    TEST(a.sci.length == 120 && a.sci.caret == 120 && a.overflow > 0 && a.scroll == 0);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.length == 116 && a.sci.caret == 116 && a.overflow > 0 && a.scroll == 0);
    key(&w, 36, 0);
    TEST(a.sci.caret == 0 && a.scroll > 0);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.length == 120 && a.sci.caret == 120 && a.overflow > 0 && a.scroll == 0);
    /* Function deletion: Backspace removes entire sin( via sci_erase_at (1 chord undo/redo). */
    key(&w, 8, 0);
    TEST(a.sci.length == 116 && a.sci.caret == 116 && a.overflow > 0 && a.scroll == 0);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.length == 120 && a.sci.caret == 120 && a.overflow > 0 && a.scroll == 0);
    key(&w, 36, 0);
    TEST(a.sci.caret == 0 && a.scroll > 0);
    key(&w, 'Z', IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.sci.length == 116 && a.sci.caret == 116 && a.overflow > 0 && a.scroll == 0);
    /* Paste inside overflowing expression (1 chord undo/redo; wraps as "(cos(60)+2)"). */
    txt_set(clipboard, sizeof clipboard, "cos(60)+2");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.sci.length == 127 && a.sci.caret == 127 && a.overflow > 0 && a.scroll == 0);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.length == 116 && a.sci.caret == 116 && a.overflow > 0 && a.scroll == 0);
    key(&w, 36, 0);
    TEST(a.sci.caret == 0 && a.scroll > 0);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.length == 127 && a.sci.caret == 127 && a.overflow > 0 && a.scroll == 0);
    /* Memory recall (MR) inside overflowing expression (1 chord undo/redo) + immediate continued typing. */
    type(&w, "+");
    click(&w, 1); /* MR inserts "(42)" */
    TEST(a.sci.length == 132 && a.sci.caret == 132 && a.overflow > 0 && a.scroll == 0);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.length == 128 && a.sci.caret == 128 && a.overflow > 0 && a.scroll == 0);
    key(&w, 36, 0);
    TEST(a.sci.caret == 0 && a.scroll > 0);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.length == 132 && a.sci.caret == 132 && a.overflow > 0 && a.scroll == 0);
    /* Undo after Home restores the caret=0 snapshot captured by the preceding Ctrl+Y; redo mirrors it. */
    key(&w, 36, 0);
    TEST(a.sci.caret == 0 && a.scroll > 0);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.length == 128 && a.sci.caret == 0 && a.overflow > 0 && a.scroll > 0);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.length == 132 && a.sci.caret == 0 && a.overflow > 0 && a.scroll > 0);
    key(&w, 35, 0); /* End: continue typing at end */
    TEST(a.sci.caret == 132 && a.scroll == 0);
    type(&w, "+1");
    TEST(a.sci.length == 134 && a.sci.caret == 134 && a.overflow > 0 && a.scroll == 0);
    /* Scrolled-away undo from caret=0 jumps back to end caret=133 with scroll=0 immediately visible. */
    key(&w, 36, 0);
    TEST(a.sci.caret == 0 && a.scroll > 0);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.length == 133 && a.sci.caret == 133 && a.overflow > 0 && a.scroll == 0);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.length == 134 && a.sci.caret == 0 && a.overflow > 0 && a.scroll > 0);
    key(&w, 35, 0);
    TEST(a.sci.caret == 134 && a.scroll == 0);

    calculator_free(&a);
    TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
}

static void scientific_tests(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.clipboard_set_utf8 = write_text;
    a.host.clipboard_get_utf8 = read_text;
    a.clipboard_error = test_clipboard_error;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    test_clip_err = IM_CLIPBOARD_ERR_BUSY;
    reads = writes = 0;
    busy = false;
    busy_attempts = 0;

    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    TEST(a.page == SCIENTIFIC_PAGE && a.row.min_width >= 474 && calculator_last_key(&a) == 46);
    TEST(paint_at(&w, 100));

    /* Keypad sin(30)+√(16)×2^3 = 32.5 in DEG, exact match with approved state. */
    click(&w, 5); /* sin( */
    type(&w, "30)+");
    click(&w, 15); /* √( */
    type(&w, "16)");
    click(&w, 22); /* × */
    type(&w, "2^3");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "32.5") && txt_eq(a.expression, "sin(30)+√(16)×2^3 ="));
    TEST(history_count(&a.history) == 1 && history_get(&a.history, 0)->mode == HISTORY_SCIENTIFIC);

    /* DEG vs RAD toggle, indicator text, and inverse trig answers. */
    click(&w, PAGE_ACTION);
    TEST(a.sci.angle == ANGLE_RAD);
    bool found_rad = false;
    for (int i = 0; i < a.row.count; i++)
        if (a.row.items[i].control == PAGE_ACTION && a.row.items[i].text && txt_eq(a.row.items[i].text, "RAD"))
            found_rad = true;
    TEST(found_rad);
    type(&w, "asin(1)*2");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "3.1415926535897932384626433832795"));
    click(&w, PAGE_ACTION);
    TEST(a.sci.angle == ANGLE_DEG);

    /* Keyboard typing for %, cbrt, root(x,n), mod (Ctrl+H and typed word), ans, and Ctrl+K = π. */
    key(&w, 27, 0);
    type(&w, "50%");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "0.5"));
    key(&w, 27, 0);
    type(&w, "cbrt(27)+root(32,5)+(5");
    key(&w, 'H', IM_MOD_CTRL);
    type(&w, "3)+(5 mod 3)");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "9"));
    type(&w, "+ans");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "18"));
    key(&w, 27, 0);
    key(&w, 'K', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "π"));

    /* Memory controls and keyboard shortcuts across empty, populated, and error states. */
    key(&w, 27, 0);
    TEST(!calculator_enabled(&a, 0) && !calculator_enabled(&a, 1));
    type(&w, "10");
    key(&w, 13, 0);
    key(&w, 'M', IM_MOD_CTRL); /* MS */
    TEST(calculator_enabled(&a, 0) && calculator_enabled(&a, 1) && std_has_memory(&a.calc));
    type(&w, "5");
    key(&w, 'P', IM_MOD_CTRL); /* M+ -> 15 */
    key(&w, 27, 0);
    type(&w, "2");
    key(&w, 'Q', IM_MOD_CTRL); /* M- -> 13 */
    key(&w, 27, 0);
    type(&w, "1+");
    key(&w, 'M', IM_MOD_CTRL); /* invalid expression MS refused with notification, memory preserved */
    TEST(a.notice != NULL && std_has_memory(&a.calc) && a.calc.memory->count == 1);
    key(&w, 27, 0);
    type(&w, "2+");
    key(&w, 'R', IM_MOD_CTRL); /* MR mid-operand */
    TEST(txt_eq(a.sci.text, "2+(13)"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "15"));
    key(&w, 'L', IM_MOD_CTRL); /* MC */
    TEST(!calculator_enabled(&a, 0) && !calculator_enabled(&a, 1));

    /* Plan review #9: result-row error presentation across all error classes with retained editable expression. */
    static const struct { const char *expr, *want_expr, *msg; int err; } err_cases[] = {
        {"1/0", "1÷0", "Cannot divide by zero", CALC_DIV_ZERO},
        {"sqrt(-1)", "sqrt(−1)", "sqrt requires value \xE2\x89\xA5 0", CALC_INVALID},
        {"1+2+3+4+5+sin(30+)+6+7+8", "1+2+3+4+5+sin(30+)+6+7+8", "Enter a number after +", CALC_SYNTAX},
        {"10^1234", "10^1234", "Overflow", CALC_OVERFLOW},
        {"sin(30+", "sin(30+", "Enter a number after +", CALC_UNFINISHED},
    };
    for (int ei = 0; ei < 5; ei++) {
        key(&w, 27, 0);
        type(&w, err_cases[ei].expr);
        key(&w, 13, 0);
        TEST(!a.sci.finished && a.sci.error == err_cases[ei].err && a.sci.has_error_pos);
        TEST(txt_eq(a.shown, err_cases[ei].msg) && txt_eq(a.expression, err_cases[ei].want_expr));
        TEST(paint_at(&w, 100));
    }
    /* Next-key recovery on the last error edits in place at error_pos. */
    key(&w, 37, 0); /* Left clears error, keeps editable expression */
    TEST(!a.sci.error && txt_eq(a.shown, "sin(30+"));
    key(&w, 27, 0);
    type(&w, "1+2+3+4+5+sin(30+)+6+7+8");
    key(&w, 13, 0);
    TEST(!a.sci.finished && a.sci.error == CALC_SYNTAX && a.sci.caret == 17);
    key(&w, 37, 0); /* clears error and moves caret left */
    TEST(!a.sci.error && txt_eq(a.shown, "1+2+3+4+5+sin(30+)+6+7+8"));

    /* Click on result when editing moves caret; Left/Right/Home/End and Delete (CE) work. */
    PadRect rb;
    TEST(calculator_bounds(&a, RESULT, &rb));
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .x = rb.x + 12, .y = rb.y + rb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .x = rb.x + 12, .y = rb.y + rb.h / 2});
    TEST(a.focus == RESULT && a.sci.caret < a.sci.length);
    key(&w, 36, 0); /* Home */
    TEST(a.sci.caret == 0);
    key(&w, 39, 0); /* Right */
    TEST(a.sci.caret == 1);
    key(&w, 35, 0); /* End */
    TEST(a.sci.caret == a.sci.length);
    size_t before_len = a.sci.length;
    key(&w, 0x2e, 0); /* Delete = CE */
    TEST(a.sci.length == before_len - 1 && a.sci.caret == a.sci.length);

    /* Clipboard copy, paste, grammar refusal (1/0+garbage), operand wrapping (2× + 3+4 -> 14), and %/mod parity. */
    key(&w, 27, 0);
    type(&w, "1+root(32,5)");
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "1+root(32,5)") && a.notice && txt_eq(a.notice, "Copied"));
    key(&w, 13, 0);
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "3"));
    key(&w, 27, 0);
    type(&w, "10+");
    txt_set(clipboard, sizeof clipboard, "cbrt(8)");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "10+cbrt(8)"));
    txt_set(clipboard, sizeof clipboard, "not an expression");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "10+cbrt(8)"));
    txt_set(clipboard, sizeof clipboard, "1/0+garbage");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "10+cbrt(8)"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "12"));
    /* Operand paste wraps 3+4 after 2× so result is 14, not 10. */
    key(&w, 27, 0);
    type(&w, "2");
    click(&w, 22); /* × */
    txt_set(clipboard, sizeof clipboard, "3+4");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "2×(3+4)"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "14"));
    /* Ctrl+Z one-step undo after paste and clear (Plan review #14). */
    key(&w, 27, 0);
    type(&w, "7+8");
    key(&w, 27, 0); /* clear */
    TEST(a.sci.length == 0);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "7+8"));
    txt_set(clipboard, sizeof clipboard, "9+1");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "7+8(9+1)"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "7+8"));

    /* Plan review #14: keyboard-only finished-expression resume preserves prev_ans and angle. */
    key(&w, 27, 0);
    type(&w, "5");
    key(&w, 13, 0);
    type(&w, "ans+2");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "7"));
    key(&w, 37, 0); /* Left reopens finished expression preserving prev_ans=5 */
    TEST(!a.sci.finished && txt_eq(a.sci.text, "ans+2") && a.sci.caret == 4);
    key(&w, 39, 0);
    key(&w, 8, 0);
    type(&w, "3");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "8"));

    /* Plan review #3: % and mod parity through copy/paste. */
    key(&w, 27, 0);
    type(&w, "50%");
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "50%"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "0.5"));
    key(&w, 27, 0);
    key(&w, 'V', IM_MOD_CTRL);
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "0.5"));
    key(&w, 27, 0);
    type(&w, "17 mod 5");
    key(&w, 'C', IM_MOD_CTRL);
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "2"));
    key(&w, 27, 0);
    key(&w, 'V', IM_MOD_CTRL);
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "2"));

    /* Plan review #4: capacity overflow shows visible Overflow notification and recovers after deletion. */
    key(&w, 27, 0);
    char full_expr[SCI_MAX_EXPRESSION + 1];
    memset(full_expr, '1', SCI_MAX_EXPRESSION);
    full_expr[SCI_MAX_EXPRESSION] = 0;
    sci_insert(&a.sci, full_expr);
    scientific_present(&a);
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '2'});
    TEST(a.sci.length == SCI_MAX_EXPRESSION && a.notice && txt_eq(a.notice, "Overflow"));
    key(&w, 8, 0);
    w.event(&w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = '2'});
    TEST(a.sci.length == SCI_MAX_EXPRESSION && a.sci.text[SCI_MAX_EXPRESSION - 1] == '2');

    /* Plan review #10: regional decimal-comma, Arabic-Indic digits, ';' arg separator, and caret round-trip. */
    im_number_format old_fmt = a.format;
    txt_set(a.format.decimal_sep, sizeof a.format.decimal_sep, ",");
    txt_set(a.format.grouping_sep, sizeof a.format.grouping_sep, " ");
    static const char *const ar_digits[10] = {"٠", "١", "٢", "٣", "٤", "٥", "٦", "٧", "٨", "٩"};
    for (int d = 0; d < 10; d++) txt_set(a.format.digits[d], sizeof a.format.digits[d], ar_digits[d]);
    key(&w, 27, 0);
    type(&w, "root(٣٢;٥)+١,٥");
    TEST(txt_eq(a.sci.text, "root(32,5)+1.5"));
    TEST(txt_eq(a.shown, "root(٣٢;٥)+١,٥"));
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "root(٣٢;٥)+١,٥"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "٣,٥"));
    key(&w, 27, 0);
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "root(32,5)+1.5"));
    a.format = old_fmt;

    /* Plan review #11: cancellation, repeat termination, stale release, page switch, DPI/scale/contrast. */
    key(&w, 27, 0);
    type(&w, "12+");
    PadRect k7;
    TEST(calculator_bounds(&a, 19, &k7)); /* digit 7 */
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 7, .x = k7.x + k7.w / 2, .y = k7.y + k7.h / 2});
    TEST(a.down == 19);
    w.event(&w, &(im_event){.kind = IM_POINTER_CANCEL, .pointer_id = 7});
    TEST(a.down == NO_CONTROL);
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 7, .x = k7.x + k7.w / 2, .y = k7.y + k7.h / 2});
    TEST(txt_eq(a.sci.text, "12+"));
    /* Focus loss cancels press and repeat. */
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 8, .x = k7.x + k7.w / 2, .y = k7.y + k7.h / 2});
    w.event(&w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
    TEST(a.down == NO_CONTROL);
    /* Page switch preserves unfinished expression and caret. */
    sci_set_caret(&a.sci, 1);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    TEST(txt_eq(a.sci.text, "12+") && a.sci.caret == 1);

    /* History pane on Scientific: recall expression, edit middle, re-evaluate, and tab traversal. */
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open);
    a.focus = calculator_last_key(&a);
    TEST(a.focus == 46);
    key(&w, 9, 0); /* Tab enters pane */
    TEST(a.pane.has_focus);
    key(&w, 9, IM_MOD_SHIFT); /* Shift+Tab returns to Scientific's last key 46 */
    TEST(!a.pane.has_focus && a.focus == 46);
    /* Switch back to Standard and prove Tab/Shift+Tab uses Standard's last key 28, not 46! */
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(calculator_last_key(&a) == 28);
    a.focus = 28;
    key(&w, 9, 0);
    TEST(a.pane.has_focus);
    key(&w, 9, IM_MOD_SHIFT);
    TEST(!a.pane.has_focus && a.focus == 28);

    /* Scientific scale, DPI relayout hit-test, and contrast smoke. */
    if (a.pane.open) key(&w, 'H', IM_MOD_ALT);
    TEST(!a.pane.open);
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    im_appearance_defaults(&system_style);
    a.host.now_ms = test_time;
    a.host.appearance = appearance;
    clock_ms = 0;

    /* Round 1 #1: pasting 101 nested √ signs is refused atomically. */
    key(&w, 27, 0);
    type(&w, "2+");
    size_t dr = 0;
    for (int i = 0; i < 101; i++) {
        memcpy(clipboard + dr, "\xE2\x88\x9A", 3);
        dr += 3;
    }
    clipboard[dr++] = '1';
    clipboard[dr] = 0;
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "2+") && a.notice && txt_eq(a.notice, "Invalid input"));

    /* Completion gap 1: Scientific clipboard paste rejects control chars (including tab, LF, DEL). */
    key(&w, 27, 0);
    type(&w, "9+9");
    key(&w, 27, 0); /* seed valid undo = "9+9" */
    TEST(scientific_undo_top(&a) && txt_eq(scientific_undo_top(&a)->text, "9+9"));
    type(&w, "2+");
    {
        size_t uc = scientific_undo_count(&a), rc = scientific_redo_count(&a);
        char top_txt[SCI_MAX_EXPRESSION + 1];
        TEST(scientific_undo_top(&a) != NULL);
        txt_set(top_txt, sizeof top_txt, scientific_undo_top(&a)->text);
        static const char *const bad_ctrl[] = {"1\t+\t2", "1\n+2", "1\x7f+2"};
        for (int bi = 0; bi < 3; bi++) {
            txt_set(clipboard, sizeof clipboard, bad_ctrl[bi]);
            key(&w, 'V', IM_MOD_CTRL);
            TEST(txt_eq(a.sci.text, "2+") && a.sci.caret == 2 && a.notice && txt_eq(a.notice, "Invalid input") &&
                 scientific_undo_count(&a) == uc && scientific_redo_count(&a) == rc &&
                 scientific_undo_top(&a) && txt_eq(scientific_undo_top(&a)->text, top_txt));
        }
        /* Undo through intervening edits ("2", "+") and Clear to recover "9+9". */
        for (int ui = 0; ui < 3; ui++) key(&w, 'Z', IM_MOD_CTRL);
        TEST(txt_eq(a.sci.text, "9+9"));
    }

    /* Round 1 #2: pasting +3+4 after finished 5 replaces instead of continuing ans. */
    key(&w, 27, 0);
    type(&w, "5");
    key(&w, 13, 0);
    txt_set(clipboard, sizeof clipboard, "+3+4");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "+3+4"));
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "7"));

    /* Round 1 #3: tracked EXPR_ROW rejects cancelled mouse drag, accepts touch, rejects cancelled pen. */
    key(&w, 27, 0);
    type(&w, "2+3");
    key(&w, 13, 0);
    TEST(a.sci.finished);
    PadRect er, k7b;
    TEST(calculator_bounds(&a, EXPR_ROW, &er) && calculator_bounds(&a, 19, &k7b));
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 0, .x = k7b.x + k7b.w / 2, .y = k7b.y + k7b.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .pointer_id = 0,
                            .x = er.x + er.w - 40, .y = er.y + er.h / 2});
    TEST(a.down == NO_CONTROL);
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 0, .x = er.x + er.w - 40, .y = er.y + er.h / 2});
    TEST(a.sci.finished);
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 42,
                            .x = er.x + er.w - 40, .y = er.y + er.h / 2});
    TEST(a.down == EXPR_ROW && a.pointer == 42);
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 42,
                            .x = er.x + er.w - 40, .y = er.y + er.h / 2});
    TEST(!a.sci.finished && txt_eq(a.sci.text, "2+3"));
    key(&w, 13, 0);
    TEST(a.sci.finished && calculator_bounds(&a, EXPR_ROW, &er));
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 43,
                            .x = er.x + er.w - 40, .y = er.y + er.h / 2});
    TEST(a.down == EXPR_ROW);
    w.event(&w, &(im_event){.kind = IM_TOUCH_CANCEL, .pointer_id = 43});
    TEST(a.down == NO_CONTROL);
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 43,
                            .x = er.x + er.w - 40, .y = er.y + er.h / 2});
    TEST(a.sci.finished);

    /* Round 1 #4: keyboard 2e-3 produces Unicode − and evaluates to 0.002. */
    key(&w, 27, 0);
    type(&w, "2e-3");
    TEST(txt_eq(a.sci.text, "2e−3"));
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "0.002"));

    /* Round 1 #5: keypad √x 9 ) % = gives 0.03, and √(9)! gives 6. */
    key(&w, 27, 0);
    click(&w, 15); /* √( */
    click(&w, 21); /* 9 */
    click(&w, 42); /* ) */
    click(&w, 7);  /* % */
    click(&w, 40); /* = */
    TEST(a.sci.finished && txt_eq(a.shown, "0.03"));
    key(&w, 27, 0);
    click(&w, 15); /* √( */
    type(&w, "9)!");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "6"));

    /* Round 1 #8: pasting 1/0 reaches sci_paste_expression and evaluates to div-by-zero. */
    key(&w, 27, 0);
    txt_set(clipboard, sizeof clipboard, "1/0");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "1/0"));
    key(&w, 13, 0);
    TEST(!a.sci.finished && a.sci.error == CALC_DIV_ZERO && txt_eq(a.shown, "Cannot divide by zero"));

    /* Round 1 #9: direct MR and Ctrl+R save Scientific undo. */
    key(&w, 27, 0);
    type(&w, "5");
    click(&w, 4); /* MS */
    key(&w, 27, 0);
    type(&w, "2+");
    click(&w, 1); /* MR */
    TEST(txt_eq(a.sci.text, "2+(5)"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "2+"));
    key(&w, 'R', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "2+(5)"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "2+"));

    /* Round 1 #10: allocation failure while saving undo aborts mutation and preserves prior undo. */
    key(&w, 27, 0);
    type(&w, "9+9");
    key(&w, 27, 0); /* saves valid undo="9+9" */
    TEST(scientific_undo_top(&a) && txt_eq(scientific_undo_top(&a)->text, "9+9"));
    type(&w, "4+4");
    {
        size_t uc = scientific_undo_count(&a), rc = scientific_redo_count(&a);
        char top_txt[SCI_MAX_EXPRESSION + 1];
        TEST(scientific_undo_top(&a) != NULL);
        txt_set(top_txt, sizeof top_txt, scientific_undo_top(&a)->text);
        calc_fail_allocation(1, true);
        scientific_press(&w, 9); /* C */
        calc_fail_allocation(0, false);
        TEST(txt_eq(a.sci.text, "4+4") && scientific_undo_count(&a) == uc && scientific_redo_count(&a) == rc &&
             scientific_undo_top(&a) && txt_eq(scientific_undo_top(&a)->text, top_txt) &&
             a.notice && txt_eq(a.notice, "Out of memory"));
        calc_fail_allocation(1, true);
        scientific_press(&w, 1); /* MR */
        calc_fail_allocation(0, false);
        TEST(txt_eq(a.sci.text, "4+4") && scientific_undo_count(&a) == uc && scientific_redo_count(&a) == rc &&
             scientific_undo_top(&a) && txt_eq(scientific_undo_top(&a)->text, top_txt) &&
             a.notice && txt_eq(a.notice, "Out of memory"));
        txt_set(clipboard, sizeof clipboard, "1+2");
        calc_fail_allocation(2, true); /* alloc 1 is clipboard buffer; alloc 2 is ans copy */
        calculator_clipboard(&w, true);
        calc_fail_allocation(0, false);
        TEST(txt_eq(a.sci.text, "4+4") && scientific_undo_count(&a) == uc && scientific_redo_count(&a) == rc &&
             scientific_undo_top(&a) && txt_eq(scientific_undo_top(&a)->text, top_txt) &&
             a.notice && txt_eq(a.notice, "Out of memory"));
        if (!a.pane.open) key(&w, 'H', IM_MOD_ALT);
        a.pane.tab = PANE_TAB_MEMORY;
        TEST(paint_at(&w, 100));
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ENTRY;
        a.pane.focus_index = 0;
        calc_fail_allocation(1, true);
        key(&w, 13, 0); /* Enter recalls memory item 0 via side_pane recall_entry */
        calc_fail_allocation(0, false);
        TEST(txt_eq(a.sci.text, "4+4") && scientific_undo_count(&a) == uc && scientific_redo_count(&a) == rc &&
             scientific_undo_top(&a) && txt_eq(scientific_undo_top(&a)->text, top_txt) &&
             a.notice && txt_eq(a.notice, "Out of memory"));
        if (a.pane.open) key(&w, 'H', IM_MOD_ALT);
        /* Undo through intervening edits ("4", "+", "4") and Clear to recover "9+9". */
        for (int ui = 0; ui < 4; ui++) key(&w, 'Z', IM_MOD_CTRL);
        TEST(txt_eq(a.sci.text, "9+9"));
    }

    /* Round 1 #12 & #16: regional History expression formatting and exact regional click-to-caret byte offsets. */
    im_number_format saved_fmt = a.format;
    txt_set(a.format.decimal_sep, sizeof a.format.decimal_sep, ",");
    txt_set(a.format.grouping_sep, sizeof a.format.grouping_sep, " ");
    static const char *const ar_d[10] = {"٠", "١", "٢", "٣", "٤", "٥", "٦", "٧", "٨", "٩"};
    for (int d = 0; d < 10; d++) txt_set(a.format.digits[d], sizeof a.format.digits[d], ar_d[d]);
    key(&w, 27, 0);
    type(&w, "root(٣٢;٥)+١,٥");
    key(&w, 13, 0);
    if (!a.pane.open) key(&w, 'H', IM_MOD_ALT);
    a.pane.tab = PANE_TAB_HISTORY;
    TEST(paint_at(&w, 100));
    bool found_hist_sci = false;
    for (int i = 0; i < a.pane.layout_count; i++) {
        if (a.pane.layout_items[i].text && txt_eq(a.pane.layout_items[i].text, "root(٣٢;٥)+١,٥ ="))
            found_hist_sci = true;
    }
    TEST(found_hist_sci);
    if (a.pane.open) key(&w, 'H', IM_MOD_ALT);
    /* Regional click-to-caret on unfinished root(٣٢;٥)+١,٥. */
    key(&w, 27, 0);
    type(&w, "root(٣٢;٥)+١,٥");
    TEST(paint_at(&w, 100) && calculator_bounds(&a, RESULT, &rb));
    int inset_r = 7;
    int space_r = rb.w - 2 * inset_r;
    im_text_style rstyle = calculator_style(&a, 600, true);
    rstyle.font_size = 43 * IM_ONE;
    char rdisp[256];
    size_t rmap[SCI_MAX_EXPRESSION + 1];
    scientific_format_expr(&a.format, a.sci.text, a.sci.length, rdisp, sizeof rdisp, rmap);
    im_text_layout rfull;
    int fsz = 43;
    for (; fsz >= 15; fsz--) {
        rstyle.font_size = fsz * IM_ONE;
        if (!im_text_layout_build(&rfull, im_host_allocator(&a.host), rdisp, txt_len(rdisp), &rstyle)) break;
        if (rfull.width <= space_r * IM_ONE || fsz == 15) break;
        im_text_layout_destroy(&rfull);
    }
    im_fixed rbase = (rb.x + inset_r) * IM_ONE + (space_r * IM_ONE - rfull.width) - rstyle.letter_spacing;
    im_text_layout_destroy(&rfull);
    /* Click strictly left edge, after ',', after ';', and right edge. */
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .x = rb.x + 2, .y = rb.y + rb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .x = rb.x + 2, .y = rb.y + rb.h / 2});
    TEST(a.sci.caret == 0);
    const size_t reg_targets[] = {7, 8, 12, a.sci.length}; /* before ',', after ',', after '+', end */
    for (size_t ti = 0; ti < sizeof reg_targets / sizeof reg_targets[0]; ti++) {
        size_t want_eng = reg_targets[ti];
        im_text_layout pl;
        size_t dpos = rmap[want_eng];
        if (im_text_layout_build(&pl, im_host_allocator(&a.host), rdisp, dpos, &rstyle)) {
            int click_x = (int)((rbase + pl.width + IM_ONE / 2) / IM_ONE);
            im_text_layout_destroy(&pl);
            w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                    .x = click_x, .y = rb.y + rb.h / 2});
            w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                    .x = click_x, .y = rb.y + rb.h / 2});
            TEST(a.sci.caret == want_eng);
        }
    }
    a.format = saved_fmt;

    /* Round 1 #14: real timer-driven digit and Backspace repeat with Escape, page switch, focus loss,
     * pen/touch RESULT cancel, live 200% text scale, and 4 High Contrast themes. */
    key(&w, 27, 0);
    type(&w, "123");
    TEST(calculator_bounds(&a, 19, &k7b)); /* digit 7 */
    clock_ms = 1000;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 11, .x = k7b.x + k7b.w / 2, .y = k7b.y + k7b.h / 2});
    clock_ms += 450;
    w.tick(&w);
    clock_ms += 75;
    w.tick(&w);
    TEST(txt_eq(a.sci.text, "12377") && a.repeated);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 27}); /* Escape cancels active repeat */
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 27});
    TEST(a.down == NO_CONTROL);
    clock_ms += 200;
    w.tick(&w);
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 11, .x = k7b.x + k7b.w / 2, .y = k7b.y + k7b.h / 2});
    TEST(txt_eq(a.sci.text, "12377"));

    PadRect kbs;
    TEST(calculator_bounds(&a, 10, &kbs)); /* Backspace */
    clock_ms = 2000;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 12, .x = kbs.x + kbs.w / 2, .y = kbs.y + kbs.h / 2});
    clock_ms += 450;
    w.tick(&w);
    clock_ms += 75;
    w.tick(&w);
    TEST(txt_eq(a.sci.text, "123"));
    key(&w, '1', IM_MOD_ALT); /* page switch cancels repeat */
    TEST(a.page == STANDARD_PAGE && a.down == NO_CONTROL);
    clock_ms += 200;
    w.tick(&w);
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE) && txt_eq(a.sci.text, "123"));

    clock_ms = 3000;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 13, .x = kbs.x + kbs.w / 2, .y = kbs.y + kbs.h / 2});
    clock_ms += 450;
    w.tick(&w);
    TEST(txt_eq(a.sci.text, "12"));
    w.event(&w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
    TEST(a.down == NO_CONTROL);
    clock_ms += 200;
    w.tick(&w);
    TEST(txt_eq(a.sci.text, "12"));

    /* Touch & pen cancellation on RESULT. */
    TEST(calculator_bounds(&a, RESULT, &rb));
    sci_set_caret(&a.sci, 1);
    a.focus = NO_CONTROL;
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 20, .x = rb.x + 12, .y = rb.y + rb.h / 2});
    w.event(&w, &(im_event){.kind = IM_TOUCH_CANCEL, .pointer_id = 20});
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 20, .x = rb.x + 12, .y = rb.y + rb.h / 2});
    TEST(a.sci.caret == 1 && a.focus == NO_CONTROL);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_kind = IM_POINTER_KIND_PEN,
                            .pointer_id = 21, .x = rb.x + 12, .y = rb.y + rb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_CANCEL, .pointer_id = 21});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_kind = IM_POINTER_KIND_PEN,
                            .pointer_id = 21, .x = rb.x + 12, .y = rb.y + rb.h / 2});
    TEST(a.sci.caret == 1 && a.focus == NO_CONTROL);

    /* Round 1 #18: finished expression-row click and overflowing error expression-row click. */
    key(&w, 27, 0);
    type(&w, "123456+789012");
    key(&w, 13, 0);
    TEST(a.sci.finished && calculator_bounds(&a, EXPR_ROW, &er));
    int fin_x = er.x + er.w - 110;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 30, .x = fin_x, .y = er.y + er.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 30, .x = fin_x, .y = er.y + er.h / 2});
    TEST(!a.sci.finished && a.sci.caret <= 6);
    key(&w, 27, 0);
    type(&w, "111111+222222+333333+444444+555555+sin(30+)+666666");
    key(&w, 13, 0);
    TEST(!a.sci.finished && a.sci.error == CALC_SYNTAX && calculator_bounds(&a, EXPR_ROW, &er));
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 31, .x = er.x + 12, .y = er.y + er.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 31, .x = er.x + 12, .y = er.y + er.h / 2});
    TEST(!a.sci.error && a.sci.caret > 0 && a.sci.caret < a.sci.length);

    /* Round 1 #19: EOF error (1+ -> =) paints visible accent caret strictly inside clip box in light & dark. */
    key(&w, 27, 0);
    type(&w, "1+");
    key(&w, 13, 0);
    TEST(!a.sci.finished && a.sci.error == CALC_UNFINISHED && a.sci.error_pos == 2);
    for (int dark = 0; dark < 2; dark++) {
        im_appearance_defaults(&system_style);
        system_style.palette.theme = dark ? IM_DARK : IM_LIGHT;
        im_palette pal = system_style.palette;
        Colors cols = calculator_colours(&pal, FOLLOW_SYSTEM);
        const PageSpec *spec = &pages[SCIENTIFIC_PAGE];
        im_canvas cv = {.width = spec->width, .height = spec->height, .scale = 1.0f,
                        .pixels = im_alloc((size_t)spec->width * spec->height * sizeof(uint32_t))};
        TEST(cv.pixels != NULL);
        if (cv.pixels) {
            a.dpi = 96;
            a.width = spec->width;
            a.height = spec->height;
            a.failed = false;
            w.paint(&w, &cv);
            TEST(!a.failed && calculator_bounds(&a, RESULT, &rb));
            int top = standard_top(&a);
            int clip_l = 16, clip_r = spec->width - 16;
            int accent_px = 0;
            for (int y = top; y < rb.y + 14 && y < cv.height; y++) {
                for (int x = clip_l; x < clip_r && x < cv.width; x++) {
                    if ((cv.pixels[y * cv.width + x] & 0x00ffffffu) == (cols.accent & 0x00ffffffu)) accent_px++;
                }
            }
            TEST(accent_px >= 40);
            im_free(cv.pixels);
        }
    }

    /* Live 200% text scale, 4 High Contrast themes, and DPI relayout click-to-caret assertions. */
    im_appearance_defaults(&system_style);
    system_style.text_scale_percent = 200;
    key(&w, 27, 0);
    type(&w, "12345+67890");
    TEST(paint_at(&w, 100));
    system_style.text_scale_percent = 100;
    static const uint32_t hc_bg[4] = {0xff202020, 0xfffffaef, 0xff2d323e, 0xff000000};
    static const uint32_t hc_fg[4] = {0xffffffff, 0xff3d3d3d, 0xffb6f6f0, 0xffffffff};
    static const uint32_t hc_hi[4] = {0xff8ee3f0, 0xff903909, 0xffa1bfde, 0xff1aebff};
    for (int hi = 0; hi < 4; hi++) {
        im_appearance_defaults(&system_style);
        system_style.palette.theme = IM_CONTRAST;
        system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = hc_bg[hi];
        system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = hc_fg[hi];
        system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = hc_fg[hi];
        system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = hc_hi[hi];
        TEST(paint_at(&w, 100) && !a.failed);
    }
    im_appearance_defaults(&system_style);
    TEST(paint_at(&w, 150) && paint_at(&w, 200) && paint_at(&w, 300));
    TEST(calculator_bounds(&a, RESULT, &rb));
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 50, .x = rb.x + 12, .y = rb.y + rb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 50, .x = rb.x + 12, .y = rb.y + rb.h / 2});
    TEST(a.focus == RESULT && a.sci.caret == 0);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 51, .x = rb.x + rb.w - 4, .y = rb.y + rb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 51, .x = rb.x + rb.w - 4, .y = rb.y + rb.h / 2});
    TEST(a.focus == RESULT && a.sci.caret == a.sci.length);

    calculator_free(&a);
    TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
}

static void programmer_tests(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    a.host.now_ms = test_time;
    a.host.appearance = appearance;
    im_appearance_defaults(&system_style);
    a.schedule = schedule;
    a.host.clipboard_set_utf8 = write_text;
    a.host.clipboard_get_utf8 = read_text;
    a.clipboard_error = test_clipboard_error;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    a.host.number_format = read_region;
    clock_ms = 1000;
    requested = 0;
    reads = writes = 0;
    busy = false;
    busy_attempts = 0;
    test_clip_err = IM_CLIPBOARD_ERR_BUSY;
    im_number_format_default(&regional);
    a.width = 400;
    a.height = 589;
    TEST(calculator_switch(&w, PROGRAMMER_PAGE));

    /* 1. First-use defaults match design/calculator.html: HEX, QWORD, Signed, Keypad view. */
    TEST(a.prog.base == 16 && a.prog.bits == 64 && a.prog.is_signed && !a.prog_ui.bits_view);

    /* 2. All 12 directed base transitions clear entering and preserve acc/pending/carry. */
    static const int p_bases[4] = {16, 10, 8, 2};
    static const int p_ctls[4] = {PROG_BASE_HEX, PROG_BASE_DEC, PROG_BASE_OCT, PROG_BASE_BIN};
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            if (i == j) continue;
            key(&w, 27, 0);
            click(&w, p_ctls[i]);
            type(&w, "10+1");
            a.prog.carry = true;
            TEST(a.prog.entering);
            click(&w, p_ctls[j]);
            TEST(!a.prog.entering && a.prog.base == p_bases[j] && a.prog.pending == PROG_OP_ADD && a.prog.carry);
            type(&w, p_bases[j] == 16 ? "A" : "1");
            TEST(a.prog.value == (uint64_t)(p_bases[j] == 16 ? 10 : 1));
        }
    }

    /* 3. F5-F8 direct base switching and disabled digit appearance/refusal/focus recovery. */
    key(&w, 116, 0); TEST(a.prog.base == 16);
    a.focus = 6; /* A */
    TEST(calculator_enabled(&a, 6));
    key(&w, 119, 0); TEST(a.prog.base == 2 && !calculator_enabled(&a, 6) && a.focus == PROG_BASE_BIN);
    key(&w, 118, 0); TEST(a.prog.base == 8 && !calculator_enabled(&a, 15));
    key(&w, 117, 0); TEST(a.prog.base == 10 && calculator_enabled(&a, 15) && !calculator_enabled(&a, 6));
    key(&w, 116, 0); TEST(a.prog.base == 16);

    /* 4. 64 ones fit in BIN without clipping or resizing window. */
    key(&w, 27, 0);
    type(&w, "FFFFFFFFFFFFFFFF");
    TEST(a.prog.value == ~(uint64_t)0);
    {
        im_canvas frame = {.width = 400, .height = 589, .scale = 1};
        frame.pixels = im_alloc(400 * 589 * sizeof *frame.pixels);
        TEST(frame.pixels != NULL);
        if (frame.pixels) {
            w.paint(&w, &frame);
            TEST(!a.failed && a.width == 400 && a.height == 589);
            im_free(frame.pixels);
        }
    }

    /* 5. Typed digit overflow shows visible notice without losing accepted digits; direct signed min. */
    key(&w, 117, 0); /* DEC */
    key(&w, 113, 0); key(&w, 113, 0); key(&w, 113, 0); /* F2x3 -> BYTE */
    TEST(a.prog.bits == 8);
    key(&w, 27, 0);
    type(&w, "128");
    TEST(a.prog.value == 12 && a.notice && txt_eq(a.notice, "Overflow"));
    key(&w, 0x78, 0); /* F9 negate during entry */
    TEST(a.prog.entering && a.prog.value == 244);
    type(&w, "8");
    TEST(a.prog.value == 128 && txt_eq(a.shown, "−128"));
    key(&w, 8, 0);
    TEST(a.prog.value == 244 && txt_eq(a.shown, "−12"));

    /* 6. Word-size change and signedness immediately reconstruct prog_expr. */
    a.prog.is_signed = false;
    key(&w, 27, 0);
    type(&w, "255+");
    TEST(txt_eq(a.prog_ui.expr, "255 +"));
    click(&w, PROG_SIGNED);
    TEST(a.prog.is_signed && txt_eq(a.prog_ui.expr, "−1 +"));
    type(&w, "1=");
    TEST(a.prog.value == 0 && txt_eq(a.prog_ui.expr, "−1 + 1 ="));
    /* Undo narrowing snapshot works even with history disabled. */
    history_set_enabled(&a.history, false);
    key(&w, 113, 0); /* BYTE -> QWORD */
    key(&w, 116, 0); /* HEX */
    key(&w, 27, 0);
    type(&w, "1234567890ABCDEF+");
    key(&w, 113, 0); /* QWORD -> DWORD (destructive narrow) */
    TEST(a.prog.bits == 32 && a.prog.value == 0x90ABCDEFu && a.prog_ui.undo.valid);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.prog.bits == 64 && a.prog.value == 0x1234567890ABCDEFu && a.prog.pending == PROG_OP_ADD);
    history_set_enabled(&a.history, true);

    /* 7. NOT, +/-, both C keys (Clear=10 vs digit C=12), CE, Backspace, CALC_DIV_ZERO, CALC_MEMORY. */
    key(&w, 27, 0);
    key(&w, 116, 0); /* HEX */
    click(&w, 12); /* digit C */
    TEST(a.prog.value == 0xCu);
    click(&w, 10); /* Clear */
    TEST(a.prog.value == 0 && !a.prog.carry);
    type(&w, "5/0=");
    TEST(a.prog.error == CALC_DIV_ZERO && txt_eq(a.shown, "Cannot divide by zero"));
    type(&w, "7");
    TEST(!a.prog.error && a.prog.value == 7);
    key(&w, 27, 0);
    type(&w, "1+2");
    calc_fail_allocation(1, true);
    key(&w, 13, 0);
    calc_fail_allocation(0, false);
    TEST(a.prog.pending == PROG_OP_ADD && a.prog.acc == 1 && a.prog.value == 2);
    TEST(a.notice && txt_eq(a.notice, calc_error_text(CALC_MEMORY)));
    size_t hc_before = history_count(&a.history);
    key(&w, 13, 0);
    TEST(a.prog.value == 3 && history_count(&a.history) == hc_before + 1);

    /* 8. Shift/rotate context menus (right click, touch long press, Shift+F10, Escape focus restore). */
    key(&w, 27, 0);
    type(&w, "80");
    key(&w, 113, 0); key(&w, 113, 0); key(&w, 113, 0); /* BYTE */
    a.prog.is_signed = true;
    a.focus = 9; /* » */
    key(&w, 0x79, IM_MOD_SHIFT); /* Shift+F10 */
    TEST(programmer_menu_box(&a, NULL));
    key(&w, 27, 0);
    TEST(!programmer_menu_box(&a, NULL) && a.focus == 9);
    TEST(programmer_menu_open(&w, PROG_MENU_SHIFT_RIGHT, 9, 0, true));
    key(&w, 40, 0); key(&w, 13, 0); /* Arithmetic shift right (Asr) */
    TEST(a.prog.pending == PROG_OP_SHR_ARITHMETIC && txt_eq(a.prog_ui.expr, "80 ASR"));
    {
        size_t h_before_asr = history_count(&a.history);
        type(&w, "1");
        TEST(a.focus == NO_CONTROL);
        key(&w, 13, 0); /* Enter must execute =, NOT previously focused » */
        TEST(a.prog.value == 0xC0u && a.prog.pending == PROG_OP_NONE && history_count(&a.history) == h_before_asr + 1);
        /* Digit entry clears focus even when a digit key was focused. */
        key(&w, 27, 0);
        a.focus = 26; /* digit '1' */
        type(&w, "2");
        TEST(a.focus == NO_CONTROL);
        key(&w, 13, 0);
        TEST(a.prog.value == 2);
    }
    /* Touch long press on ROL opens menu without firing ROL on release. */
    key(&w, 27, 0);
    type(&w, "1");
    {
        PadRect rb;
        TEST(calculator_bounds(&a, 30, &rb));
        int rx = rb.x + rb.w / 2, ry = rb.y + rb.h / 2;
        requested = 0;
        w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_kind = IM_POINTER_KIND_TOUCH, .pointer_id = 41, .x = rx, .y = ry});
        TEST(requested > 0);
        clock_ms += 501;
        w.tick(&w);
        TEST(programmer_menu_box(&a, NULL));
        w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_kind = IM_POINTER_KIND_TOUCH, .pointer_id = 41, .x = rx, .y = ry});
        TEST(programmer_menu_box(&a, NULL) && a.prog.pending == PROG_OP_NONE);
        key(&w, 27, 0);
    }
    /* Base-row right-click and Shift+F10 open Copy menu without switching active base. */
    key(&w, 27, 0);
    type(&w, "FF");
    txt_set(clipboard, sizeof clipboard, "");
    {
        PadRect br;
        TEST(calculator_bounds(&a, PROG_BASE_DEC, &br));
        im_event rdown = {.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_SECONDARY,
                          .x = br.x + br.w / 2, .y = br.y + br.h / 2};
        w.event(&w, &rdown);
        rdown.kind = IM_POINTER_UP;
        w.event(&w, &rdown);
        TEST(programmer_menu_box(&a, NULL));
        key(&w, 13, 0);
        TEST(!programmer_menu_box(&a, NULL) && a.prog.base == 16 && txt_eq(clipboard, "-1"));
        txt_set(clipboard, sizeof clipboard, "");
        a.focus = PROG_BASE_DEC;
        key(&w, 0x79, IM_MOD_SHIFT);
        TEST(programmer_menu_box(&a, NULL));
        key(&w, 13, 0);
        TEST(!programmer_menu_box(&a, NULL) && a.prog.base == 16 && txt_eq(clipboard, "-1"));
        /* Result click and Result context menu copy; disabled in error state. */
        txt_set(clipboard, sizeof clipboard, "");
        click(&w, RESULT);
        TEST(txt_eq(clipboard, "FF") && a.notice_kind == COPIED);
        txt_set(clipboard, sizeof clipboard, "");
        TEST(calculator_bounds(&a, RESULT, &br));
        rdown = (im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_SECONDARY,
                           .x = br.x + br.w - 4, .y = br.y + br.h / 2};
        w.event(&w, &rdown);
        rdown.kind = IM_POINTER_UP;
        w.event(&w, &rdown);
        TEST(a.result_menu && a.result_menu->menu.depth);
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "FF") && !a.result_menu->menu.depth);
        txt_set(clipboard, sizeof clipboard, "");
        a.focus = RESULT;
        key(&w, 0x79, IM_MOD_SHIFT);
        TEST(a.result_menu && a.result_menu->menu.depth);
        key(&w, 27, 0);
        TEST(a.result_menu && !a.result_menu->menu.depth);
        type(&w, "/0=");
        TEST(a.prog.error == CALC_DIV_ZERO);
        a.focus = RESULT;
        key(&w, 0x79, IM_MOD_SHIFT);
        TEST(a.result_menu && a.result_menu->menu.depth && a.result_menu->items[0].disabled);
        key(&w, 27, 0);
        key(&w, 27, 0);
    }

    /* 9. View selectors (Keypad/Bits) and all 64 bits toggled via pointer and keyboard. */
    key(&w, 113, 0); /* BYTE -> QWORD */
    key(&w, 27, 0);
    click(&w, PROG_VIEW_BITS);
    TEST(a.prog_ui.bits_view);
    for (int b = 0; b < 64; b++) {
        click(&w, PROG_BIT_BASE + b);
        TEST(((a.prog.value >> b) & 1u) == 1u);
        a.focus = PROG_BIT_BASE + b;
        key(&w, 32, 0);
        TEST(((a.prog.value >> b) & 1u) == 0u);
    }
    key(&w, 113, 0); /* QWORD -> DWORD */
    a.focus = PROG_BIT_BASE + 31;
    key(&w, 113, 0); key(&w, 113, 0); /* WORD -> BYTE */
    TEST(a.prog.bits == 8 && a.focus == PROG_BIT_BASE + 7);
    click(&w, PROG_BIT_BASE + 15); /* disabled bit refused */
    TEST(a.prog.value == 0);
    click(&w, PROG_VIEW_KEYS);
    TEST(!a.prog_ui.bits_view);

    /* 10. Clipboard: signed HEX round trip, base-row copy, History copy, regional DEC, hostile refusal, LOST. */
    key(&w, 113, 0); /* BYTE -> QWORD */
    key(&w, 113, 0); key(&w, 113, 0); key(&w, 113, 0); /* BYTE */
    a.prog.is_signed = true;
    key(&w, 116, 0); /* HEX */
    key(&w, 27, 0);
    type(&w, "FF");
    key(&w, 'C', IM_MOD_CTRL);
    TEST(txt_eq(clipboard, "FF") && a.notice_kind == COPIED);
    key(&w, 27, 0);
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.prog.value == 0xFFu);
    txt_set(clipboard, sizeof clipboard, "0xFF");
    key(&w, 27, 0);
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.prog.value == 0xFFu);
    /* Hostile pastes leave a.prog, expr, and history byte-for-byte unchanged with a fresh notice. */
    Prog snap = a.prog;
    char expr_snap[256];
    txt_set(expr_snap, sizeof expr_snap, a.prog_ui.expr);
    size_t hist_snap = history_count(&a.history);
    const char *bad_pastes[] = {"", "   ", "1\n2", "0b101", "FF.5", "100", "1 G", " 12"};
    for (size_t i = 0; i < sizeof bad_pastes / sizeof *bad_pastes; i++) {
        a.notice = NULL;
        txt_set(clipboard, sizeof clipboard, bad_pastes[i]);
        key(&w, 'V', IM_MOD_CTRL);
        TEST(memcmp(&a.prog, &snap, sizeof snap) == 0 && txt_eq(a.prog_ui.expr, expr_snap) &&
             history_count(&a.history) == hist_snap && a.notice != NULL);
    }
    /* Unsigned DEC rejects negative zero ("-0", "-000") atomically. */
    {
        a.prog.is_signed = false;
        key(&w, 117, 0); /* DEC */
        key(&w, 27, 0);
        type(&w, "42");
        Prog usnap = a.prog;
        char uexpr[256];
        txt_set(uexpr, sizeof uexpr, a.prog_ui.expr);
        const char *neg_zeros[] = {"-0", "-000"};
        for (size_t i = 0; i < 2; i++) {
            a.notice = NULL;
            txt_set(clipboard, sizeof clipboard, neg_zeros[i]);
            key(&w, 'V', IM_MOD_CTRL);
            TEST(memcmp(&a.prog, &usnap, sizeof usnap) == 0 && txt_eq(a.prog_ui.expr, uexpr) &&
                 a.notice != NULL && a.prog.value == 42);
        }
        a.prog.is_signed = true;
        key(&w, 116, 0); /* HEX */
        key(&w, 27, 0);
        type(&w, "FF");
    }
    /* Copy base row DEC without switching active base HEX. */
    TEST(programmer_copy_base_row(&w, 10));
    TEST(a.prog.base == 16 && txt_eq(clipboard, "-1"));
    /* Clipboard LOST warning, temporary BUSY (2 fails then success), and permanent BUSY (3 fails). */
    {
        Prog csnap = a.prog;
        int wstart = writes;
        test_clip_err = IM_CLIPBOARD_ERR_LOST;
        busy = true;
        key(&w, 'C', IM_MOD_CTRL);
        TEST(writes == wstart + 1 && a.notice_kind == COPY_LOST &&
             a.notice && txt_eq(a.notice, "Clipboard cleared; copy failed. Try again.") &&
             a.prog.value == csnap.value && a.prog.base == csnap.base && a.prog.bits == csnap.bits);
        a.clip_loss_unpainted = false;
        clock_ms += 1200;
        calculator_tick(&w);
        TEST(!a.notice);
        busy = false;
        test_clip_err = IM_CLIPBOARD_ERR_BUSY;
        wstart = writes;
        busy_attempts = 2;
        txt_set(clipboard, sizeof clipboard, "");
        key(&w, 'C', IM_MOD_CTRL);
        TEST(writes == wstart + 1 && clipboard_pending(&a));
        for (int t = 0; t < 2; t++) {
            clock_ms += 25;
            calculator_tick(&w);
        }
        TEST(!clipboard_pending(&a) && writes == wstart + 3 && a.notice_kind == COPIED && txt_eq(clipboard, "FF"));
        wstart = writes;
        busy_attempts = 100;
        txt_set(clipboard, sizeof clipboard, "keep");
        key(&w, 'C', IM_MOD_CTRL);
        TEST(writes == wstart + 1 && clipboard_pending(&a));
        for (int t = 0; t < 62; t++) {
            clock_ms += 25;
            calculator_tick(&w);
        }
        TEST(!clipboard_pending(&a) && a.notice_kind == COPY_FAILED &&
             a.notice && txt_eq(a.notice, "Copy failed. Try again.") && txt_eq(clipboard, "keep") &&
             a.prog.value == csnap.value);
        busy_attempts = 0;
        busy = false;
    }
    /* Regional DEC paste: grouping '.', decimal ',', negative '-'. */
    {
        key(&w, 113, 0); /* BYTE -> QWORD */
        key(&w, 117, 0); /* DEC */
        key(&w, 27, 0);
        txt_set(regional.grouping_sep, sizeof regional.grouping_sep, ".");
        txt_set(regional.decimal_sep, sizeof regional.decimal_sep, ",");
        txt_set(regional.negative_sign, sizeof regional.negative_sign, "-");
        w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
        txt_set(clipboard, sizeof clipboard, "-1.234");
        key(&w, 'V', IM_MOD_CTRL);
        TEST(a.prog.value == (uint64_t)-1234 && txt_eq(a.shown, "−1.234"));
        Prog rsnap = a.prog;
        const char *bad_reg[] = {"1,5", "1.23"};
        for (size_t i = 0; i < sizeof bad_reg / sizeof *bad_reg; i++) {
            txt_set(clipboard, sizeof clipboard, bad_reg[i]);
            key(&w, 'V', IM_MOD_CTRL);
            TEST(a.prog.value == rsnap.value && a.prog.base == rsnap.base && a.prog.bits == rsnap.bits && a.notice != NULL);
        }
        im_number_format_default(&regional);
        w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
        /* Regional DEC copy across Ctrl+C, DEC row, and History emits Arabic-Indic digits + U+2212. */
        {
            static const char *const arab[10] = {"\xD9\xA0", "\xD9\xA1", "\xD9\xA2", "\xD9\xA3", "\xD9\xA4",
                                                 "\xD9\xA5", "\xD9\xA6", "\xD9\xA7", "\xD9\xA8", "\xD9\xA9"};
            for (int d = 0; d < 10; d++) txt_set(regional.digits[d], sizeof regional.digits[d], arab[d]);
            txt_set(regional.negative_sign, sizeof regional.negative_sign, "\xE2\x88\x92");
            w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
            history_clear(&a.history);
            key(&w, 117, 0); /* DEC */
            key(&w, 27, 0);
            type(&w, "0-42=");
            const char *want = "\xE2\x88\x92\xD9\xA4\xD9\xA2";
            txt_set(clipboard, sizeof clipboard, "");
            key(&w, 'C', IM_MOD_CTRL);
            TEST(txt_eq(clipboard, want));
            txt_set(clipboard, sizeof clipboard, "");
            TEST(programmer_copy_base_row(&w, 10) && txt_eq(clipboard, want));
            a.pane.open = true;
            a.pane.tab = PANE_TAB_HISTORY;
            calculator_bump_list(&a);
            side_pane_on_list_mutation(&w);
            txt_set(clipboard, sizeof clipboard, "");
            a.pane.has_focus = true;
            a.pane.focus_part = PANE_PART_ACTION_COPY;
            a.pane.focus_index = 0;
            a.pane.actions_index = 0;
            key(&w, 13, 0);
            TEST(txt_eq(clipboard, want));
            a.pane.has_focus = false;
            a.pane.open = false;
            key(&w, 27, 0);
            key(&w, 'V', IM_MOD_CTRL);
            TEST(a.prog.value == (uint64_t)-42);
            im_number_format_default(&regional);
            w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
        }
        key(&w, 116, 0); /* HEX */
    }
    /* History formatting has no decimal commas in HEX and copies in source base even when DEC active. */
    history_clear(&a.history);
    key(&w, 27, 0);
    type(&w, "FF00|2A=");
    {
        const HistoryEntry *he = history_get(&a.history, 0);
        char ebuf[256];
        programmer_format_history_expr(&a, he, ebuf, sizeof ebuf);
        TEST(txt_eq(ebuf, "FF00 OR 2A ="));
        key(&w, 117, 0); /* DEC active */
        a.pane.open = true;
        a.pane.tab = PANE_TAB_HISTORY;
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        txt_set(clipboard, sizeof clipboard, "");
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ACTION_COPY;
        a.pane.focus_index = 0;
        a.pane.actions_index = 0;
        key(&w, 13, 0);
        TEST(txt_eq(clipboard, "FF2A"));
        key(&w, 27, 0);
        a.prog.value = 0;
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ENTRY;
        a.pane.focus_index = 0;
        key(&w, 13, 0); /* Enter recall from live History pane */
        TEST(a.prog.value == 0xFF2Au);
        a.pane.has_focus = false;
        a.pane.open = false;
    }

    /* 11. Memory chords and indexed Memory slot recall isolate Standard. */
    a.prog.is_signed = true;
    memory_clear(a.calc.memory);
    std_key(&a.calc, STD_KEY_C);
    std_key(&a.calc, STD_KEY_9);
    key(&w, 117, 0); /* DEC */
    key(&w, 27, 0);
    type(&w, "42");
    key(&w, 'M', IM_MOD_CTRL);
    TEST(a.calc.memory->count == 1 && txt_eq(a.calc.display, "9"));
    key(&w, 27, 0);
    type(&w, "10");
    key(&w, 'P', IM_MOD_CTRL); /* M+ -> 52 */
    key(&w, 27, 0);
    key(&w, 'R', IM_MOD_CTRL);
    TEST(a.prog.value == 52 && txt_eq(a.calc.display, "9"));
    /* Live SidePane Memory recall: older non-top slot succeeds; fractional and out-of-width refuse atomically. */
    {
        Num frac = num_parse("1.5", 3);
        Num big_ov = num_from_i64(300);
        memory_write(a.calc.memory, MEM_STORE, 0, &big_ov);
        memory_write(a.calc.memory, MEM_STORE, 0, &frac);
        num_free(&frac);
        num_free(&big_ov);
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);
        key(&w, 27, 0);
        type(&w, "7");
        a.pane.open = true;
        a.pane.tab = PANE_TAB_MEMORY;
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ENTRY;
        a.pane.focus_index = 0; /* 1.5 fractional */
        a.notice = NULL;
        key(&w, 13, 0);
        TEST(a.prog.value == 7 && a.notice && txt_eq(a.notice, "Invalid input"));
        key(&w, 113, 0); key(&w, 113, 0); key(&w, 113, 0); /* BYTE */
        a.pane.focus_index = 1; /* 300 out-of-width for BYTE */
        a.notice = NULL;
        key(&w, 13, 0);
        TEST(a.prog.value == 7 && a.notice && txt_eq(a.notice, "Overflow"));
        key(&w, 113, 0); /* QWORD */
        a.pane.focus_index = 2; /* older slot: 52 */
        a.notice = NULL;
        key(&w, 13, 0);
        TEST(a.prog.value == 52 && a.notice == NULL);
        a.pane.has_focus = false;
        a.pane.open = false;
    }
    key(&w, 'L', IM_MOD_CTRL);
    TEST(a.calc.memory->count == 0);

    /* 11b. Repeat timing (450ms/75ms) for digit/Backspace, non-repeat for op/bit, and cancellations. */
    {
        key(&w, 117, 0); /* DEC */
        key(&w, 27, 0);
        point(&w, 26, IM_POINTER_DOWN); /* digit '1' */
        clock_ms += 449;
        w.tick(&w);
        TEST(a.prog.value == 0);
        clock_ms += 1;
        w.tick(&w);
        TEST(a.prog.value == 1);
        clock_ms += 74;
        w.tick(&w);
        TEST(a.prog.value == 1);
        clock_ms += 1;
        w.tick(&w);
        TEST(a.prog.value == 11);
        point(&w, 26, IM_POINTER_UP);
        TEST(a.prog.value == 11);
        /* Backspace repeats. */
        point(&w, 5, IM_POINTER_DOWN);
        clock_ms += 450;
        w.tick(&w);
        TEST(a.prog.value == 1);
        clock_ms += 75;
        w.tick(&w);
        TEST(a.prog.value == 0);
        point(&w, 5, IM_POINTER_UP);
        /* Operator does not repeat. */
        type(&w, "5");
        point(&w, 29, IM_POINTER_DOWN); /* + */
        clock_ms += 600;
        w.tick(&w);
        TEST(a.down == 29 && !a.repeated);
        /* Cancellation on pointer leave, focus loss, DPI change, theme change, page switch. */
        w.event(&w, &(im_event){.kind = IM_POINTER_LEAVE, .pointer_id = 0});
        TEST(a.down == NO_CONTROL);
        point(&w, 26, IM_POINTER_DOWN);
        w.event(&w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST});
        TEST(a.down == NO_CONTROL);
        point(&w, 26, IM_POINTER_DOWN);
        w.event(&w, &(im_event){.kind = IM_DPI_CHANGED});
        TEST(a.down == NO_CONTROL);
        point(&w, 26, IM_POINTER_DOWN);
        w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
        TEST(a.down == NO_CONTROL);
        point(&w, 26, IM_POINTER_DOWN);
        TEST(calculator_switch(&w, STANDARD_PAGE));
        TEST(a.down == NO_CONTROL);
        TEST(calculator_switch(&w, PROGRAMMER_PAGE));
        /* Bit toggle does not repeat. */
        key(&w, 27, 0);
        click(&w, PROG_VIEW_BITS);
        point(&w, PROG_BIT_BASE + 0, IM_POINTER_DOWN);
        clock_ms += 600;
        w.tick(&w);
        TEST(a.down == PROG_BIT_BASE + 0 && !a.repeated);
        point(&w, PROG_BIT_BASE + 0, IM_POINTER_UP);
        TEST(a.prog.value == 1);
        click(&w, PROG_VIEW_KEYS);
    }

    /* 11c. Full Tab/Shift+Tab and 2D arrow walk skipping disabled digits and bits. */
    {
        key(&w, 117, 0); /* DEC: A-F disabled */
        a.focus = NO_CONTROL;
        key(&w, 9, 0); TEST(a.focus == MODE);
        key(&w, 9, 0); TEST(a.focus == HISTORY);
        key(&w, 9, 0); TEST(a.focus == RESULT);
        key(&w, 9, 0); TEST(a.focus == PROG_BASE_HEX);
        key(&w, 40, 0); TEST(a.focus == PROG_BASE_DEC);
        key(&w, 38, 0); TEST(a.focus == PROG_BASE_HEX);
        key(&w, 9, IM_MOD_SHIFT); TEST(a.focus == RESULT);
        a.focus = PROG_VIEW_KEYS;
        key(&w, 39, 0); TEST(a.focus == PROG_VIEW_BITS);
        key(&w, 39, 0); TEST(a.focus == PROG_SIGNED);
        key(&w, 39, 0); TEST(a.focus == PROG_WORD_SIZE);
        key(&w, 37, 0); TEST(a.focus == PROG_SIGNED);
        /* Keypad traversal skips disabled hex digits in DEC. */
        int seen = 0;
        a.focus = PROG_WORD_SIZE;
        for (int i = 0; i < 40; i++) {
            key(&w, 9, 0);
            if (a.focus >= 0 && a.focus < 36) {
                TEST(calculator_enabled(&a, a.focus));
                seen++;
            } else {
                break;
            }
        }
        TEST(seen == 30); /* 36 - 6 disabled hex digits A..F */
        /* Bit view traversal skips disabled bits in BYTE. */
        click(&w, PROG_VIEW_BITS);
        key(&w, 113, 0); key(&w, 113, 0); key(&w, 113, 0); /* BYTE */
        TEST(a.prog.bits == 8);
        a.focus = PROG_WORD_SIZE;
        key(&w, 9, 0);
        TEST(a.focus == PROG_BIT_BASE + 7);
        int bit_seen = 0;
        for (int i = 0; i < 12; i++) {
            if (a.focus >= PROG_BIT_BASE && a.focus < PROG_CONTROL_END) {
                TEST((a.focus - PROG_BIT_BASE) < 8);
                bit_seen++;
            } else {
                break;
            }
            key(&w, 9, 0);
        }
        TEST(bit_seen == 8);
        a.focus = PROG_BIT_BASE + 7;
        key(&w, 39, 0);
        TEST(a.focus == PROG_BIT_BASE + 6);
        key(&w, 113, 0); /* QWORD */
        click(&w, PROG_VIEW_KEYS);
        /* Context menu cannot open on ROL hidden behind History overlay. */
        {
            PadRect rol_r;
            TEST(calculator_bounds(&a, 30, &rol_r));
            a.pane.open = true;
            a.pane.docked = false;
            side_pane_sync_layout(&w);
            programmer_menu_cancel(&a);
            im_event rdown = {.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_SECONDARY,
                              .x = rol_r.x + rol_r.w / 2, .y = rol_r.y + rol_r.h / 2};
            w.event(&w, &rdown);
            rdown.kind = IM_POINTER_UP;
            w.event(&w, &rdown);
            TEST(!programmer_menu_box(&a, NULL));
            a.pane.open = false;
        }
        /* Base-change reconstructs completed binary and unary NOT expressions. */
        {
            key(&w, 116, 0); /* HEX */
            key(&w, 113, 0); key(&w, 113, 0); key(&w, 113, 0); /* BYTE */
            a.prog.is_signed = false;
            key(&w, 27, 0);
            type(&w, "FF+1=");
            key(&w, 117, 0); /* DEC */
            TEST(txt_eq(a.prog_ui.expr, "255 + 1 ="));
            key(&w, 116, 0); /* HEX */
            key(&w, 27, 0);
            type(&w, "FF~");
            key(&w, 117, 0); /* DEC */
            TEST(txt_eq(a.prog_ui.expr, "NOT(255)"));
            key(&w, 113, 0); /* QWORD */
            a.prog.is_signed = true;
        }
        /* Indexed Memory recall preserves pending expression (matches Ctrl+R). */
        {
            memory_clear(a.calc.memory);
            key(&w, 117, 0); /* DEC */
            key(&w, 27, 0);
            type(&w, "3");
            key(&w, 'M', IM_MOD_CTRL);
            key(&w, 27, 0);
            type(&w, "5+");
            a.pane.open = true;
            a.pane.tab = PANE_TAB_MEMORY;
            calculator_bump_list(&a);
            side_pane_on_list_mutation(&w);
            a.pane.has_focus = true;
            a.pane.focus_part = PANE_PART_ENTRY;
            a.pane.focus_index = 0;
            key(&w, 13, 0);
            TEST(a.prog.value == 3 && txt_eq(a.prog_ui.expr, "5 +"));
            a.pane.has_focus = false;
            a.pane.open = false;
            key(&w, 13, 0);
            TEST(a.prog.value == 8 && txt_eq(a.prog_ui.expr, "5 + 3 ="));
            memory_clear(a.calc.memory);
        }
        /* Bits view Tab traversal into and out of side pane. */
        {
            click(&w, PROG_VIEW_BITS);
            a.pane.open = true;
            a.pane.tab = PANE_TAB_HISTORY;
            a.pane.has_focus = false;
            a.focus = PROG_BIT_BASE;
            key(&w, 9, 0);
            TEST(a.pane.has_focus);
            a.pane.focus_part = PANE_PART_TAB_HISTORY;
            key(&w, 9, IM_MOD_SHIFT);
            TEST(!a.pane.has_focus && a.focus == PROG_BIT_BASE);
            a.pane.open = false;
            click(&w, PROG_VIEW_KEYS);
        }
        /* Non-repeating press (Clear and bit button) cancelled on IM_THEME_CHANGED. */
        {
            key(&w, 117, 0); /* DEC */
            key(&w, 27, 0);
            type(&w, "9");
            point(&w, 10, IM_POINTER_DOWN); /* Clear */
            w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
            TEST(a.down == NO_CONTROL);
            point(&w, 10, IM_POINTER_UP);
            TEST(a.prog.value == 9);
            click(&w, PROG_VIEW_BITS);
            point(&w, PROG_BIT_BASE, IM_POINTER_DOWN);
            w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
            TEST(a.down == NO_CONTROL);
            point(&w, PROG_BIT_BASE, IM_POINTER_UP);
            TEST(a.prog.value == 9);
            click(&w, PROG_VIEW_KEYS);
        }
        key(&w, 116, 0); /* HEX */
    }

    /* 12. Group digits toggle updates result, expression, base rows, and History immediately. */
    {
        key(&w, 117, 0); /* DEC */
        key(&w, 27, 0);
        history_clear(&a.history);
        type(&w, "12345+0=");
        const HistoryEntry *he = history_get(&a.history, 0);
        char hbuf[256];
        TEST(txt_eq(a.shown, "12,345") && txt_eq(a.prog_ui.expr, "12,345 + 0 ="));
        programmer_format_history_expr(&a, he, hbuf, sizeof hbuf);
        TEST(txt_eq(hbuf, "12,345 + 0 ="));
        {
            im_canvas f = {.width = a.width, .height = a.height, .scale = (float)a.dpi / 96.0f};
            f.pixels = im_alloc((size_t)a.width * a.height * sizeof *f.pixels);
            if (f.pixels) {
                w.paint(&w, &f);
                bool found_grouped_dec = false;
                for (int bi = 0; bi < a.body_count; bi++)
                    if (a.body[bi].text && txt_eq(a.body[bi].text, "12,345")) found_grouped_dec = true;
                TEST(found_grouped_dec);
                im_free(f.pixels);
            }
        }
        programmer_set_grouping(&a, false);
        TEST(txt_eq(a.shown, "12345") && txt_eq(a.prog_ui.expr, "12345 + 0 ="));
        programmer_format_history_expr(&a, he, hbuf, sizeof hbuf);
        TEST(txt_eq(hbuf, "12345 + 0 ="));
        {
            im_canvas f = {.width = a.width, .height = a.height, .scale = (float)a.dpi / 96.0f};
            f.pixels = im_alloc((size_t)a.width * a.height * sizeof *f.pixels);
            if (f.pixels) {
                w.paint(&w, &f);
                bool found_ungrouped_dec = false;
                for (int bi = 0; bi < a.body_count; bi++)
                    if (a.body[bi].text && txt_eq(a.body[bi].text, "12345")) found_ungrouped_dec = true;
                TEST(found_ungrouped_dec);
                im_free(f.pixels);
            }
        }
        programmer_set_grouping(&a, true);
        TEST(txt_eq(a.shown, "12,345"));
    }

    /* 13. UI-to-Store-to-UI round trip into a brand-new Calculator preserves entering, after_op, bits_view, carry, grouping, and expr. */
    {
        Store *st = store_new();
        TEST(st != NULL);
        if (st) {
            /* Case A: entering + bits_view + carry + grouping=false */
            click(&w, PROG_VIEW_BITS);
            key(&w, 116, 0); /* HEX */
            programmer_set_grouping(&a, false);
            key(&w, 27, 0);
            type(&w, "12");
            a.prog.carry = true;
            programmer_to_store(&a, st);
            uint8_t *bytes = NULL;
            size_t len = 0;
            TEST(store_encode(st, &bytes, &len) == STORE_OK);
            Store *rt = NULL;
            TEST(store_decode(bytes, len, &rt) == STORE_OK);
            calc_free(bytes);
            Calculator b;
            im_window wb;
            TEST(calculator_init(&b, &wb));
            TEST(calculator_switch(&wb, PROGRAMMER_PAGE));
            programmer_from_store(&b, rt);
            TEST(b.prog_ui.bits_view && !b.grouping && b.prog.entering && b.prog.carry && b.prog.value == 0x12u);
            type(&wb, "3");
            TEST(b.prog.value == 0x123u);
            calculator_free(&b);
            store_free(rt);

            /* Case B: after_op + pending + expr reconstruction */
            click(&w, PROG_VIEW_KEYS);
            programmer_set_grouping(&a, true);
            key(&w, 27, 0);
            type(&w, "12+");
            TEST(a.prog.after_op && a.prog.pending == PROG_OP_ADD && txt_eq(a.prog_ui.expr, "12 +"));
            programmer_to_store(&a, st);
            bytes = NULL; len = 0;
            TEST(store_encode(st, &bytes, &len) == STORE_OK);
            rt = NULL;
            TEST(store_decode(bytes, len, &rt) == STORE_OK);
            calc_free(bytes);
            TEST(calculator_init(&b, &wb));
            TEST(calculator_switch(&wb, PROGRAMMER_PAGE));
            programmer_from_store(&b, rt);
            TEST(b.prog.after_op && b.prog.pending == PROG_OP_ADD && txt_eq(b.prog_ui.expr, "12 +"));
            type(&wb, "*3=");
            TEST(b.prog.value == 0x36u);
            calculator_free(&b);
            store_free(rt);

            /* Case C: completed arithmetic, last_op/last_operand, cleared completed expr, and repeated =. */
            key(&w, 27, 0);
            key(&w, 117, 0); /* DEC */
            type(&w, "10+5=");
            TEST(a.prog.base == 10 && a.prog.value == 15 && a.prog.last_op == PROG_OP_ADD &&
                 a.prog.last_operand == 5 && a.prog.pending == PROG_OP_NONE);
            programmer_to_store(&a, st);
            bytes = NULL; len = 0;
            TEST(store_encode(st, &bytes, &len) == STORE_OK);
            rt = NULL;
            TEST(store_decode(bytes, len, &rt) == STORE_OK);
            calc_free(bytes);
            TEST(calculator_init(&b, &wb));
            TEST(calculator_switch(&wb, PROGRAMMER_PAGE));
            programmer_from_store(&b, rt);
            TEST(b.prog.base == 10 && b.prog.value == 15 && b.prog.last_op == PROG_OP_ADD &&
                 b.prog.last_operand == 5 && b.prog.pending == PROG_OP_NONE && b.prog_ui.expr[0] == 0);
            key(&wb, 13, 0);
            TEST(b.prog.value == 20 && txt_eq(b.prog_ui.expr, "15 + 5 ="));
            calculator_free(&b);
            store_free(rt);

            /* Case D: restored CALC_DIV_ZERO error and recovery. */
            key(&w, 27, 0);
            key(&w, 117, 0); /* DEC */
            type(&w, "9/0=");
            TEST(a.prog.error == CALC_DIV_ZERO);
            programmer_to_store(&a, st);
            bytes = NULL; len = 0;
            TEST(store_encode(st, &bytes, &len) == STORE_OK);
            rt = NULL;
            TEST(store_decode(bytes, len, &rt) == STORE_OK);
            calc_free(bytes);
            TEST(calculator_init(&b, &wb));
            TEST(calculator_switch(&wb, PROGRAMMER_PAGE));
            programmer_from_store(&b, rt);
            TEST(b.prog.error == CALC_DIV_ZERO && txt_eq(b.shown, calc_error_text(CALC_DIV_ZERO)));
            key(&wb, 27, 0);
            TEST(b.prog.error == CALC_OK && b.prog.value == 0);
            type(&wb, "7+8=");
            TEST(b.prog.value == 15);
            calculator_free(&b);
            store_free(rt);
            store_free(st);
            key(&w, 27, 0);
            key(&w, 116, 0); /* restore HEX */
        }
    }

    /* 14. DPI 100-300% (including 150% + 125% text scale), text scale 110-200%, 4 High Contrast themes, ungrouped BIN wrap, and result font fit. */
    {
        /* 14a. Fractional 150% DPI + 125% text scale at minimum height keeps all 36 keypad controls. */
        im_appearance_defaults(&system_style);
        system_style.text_scale_percent = 125;
        a.dpi = 144;
        int ts_line = (int)((im_scale_text_size(24 * IM_ONE, 125) + IM_ONE / 2) / IM_ONE) - 24;
        a.width = (400 * a.dpi + 48) / 96;
        a.height = ((589 + ts_line + programmer_extra_height_for(&a, 400, 125)) * a.dpi + 48) / 96;
        {
            im_canvas f = {.width = a.width, .height = a.height, .scale = 1.5f};
            f.pixels = im_alloc((size_t)a.width * a.height * sizeof *f.pixels);
            if (f.pixels) {
                w.paint(&w, &f);
                int keys_seen = 0;
                for (int bi = 0; bi < a.body_count; bi++)
                    if (a.body[bi].control >= 0 && a.body[bi].control < 36) keys_seen++;
                TEST(!a.failed && !a.key_failed && keys_seen == 36);
                PadRect kb;
                TEST(programmer_bounds(&a, 35, &kb) && kb.w > 0 && kb.h > 0);
                im_free(f.pixels);
            }
        }
        /* 14b. Text scale 110% gives >= 32 DIP base rows. */
        im_appearance_defaults(&system_style);
        system_style.text_scale_percent = 110;
        a.dpi = 96;
        a.width = 400;
        a.height = 589 + programmer_extra_height_for(&a, 400, 110);
        {
            im_canvas f = {.width = a.width, .height = a.height, .scale = 1.0f};
            f.pixels = im_alloc((size_t)a.width * a.height * sizeof *f.pixels);
            if (f.pixels) {
                w.paint(&w, &f);
                PadRect br;
                TEST(!a.failed && a.prog_ui.row_h >= 32 && programmer_bounds(&a, PROG_BASE_HEX, &br) && br.h >= 32);
                im_free(f.pixels);
            }
        }
        /* 14c. Ungrouped 64-bit BIN wraps onto 2 lines without clipping. */
        im_appearance_defaults(&system_style);
        a.dpi = 96;
        a.width = 400;
        a.height = 589;
        key(&w, 116, 0); /* HEX */
        programmer_set_grouping(&a, false);
        key(&w, 27, 0);
        type(&w, "FFFFFFFFFFFFFFFF");
        {
            im_canvas f = {.width = a.width, .height = a.height, .scale = 1.0f};
            f.pixels = im_alloc((size_t)a.width * a.height * sizeof *f.pixels);
            if (f.pixels) {
                w.paint(&w, &f);
                bool bin_wrapped = false;
                for (int bi = 0; bi < a.body_count; bi++)
                    if (a.body[bi].text && txt_len(a.body[bi].text) == 64 && a.body[bi].size < 13) bin_wrapped = true;
                TEST(!a.failed && bin_wrapped);
                im_free(f.pixels);
            }
        }
        /* 14d. Result font shrink tests intermediate sizes 30..42 (not jumping straight to 29). */
        programmer_set_grouping(&a, true);
        key(&w, 27, 0);
        type(&w, "123456789ABCDEF0");
        {
            im_canvas f = {.width = a.width, .height = a.height, .scale = 1.0f};
            f.pixels = im_alloc((size_t)a.width * a.height * sizeof *f.pixels);
            if (f.pixels) {
                w.paint(&w, &f);
                int res_size = 0;
                for (int bi = 0; bi < a.body_count; bi++)
                    if (a.body[bi].control == RESULT) res_size = a.body[bi].size;
                TEST(!a.failed && res_size >= 30 && res_size <= 42);
                im_free(f.pixels);
            }
        }
        /* 14e. 4 High Contrast themes across Keypad and Bits views paint all 36 keys / 64 bits. */
        static const uint32_t phc_bg[4] = {0xff202020, 0xfffffaef, 0xff2d323e, 0xff000000};
        static const uint32_t phc_fg[4] = {0xffffffff, 0xff3d3d3d, 0xffb6f6f0, 0xffffffff};
        static const uint32_t phc_hi[4] = {0xff8ee3f0, 0xff903909, 0xffa1bfde, 0xff1aebff};
        for (int view = 0; view < 2; view++) {
            click(&w, view ? PROG_VIEW_BITS : PROG_VIEW_KEYS);
            for (int hi = 0; hi < 4; hi++) {
                im_appearance_defaults(&system_style);
                system_style.palette.theme = IM_CONTRAST;
                system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = phc_bg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = phc_fg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = phc_fg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = phc_hi[hi];
                im_canvas f = {.width = 400, .height = 589, .scale = 1.0f};
                f.pixels = im_alloc(400 * 589 * sizeof *f.pixels);
                if (f.pixels) {
                    w.paint(&w, &f);
                    int cnt = 0;
                    for (int bi = 0; bi < a.body_count; bi++) {
                        if (view && a.body[bi].control >= PROG_BIT_BASE && a.body[bi].control < PROG_CONTROL_END) cnt++;
                        else if (!view && a.body[bi].control >= 0 && a.body[bi].control < 36) cnt++;
                    }
                    TEST(!a.failed && !a.key_failed && cnt == (view ? 64 : 36));
                    im_free(f.pixels);
                }
            }
        }
        click(&w, PROG_VIEW_KEYS);
        im_appearance_defaults(&system_style);
        int scales[4] = {96, 120, 192, 288};
        for (int si = 0; si < 4; si++) {
            a.dpi = scales[si];
            a.width = (400 * a.dpi + 48) / 96;
            a.height = (589 * a.dpi + 48) / 96;
            im_canvas f = {.width = a.width, .height = a.height, .scale = (float)a.dpi / 96.0f};
            f.pixels = im_alloc((size_t)a.width * a.height * sizeof *f.pixels);
            if (f.pixels) {
                w.paint(&w, &f);
                int keys_seen = 0;
                for (int bi = 0; bi < a.body_count; bi++)
                    if (a.body[bi].control >= 0 && a.body[bi].control < 36) keys_seen++;
                TEST(!a.failed && !a.key_failed && keys_seen == 36);
                im_free(f.pixels);
            }
        }
    }
    /* Moving hover from a Programmer control (> HISTORY) to HISTORY invalidates both rects. */
    {
        bool (*saved_inv)(im_window *, int, int, int, int) = a.invalidate;
        a.dpi = 96;
        a.width = 400;
        a.height = 589;
        a.invalidate = collect;
        PadRect hb, yb;
        TEST(calculator_bounds(&a, PROG_BASE_HEX, &hb) && calculator_bounds(&a, HISTORY, &yb));
        w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hb.x + hb.w / 2, .y = hb.y + hb.h / 2});
        TEST(a.hover == PROG_BASE_HEX);
        part_count = 0;
        w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = yb.x + yb.w / 2, .y = yb.y + yb.h / 2});
        TEST(a.hover == HISTORY);
        bool saw_hex = false, saw_hist = false;
        for (int pi = 0; pi < part_count; pi++) {
            im_dirty_rect r = parts[pi];
            if (r.left <= hb.x + hb.w / 2 && r.right > hb.x + hb.w / 2 &&
                r.top <= hb.y + hb.h / 2 && r.bottom > hb.y + hb.h / 2) saw_hex = true;
            if (r.left <= yb.x + yb.w / 2 && r.right > yb.x + yb.w / 2 &&
                r.top <= yb.y + yb.h / 2 && r.bottom > yb.y + yb.h / 2) saw_hist = true;
        }
        TEST(part_count == 2 && saw_hex && saw_hist);
        a.invalidate = saved_inv;
    }
    /* 15. Negative mutation checks: wrong dispatch and stale result detection. */
    {
        /* Wrong-dispatch check: verify AND vs OR and ADD vs SUB diverge against exact expected values. */
        key(&w, 116, 0); /* HEX */
        key(&w, 27, 0);
        type(&w, "F0&0F=");
        uint64_t and_val = a.prog.value;
        TEST(and_val == 0x00u && txt_eq(a.shown, "0"));
        key(&w, 27, 0);
        type(&w, "F0|0F=");
        uint64_t or_val = a.prog.value;
        TEST(or_val == 0xFFu && txt_eq(a.shown, "FF") && and_val != or_val);
        key(&w, 117, 0); /* DEC */
        key(&w, 27, 0);
        type(&w, "10+3=");
        uint64_t add_val = a.prog.value;
        TEST(add_val == 13u && txt_eq(a.shown, "13"));
        key(&w, 27, 0);
        type(&w, "10-3=");
        uint64_t sub_val = a.prog.value;
        TEST(sub_val == 7u && txt_eq(a.shown, "7") && add_val != sub_val);
        /* Stale-result check: mutating a.prog.value without programmer_present leaves stale display text. */
        key(&w, 116, 0); /* HEX */
        key(&w, 27, 0);
        type(&w, "FF+1=");
        TEST(a.prog.value == 0x100u && txt_eq(a.shown, "100"));
        a.prog.value = 0x200u;
        TEST(!txt_eq(a.shown, "200"));
        programmer_present(&a);
        TEST(txt_eq(a.shown, "200"));
    }
    a.host.number_format = NULL;
    clock_ms = 0;
    requested = 0;
    calculator_free(&a);
    TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
}

static const RowItem *pane_find_item(const SidePane *pane, const char *name) {
    for (int i = 0; i < pane->layout_count; i++) {
        if (pane->layout_items[i].name && txt_eq(pane->layout_items[i].name, name))
            return &pane->layout_items[i];
    }
    return NULL;
}

static void pane_click_item(im_window *w, const RowItem *it) {
    Calculator *a = w->user;
    int cx = px_of_dip(it->x + it->width / 2, a->dpi);
    int cy = px_of_dip(it->y + it->height / 2, a->dpi);
    w->event(w, &(im_event){.kind = IM_POINTER_DOWN, .x = cx, .y = cy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    w->event(w, &(im_event){.kind = IM_POINTER_UP, .x = cx, .y = cy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
}

static bool pane_focus_ring_visible(im_window *w, const RowItem *it) {
    Calculator *a = w->user;
    if (!it || a->width <= 0 || a->height <= 0) return false;
    size_t sz = (size_t)a->width * (size_t)a->height * sizeof(uint32_t);
    im_canvas off = {.width = a->width, .height = a->height, .scale = (float)a->dpi / 96.0f,
                     .pixels = im_alloc(sz), .full_redraw = true};
    im_canvas on = {.width = a->width, .height = a->height, .scale = (float)a->dpi / 96.0f,
                    .pixels = im_alloc(sz), .full_redraw = true};
    bool ok = false;
    if (off.pixels && on.pixels) {
        bool prev_focus = a->pane.has_focus;
        a->pane.has_focus = false;
        w->paint(w, &off);
        a->pane.has_focus = true;
        w->paint(w, &on);
        a->pane.has_focus = prev_focus;
        int x0 = px_of_dip(it->x, a->dpi) - 1;
        int y0 = px_of_dip(it->y, a->dpi) - 1;
        int x1 = px_of_dip(it->x + it->width, a->dpi) + 1;
        int y1 = px_of_dip(it->y + it->height, a->dpi) + 1;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > a->width) x1 = a->width;
        if (y1 > a->height) y1 = a->height;
        int bw = px_of_dip(3 * IM_ONE, a->dpi);
        if (bw < 2) bw = 2;
        int top_diff = 0, bot_diff = 0, left_diff = 0, right_diff = 0;
        for (int y = y0; y < y1; y++) {
            for (int x = x0; x < x1; x++) {
                size_t idx = (size_t)y * (size_t)a->width + (size_t)x;
                if (on.pixels[idx] == off.pixels[idx]) continue;
                if (y < y0 + bw + 1) top_diff++;
                if (y >= y1 - bw - 1) bot_diff++;
                if (x < x0 + bw + 1) left_diff++;
                if (x >= x1 - bw - 1) right_diff++;
            }
        }
        ok = top_diff > 0 && bot_diff > 0 && left_diff > 0 && right_diff > 0;
    }
    im_free(off.pixels);
    im_free(on.pixels);
    return ok;
}

static void verify_memory_strip_invariants(im_window *w, int row, bool expect_disabled, bool test_live_clicks) {
    static const char *const names[4] = {
        "Add to memory entry", "Subtract from memory entry", "Copy", "Remove"
    };
    static const PanePart parts[4] = {
        PANE_PART_ACTION_ADD, PANE_PART_ACTION_SUB, PANE_PART_ACTION_COPY, PANE_PART_ACTION_REMOVE
    };
    Calculator *a = w->user;
    TEST(a->pane.has_focus && a->pane.focus_part == PANE_PART_ACTION_ADD &&
         a->pane.focus_index == row && a->pane.actions_index == row &&
         a->pane.focus_entry_id == memory_id(a->calc.memory, row));
    pane_paint_now(w);
    const RowItem *found[4];
    for (int k = 0; k < 4; k++) found[k] = pane_find_item(&a->pane, names[k]);
    const RowItem *acard = pane_find_item(&a->pane, "ent");
    TEST(!a->failed && found[0] && found[1] && found[2] && found[3] && acard);
    if (!(found[0] && found[1] && found[2] && found[3] && acard)) return;
    RowItem box[4];
    for (int k = 0; k < 4; k++) box[k] = *found[k];
    TEST(box[0].x < box[1].x && box[1].x < box[2].x && box[2].x < box[3].x);
    TEST(box[0].x >= a->pane.list_rect.left && box[3].x + box[3].width <= a->pane.list_rect.right);
    for (int k = 0; k < 4; k++) {
        TEST(box[k].width >= 32 * IM_ONE && box[k].height >= 32 * IM_ONE);
        TEST(box[k].y >= a->pane.list_rect.top && box[k].y + box[k].height <= a->pane.list_rect.bottom);
    }
    if (expect_disabled) {
        TEST(box[0].ink != box[2].ink && box[1].ink != box[2].ink);
    }
    for (int k = 0; k < 4; k++) {
        a->pane.has_focus = true;
        a->pane.focus_part = parts[k];
        a->pane.focus_index = row;
        a->pane.actions_index = row;
        a->pane.focus_entry_id = memory_id(a->calc.memory, row);
        TEST(pane_focus_ring_visible(w, &box[k]));
    }
    if (test_live_clicks) {
        uint64_t pre_g = a->calc.memory->gen;
        pane_click_item(w, &box[0]);
        TEST(a->calc.memory->gen == pre_g + 1);
        TEST(side_pane_undo(w));
        a->pane.actions_index = row;
        pre_g = a->calc.memory->gen;
        pane_click_item(w, &box[1]);
        TEST(a->calc.memory->gen == pre_g + 1);
        TEST(side_pane_undo(w));
    }
    a->pane.has_focus = true;
    a->pane.focus_part = PANE_PART_ACTION_ADD;
    a->pane.focus_index = row;
    a->pane.actions_index = row;
    a->pane.focus_entry_id = memory_id(a->calc.memory, row);
}

static void pane_press_item(im_window *w, const RowItem *it) {
    Calculator *a = w->user;
    int cx = px_of_dip(it->x + it->width / 2, a->dpi);
    int cy = px_of_dip(it->y + it->height / 2, a->dpi);
    w->event(w, &(im_event){.kind = IM_POINTER_DOWN, .x = cx, .y = cy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
}

static void pane_release_item(im_window *w, const RowItem *it) {
    Calculator *a = w->user;
    int cx = px_of_dip(it->x + it->width / 2, a->dpi);
    int cy = px_of_dip(it->y + it->height / 2, a->dpi);
    w->event(w, &(im_event){.kind = IM_POINTER_UP, .x = cx, .y = cy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
}

static bool s33_busy_try_set(im_window *w, const char *text, size_t n, uint32_t seq,
                             const volatile int32_t *cancel, bool *out_committed) {
    (void)w; (void)text; (void)n; (void)seq; (void)cancel;
    if (out_committed) *out_committed = false;
    return false;
}

static uint32_t s33_real_now_ms(void *ctx) {
    return pane_now_ms((im_window *)ctx);
}

typedef struct {
    volatile int32_t stop;
    int32_t failed;
} S33AllocWorkerCtx;

static void s33_alloc_worker(void *ctx) {
    S33AllocWorkerCtx *c = ctx;
    for (int i = 0; i < 4000 && !__atomic_load_n(&c->stop, __ATOMIC_ACQUIRE); i++) {
        void *p = calc_alloc(32);
        if (!p) {
            __atomic_store_n(&c->failed, 1, __ATOMIC_RELEASE);
            return;
        }
        calc_free(p);
    }
}

static bool s33_paint_canvas(im_window *w, int width_dip, int percent, im_canvas *out) {
    int cw = (width_dip * percent + 50) / 100;
    int base_h = pages[((Calculator *)w->user)->page].height + (system_style.text_scale_percent > 100 ? 64 : 0);
    int ch = (base_h * percent + 50) / 100;
    *out = (im_canvas){.width = cw, .height = ch, .scale = (float)percent / 100, .full_redraw = true};
    out->pixels = im_alloc((size_t)cw * ch * sizeof(uint32_t));
    if (!out->pixels) return false;
    w->paint(w, out);
    return true;
}

static int s33_count_non_bg(const im_canvas *c, int x0, int y0, int x1, int y1, uint32_t bg) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->width) x1 = c->width;
    if (y1 > c->height) y1 = c->height;
    int hits = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if ((c->pixels[(size_t)y * c->width + x] & 0x00ffffffu) != (bg & 0x00ffffffu))
                hits++;
    return hits;
}

static bool s33_starts_with(const char *s, const char *prefix) {
    if (!s || !prefix) return false;
    size_t n = txt_len(prefix);
    return memcmp(s, prefix, n) == 0;
}

static bool s33_history_entry_equal(const HistoryEntry *x, const HistoryEntry *y) {
    if (!x || !y) return false;
    if (x->mode != y->mode || x->angle != y->angle || x->places != y->places) return false;
    if (!txt_eq(x->expression, y->expression) || !txt_eq(x->result, y->result)) return false;
    if (x->word.value != y->word.value || x->word.base != y->word.base ||
        x->word.bits != y->word.bits || x->word.is_signed != y->word.is_signed)
        return false;
    int ord = 1;
    if (num_cmp(&x->exact, &y->exact, &ord) != CALC_OK || ord != 0) return false;
    ord = 1;
    if (num_cmp(&x->previous, &y->previous, &ord) != CALC_OK || ord != 0) return false;
    return true;
}

static bool s33_sci_undo_equal(const SciUndo *x, const SciUndo *y) {
    if (!x || !y) return false;
    if (x->valid != y->valid || x->length != y->length || x->caret != y->caret ||
        x->error_pos != y->error_pos || x->has_error_pos != y->has_error_pos ||
        !sci_diag_eq_std(&x->error_diag, &y->error_diag) ||
        x->angle != y->angle || x->has_prev_ans != y->has_prev_ans ||
        x->prev_angle != y->prev_angle || x->error != y->error || x->finished != y->finished)
        return false;
    if (!txt_eq(x->text, y->text) || !txt_eq(x->display, y->display)) return false;
    int ord = 1;
    if (num_cmp(&x->ans, &y->ans, &ord) != CALC_OK || ord != 0) return false;
    if (x->has_prev_ans && (num_cmp(&x->prev_ans, &y->prev_ans, &ord) != CALC_OK || ord != 0)) return false;
    return true;
}

static bool s33_sci_equal(const Scientific *x, const Scientific *y) {
    if (!x || !y) return false;
    if (x->length != y->length || x->caret != y->caret || x->error_pos != y->error_pos ||
        x->has_error_pos != y->has_error_pos || !sci_diag_eq_std(&x->error_diag, &y->error_diag) ||
        x->angle != y->angle ||
        x->has_prev_ans != y->has_prev_ans || x->prev_angle != y->prev_angle ||
        x->error != y->error || x->finished != y->finished)
        return false;
    if (!txt_eq(x->text, y->text) || !txt_eq(x->display, y->display)) return false;
    int ord = 1;
    if (num_cmp(&x->ans, &y->ans, &ord) != CALC_OK || ord != 0) return false;
    if (x->has_prev_ans && (num_cmp(&x->prev_ans, &y->prev_ans, &ord) != CALC_OK || ord != 0)) return false;
    return x->history == y->history && x->memory == y->memory;
}

static void s33_click_angle(im_window *w) {
    Calculator *a = w->user;
    PadRect ar;
    TEST(calculator_bounds(a, PAGE_ACTION, &ar));
    w->event(w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 7, .x = ar.x + ar.w / 2, .y = ar.y + ar.h / 2});
    w->event(w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 7, .x = ar.x + ar.w / 2, .y = ar.y + ar.h / 2});
}

static void scientific_live_preview_tests(void) {
    Calculator a;
    im_window w;
    TEST(calculator_init(&a, &w));
    a.host.appearance = appearance;
    a.host.now_ms = test_time;
    a.host.number_format = read_region;
    a.schedule = schedule;
    a.invalidate = collect;
    a.set_minimum = a.set_client = take_size;
    im_number_format_default(&regional);
    im_appearance_defaults(&system_style);
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    TEST(a.live_preview);

    /* Consecutive transitions, equal-length edits, bare literal suppression, and single Equals commit. */
    type(&w, "42");
    TEST(a.expression[0] == 0);
    type(&w, "+3");
    TEST(txt_eq(a.expression, "= 45"));
    key(&w, 8, 0);
    TEST(a.expression[0] == 0);
    type(&w, "4");
    TEST(txt_eq(a.expression, "= 46"));
    key(&w, 8, 0);
    type(&w, "5");
    TEST(txt_eq(a.expression, "= 47"));
    TEST(history_count(&a.history) == 0 && scientific_can_undo(&a));
    size_t undo_before = scientific_undo_count(&a);
    size_t hist_before = history_count(&a.history);
    uint32_t evals_before_nav = a.sci_preview_evals;
    key(&w, 37, 0); /* Left */
    key(&w, 39, 0); /* Right */
    key(&w, 36, 0); /* Home */
    key(&w, 35, 0); /* End */
    TEST(a.sci_preview_evals == evals_before_nav);
    TEST(scientific_undo_count(&a) == undo_before && history_count(&a.history) == hist_before);
    type(&w, "=");
    TEST(a.sci.finished && txt_eq(a.shown, "47") && history_count(&a.history) == hist_before + 1);

    /* Calculator -> scientific_to_store -> store_encode -> store_decode -> fresh Calculator -> scientific_from_store. */
    key(&w, 27, 0);
    type(&w, "sin(30)+sqrt(16)*2^3");
    TEST(txt_eq(a.expression, "= 32.5"));
    size_t kept_caret = a.sci.caret;
    calculator_set_live_preview(&w, false);
    TEST(a.expression[0] == 0 && txt_eq(a.sci.text, "sin(30)+sqrt(16)\xC3\x97" "2^3") && a.sci.caret == kept_caret);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    TEST(txt_eq(a.shown, "0"));
    Store *st = store_new();
    TEST(st);
    scientific_to_store(&a, st);
    TEST(!st->live_preview);
    uint8_t *bytes = NULL;
    size_t blen = 0;
    TEST(store_encode(st, &bytes, &blen) == STORE_OK);
    store_free(st);
    st = NULL;
    TEST(store_decode(bytes, blen, &st) == STORE_OK && !st->live_preview);
    calc_free(bytes);
    Calculator fresh_a;
    im_window fresh_w;
    TEST(calculator_init(&fresh_a, &fresh_w));
    fresh_a.host.appearance = appearance;
    fresh_a.host.now_ms = test_time;
    fresh_a.schedule = schedule;
    fresh_a.invalidate = collect;
    scientific_from_store(&fresh_a, st);
    TEST(!fresh_a.live_preview);
    TEST(calculator_switch(&fresh_w, SCIENTIFIC_PAGE));
    type(&fresh_w, "2+3");
    TEST(fresh_a.expression[0] == 0);
    calculator_set_live_preview(&fresh_w, true);
    TEST(txt_eq(fresh_a.expression, "= 5"));
    store_free(st);
    calculator_free(&fresh_a);

    /* Re-enable live preview and verify grouping on-off-on with regional digits. */
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    calculator_set_live_preview(&w, true);
    TEST(txt_eq(a.expression, "= 32.5"));
    key(&w, 27, 0);
    type(&w, "1000*2345");
    TEST(txt_eq(a.expression, "= 2,345,000"));
    calculator_set_grouping(&w, false);
    TEST(txt_eq(a.expression, "= 2345000") && txt_eq(a.sci.text, "1000\xC3\x97" "2345"));
    calculator_set_grouping(&w, true);
    TEST(txt_eq(a.expression, "= 2,345,000"));
    type(&w, "=");
    TEST(txt_eq(a.shown, "2,345,000"));
    calculator_set_grouping(&w, false);
    TEST(txt_eq(a.shown, "2345000"));
    calculator_set_grouping(&w, true);
    TEST(txt_eq(a.shown, "2,345,000"));

    /* Finding 6: programmer_set_grouping delegates to calculator_set_grouping on Scientific. */
    key(&w, 27, 0);
    type(&w, "1000*2345");
    TEST(paint_at(&w, 100) && txt_eq(a.expression, "= 2,345,000"));
    part_count = 0;
    programmer_set_grouping(&a, false);
    TEST(part_count > 0 && txt_eq(a.expression, "= 2345000"));
    part_count = 0;
    programmer_set_grouping(&a, true);
    TEST(part_count > 0 && txt_eq(a.expression, "= 2,345,000"));

    /* Finding 4: disabling grouping also updates History and Memory side-pane displays. */
    type(&w, "=");
    key(&w, 'M', IM_MOD_CTRL); /* MS */
    TEST(history_count(&a.history) > 0 && a.calc.memory->count > 0);
    a.pane.open = true;
    a.pane.docked = true;
    a.pane.tab = PANE_TAB_HISTORY;
    side_pane_sync_layout(&w);
    calculator_set_grouping(&w, false);
    im_canvas spc;
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width + 240, 100, &spc));
    bool hist_ungrouped = false, hist_grouped = false;
    for (int i = 0; i < a.pane.layout_count; i++) {
        if (!a.pane.layout_items[i].text) continue;
        if (txt_eq(a.pane.layout_items[i].text, "2345000")) hist_ungrouped = true;
        if (txt_eq(a.pane.layout_items[i].text, "2,345,000")) hist_grouped = true;
    }
    im_free(spc.pixels);
    TEST(hist_ungrouped && !hist_grouped);
    a.pane.tab = PANE_TAB_MEMORY;
    side_pane_sync_layout(&w);
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width + 240, 100, &spc));
    bool mem_ungrouped = false, mem_grouped = false;
    for (int i = 0; i < a.pane.layout_count; i++) {
        if (!a.pane.layout_items[i].text) continue;
        if (txt_eq(a.pane.layout_items[i].text, "2345000")) mem_ungrouped = true;
        if (txt_eq(a.pane.layout_items[i].text, "2,345,000")) mem_grouped = true;
    }
    im_free(spc.pixels);
    TEST(mem_ungrouped && !mem_grouped);
    calculator_set_grouping(&w, true);
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width + 240, 100, &spc));
    bool mem_regrouped = false;
    for (int i = 0; i < a.pane.layout_count; i++)
        if (a.pane.layout_items[i].text && txt_eq(a.pane.layout_items[i].text, "2,345,000")) mem_regrouped = true;
    im_free(spc.pixels);
    TEST(mem_regrouped);
    a.pane.open = false;
    a.pane.docked = false;
    history_clear(&a.history);
    memory_clear(a.calc.memory);

    /* Notice preservation across COPIED and COPY_FAILED, angle, regional format, disable, expiry, cancel, and both schedule-failure paths. */
    key(&w, 27, 0);
    type(&w, "sin(30)");
    TEST(txt_eq(a.expression, "= 0.5"));
    calculator_message(&w, COPIED, "Copied");
    s33_click_angle(&w);
    TEST(a.notice && !txt_eq(a.expression, "= 0.5"));
    clock_ms += 1000;
    w.tick(&w);
    TEST(!a.notice && !txt_eq(a.expression, "= 0.5") && a.expression[0] == '=');
    im_canvas nc;
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &nc));
    TEST(a.body_count > 0 && a.body[0].text && txt_eq(a.body[0].text, a.expression));
    im_free(nc.pixels);
    s33_click_angle(&w); /* back to DEG */
    TEST(txt_eq(a.expression, "= 0.5"));

    /* Ordinary schedule failure clears COPIED notice and reveals updated preview immediately on first painted frame. */
    a.schedule = s33_sched_fail;
    calculator_message(&w, COPIED, "Copied");
    calculator_schedule_next(&w);
    TEST(!a.notice && txt_eq(a.expression, "= 0.5"));
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &nc));
    TEST(a.body_count > 0 && a.body[0].text && txt_eq(a.body[0].text, "= 0.5"));
    im_free(nc.pixels);
    a.schedule = schedule;

    /* Finding 10: real clipboard retry schedule failure retains COPY_FAILED across angle, format, and disable changes. */
    im_host_result (*saved_set)(void *, const char *, size_t) = a.host.clipboard_set_utf8;
    im_clipboard_error (*saved_err)(void) = a.clipboard_error;
    uint32_t (*saved_seq)(void) = a.clipboard_sequence;
    bool (*saved_try_set)(im_window *, const char *, size_t, uint32_t, const volatile int32_t *, bool *) = a.clip_try_set;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_error = test_clipboard_error;
    a.clipboard_sequence = test_clipboard_sequence;
    a.clip_try_set = s33_busy_try_set;
    test_clip_seq = 1u;
    test_clip_err = IM_CLIPBOARD_ERR_BUSY;
    busy = true;
    a.schedule = s33_sched_fail;
    key(&w, 'C', IM_MOD_CTRL);
    a.schedule = schedule;
    TEST(a.notice && a.notice_kind == COPY_FAILED && txt_eq(a.notice, "Copy failed. Try again."));
    const char *keep_msg = a.notice;
    s33_click_angle(&w); /* RAD while COPY_FAILED covers preview */
    TEST(a.notice == keep_msg && a.expression[0] == '=' && !txt_eq(a.expression, "= 0.5"));
    char expected_rad[sizeof a.expression];
    txt_set(expected_rad, sizeof expected_rad, a.expression);
    clock_ms += 1500;
    w.tick(&w);
    TEST(!a.notice && txt_eq(a.expression, expected_rad));
    /* First uncovered painted frame shows latest RAD preview immediately. */
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &nc));
    TEST(a.body_count > 0 && a.body[0].text && txt_eq(a.body[0].text, expected_rad));
    im_free(nc.pixels);
    /* Re-trigger real COPY_FAILED and disable preview while covered; first uncovered frame is empty. */
    a.schedule = s33_sched_fail;
    key(&w, 'C', IM_MOD_CTRL);
    a.schedule = schedule;
    TEST(a.notice && a.notice_kind == COPY_FAILED && txt_eq(a.notice, "Copy failed. Try again."));
    keep_msg = a.notice;
    calculator_set_live_preview(&w, false);
    TEST(a.notice == keep_msg && a.expression[0] == 0);
    clock_ms += 1500;
    w.tick(&w);
    TEST(!a.notice && a.expression[0] == 0);
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &nc));
    TEST(!(a.body_count > 0 && a.body[0].text && a.body[0].text[0] == '='));
    im_free(nc.pixels);
    busy = false;
    a.schedule = schedule;
    a.host.clipboard_set_utf8 = saved_set;
    a.clipboard_error = saved_err;
    a.clipboard_sequence = saved_seq;
    a.clip_try_set = saved_try_set;
    calculator_set_live_preview(&w, true);
    s33_click_angle(&w); /* back to DEG */
    TEST(txt_eq(a.expression, "= 0.5"));

    /* Finding 1: background allocator thread runs concurrently with UI sci_preview without racing on active_abort. */
    {
        S33AllocWorkerCtx wctx = {0};
        im_thread *wt = NULL;
        TEST(im_thread_start(&wt, s33_alloc_worker, &wctx) == IM_STATUS_OK && wt);
        Scientific sc_t;
        TEST(sci_init(&sc_t, NULL, NULL));
        sci_insert_at(&sc_t, "9^9999");
        SciPreviewBudget tb = {.max_allocs = 3};
        char tout[NUM_TEXT_MAX];
        for (int iter = 0; iter < 50; iter++)
            TEST(sci_preview(&sc_t, &tb, tout, sizeof tout, NULL) == PREVIEW_BUDGET && !tout[0]);
        sci_free(&sc_t);
        __atomic_store_n(&wctx.stop, 1, __ATOMIC_RELEASE);
        TEST(im_thread_join(&wt) == IM_STATUS_OK && !wctx.failed);
    }

    /* Findings 5, 12, 14: clipped preview at minimum 11 DIP, leading-preserving resize, and 32 DIP hit target. */
    im_number_format saved_reg = regional;
    im_number_format_default(&regional);
    regional.primary_group = 1;
    regional.secondary_group = 1;
    txt_set(regional.grouping_sep, sizeof regional.grouping_sep, " , ");
    w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
    key(&w, 27, 0);
    type(&w, "-12345678901234567890123456789012-1");
    /* Finding 14: fits wide first, then shrinking to min width preserves leading '=' and sign. */
    im_canvas wc;
    TEST(s33_paint_canvas(&w, 1200, 100, &wc));
    im_free(wc.pixels);
    TEST(a.preview_overflow == 0);
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &wc));
    im_free(wc.pixels);
    TEST(a.preview_overflow > 0 && a.preview_scroll == a.preview_overflow);
    PadRect er, rr, rt;
    TEST(calculator_bounds(&a, EXPR_ROW, &er));
    TEST(calculator_bounds(&a, RESULT, &rr));
    TEST(calculator_target(&a, RESULT, &rt));
    TEST(er.h == 32 && er.y + er.h <= rt.y);
    size_t caret_before = a.sci.caret;
    im_fixed expr_scroll_before = a.scroll;
    uint32_t evals_before = a.sci_preview_evals;
    /* Ctrl+Shift+End/Home/Left/Right */
    key(&w, 35, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.preview_scroll == 0 && a.sci.caret == caret_before && a.scroll == expr_scroll_before);
    key(&w, 36, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.preview_scroll == a.preview_overflow && a.sci.caret == caret_before);
    key(&w, 39, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.preview_scroll < a.preview_overflow && a.sci.caret == caret_before);
    key(&w, 37, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.sci.caret == caret_before && a.sci_preview_evals == evals_before);
    /* Pen tap on right half scrolls toward trailing without moving caret. */
    int pen_y = er.y + er.h / 2;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_kind = IM_POINTER_KIND_PEN,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .pointer_id = 33, .x = er.x + er.w - 20, .y = pen_y});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_kind = IM_POINTER_KIND_PEN,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .pointer_id = 33, .x = er.x + er.w - 20, .y = pen_y});
    TEST(a.sci.caret == caret_before && a.sci_preview_evals == evals_before && a.preview_scroll < a.preview_overflow);
    /* Finding 12: touch drag pans preview_scroll right and left within [0, preview_overflow] without moving caret. */
    key(&w, 35, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.preview_scroll == 0);
    im_fixed scroll_before_drag = a.preview_scroll;
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 34, .x = er.x + 120, .y = pen_y});
    w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_id = 34, .x = er.x + 200, .y = pen_y});
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 34, .x = er.x + 200, .y = pen_y});
    im_fixed scroll_after_right = a.preview_scroll;
    TEST(scroll_after_right > scroll_before_drag && scroll_after_right <= a.preview_overflow);
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 35, .x = er.x + 200, .y = pen_y});
    w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_id = 35, .x = er.x + 160, .y = pen_y});
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 35, .x = er.x + 160, .y = pen_y});
    TEST(a.preview_scroll < scroll_after_right && a.preview_scroll >= 0);
    TEST(a.sci.caret == caret_before && a.sci_preview_evals == evals_before);

    /* Gap 2: All 48 High Contrast x DPI x text_scale combinations with exact SDK reference pixel verification. */
    static const char lead_tok_str[] = "= \xe2\x88\x92" "1";
    static const char last_tok_str[] = "3";
    TEST(s33_starts_with(a.expression, lead_tok_str));
    TEST(txt_len(a.expression) >= 5 && txt_eq(a.expression + txt_len(a.expression) - 5, "1 , 3"));
    static const uint32_t hc_bg[4] = {0xff202020, 0xfffffaef, 0xff2d323e, 0xff000000};
    static const uint32_t hc_fg[4] = {0xffffffff, 0xff3d3d3d, 0xffb6f6f0, 0xffffffff};
    static const uint32_t hc_hi[4] = {0xff8ee3f0, 0xff903909, 0xffa1bfde, 0xff1aebff};
    static const int ts_vals[3] = {100, 200, 225};
    static const int dpi_vals[4] = {100, 150, 200, 300};
    static const im_opentype_feature s33_tab = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    int hc_combos = 0;
    for (int hi = 0; hi < 4; hi++) {
        for (int di = 0; di < 4; di++) {
            for (int ti = 0; ti < 3; ti++) {
                im_appearance_defaults(&system_style);
                system_style.palette.theme = IM_CONTRAST;
                system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = hc_bg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = hc_fg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = hc_fg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = hc_hi[hi];
                system_style.text_scale_percent = (uint32_t)ts_vals[ti];
                Colors exp_c = calculator_colours(&system_style.palette, FOLLOW_SYSTEM);
                calculator_set_live_preview(&w, true);
                im_canvas hc_lead, hc_trail, hc_off;
                key(&w, 36, IM_MOD_CTRL | IM_MOD_SHIFT); /* leading */
                TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, dpi_vals[di], &hc_lead) && !a.failed);
                PadRect keys_on[64];
                int kcount = pad_count(PAD_SCI);
                TEST(kcount <= 64);
                for (int ki = 0; ki < kcount; ki++) TEST(calculator_bounds(&a, ki, &keys_on[ki]));
                TEST(a.expression[0] == '=' && a.preview_overflow > 0 && a.preview_scroll == a.preview_overflow);
                TEST(a.body_count > 0 && a.body[0].text && txt_eq(a.body[0].text, a.expression));
                TEST(a.body[0].ink == exp_c.dim && (a.body[0].ink & 0x00ffffffu) != (hc_bg[hi] & 0x00ffffffu));
                TEST(a.body[0].width > 0 && a.body[0].height > 0);
                int ex0 = a.body[0].x / IM_ONE;
                int ey0 = a.body[0].y / IM_ONE;
                int bw = a.body[0].width / IM_ONE;
                int bh = a.body[0].height / IM_ONE;
                int inset = (9 * a.dpi + 48) / 96;
                int space = bw - 2 * inset;
                int rail_h = (2 * a.dpi + 48) / 96;
                int min_px = (11 * a.dpi + 48) / 96;
                int vx0 = ex0 + inset;
                int text_h = bh - rail_h;
                TEST(space > 0 && text_h > 0 && a.body[0].size >= min_px);
                TEST(vx0 >= 0 && vx0 + space <= hc_lead.width && ey0 >= 0 && ey0 + text_h <= hc_lead.height);
                /* Independent SDK reference render of full preview text, leading "= −1", and trailing "3". */
                im_allocator alloc = im_host_allocator(&a.host);
                im_text_style ref_st = calculator_style(&a, 400, true);
                ref_st.color = exp_c.dim;
                ref_st.features = &s33_tab;
                ref_st.feature_count = 1;
                ref_st.font_size = a.body[0].size * IM_ONE;
                im_text_layout ref_full = {0}, lead_tok = {0}, last_tok = {0};
                TEST(im_text_layout_build(&ref_full, alloc, a.expression, txt_len(a.expression), &ref_st));
                TEST(im_text_layout_build(&lead_tok, alloc, lead_tok_str, txt_len(lead_tok_str), &ref_st));
                TEST(im_text_layout_build(&last_tok, alloc, last_tok_str, txt_len(last_tok_str), &ref_st));
                int lead_w = (lead_tok.width + IM_ONE - 1) / IM_ONE;
                int last_w = (last_tok.width + IM_ONE - 1) / IM_ONE;
                TEST(ref_full.height <= bh * IM_ONE && ref_full.width > space * IM_ONE);
                TEST(lead_w > 0 && lead_w < space && last_w > 0 && last_w < space);
                int y_draw = (bh * IM_ONE - ref_full.height) / 2;
                if (ref_full.line_count) {
                    int baseline = ref_full.lines[0].baseline;
                    int ascent = (baseline + IM_ONE / 2) / IM_ONE;
                    int descent = (ref_full.height - baseline + IM_ONE / 2) / IM_ONE;
                    int line = (bh + ascent - descent) / 2;
                    y_draw = line * IM_ONE - baseline;
                }
                uint32_t *ref_px = im_alloc((size_t)space * bh * sizeof(uint32_t));
                TEST(ref_px != NULL);
                im_surface ref_s = {
                    .width = space,
                    .height = bh,
                    .pixels = ref_px,
                    .stride = space,
                    .palette = system_style.palette,
                    .glyphs = a.glyphs_ready ? &a.glyphs : NULL,
                    .scale = (im_fixed)((int64_t)a.dpi * IM_ONE / 96),
                };
                im_layer_ctx ref_layer;
                TEST(im_layer_init(&ref_layer, &ref_s, alloc, (size_t)space * bh * sizeof(uint32_t) * 2));
                /* Leading endpoint proof: full clipped viewport matches ref_full pixel-for-pixel. */
                for (int pi = 0; pi < space * bh; pi++) ref_px[pi] = hc_bg[hi] & 0x00ffffffu;
                TEST(im_text_layout_draw(&ref_s, alloc, &ref_full, &ref_st, 0, y_draw));
                int lead_mismatch = 0;
                for (int y = 0; y < text_h; y++)
                    for (int x = 0; x < space; x++)
                        if ((ref_px[(size_t)y * space + x] & 0x00ffffffu) !=
                            (hc_lead.pixels[(size_t)(ey0 + y) * hc_lead.width + (vx0 + x)] & 0x00ffffffu))
                            lead_mismatch++;
                TEST(lead_mismatch == 0);
                /* Standalone "= −1" matches leading edge pixel-for-pixel and is visibly inked. */
                for (int pi = 0; pi < space * bh; pi++) ref_px[pi] = hc_bg[hi] & 0x00ffffffu;
                TEST(im_text_layout_draw(&ref_s, alloc, &lead_tok, &ref_st, 0, y_draw));
                int tok_mismatch = 0;
                int lead_ink = 0;
                for (int y = 0; y < text_h; y++)
                    for (int x = 0; x < lead_w - 1; x++) {
                        uint32_t got = hc_lead.pixels[(size_t)(ey0 + y) * hc_lead.width + (vx0 + x)];
                        if ((ref_px[(size_t)y * space + x] & 0x00ffffffu) != (got & 0x00ffffffu)) tok_mismatch++;
                        if ((got & 0x00ffffffu) != (hc_bg[hi] & 0x00ffffffu)) lead_ink++;
                    }
                TEST(tok_mismatch == 0 && lead_ink >= 5);
                /* Exact caret column check: 2 DIP bar at right inset 5 DIP in exact exp_c.ink. */
                PadRect hrr;
                TEST(calculator_bounds(&a, RESULT, &hrr));
                int bar_px = (int)(((int64_t)2 * a.dpi + 48) / 96);
                if (bar_px < 1) bar_px = 1;
                int inset_px = (int)(((int64_t)5 * a.dpi + 48) / 96);
                int cx_px = hrr.x + hrr.w - inset_px - bar_px;
                int best_col_run = 0;
                int cy0 = hrr.y + hrr.h / 4, cy1 = hrr.y + hrr.h * 3 / 4;
                for (int cx = cx_px - 1; cx <= cx_px + bar_px; cx++) {
                    if (cx < 0 || cx >= hc_lead.width) continue;
                    int run = 0;
                    for (int cy = cy0; cy < cy1 && cy < hc_lead.height; cy++) {
                        if ((hc_lead.pixels[(size_t)cy * hc_lead.width + cx] & 0x00ffffffu) == (exp_c.ink & 0x00ffffffu)) {
                            run++;
                            if (run > best_col_run) best_col_run = run;
                        } else {
                            run = 0;
                        }
                    }
                }
                TEST(best_col_run >= hrr.h / 3);
                /* Trailing endpoint proof: full clipped viewport matches right-aligned ref_full pixel-for-pixel. */
                key(&w, 35, IM_MOD_CTRL | IM_MOD_SHIFT);
                TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, dpi_vals[di], &hc_trail) && !a.failed);
                TEST(a.preview_scroll == 0);
                for (int pi = 0; pi < space * bh; pi++) ref_px[pi] = hc_bg[hi] & 0x00ffffffu;
                TEST(im_text_layout_draw(&ref_s, alloc, &ref_full, &ref_st, space * IM_ONE - ref_full.width, y_draw));
                int trail_mismatch = 0;
                for (int y = 0; y < text_h; y++)
                    for (int x = 0; x < space; x++)
                        if ((ref_px[(size_t)y * space + x] & 0x00ffffffu) !=
                            (hc_trail.pixels[(size_t)(ey0 + y) * hc_trail.width + (vx0 + x)] & 0x00ffffffu))
                            trail_mismatch++;
                TEST(trail_mismatch == 0);
                int trail_ink = s33_count_non_bg(&hc_trail, vx0 + space - last_w, ey0, vx0 + space, ey0 + text_h, hc_bg[hi]);
                TEST(trail_ink >= 5);
                int diff_lead_box = 0, diff_trail_box = 0;
                for (int y = 0; y < text_h; y++) {
                    for (int x = 0; x < lead_w; x++)
                        if (hc_lead.pixels[(size_t)(ey0 + y) * hc_lead.width + (vx0 + x)] !=
                            hc_trail.pixels[(size_t)(ey0 + y) * hc_trail.width + (vx0 + x)])
                            diff_lead_box++;
                    for (int x = space - last_w; x < space; x++)
                        if (hc_lead.pixels[(size_t)(ey0 + y) * hc_lead.width + (vx0 + x)] !=
                            hc_trail.pixels[(size_t)(ey0 + y) * hc_trail.width + (vx0 + x)])
                            diff_trail_box++;
                }
                TEST(diff_lead_box > 10 && diff_trail_box > 10);
                im_layer_destroy(&ref_layer);
                im_text_layout_destroy(&ref_full);
                im_text_layout_destroy(&lead_tok);
                im_text_layout_destroy(&last_tok);
                im_free(ref_px);
                im_free(hc_lead.pixels);
                im_free(hc_trail.pixels);
                /* Stationary keys with preview disabled at the same DPI and text scale. */
                calculator_set_live_preview(&w, false);
                TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, dpi_vals[di], &hc_off) && !a.failed);
                im_free(hc_off.pixels);
                for (int ki = 0; ki < kcount; ki++) {
                    PadRect koff;
                    TEST(calculator_bounds(&a, ki, &koff));
                    TEST(koff.x == keys_on[ki].x && koff.y == keys_on[ki].y && koff.w == keys_on[ki].w && koff.h == keys_on[ki].h);
                }
                hc_combos++;
            }
        }
    }
    TEST(hc_combos == 48);
    calculator_set_live_preview(&w, true);
    regional = saved_reg;
    w.event(&w, &(im_event){.kind = IM_NUMBER_FORMAT_CHANGED});
    im_appearance_defaults(&system_style);

    /* Gap 1: UI-level OOM sweep with full undo/redo, Scientific, History, and Memory content snapshots. */
    {
        history_clear(&a.history);
        memory_clear(a.calc.memory);
        key(&w, 27, 0);
        if (a.sci.angle != ANGLE_DEG) s33_click_angle(&w);
        type(&w, "10+20=");
        key(&w, 'M', IM_MOD_CTRL); /* MS: 30 */
        key(&w, 27, 0);
        type(&w, "3*7=");
        key(&w, 'M', IM_MOD_CTRL); /* MS: 21 */
        uint32_t hist_cnt = history_count(&a.history);
        uint64_t hist_gen = a.history.gen;
        bool hist_disabled = a.history.disabled;
        int mem_cnt = a.calc.memory->count;
        uint64_t mem_gen = a.calc.memory->gen;
        uint64_t mem_next_id = a.calc.memory->next_id;
        TEST(hist_cnt == 2 && mem_cnt == 2);
        HistoryEntry hsnap[2];
        for (uint32_t hi = 0; hi < hist_cnt; hi++) {
            const HistoryEntry *src = history_get(&a.history, hi);
            TEST(src);
            hsnap[hi] = *src;
            hsnap[hi].exact = num_copy(&src->exact);
            hsnap[hi].previous = num_copy(&src->previous);
        }
        uint64_t mid[2], megen[2];
        uint8_t mpl[2];
        Num mval[2];
        for (int mi = 0; mi < mem_cnt; mi++) {
            mid[mi] = memory_id(a.calc.memory, mi);
            mpl[mi] = memory_places(a.calc.memory, mi);
            megen[mi] = memory_entry_gen(a.calc.memory, mi);
            mval[mi] = num_copy(memory_get(a.calc.memory, mi));
        }
        key(&w, 27, 0);
        if (a.sci.angle != ANGLE_DEG) s33_click_angle(&w);
        type(&w, "sin(30)+sqrt(16)*2^3");
        type(&w, "+1");
        type(&w, "+2");
        key(&w, 'Z', IM_MOD_CTRL);
        key(&w, 'Z', IM_MOD_CTRL);
        key(&w, 'Z', IM_MOD_CTRL);
        key(&w, 'Z', IM_MOD_CTRL);
        TEST(a.sci_undo != NULL);
        uint8_t undo_head = a.sci_undo->undo_head, undo_cnt = a.sci_undo->undo_count;
        uint8_t redo_head = a.sci_undo->redo_head, redo_cnt = a.sci_undo->redo_count;
        TEST(undo_cnt >= 3 && redo_cnt == 4 && txt_eq(a.expression, "= 32.5"));
        Scientific sci_snap = a.sci;
        sci_snap.ans = num_copy(&a.sci.ans);
        sci_snap.prev_ans = a.sci.has_prev_ans ? num_copy(&a.sci.prev_ans) : (Num){0};
        SciUndo usnap[SCI_UNDO_CAP], rsnap[SCI_UNDO_CAP];
        for (uint8_t i = 0; i < undo_cnt; i++) {
            const SciUndo *src = &a.sci_undo->undo[(undo_head + i) % SCI_UNDO_CAP];
            usnap[i] = *src;
            usnap[i].ans = num_copy(&src->ans);
            usnap[i].prev_ans = src->has_prev_ans ? num_copy(&src->prev_ans) : (Num){0};
        }
        for (uint8_t i = 0; i < redo_cnt; i++) {
            const SciUndo *src = &a.sci_undo->redo[(redo_head + i) % SCI_UNDO_CAP];
            rsnap[i] = *src;
            rsnap[i].ans = num_copy(&src->ans);
            rsnap[i].prev_ans = src->has_prev_ans ? num_copy(&src->prev_ans) : (Num){0};
        }
        size_t ui_baseline = calc_live_bytes();
        calc_fail_allocation(0, false);
        scientific_present(&a);
        long ui_allocs = calc_allocation_count();
        TEST(ui_allocs > 0 && calc_live_bytes() == ui_baseline && txt_eq(a.expression, "= 32.5"));
        for (long k = 1; k <= ui_allocs; k++) {
            calc_fail_allocation(k, true);
            scientific_present(&a);
            calc_fail_allocation(0, false);
            TEST(a.expression[0] == 0);
            TEST(s33_sci_equal(&a.sci, &sci_snap));
            TEST(a.sci_undo != NULL && a.sci_undo->undo_head == undo_head && a.sci_undo->undo_count == undo_cnt &&
                 a.sci_undo->redo_head == redo_head && a.sci_undo->redo_count == redo_cnt);
            for (uint8_t i = 0; i < undo_cnt; i++)
                TEST(s33_sci_undo_equal(&a.sci_undo->undo[(undo_head + i) % SCI_UNDO_CAP], &usnap[i]));
            for (uint8_t i = 0; i < redo_cnt; i++)
                TEST(s33_sci_undo_equal(&a.sci_undo->redo[(redo_head + i) % SCI_UNDO_CAP], &rsnap[i]));
            TEST(history_count(&a.history) == hist_cnt && a.history.gen == hist_gen && a.history.disabled == hist_disabled);
            for (uint32_t hi = 0; hi < hist_cnt; hi++)
                TEST(s33_history_entry_equal(history_get(&a.history, hi), &hsnap[hi]));
            TEST(a.calc.memory->count == mem_cnt && a.calc.memory->gen == mem_gen && a.calc.memory->next_id == mem_next_id);
            for (int mi = 0; mi < mem_cnt; mi++) {
                int ord = 1;
                TEST(memory_id(a.calc.memory, mi) == mid[mi] &&
                     memory_places(a.calc.memory, mi) == mpl[mi] &&
                     memory_entry_gen(a.calc.memory, mi) == megen[mi] &&
                     num_cmp(memory_get(a.calc.memory, mi), &mval[mi], &ord) == CALC_OK && ord == 0);
            }
            TEST(calc_live_bytes() == ui_baseline);
        }
        for (uint8_t i = 0; i < undo_cnt; i++) {
            num_free(&usnap[i].ans);
            if (usnap[i].has_prev_ans) num_free(&usnap[i].prev_ans);
        }
        for (uint8_t i = 0; i < redo_cnt; i++) {
            num_free(&rsnap[i].ans);
            if (rsnap[i].has_prev_ans) num_free(&rsnap[i].prev_ans);
        }
        num_free(&sci_snap.ans);
        if (sci_snap.has_prev_ans) num_free(&sci_snap.prev_ans);
        for (uint32_t hi = 0; hi < hist_cnt; hi++) {
            num_free(&hsnap[hi].exact);
            num_free(&hsnap[hi].previous);
        }
        for (int mi = 0; mi < mem_cnt; mi++) num_free(&mval[mi]);
        scientific_present(&a);
        TEST(txt_eq(a.expression, "= 32.5"));
        history_clear(&a.history);
        memory_clear(a.calc.memory);
    }

    /* Finding 7 / Gap 3: repeatable 10-expression corpus with real monotonic wall clock (< 100 ms per expression). */
    static const char *const corpus[10] = {
        "2+3", "10*20+5", "sin(30)+cos(60)", "sqrt(144)+2^8", "50%+1.5",
        "6!/120", "log(1000)+ln(1)", "3.14159*2", "(12+8)*(9-4)", "1000/8",
    };
    uint32_t (*saved_now)(void *) = a.host.now_ms;
    void *saved_ctx = a.host.ctx;
    a.host.now_ms = s33_real_now_ms;
    a.host.ctx = &w;
    uint32_t dts[10], max_ms = 0;
    for (int ci = 0; ci < 10; ci++) {
        key(&w, 27, 0);
        uint32_t t0 = pane_now_ms(&w);
        TEST(t0 > 0);
        type(&w, corpus[ci]);
        TEST(a.expression[0] == '=' && paint_at(&w, 100) && !a.failed);
        uint32_t t1 = pane_now_ms(&w);
        TEST(t1 >= t0);
        uint32_t dt = t1 - t0;
        dts[ci] = dt;
        if (dt > max_ms) max_ms = dt;
        TEST(dt < 100u);
    }
    for (int i = 0; i < 9; i++)
        for (int j = i + 1; j < 10; j++)
            if (dts[j] < dts[i]) { uint32_t tmp = dts[i]; dts[i] = dts[j]; dts[j] = tmp; }
    uint32_t med_ms = (dts[4] + dts[5]) / 2;
    {
        im_text rep = {0};
        im_add(&rep, "sci preview corpus (10 exprs): median_ms=");
        im_add_number(&rep, med_ms, 1);
        im_add(&rep, " max_ms=");
        im_add_number(&rep, max_ms, 1);
        im_add(&rep, " (budget <100ms)\n");
        im_print(rep.data);
        im_text_free(&rep);
    }
    /* Running-process engine-only sci_preview benchmark on the identical 10-expression corpus. */
    {
        enum { ENG_ITERS = 200 };
        uint32_t eng_us[10], eng_max_us = 0;
        char ebuf[NUM_TEXT_MAX];
        for (int ci = 0; ci < 10; ci++) {
            key(&w, 27, 0);
            if (a.sci.angle != ANGLE_DEG) s33_click_angle(&w);
            type(&w, corpus[ci]);
            Num pv = {0};
            TEST(sci_preview(&a.sci, NULL, ebuf, sizeof ebuf, &pv) == PREVIEW_OK);
            num_free(&pv);
            uint32_t et0 = pane_now_ms(&w);
            for (int it = 0; it < ENG_ITERS; it++) {
                pv = (Num){0};
                TEST(sci_preview(&a.sci, NULL, ebuf, sizeof ebuf, &pv) == PREVIEW_OK);
                num_free(&pv);
            }
            uint32_t et1 = pane_now_ms(&w);
            TEST(et1 >= et0);
            uint32_t us = (uint32_t)(((uint64_t)(et1 - et0) * 1000u) / ENG_ITERS);
            eng_us[ci] = us;
            if (us > eng_max_us) eng_max_us = us;
        }
        for (int i = 0; i < 9; i++)
            for (int j = i + 1; j < 10; j++)
                if (eng_us[j] < eng_us[i]) { uint32_t tmp = eng_us[i]; eng_us[i] = eng_us[j]; eng_us[j] = tmp; }
        uint32_t eng_med_us = (eng_us[4] + eng_us[5]) / 2;
        im_text rep = {0};
        im_add(&rep, "sci preview engine (10 exprs): median_us=");
        im_add_number(&rep, eng_med_us, 1);
        im_add(&rep, " max_us=");
        im_add_number(&rep, eng_max_us, 1);
        im_add(&rep, "\n");
        im_print(rep.data);
        im_text_free(&rep);
    }
    a.host.now_ms = saved_now;
    a.host.ctx = saved_ctx;
    /* Expensive expressions stay responsive and allow subsequent editing and Equals. */
    key(&w, 27, 0);
    type(&w, "1000!");
    TEST(paint_at(&w, 100) && !a.failed);
    key(&w, 27, 0);
    type(&w, "9^9999");
    TEST(paint_at(&w, 100) && !a.failed);
    key(&w, 27, 0);
    type(&w, "2+2");
    TEST(txt_eq(a.expression, "= 4"));
    type(&w, "=");
    TEST(a.sci.finished && txt_eq(a.shown, "4"));
    calculator_free(&a);
}


static void memory_entry_arith_tests(void) {
    Calculator a;
    im_window w;
    char mb[64];
    if (!calculator_init(&a, &w)) {
        TEST(false);
        return;
    }
    im_appearance prev_style = system_style;
    im_host_result (*prev_app)(void *, im_appearance *) = a.host.appearance;
    a.host.appearance = appearance;
    im_appearance_defaults(&system_style);
    system_style.transparency_enabled = true;
    a.host.clipboard_get_utf8 = read_text;
    a.host.clipboard_set_utf8 = write_text;
    a.host.announce = ca_announce;
    g_ca = (ClipAsyncTestCtx){0};
    a.clipboard_error = test_clipboard_error;
    a.clipboard_sequence = test_clipboard_sequence;
    test_clip_seq = 1u;
    a.get_monitor = pane_test_monitor;
    a.host.now_ms = test_time;
    a.schedule = schedule;
    test_mon_x = 0;
    test_mon_w = 1920;
    test_mon_h = 1080;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open && a.pane.docked);

    /* Seed duplicate values [10, 10, 20.5] with distinct places [0, 2, 1]. */
    Num n10 = num_from_i64(10), n205 = num_parse("20.5", 4);
    TEST(memory_write_places(a.calc.memory, MEM_STORE, 0, &n205, 1) == CALC_OK);
    TEST(memory_write_places(a.calc.memory, MEM_STORE, 0, &n10, 2) == CALC_OK);
    TEST(memory_write_places(a.calc.memory, MEM_STORE, 0, &n10, 0) == CALC_OK);
    num_free(&n10); num_free(&n205);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);

    /* Switch to Memory tab via public click and verify zero reflow + Remove alignment. */
    int mx = px_of_dip((a.pane.tab_rect[1].left + a.pane.tab_rect[1].right) / 2, a.dpi);
    int my = px_of_dip((a.pane.tab_rect[1].top + a.pane.tab_rect[1].bottom) / 2, a.dpi);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .x = mx, .y = my, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .x = mx, .y = my, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    TEST(a.pane.tab == PANE_TAB_MEMORY);
    pane_paint_now(&w);
    const RowItem *v205_rest = pane_find_item(&a.pane, "20.5");
    TEST(v205_rest != NULL);
    im_fixed row2_y_rest = v205_rest ? v205_rest->y : 0;

    /* Hover row 0 to reveal strip; row 2 must not move, ent is 80 DIP, Remove aligns with Clear all. */
    int hx = px_of_dip((a.pane.list_rect.left + a.pane.list_rect.right) / 2, a.dpi);
    int hy = px_of_dip(a.pane.list_rect.top + 20 * IM_ONE, a.dpi);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hx, .y = hy});
    TEST(a.pane.actions_index == 0);
    pane_paint_now(&w);
    const RowItem *ent = pane_find_item(&a.pane, "ent");
    const RowItem *v205_act = pane_find_item(&a.pane, "20.5");
    const RowItem *madd = pane_find_item(&a.pane, "Add to memory entry");
    const RowItem *msub = pane_find_item(&a.pane, "Subtract from memory entry");
    const RowItem *mcpy = pane_find_item(&a.pane, "Copy");
    const RowItem *mrem = pane_find_item(&a.pane, "Remove");
    const RowItem *v10_act = pane_find_item(&a.pane, "10");
    TEST(ent && ent->height == 80 * IM_ONE);
    TEST(v205_act && v205_act->y == row2_y_rest);
    TEST(madd && msub && mcpy && mrem && v10_act);
    if (madd && mrem && v10_act) {
        TEST(madd->height >= 32 * IM_ONE);
        TEST(v10_act->y + v10_act->height <= madd->y);
        im_fixed clear_cx = (a.pane.clear_rect.left + a.pane.clear_rect.right) / 2;
        im_fixed rem_cx = mrem->x + mrem->width / 2;
        TEST(clear_cx == rem_cx);
    }

    /* Standard: entering 1.200 + clicking row 1 M+ updates only row 1 and propagates places == 3. */
    type(&w, "1.200");
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hx, .y = hy + px_of_dip(80 * IM_ONE, a.dpi)});
    TEST(a.pane.actions_index == 1);
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    RowItem row1_add = madd ? *madd : (RowItem){0};
    pane_click_item(&w, &row1_add);
    TEST(memory_places(a.calc.memory, 1) == 3);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "11.200"));
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 0, mb, sizeof mb);
    TEST(txt_eq(mb, "10"));

    /* Copy, recall, and Remove + Ctrl+Z after arithmetic on updated row 1. */
    pane_paint_now(&w);
    mcpy = pane_find_item(&a.pane, "Copy");
    TEST(mcpy != NULL);
    if (mcpy) {
        RowItem row1_cpy = *mcpy;
        clipboard[0] = 0;
        pane_click_item(&w, &row1_cpy);
        TEST(txt_eq(clipboard, "11.2"));
    }
    /* Test recall via row 1 click outside buttons. */
    key(&w, 27, 0);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .x = hx, .y = hy + px_of_dip(80 * IM_ONE, a.dpi), .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .x = hx, .y = hy + px_of_dip(80 * IM_ONE, a.dpi), .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    TEST(txt_eq(a.shown, "11.200"));
    /* Undo via Ctrl+Z directly after pointer M+ without pane focus. */
    key(&w, 27, 0);
    type(&w, "1.200");
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hx, .y = hy + px_of_dip(80 * IM_ONE, a.dpi)});
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    if (madd) {
        row1_add = *madd;
        pane_click_item(&w, &row1_add);
    }
    calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "12.400"));
    TEST(a.pane.undo.active && !a.pane.has_focus);
    key(&w, 'Z', IM_MOD_CTRL);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "11.200") && memory_places(a.calc.memory, 1) == 3);
    /* Remove row 1 then undo restores updated 11.200 with places == 3. */
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hx, .y = hy + px_of_dip(80 * IM_ONE, a.dpi)});
    pane_paint_now(&w);
    mrem = pane_find_item(&a.pane, "Remove");
    TEST(mrem != NULL);
    if (mrem) {
        RowItem row1_rem = *mrem;
        pane_click_item(&w, &row1_rem);
    }
    TEST(a.calc.memory->count == 2);
    TEST(side_pane_undo(&w));
    TEST(a.calc.memory->count == 3 && memory_places(a.calc.memory, 1) == 3);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "11.200"));
    /* Reset row 1 back to 10.00 for deterministic subsequent assertions. */
    Num rst10 = num_from_i64(10);
    TEST(memory_replace_at(a.calc.memory, 1, &rst10, 2) == CALC_OK);
    num_free(&rst10);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);

    /* Stale-release cancellation: REAL memory mutation (without calling side_pane_on_list_mutation), theme, DPI, active. */
    key(&w, 27, 0);
    type(&w, "1.200");
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hx, .y = hy + px_of_dip(80 * IM_ONE, a.dpi)});
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    if (madd) {
        row1_add = *madd;
        pane_press_item(&w, &row1_add);
        TEST(a.pane.down_part == PANE_PART_ACTION_ADD && a.pane.down_index == 1);
        Num stale_n = num_from_i64(77);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &stale_n) == CALC_OK);
        num_free(&stale_n);
        calculator_bump_list(&a);
        /* Deliberately do NOT call side_pane_on_list_mutation(&w): release must cancel via down_gen mismatch! */
        pane_release_item(&w, &row1_add);
        calculator_format_value(&a.format, memory_get(a.calc.memory, 2), 2, mb, sizeof mb);
        TEST(txt_eq(mb, "10.00"));
        TEST(memory_remove(a.calc.memory, 0));
        calculator_bump_list(&a);
        side_pane_on_list_mutation(&w);

        pane_press_item(&w, &row1_add);
        w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
        pane_release_item(&w, &row1_add);
        calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 2, mb, sizeof mb);
        TEST(txt_eq(mb, "10.00"));

        pane_press_item(&w, &row1_add);
        w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 120});
        pane_release_item(&w, &row1_add);
        calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 2, mb, sizeof mb);
        TEST(txt_eq(mb, "10.00"));
        w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 96});

        pane_press_item(&w, &row1_add);
        w.event(&w, &(im_event){.kind = IM_WINDOW_ACTIVE_CHANGED});
        pane_release_item(&w, &row1_add);
        calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 2, mb, sizeof mb);
        TEST(txt_eq(mb, "10.00"));
    }

    /* Mixed hover + keyboard focus: focused M+ on row 1 stays active and keeps its card background ("ent"). */
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ACTION_ADD;
    a.pane.focus_index = 1;
    a.pane.actions_index = 1;
    a.pane.focus_entry_id = memory_id(a.calc.memory, 1);
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hx, .y = hy});
    TEST(a.pane.actions_index == 1 && a.pane.focus_index == 1);
    w.event(&w, &(im_event){.kind = IM_POINTER_LEAVE});
    pane_paint_now(&w);
    TEST(pane_find_item(&a.pane, "ent") != NULL);
    /* Prepending via Ctrl+M relocates focus_entry_id so Enter still updates the original row (now index 2). */
    uint64_t orig_id = a.pane.focus_entry_id;
    key(&w, 'M', IM_MOD_CTRL);
    TEST(memory_find_id(a.calc.memory, orig_id) == 2 && a.pane.focus_index == 2);
    key(&w, 13, 0);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 2), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "11.200"));
    /* Repeated keyboard-only navigation preserves M+ across Up/Down and ignores autorepeat. */
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 13, .key_repeat = true});
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = 13});
    calculator_format_value(&a.format, memory_get(a.calc.memory, 2), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "11.200"));
    key(&w, 38, 0); /* Up -> keeps PANE_PART_ACTION_ADD on row 1 */
    TEST(a.pane.focus_part == PANE_PART_ACTION_ADD && a.pane.focus_index == 1);
    key(&w, 13, 0);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "11.200"));
    key(&w, 'Z', IM_MOD_CTRL);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 1), 0, mb, sizeof mb);
    TEST(txt_eq(mb, "10"));

    /* Touch long-press lifecycle: release after hold must NOT recall; real touch taps fire M+/M-; drag cancels. */
    a.pane.has_focus = false;
    a.pane.actions_index = -1;
    a.pane.actions_pinned_touch = false;
    pane_paint_now(&w);
    key(&w, 27, 0);
    type(&w, "2");
    int t_y = px_of_dip(a.pane.list_rect.top + 28 * IM_ONE, a.dpi);
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 31, .x = hx, .y = t_y});
    TEST(a.pane.touch_holding);
    clock_ms += 550;
    w.tick(&w);
    TEST(a.pane.actions_pinned_touch && a.pane.actions_index == 0);
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 31, .x = hx, .y = t_y});
    TEST(txt_eq(a.shown, "2"));
    pane_paint_now(&w);
    /* Touch-pinned row without hover keeps its card background ("ent"). */
    TEST(pane_find_item(&a.pane, "ent") != NULL);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    if (madd) {
        RowItem t_add = *madd;
        int tx = px_of_dip(t_add.x + t_add.width / 2, a.dpi);
        int ty = px_of_dip(t_add.y + t_add.height / 2, a.dpi);
        /* Drag scroll starting on M+ and moving back before release must NOT execute M+. */
        w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 32, .x = tx, .y = ty});
        w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_id = 32, .x = tx, .y = ty + 24});
        w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_id = 32, .x = tx, .y = ty});
        w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 32, .x = tx, .y = ty});
        calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
        TEST(txt_eq(mb, "1.200"));
        /* Real touch tap on M+. */
        w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 33, .x = tx, .y = ty});
        w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 33, .x = tx, .y = ty});
    }
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "3.200"));
    pane_paint_now(&w);
    msub = pane_find_item(&a.pane, "Subtract from memory entry");
    TEST(msub != NULL);
    if (msub) {
        RowItem t_sub = *msub;
        int tx = px_of_dip(t_sub.x + t_sub.width / 2, a.dpi);
        int ty = px_of_dip(t_sub.y + t_sub.height / 2, a.dpi);
        w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 34, .x = tx, .y = ty});
        w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 34, .x = tx, .y = ty});
    }
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "1.200"));

    /* Standard after_op refusal for both M+ and M- preserves memory, gen, and undo. */
    key(&w, 27, 0);
    type(&w, "12+");
    uint64_t pre_unfin_gen = a.calc.memory->gen;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ACTION_ADD;
    a.pane.focus_index = 1;
    a.pane.actions_index = 1;
    a.pane.focus_entry_id = memory_id(a.calc.memory, 1);
    key(&w, 13, 0);
    TEST(a.calc.memory->gen == pre_unfin_gen && a.notice && txt_eq(a.notice, calc_error_text(CALC_UNFINISHED)));
    a.pane.focus_part = PANE_PART_ACTION_SUB;
    key(&w, 13, 0);
    TEST(a.calc.memory->gen == pre_unfin_gen && a.notice && txt_eq(a.notice, calc_error_text(CALC_UNFINISHED)));

    /* Scientific: unified time-ordered undo covers expression and Memory M+/M-, and error disables M+/M-. */
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    a.pane.open = true;
    a.pane.tab = PANE_TAB_MEMORY;
    a.pane.has_focus = false;
    side_pane_sync_layout(&w);
    int shx = px_of_dip((a.pane.list_rect.left + a.pane.list_rect.right) / 2, a.dpi);
    int shy = px_of_dip(a.pane.list_rect.top + 20 * IM_ONE, a.dpi);
    type(&w, "1+2=");
    type(&w, "9");
    TEST(scientific_can_undo(&a));
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = shx, .y = shy});
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    if (madd) {
        RowItem s_add = *madd;
        pane_click_item(&w, &s_add);
    }
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "10.200"));
    key(&w, 'Z', IM_MOD_CTRL);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "1.200") && a.sci.length == 1);
    type(&w, "5");
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.length == 1);
    /* Scientific recall right after M+ sits above M+ in the single history, so Undo reverses recall first then M+. */
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = shx, .y = shy});
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    if (madd) {
        RowItem s_rec_add = *madd;
        pane_click_item(&w, &s_rec_add);
    }
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "10.200"));
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .x = shx, .y = shy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .x = shx, .y = shy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    key(&w, 'Z', IM_MOD_CTRL);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "10.200"));
    key(&w, 'Z', IM_MOD_CTRL);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "1.200"));
    a.pane.has_focus = false;
    a.pane.focus_part = PANE_PART_NONE;
    if (!a.pane.docked) a.pane.open = false;
    key(&w, 27, 0);
    type(&w, "1/0=");
    a.pane.open = true;
    side_pane_sync_layout(&w);
    TEST(a.pane.open && side_pane_memory_arith_disabled(&a));
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = shx, .y = shy});
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    if (madd) {
        RowItem s_dis_add = *madd;
        pane_click_item(&w, &s_dis_add);
    }
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "1.200"));

    /* Paint Light, Dark, and all 4 High Contrast themes verifying disabled/enabled ink, order, bounds, and Copy. */
    static const uint32_t hc_pal[4][4] = {
        {0xff202020u, 0xffffffffu, 0xffffffffu, 0xff8ee3f0u}, /* Aquatic */
        {0xfffffaefu, 0xff3d3d3du, 0xff202020u, 0xff903909u}, /* Desert */
        {0xff2d3236u, 0xffffffffu, 0xffffffffu, 0xffa1bfdeu}, /* Dusk */
        {0xff000000u, 0xffffffffu, 0xffffff00u, 0xffd6b4fdu}, /* Night sky */
    };
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ACTION_ADD;
    a.pane.focus_index = 0;
    a.pane.actions_index = 0;
    a.pane.focus_entry_id = memory_id(a.calc.memory, 0);
    for (int tmode = 0; tmode < 6; tmode++) {
        if (tmode == 0) {
            a.theme = FORCE_LIGHT;
        } else if (tmode == 1) {
            a.theme = FORCE_DARK;
        } else {
            a.theme = FOLLOW_SYSTEM;
            im_appearance_defaults(&system_style);
            system_style.palette.theme = IM_CONTRAST;
            system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = hc_pal[tmode - 2][0];
            system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = hc_pal[tmode - 2][1];
            system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = hc_pal[tmode - 2][2];
            system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = hc_pal[tmode - 2][3];
        }
        w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
        verify_memory_strip_invariants(&w, 0, true, false);
        if (tmode >= 2) {
            /* Prove all 4 High Contrast palettes at 200% DPI + text_scale=200. */
            int prev_dpi = a.dpi, prev_w = a.width, prev_h = a.height;
            uint32_t prev_ts = system_style.text_scale_percent;
            system_style.text_scale_percent = 200;
            a.width = (prev_w * 192 + 48) / 96;
            a.height = (prev_h * 192 + 48) / 96;
            w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
            w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 192});
            verify_memory_strip_invariants(&w, 0, true, false);
            system_style.text_scale_percent = prev_ts;
            a.width = prev_w;
            a.height = prev_h;
            w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
            w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = prev_dpi});
        }
    }
    /* Copy remains usable even while Scientific error disables M+/M-. */
    clipboard[0] = 0;
    pane_paint_now(&w);
    mcpy = pane_find_item(&a.pane, "Copy");
    TEST(mcpy != NULL);
    if (mcpy) {
        RowItem s_dis_cpy = *mcpy;
        pane_click_item(&w, &s_dis_cpy);
        TEST(txt_eq(clipboard, "1.2"));
    }
    im_appearance_defaults(&system_style);
    system_style.transparency_enabled = true;
    a.theme = FORCE_DARK;
    w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});

    /* Programmer signed/unsigned 8/16/32/64-bit matrix, error refusal, and competing narrowing undo. */
    TEST(calculator_switch(&w, PROGRAMMER_PAGE));
    a.pane.open = true;
    a.pane.tab = PANE_TAB_MEMORY;
    static const struct { int bits; bool sig; uint64_t val; const char *want; } pmat[8] = {
        {8,  true,  0xFEu,                 "3.200"},               /* 1.2 - (-2) */
        {8,  false, 0xFEu,                 "\xE2\x88\x92" "250.800"}, /* 3.2 - 254 */
        {16, true,  0xFFFFu,               "\xE2\x88\x92" "249.800"}, /* -250.8 - (-1) */
        {16, false, 0x000Au,               "\xE2\x88\x92" "259.800"}, /* -249.8 - 10 */
        {32, true,  0xFFFFFFFEu,           "\xE2\x88\x92" "257.800"}, /* -259.8 - (-2) */
        {32, false, 0x00000002u,           "\xE2\x88\x92" "259.800"}, /* -257.8 - 2 */
        {64, true,  0xFFFFFFFFFFFFFFFFULL, "\xE2\x88\x92" "258.800"}, /* -259.8 - (-1) */
        {64, false, 0x0000000000000001ULL, "\xE2\x88\x92" "259.800"}, /* -258.8 - 1 */
    };
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ACTION_SUB;
    a.pane.focus_index = 0;
    a.pane.actions_index = 0;
    a.pane.focus_entry_id = memory_id(a.calc.memory, 0);
    for (int pm = 0; pm < 8; pm++) {
        a.prog.bits = pmat[pm].bits;
        a.prog.is_signed = pmat[pm].sig;
        a.prog.value = pmat[pm].val;
        key(&w, 13, 0);
        calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
        TEST(txt_eq(mb, pmat[pm].want));
    }
    /* Programmer error disables M+/M- and leaves memory unchanged. */
    a.pane.has_focus = false;
    a.pane.focus_part = PANE_PART_NONE;
    if (!a.pane.docked) a.pane.open = false;
    key(&w, 27, 0);
    type(&w, "1/0=");
    a.pane.open = true;
    side_pane_sync_layout(&w);
    TEST(side_pane_memory_arith_disabled(&a));
    uint64_t pg_err = a.calc.memory->gen;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ACTION_ADD;
    a.pane.focus_index = 0;
    a.pane.actions_index = 0;
    a.pane.focus_entry_id = memory_id(a.calc.memory, 0);
    key(&w, 13, 0);
    TEST(a.calc.memory->gen == pg_err);
    /* Competing Programmer narrowing undo yields to recent pointer M+ Ctrl+Z. */
    a.pane.has_focus = false;
    a.pane.focus_part = PANE_PART_NONE;
    if (!a.pane.docked) a.pane.open = false;
    key(&w, 27, 0);
    a.pane.open = true;
    side_pane_sync_layout(&w);
    TEST(!side_pane_memory_arith_disabled(&a));
    a.prog.bits = 64;
    a.prog.is_signed = false;
    a.prog.value = 0x101u;
    key(&w, 113, 0); /* F2 narrows 64 -> 32/etc; seed narrowing undo directly */
    a.prog_ui.undo.valid = true;
    a.prog_ui.undo.prog = a.prog;
    a.prog_ui.undo.prog.value = 0x202u;
    a.prog.value = 2u;
    a.pane.has_focus = false;
    a.pane.actions_index = 0;
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    if (madd) {
        RowItem p_add = *madd;
        pane_click_item(&w, &p_add);
    }
    TEST(a.pane.undo.active && a.pane.undo.seq > a.prog_ui.undo.seq);
    key(&w, 'Z', IM_MOD_CTRL);
    calculator_format_value(&a.format, memory_get(a.calc.memory, 0), 3, mb, sizeof mb);
    TEST(txt_eq(mb, "\xE2\x88\x92" "259.800") && a.prog.value == 2u);

    /* Full 100-entry eviction invalidates stale replace undo; repeated Enter on row 99 does 0 rebuilds (F11). */
    memory_clear(a.calc.memory);
    for (int i = 0; i < MEMORY_LIMIT; i++) {
        Num v = num_from_i64(i);
        TEST(memory_write(a.calc.memory, MEM_STORE, 0, &v) == CALC_OK);
        num_free(&v);
    }
    a.prog.value = 1u;
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ACTION_ADD;
    a.pane.focus_index = MEMORY_LIMIT - 1;
    a.pane.actions_index = MEMORY_LIMIT - 1;
    a.pane.focus_entry_id = memory_id(a.calc.memory, MEMORY_LIMIT - 1);
    key(&w, 13, 0);
    pane_paint_now(&w);
    uint32_t rb_arith = a.pane.prefix_rebuilds;
    key(&w, 13, 0);
    pane_paint_now(&w);
    TEST(a.pane.prefix_rebuilds == rb_arith && a.pane.measure_count < 25);
    TEST(a.pane.undo.active && a.pane.undo.is_replace);
    Num ev = num_from_i64(999);
    TEST(memory_write(a.calc.memory, MEM_STORE, 0, &ev) == CALC_OK);
    num_free(&ev);
    calculator_bump_list(&a);
    side_pane_on_list_mutation(&w);
    TEST(!side_pane_undo(&w) && !a.pane.undo.active);

    /* Ctrl+M prepend on lowest visible row scrolls relocated focused M+ back into view before Enter (F3). */
    TEST(a.prog.error == CALC_OK);
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    key(&w, 36, 0); /* Home: scroll back to row 0 */
    a.pane.focus_part = PANE_PART_ACTION_ADD;
    a.pane.focus_index = 4;
    a.pane.actions_index = 4;
    a.pane.focus_entry_id = memory_id(a.calc.memory, 4);
    key(&w, 'M', IM_MOD_CTRL);
    TEST(a.pane.focus_index == 5);
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd && madd->y >= a.pane.list_rect.top && madd->y + madd->height <= a.pane.list_rect.bottom);

    /* Allocation-failure sweep: M+ OOM preserves prior undo/value/gen; undo OOM retains undo and retries (F6). */
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ENTRY;
    key(&w, 36, 0); /* Home: scroll back to row 0 */
    a.pane.has_focus = false;
    a.pane.actions_index = 0;
    pane_paint_now(&w);
    mrem = pane_find_item(&a.pane, "Remove");
    TEST(mrem != NULL);
    if (mrem) {
        RowItem pre_rem = *mrem;
        pane_click_item(&w, &pre_rem); /* Seed prior Remove undo. */
    }
    TEST(a.pane.undo.active && !a.pane.undo.is_replace);
    pane_paint_now(&w);
    madd = pane_find_item(&a.pane, "Add to memory entry");
    TEST(madd != NULL);
    bool arith_ok = false;
    if (madd) {
        RowItem sweep_add = *madd;
        for (int k = 1; k <= 128; k++) {
            uint64_t g = a.calc.memory->gen;
            uint64_t eg = memory_entry_gen(a.calc.memory, 0);
            uint8_t pl = memory_places(a.calc.memory, 0);
            calc_fail_allocation(k, true);
            pane_click_item(&w, &sweep_add);
            calc_fail_allocation(0, false);
            if (a.calc.memory->gen != g) {
                TEST(a.pane.undo.active && a.pane.undo.is_replace);
                TEST(g_ca.announce_count > 0 && g_ca.last_announce[0] != 0);
                arith_ok = true;
                break;
            }
            TEST(memory_entry_gen(a.calc.memory, 0) == eg && memory_places(a.calc.memory, 0) == pl);
            TEST(a.pane.undo.active && !a.pane.undo.is_replace);
        }
    }
    TEST(arith_ok);
    /* Inject OOM during undo; verify undo stays active with "Could not undo" and retry succeeds. */
    calc_fail_allocation(1, true);
    TEST(!side_pane_undo(&w));
    calc_fail_allocation(0, false);
    TEST(a.pane.undo.active && a.notice && txt_eq(a.notice, "Could not undo"));
    TEST(side_pane_undo(&w) && !a.pane.undo.active);

    /* DPI scaling (100%..300%) + text_scale=200 + narrow overlay tall wrapped row scrolling (Down then Up). */
    TEST(calculator_switch(&w, STANDARD_PAGE));
    memory_clear(a.calc.memory);
    Num big = num_parse("123456789012345678901234567890", 30);
    for (int i = 0; i < 6; i++) TEST(memory_write(a.calc.memory, MEM_STORE, 0, &big) == CALC_OK);
    num_free(&big);
    calculator_bump_list(&a);
    test_mon_w = 320;
    test_mon_h = 481;
    a.width = 320;
    a.height = 481;
    a.pane.open = true;
    a.pane.docked = false;
    a.pane.tab = PANE_TAB_MEMORY;
    a.pane.has_focus = true;
    a.pane.focus_part = PANE_PART_ACTION_ADD;
    a.pane.focus_index = 0;
    a.pane.actions_index = 0;
    a.pane.focus_entry_id = memory_id(a.calc.memory, 0);
    system_style.text_scale_percent = 200;
    w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
    side_pane_sync_layout(&w);
    type(&w, "1");
    for (int dpi = 96; dpi <= 288; dpi += 24) {
        a.width = (320 * dpi + 48) / 96;
        a.height = (481 * dpi + 48) / 96;
        w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = dpi});
        verify_memory_strip_invariants(&w, 0, false, true);
    }
    static const int wrap_dpis[3] = {96, 192, 288};
    for (int di = 0; di < 3; di++) {
        int dpi = wrap_dpis[di];
        a.width = (320 * dpi + 48) / 96;
        a.height = (481 * dpi + 48) / 96;
        w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = dpi});
        a.pane.has_focus = true;
        a.pane.focus_part = PANE_PART_ACTION_ADD;
        a.pane.focus_index = 0;
        a.pane.actions_index = 0;
        a.pane.focus_entry_id = memory_id(a.calc.memory, 0);
        for (int s = 0; s < 5; s++) key(&w, 40, 0); /* Down */
        verify_memory_strip_invariants(&w, 5, false, false);
        for (int s = 0; s < 5; s++) key(&w, 38, 0); /* Up */
        verify_memory_strip_invariants(&w, 0, false, false);
    }

    system_style = prev_style;
    a.host.appearance = prev_app;
    calculator_free(&a);
    TEST(calc_live_bytes() == 0);
}

static void scientific_diagnostic_tests(void) {
    Calculator a;
    im_window w;
    TEST(calculator_init(&a, &w));
    a.host.appearance = appearance;
    a.host.now_ms = test_time;
    a.host.number_format = read_region;
    a.host.clipboard_get_utf8 = read_text;
    a.schedule = schedule;
    a.invalidate = collect;
    a.set_minimum = a.set_client = take_size;
    im_number_format_default(&regional);
    im_appearance_defaults(&system_style);
    dress(&w, 0);
    a.dpi = 96;
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    a.width = pages[SCIENTIFIC_PAGE].width;
    a.height = pages[SCIENTIFIC_PAGE].height;

    /* 1. Capture baseline keypad bounds (stationary keys invariant). */
    PadRect base_keys[64];
    int kcount = pad_count(PAD_SCI);
    TEST(kcount <= 64);
    for (int ki = 0; ki < kcount; ki++) TEST(calculator_bounds(&a, ki, &base_keys[ki]));

    /* 2. Paint all diagnostic categories and verify exact copy, non-overlapping bounds, stationary keys. */
    static const struct { const char *expr; const char *msg; SciDiagKind kind; } cases[] = {
        {"sin(30+)+2^3", "Enter a number after +", SCI_DIAG_MISSING_OPERAND},
        {"foo(1)", "Unknown function: foo", SCI_DIAG_UNKNOWN_FUNCTION},
        {"sin(1,2)", "sin expects 1 argument", SCI_DIAG_WRONG_ARGC},
        {"root(8,3,1/0)", "root expects 2 arguments", SCI_DIAG_WRONG_ARGC},
        {"sin(sqrt(-1))+2", "sqrt requires value \xE2\x89\xA5 0", SCI_DIAG_INVALID_DOMAIN},
        {"1+\xE2\x88\x9A(\xE2\x88\x92""4)\xC3\x97""2", "sqrt requires value \xE2\x89\xA5 0", SCI_DIAG_INVALID_DOMAIN},
        {"1+2+3+4+5+sqrt(-1)+6+7+8", "sqrt requires value \xE2\x89\xA5 0", SCI_DIAG_INVALID_DOMAIN},
    };
    for (size_t ci = 0; ci < sizeof cases / sizeof cases[0]; ci++) {
        key(&w, 27, 0);
        if (ci == 5) {
            txt_set(clipboard, sizeof clipboard, cases[ci].expr);
            key(&w, 'V', IM_MOD_CTRL);
        } else {
            type(&w, cases[ci].expr);
        }
        key(&w, 13, 0);
        TEST(!a.sci.finished && a.sci.error && a.sci.error_diag.kind == cases[ci].kind);
        TEST(txt_eq(a.shown, cases[ci].msg));
        TEST(paint_at(&w, 100));
        TEST(!calculator_enabled(&a, 2) && !calculator_enabled(&a, 3) && !calculator_enabled(&a, 4));
        for (int ki = 0; ki < kcount; ki++) {
            PadRect kr;
            TEST(calculator_bounds(&a, ki, &kr));
            TEST(kr.x == base_keys[ki].x && kr.y == base_keys[ki].y &&
                 kr.w == base_keys[ki].w && kr.h == base_keys[ki].h);
        }
        /* Verify non-overlapping sci_expr_rect and hint RowItem. */
        TEST(a.body_count >= 2);
        im_fixed expr_bot = a.body[0].y + a.body[0].height;
        TEST(expr_bot <= a.body[1].y);
    }

    /* 3. Paste refusal diagnostic notices, back-to-back notice_gen, unchanged expression/undo, valid retry. */
    key(&w, 27, 0);
    type(&w, "2+3");
    size_t undo_before = scientific_undo_count(&a);
    txt_set(clipboard, sizeof clipboard, "foo(1)");
    key(&w, 'V', IM_MOD_CTRL);
    uint32_t gen1 = a.notice_gen;
    TEST(a.notice && txt_eq(a.notice, "Unknown function: foo"));
    TEST(txt_eq(a.sci.text, "2+3") && scientific_undo_count(&a) == undo_before);
    txt_set(clipboard, sizeof clipboard, "sin(1,2)");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.notice_gen != gen1);
    TEST(a.notice && txt_eq(a.notice, "sin expects 1 argument"));
    TEST(txt_eq(a.sci.text, "2+3") && scientific_undo_count(&a) == undo_before);
    txt_set(clipboard, sizeof clipboard, "2+4");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "2+3(2+4)"));

    /* 4. Lifetime across DEG/RAD angle toggle, Undo/Redo, keyboard nav, and pointer click. */
    key(&w, 27, 0);
    type(&w, "sin(30+)+2^3");
    key(&w, 13, 0);
    TEST(a.sci.error == CALC_SYNTAX && a.sci.error_diag.kind == SCI_DIAG_MISSING_OPERAND);
    s33_click_angle(&w);
    TEST(a.sci.angle == ANGLE_RAD && a.sci.error == CALC_OK && a.sci.error_diag.kind == SCI_DIAG_NONE);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.angle == ANGLE_DEG && a.sci.error == CALC_SYNTAX &&
         a.sci.error_diag.kind == SCI_DIAG_MISSING_OPERAND && txt_eq(a.shown, "Enter a number after +") &&
         a.sci.error_pos == 7 && a.sci.caret == 7);
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.angle == ANGLE_RAD && a.sci.error == CALC_OK && a.sci.error_diag.kind == SCI_DIAG_NONE);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.sci.error == CALC_SYNTAX && a.sci.error_diag.kind == SCI_DIAG_MISSING_OPERAND);
    /* Pointer click on result clears error cleanly via sci_clear_error. */
    PadRect rb;
    TEST(calculator_bounds(&a, RESULT, &rb));
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .x = rb.x + 12, .y = rb.y + rb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .x = rb.x + 12, .y = rb.y + rb.h / 2});
    TEST(!a.sci.error && a.sci.error_diag.kind == SCI_DIAG_NONE);

    /* 5. All 48 High Contrast x DPI x live text_scale combinations with pixel-exact SDK reference. */
    static const uint32_t hc_bg[4] = {0xff202020, 0xfffffaef, 0xff2d323e, 0xff000000};
    static const uint32_t hc_fg[4] = {0xffffffff, 0xff3d3d3d, 0xffb6f6f0, 0xffffffff};
    static const uint32_t hc_hi[4] = {0xff8ee3f0, 0xff903909, 0xffa1bfde, 0xff1aebff};
    static const int ts_vals[3] = {100, 200, 225};
    static const int dpi_vals[4] = {100, 150, 200, 300};
    static const im_opentype_feature tab = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    key(&w, 27, 0);
    type(&w, "sin(30+)+2^3");
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "Enter a number after +"));
    for (int th = 0; th < 2; th++) {
        dress(&w, th);
        im_canvas cv;
        TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &cv) && !a.failed);
        int ul_min = cv.width, ul_max = -1, caret_min = cv.width;
        for (int y = 100; y < 112 && y < cv.height; y++) {
            for (int x = 300; x < cv.width; x++) {
                uint32_t px = cv.pixels[y * cv.width + x];
                int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
                if (r - g > 50 && r - b > 50) {
                    if (x < ul_min) ul_min = x;
                    if (x > ul_max) ul_max = x;
                }
            }
        }
        for (int y = 77; y < 105 && y < cv.height; y++) {
            for (int x = 370; x < cv.width; x++) {
                uint32_t px = cv.pixels[y * cv.width + x];
                int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
                if ((b - r > 50 || g - r > 50) && x < caret_min) caret_min = x;
            }
        }
        TEST(ul_max >= ul_min && (ul_max - ul_min + 1) >= 16);
        TEST(caret_min < cv.width && caret_min >= ul_max + 2);
        im_free(cv.pixels);
    }
    a.theme = FOLLOW_SYSTEM;
    int hc_combos = 0;
    for (int hi = 0; hi < 4; hi++) {
        for (int di = 0; di < 4; di++) {
            for (int ti = 0; ti < 3; ti++) {
                im_appearance_defaults(&system_style);
                system_style.palette.theme = IM_CONTRAST;
                system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = hc_bg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = hc_fg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = hc_fg[hi];
                system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = hc_hi[hi];
                system_style.text_scale_percent = (uint32_t)ts_vals[ti];
                Colors exp_c = calculator_colours(&system_style.palette, FOLLOW_SYSTEM);
                im_canvas cv;
                TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, dpi_vals[di], &cv) && !a.failed);
                TEST(a.body_count >= 2 && a.body[1].text && txt_eq(a.body[1].text, a.shown));
                TEST(a.body[1].ink == exp_c.ink);
                int inset = (7 * a.dpi + 48) / 96;
                int bx = a.body[1].x / IM_ONE + inset;
                int by = a.body[1].y / IM_ONE;
                int space = a.body[1].width / IM_ONE - 2 * inset;
                int bh = a.body[1].height / IM_ONE;
                TEST(space > 0 && bh > 0 && bx >= 0 && bx + space <= cv.width && by >= 0 && by + bh <= cv.height);
                im_allocator alloc = im_host_allocator(&a.host);
                im_text_style ref_st = calculator_style(&a, 600, true);
                ref_st.color = exp_c.ink;
                ref_st.features = &tab;
                ref_st.feature_count = 1;
                uint32_t ts = (uint32_t)ts_vals[ti];
                int box_h_dip = (bh * 96) / a.dpi;
                int max_dip = box_h_dip * 5 / 6;
                if (max_dip < 11) max_dip = 11;
                int target_dip = ts <= 100 ? 18 : (int)((im_scale_text_size(18 * IM_ONE, ts) + IM_ONE / 2) / IM_ONE);
                if (target_dip > max_dip) target_dip = max_dip;
                if (target_dip < 11) target_dip = 11;
                int expected_dip = 11;
                im_text_layout rl = {0};
                bool rl_built = false;
                for (int cand_dip = target_dip; cand_dip >= 11; cand_dip--) {
                    ref_st.font_size = ((cand_dip * a.dpi + 48) / 96) * IM_ONE;
                    if (rl_built) {
                        im_text_layout_destroy(&rl);
                        rl_built = false;
                    }
                    TEST(im_text_layout_build(&rl, alloc, a.shown, txt_len(a.shown), &ref_st));
                    rl_built = true;
                    expected_dip = cand_dip;
                    if (rl.width <= space * IM_ONE && rl.height <= bh * IM_ONE) break;
                }
                TEST(rl_built && expected_dip >= 11);
                if (di == 0 && ts == 100) TEST(expected_dip == 18);
                if (di == 0 && ts == 200) TEST(expected_dip > 18);
                int expected_px = (expected_dip * a.dpi + 48) / 96;
                TEST(a.body[1].size == expected_px);
                TEST(rl.height <= bh * IM_ONE);
                uint32_t *ref_px = im_alloc((size_t)space * bh * sizeof(uint32_t));
                TEST(ref_px);
                for (int i = 0; i < space * bh; i++) ref_px[i] = hc_bg[hi];
                im_surface rs = {.pixels = ref_px, .width = space, .height = bh, .stride = space,
                                 .scale = (float)a.dpi / 96.0f, .palette = system_style.palette};
                im_layer_ctx rlayer;
                TEST(im_layer_init(&rlayer, &rs, alloc, (size_t)space * bh * sizeof(uint32_t) * 2));
                int rx = space * IM_ONE - rl.width;
                if (rx < 0) rx = 0;
                int ry = (bh * IM_ONE - rl.height) / 2;
                if (rl.line_count) {
                    int bl = rl.lines[0].baseline;
                    int asc = (bl + IM_ONE / 2) / IM_ONE;
                    int desc = (rl.height - bl + IM_ONE / 2) / IM_ONE;
                    ry = ((bh + asc - desc) / 2) * IM_ONE - bl;
                }
                TEST(im_text_layout_draw(&rs, alloc, &rl, &ref_st, rx, ry));
                im_layer_destroy(&rlayer);
                int mismatches = 0;
                for (int y = 0; y < bh; y++) {
                    for (int x = 0; x < space; x++) {
                        uint32_t got = cv.pixels[(by + y) * cv.width + (bx + x)] & 0x00ffffffu;
                        uint32_t exp = ref_px[y * space + x] & 0x00ffffffu;
                        if (got != exp) mismatches++;
                    }
                }
                TEST(mismatches == 0);
                im_free(ref_px);
                im_text_layout_destroy(&rl);
                im_free(cv.pixels);
                hc_combos++;
            }
        }
    }
    TEST(hc_combos == 48);

    /* 6. Long localized hint: shrink to 11 DIP, keyboard/pointer/touch scroll, rail movement, trailing text pixels,
     *    and tap dismissal resetting scroll and overflow. */
    im_appearance_defaults(&system_style);
    dress(&w, 0);
    a.dpi = 96;
    a.width = pages[SCIENTIFIC_PAGE].width;
    a.height = pages[SCIENTIFIC_PAGE].height;
    key(&w, 27, 0);
    type(&w, "sin(30+)+2^3");
    key(&w, 13, 0);
    txt_set(a.shown, sizeof a.shown,
            "Factorial requires whole number \xE2\x89\xA5 0 (please enter a very long localized hint value here so that it overflows at eleven pixels)");
    a.overflow = 0;
    a.show_leading = true;
    im_canvas cv_lead, cv_trail;
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &cv_lead) && !a.failed);
    TEST(a.body_count >= 2 && a.body[1].size == 11 && a.overflow > 0 && a.scroll == a.overflow);
    size_t saved_caret_ov = a.sci.caret;
    PadRect hrb;
    TEST(calculator_bounds(&a, RESULT, &hrb));
    /* Keyboard Ctrl+Shift+Right / End / Left / Home scroll hint without dismissing error or moving caret. */
    key(&w, 39, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.sci.error == CALC_SYNTAX && a.sci.caret == saved_caret_ov && a.scroll < a.overflow);
    key(&w, 35, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.sci.error == CALC_SYNTAX && a.scroll == 0);
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &cv_trail) && !a.failed);
    /* Verify 2 px accent rail thumb moved right and hint text pixels differ between start and end. */
    int rail_y = hrb.y + hrb.h - 1;
    int lead_thumb = -1, trail_thumb = -1, text_diffs = 0;
    for (int x = hrb.x + 7; x < hrb.x + hrb.w - 7; x++) {
        uint32_t pl = cv_lead.pixels[rail_y * cv_lead.width + x];
        uint32_t pt = cv_trail.pixels[rail_y * cv_trail.width + x];
        if ((int)(pl & 255) - (int)((pl >> 16) & 255) > 50 && lead_thumb < 0) lead_thumb = x;
        if ((int)(pt & 255) - (int)((pt >> 16) & 255) > 50 && trail_thumb < 0) trail_thumb = x;
    }
    for (int y = hrb.y + 4; y < hrb.y + hrb.h - 4; y++)
        for (int x = hrb.x + 7; x < hrb.x + hrb.w - 7; x++)
            if (cv_lead.pixels[y * cv_lead.width + x] != cv_trail.pixels[y * cv_trail.width + x]) text_diffs++;
    TEST(lead_thumb >= 0 && trail_thumb > lead_thumb + 10 && text_diffs > 100);
    im_free(cv_lead.pixels);
    im_free(cv_trail.pixels);
    key(&w, 37, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.sci.error == CALC_SYNTAX && a.scroll > 0);
    key(&w, 36, IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.sci.error == CALC_SYNTAX && a.scroll == a.overflow);
    /* Mouse drag scrolls without dismissing error. */
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_kind = IM_POINTER_KIND_MOUSE,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .pointer_id = 1,
                            .x = hrb.x + hrb.w / 2, .y = hrb.y + hrb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .pointer_kind = IM_POINTER_KIND_MOUSE,
                            .pointer_id = 1, .x = hrb.x + hrb.w / 2 - 120, .y = hrb.y + hrb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_kind = IM_POINTER_KIND_MOUSE,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .pointer_id = 1,
                            .x = hrb.x + hrb.w / 2 - 120, .y = hrb.y + hrb.h / 2});
    im_fixed after_mouse = a.scroll;
    TEST(a.sci.error == CALC_SYNTAX && after_mouse < a.overflow);
    /* Touch drag scrolls back without dismissing error. */
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_kind = IM_POINTER_KIND_TOUCH,
                            .pointer_id = 9, .x = hrb.x + hrb.w / 2, .y = hrb.y + hrb.h / 2});
    w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_kind = IM_POINTER_KIND_TOUCH,
                            .pointer_id = 9, .x = hrb.x + hrb.w / 2 + 60, .y = hrb.y + hrb.h / 2});
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_kind = IM_POINTER_KIND_TOUCH,
                            .pointer_id = 9, .x = hrb.x + hrb.w / 2 + 60, .y = hrb.y + hrb.h / 2});
    TEST(a.sci.error == CALC_SYNTAX && a.scroll > after_mouse);
    /* Short tap dismisses error and resets scroll/overflow. */
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_kind = IM_POINTER_KIND_MOUSE,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .pointer_id = 2,
                            .x = hrb.x + hrb.w / 2, .y = hrb.y + hrb.h / 2});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_kind = IM_POINTER_KIND_MOUSE,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .pointer_id = 2,
                            .x = hrb.x + hrb.w / 2, .y = hrb.y + hrb.h / 2});
    TEST(!a.sci.error && a.scroll == 0 && a.overflow == 0);

    /* 7. Deterministic CALC_MEMORY rollback (unconditional state assertions + hit_oom > 0 for every op). */
    key(&w, 27, 0);
    type(&w, "sin(30+)+2^3");
    key(&w, 13, 0);
    s33_click_angle(&w); /* RAD, clears error */
    key(&w, 'Z', IM_MOD_CTRL); /* back to DEG + error, with reachable undo AND redo stacks */
    TEST(a.sci.error == CALC_SYNTAX && a.sci.angle == ANGLE_DEG && a.sci.error_diag.kind == SCI_DIAG_MISSING_OPERAND);
    TEST(scientific_undo_count(&a) > 0 && scientific_redo_count(&a) > 0);
    size_t uc_diag = scientific_undo_count(&a), rc_diag = scientific_redo_count(&a);
    size_t ep_diag = a.sci.error_pos, ct_diag = a.sci.caret;
    size_t hc_diag = history_count(&a.history);
    uint64_t hg_diag = a.history.gen;
    SciDiagDetail saved_diag = a.sci.error_diag;
    char saved_shown[sizeof a.shown], saved_text[SCI_MAX_EXPRESSION + 1], saved_disp[NUM_TEXT_MAX];
    txt_set(saved_shown, sizeof saved_shown, a.shown);
    txt_set(saved_text, sizeof saved_text, a.sci.text);
    txt_set(saved_disp, sizeof saved_disp, a.sci.display);
    for (int op = 0; op < 4; op++) {
        int hit_oom = 0;
        for (int fail = 1; fail <= 16; fail++) {
            a.notice = NULL;
            calc_fail_allocation(fail, true);
            if (op == 0) key(&w, 'Z', IM_MOD_CTRL);
            else if (op == 1) key(&w, 'Y', IM_MOD_CTRL);
            else if (op == 2) s33_click_angle(&w);
            else key(&w, 13, 0);
            calc_fail_allocation(0, false);
            if (a.notice && txt_eq(a.notice, calc_error_text(CALC_MEMORY))) {
                hit_oom++;
                TEST(a.sci.error == CALC_SYNTAX && a.sci.angle == ANGLE_DEG);
                TEST(scientific_undo_count(&a) == uc_diag && scientific_redo_count(&a) == rc_diag);
                TEST(a.sci.error_pos == ep_diag && a.sci.caret == ct_diag);
                TEST(history_count(&a.history) == hc_diag && a.history.gen == hg_diag);
                TEST(txt_eq(a.sci.text, saved_text) && txt_eq(a.sci.display, saved_disp));
                TEST(sci_diag_eq_std(&a.sci.error_diag, &saved_diag) && txt_eq(a.shown, saved_shown));
            } else {
                /* Restore exact baseline when allocation failure index fell past the op's allocations. */
                while (a.sci.angle != ANGLE_DEG) s33_click_angle(&w);
                key(&w, 27, 0);
                type(&w, "sin(30+)+2^3");
                key(&w, 13, 0);
                s33_click_angle(&w);
                key(&w, 'Z', IM_MOD_CTRL);
                uc_diag = scientific_undo_count(&a);
                rc_diag = scientific_redo_count(&a);
                hg_diag = a.history.gen;
            }
        }
        TEST(hit_oom > 0);
    }
    /* Retry without OOM succeeds cleanly. */
    key(&w, 'Y', IM_MOD_CTRL);
    TEST(a.sci.angle == ANGLE_RAD && a.sci.error == CALC_OK && a.sci.error_diag.kind == SCI_DIAG_NONE);

    /* 8. Generic paste refusal maps CALC_SYNTAX/SCI_DIAG_NONE to "Invalid input" and restores diagnostic on expiry.
     *    Unfinished function paste matches Equals contextual diagnostic. */
    key(&w, 27, 0);
    type(&w, "sin(30+)+2^3");
    key(&w, 13, 0);
    size_t ug6 = scientific_undo_count(&a), rg6 = scientific_redo_count(&a);
    txt_set(clipboard, sizeof clipboard, "\x01");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.notice && txt_eq(a.notice, "Invalid input"));
    TEST(a.sci.error == CALC_SYNTAX && txt_eq(a.sci.text, "sin(30+)+2^3") &&
         scientific_undo_count(&a) == ug6 && scientific_redo_count(&a) == rg6);
    clock_ms += 1300;
    calculator_tick(&w);
    TEST(!a.notice && txt_eq(a.shown, "Enter a number after +"));
    txt_set(clipboard, sizeof clipboard, "sin(");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.notice && txt_eq(a.notice, "Enter a value for sin()"));
    TEST(a.sci.error == CALC_SYNTAX && txt_eq(a.sci.text, "sin(30+)+2^3"));
    txt_set(clipboard, sizeof clipboard, "root(");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.notice && txt_eq(a.notice, "Enter a value for root()"));
    TEST(a.sci.error == CALC_SYNTAX && txt_eq(a.sci.text, "sin(30+)+2^3"));
    clock_ms += 1300;
    calculator_tick(&w);
    TEST(!a.notice && txt_eq(a.shown, "Enter a number after +"));

    /* 9. Desmos-style inline recovery (Findings 1 & 10) + visible caret tracks editable caret on foo(1)+2^3. */
    while (a.sci.angle != ANGLE_DEG) s33_click_angle(&w);
    key(&w, 27, 0);
    type(&w, "sin(30+)+2^3");
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "Enter a number after +"));
    type(&w, "0");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "8.5"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(!a.sci.finished && txt_eq(a.sci.text, "sin(30+0)+2^3"));

    key(&w, 27, 0);
    type(&w, "foo(1)+2^3");
    key(&w, 13, 0);
    TEST(a.sci.error == CALC_SYNTAX && a.sci.caret == 3 && txt_eq(a.shown, "Unknown function: foo"));
    {
        im_canvas cv_foo;
        dress(&w, 0);
        TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &cv_foo) && !a.failed);
        int cmin = cv_foo.width;
        for (int y = 77; y < 105 && y < cv_foo.height; y++) {
            for (int x = 300; x < cv_foo.width; x++) {
                uint32_t px = cv_foo.pixels[y * cv_foo.width + x];
                int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
                if ((b - r > 50 || g - r > 50) && x < cmin) cmin = x;
            }
        }
        /* Caret after "foo" sits well left of "+2^3" (around x=375..405), never clamped at right edge. */
        TEST(cmin < cv_foo.width - 50);
        im_free(cv_foo.pixels);
    }
    key(&w, 8, 0);
    key(&w, 8, 0);
    key(&w, 8, 0);
    type(&w, "abs");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "9"));

    key(&w, 27, 0);
    type(&w, "sqrt(-1)+2");
    key(&w, 13, 0);
    TEST(a.sci.error == CALC_INVALID && txt_eq(a.shown, "sqrt requires value \xE2\x89\xA5 0"));
    key(&w, 8, 0);
    key(&w, 8, 0);
    type(&w, "9");
    key(&w, 13, 0);
    TEST(a.sci.finished && txt_eq(a.shown, "5"));

    /* 10. Oversized offending span at 225% text scale keeps painted caret inside viewport and hit-testing works. */
    key(&w, 27, 0);
    type(&w, "abcdefghijklmnopqrstuvwxyzabcdefghijklmn(1)+2^3");
    key(&w, 13, 0);
    TEST(a.sci.error == CALC_SYNTAX && a.sci.caret == 40);
    system_style.text_scale_percent = 225;
    im_canvas cv_long;
    TEST(s33_paint_canvas(&w, pages[SCIENTIFIC_PAGE].width, 100, &cv_long) && !a.failed);
    int long_caret = -1;
    for (int y = 77; y < 105 && y < cv_long.height; y++) {
        for (int x = 16; x < cv_long.width - 16; x++) {
            uint32_t px = cv_long.pixels[y * cv_long.width + x];
            int r = (int)((px >> 16) & 255), g = (int)((px >> 8) & 255), b = (int)(px & 255);
            if (b - r > 50 || g - r > 50) { long_caret = x; break; }
        }
        if (long_caret >= 0) break;
    }
    TEST(long_caret >= 16 && long_caret <= cv_long.width - 16);
    im_free(cv_long.pixels);
    /* Click in scrolled expression row places caret and dismisses error. */
    PadRect rb10;
    TEST(calculator_bounds(&a, RESULT, &rb10));
    int top10 = (standard_top(&a) * a.dpi + 48) / 96;
    int cy10 = top10 + (rb10.y - top10) / 2;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 3, .x = 120, .y = cy10});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                            .pointer_id = 3, .x = 120, .y = cy10});
    TEST(!a.sci.error && a.sci.caret > 0 && a.sci.caret < 40);
    size_t clicked_caret = a.sci.caret;
    char before_click_ins[SCI_MAX_EXPRESSION + 1];
    txt_set(before_click_ins, sizeof before_click_ins, a.sci.text);
    type(&w, "X");
    TEST(a.sci.caret == clicked_caret + 1 && a.sci.text[clicked_caret] == 'X' &&
         memcmp(a.sci.text, before_click_ins, clicked_caret) == 0 &&
         txt_eq(a.sci.text + clicked_caret + 1, before_click_ins + clicked_caret));
    system_style.text_scale_percent = 100;

    /* 11. Live DPI switch, live text_scale, notice/expiry, and diagnostic redraw parity. */
    dress(&w, 0);
    a.dpi = 96;
    a.width = pages[SCIENTIFIC_PAGE].width;
    a.height = pages[SCIENTIFIC_PAGE].height;
    int dpis[] = {96, 144, 192, 96};
    uint32_t scales[] = {100, 175, 225, 100};
    for (size_t di = 0; di < sizeof dpis / sizeof dpis[0]; di++) {
        key(&w, 27, 0);
        type(&w, "sin(30+)+2^3");
        key(&w, 13, 0);
        a.dpi = dpis[di];
        a.width = (pages[SCIENTIFIC_PAGE].width * dpis[di] + 48) / 96;
        a.height = (pages[SCIENTIFIC_PAGE].height * dpis[di] + 48) / 96;
        system_style.text_scale_percent = scales[di];
        w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = (unsigned)dpis[di]});
        w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
        im_canvas kept, fresh;
        kept = (im_canvas){.width = a.width, .height = a.height, .scale = (float)dpis[di] / 96.0f};
        size_t bsz = (size_t)kept.width * kept.height * sizeof(uint32_t);
        kept.pixels = im_alloc(bsz);
        fresh = kept;
        fresh.pixels = im_alloc(bsz);
        TEST(kept.pixels && fresh.pixels);
        kept.full_redraw = fresh.full_redraw = true;
        w.paint(&w, &kept);
        TEST(!a.failed && !calculator_enabled(&a, 2) && !calculator_enabled(&a, 3) && !calculator_enabled(&a, 4));
        kept.full_redraw = false;
        /* Paste-refusal notice and expiry parity against full repaint. */
        txt_set(clipboard, sizeof clipboard, "\x01");
        part_count = 0;
        key(&w, 'V', IM_MOD_CTRL);
        redraw(&w, &kept, &fresh, true);
        clock_ms += 1300;
        part_count = 0;
        calculator_tick(&w);
        redraw(&w, &kept, &fresh, true);
        /* Correction, undo, redo parity. */
        part_count = 0;
        type(&w, "0");
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        key(&w, 'Z', IM_MOD_CTRL);
        redraw(&w, &kept, &fresh, true);
        part_count = 0;
        key(&w, 'Y', IM_MOD_CTRL);
        redraw(&w, &kept, &fresh, true);
        im_free(kept.pixels);
        im_free(fresh.pixels);
    }
    system_style.text_scale_percent = 100;
    a.dpi = 96;
    a.width = pages[SCIENTIFIC_PAGE].width;
    a.height = pages[SCIENTIFIC_PAGE].height;

    calculator_free(&a);
}


static const RowItem *pc_find_carry(const Calculator *a) {
    for (int i = 0; i < a->body_count; i++) {
        const RowItem *it = &a->body[i];
        if (it->text && (txt_eq(it->text, "Carry 0") || txt_eq(it->text, "Carry 1"))) return it;
    }
    return NULL;
}

static bool pc_rects_overlap(PadRect a, PadRect b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static im_alloc_fn pc_orig_alloc;
static int pc_fail_countdown;
static int pc_fail_hits;
static void *pc_fail_host_alloc(void *ctx, size_t bytes) {
    if (pc_fail_countdown > 0 && --pc_fail_countdown == 0) {
        pc_fail_hits++;
        return NULL;
    }
    return pc_orig_alloc(ctx, bytes);
}

static bool pc_paint(im_window *w, int dpi_pct, im_canvas *out) {
    Calculator *a = w->user;
    uint32_t ts = system_style.text_scale_percent ? system_style.text_scale_percent : 100;
    a->dpi = (96 * dpi_pct + 50) / 100;
    FirstRow row;
    if (!calculator_row(a, PROGRAMMER_PAGE, 400, ts, &row)) return false;
    int base_h = pages[PROGRAMMER_PAGE].height + row.extra + programmer_extra_height_for(a, row.min_width, ts);
    int cw = (row.min_width * dpi_pct + 50) / 100;
    int ch = (base_h * dpi_pct + 50) / 100;
    a->width = cw;
    a->height = ch;
    *out = (im_canvas){.width = cw, .height = ch, .scale = (float)dpi_pct / 100.0f, .full_redraw = true};
    out->pixels = im_alloc((size_t)cw * ch * sizeof(uint32_t));
    if (!out->pixels) return false;
    w->paint(w, out);
    return true;
}

static void pc_expect_rendered(im_window *w, Calculator *a, bool exp_carry) {
    im_canvas cv;
    TEST(a->prog.carry == exp_carry);
    TEST(pc_paint(w, 100, &cv) && !a->failed);
    const RowItem *ci = pc_find_carry(a);
    TEST(ci && ci->control == NO_CONTROL && txt_eq(ci->text, exp_carry ? "Carry 1" : "Carry 0") &&
         ci->weight == (exp_carry ? 600 : 400));
    if (a->prog_ui.bits_view) {
        PadRect br;
        TEST(programmer_bounds(a, PROG_BIT_BASE, &br) && br.y + br.h <= a->height);
    } else {
        PadRect kr;
        TEST(programmer_bounds(a, 35, &kr) && kr.y + kr.h <= a->height);
    }
    im_free(cv.pixels);
}

static void programmer_carry_indicator_tests(void) {
    Calculator a;
    im_window w;
    TEST(calculator_init(&a, &w));
    a.host.appearance = appearance;
    a.host.now_ms = s33_now_ms;
    a.host.clipboard_get_utf8 = read_text;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_sequence = test_clipboard_sequence;
    a.schedule = schedule;
    a.invalidate = collect;
    a.set_minimum = a.set_client = take_size;
    im_appearance_defaults(&system_style);
    dress(&w, 0);
    clock_ms = 0;
    TEST(calculator_switch(&w, PROGRAMMER_PAGE));

    /* 1. Rendered Carry 0 / Carry 1 transitions across ADD, SUB, SHL, SHR, menu Asr, ROL, ROR, menu RCL, menu RCR,
     *    chained ops, repeated =, zero-count ops, CE vs error-clearing CE, C, bit toggles, base/word/signed changes. */
    key(&w, 116, 0); /* HEX */
    for (int i = 0; i < 3; i++) key(&w, 113, 0); /* BYTE */
    click(&w, PROG_SIGNED); /* Unsigned */
    im_canvas cv;
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    const RowItem *ci = pc_find_carry(&a);
    TEST(ci && ci->control == NO_CONTROL && txt_eq(ci->text, "Carry 0") && ci->weight == 400);
    PadRect r_keys0, r_bits0, r_sig0, r_word0;
    TEST(programmer_bounds(&a, PROG_VIEW_KEYS, &r_keys0) && programmer_bounds(&a, PROG_VIEW_BITS, &r_bits0) &&
         programmer_bounds(&a, PROG_SIGNED, &r_sig0) && programmer_bounds(&a, PROG_WORD_SIZE, &r_word0));
    im_free(cv.pixels);

    type(&w, "FF+1=");
    TEST(a.prog.value == 0 && a.prog.carry);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    ci = pc_find_carry(&a);
    TEST(ci && ci->control == NO_CONTROL && txt_eq(ci->text, "Carry 1") && ci->weight == 600);
    PadRect r_keys1, r_bits1, r_sig1, r_word1;
    TEST(programmer_bounds(&a, PROG_VIEW_KEYS, &r_keys1) && programmer_bounds(&a, PROG_VIEW_BITS, &r_bits1) &&
         programmer_bounds(&a, PROG_SIGNED, &r_sig1) && programmer_bounds(&a, PROG_WORD_SIZE, &r_word1));
    /* Stationary neighbouring rectangles across Carry 0 <-> Carry 1 in Keypad view. */
    TEST(r_keys0.x == r_keys1.x && r_keys0.w == r_keys1.w && r_bits0.x == r_bits1.x && r_bits0.w == r_bits1.w &&
         r_sig0.x == r_sig1.x && r_sig0.w == r_sig1.w && r_word0.x == r_word1.x && r_word0.w == r_word1.w);
    /* Non-interactive Carry click changes nothing. */
    {
        PadRect cr = {ci->x / IM_ONE, ci->y / IM_ONE, ci->width / IM_ONE, ci->height / IM_ONE};
        TEST(!pc_rects_overlap(cr, r_keys1) && !pc_rects_overlap(cr, r_bits1) &&
             !pc_rects_overlap(cr, r_sig1) && !pc_rects_overlap(cr, r_word1));
        TEST(programmer_hit(&a, cr.x + cr.w / 2, cr.y + cr.h / 2) == NO_CONTROL);
        w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                .x = cr.x + cr.w / 2, .y = cr.y + cr.h / 2});
        w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY,
                                .x = cr.x + cr.w / 2, .y = cr.y + cr.h / 2});
        TEST(a.prog.value == 0 && a.prog.carry && !a.prog.is_signed && a.prog.bits == 8);
    }
    im_free(cv.pixels);

    /* Bits view stationary check across Carry 1 <-> Carry 0. */
    click(&w, PROG_VIEW_BITS);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    ci = pc_find_carry(&a);
    TEST(ci && txt_eq(ci->text, "Carry 1") && ci->weight == 600);
    PadRect br_sig1, br_word1;
    TEST(programmer_bounds(&a, PROG_SIGNED, &br_sig1) && programmer_bounds(&a, PROG_WORD_SIZE, &br_word1));
    im_free(cv.pixels);
    key(&w, 27, 0);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    ci = pc_find_carry(&a);
    TEST(ci && txt_eq(ci->text, "Carry 0") && ci->weight == 400);
    PadRect br_sig0, br_word0;
    TEST(programmer_bounds(&a, PROG_SIGNED, &br_sig0) && programmer_bounds(&a, PROG_WORD_SIZE, &br_word0));
    TEST(br_sig0.x == br_sig1.x && br_sig0.w == br_sig1.w && br_word0.x == br_word1.x && br_word0.w == br_word1.w);
    im_free(cv.pixels);
    click(&w, PROG_VIEW_KEYS);

    /* Menu-driven RCL and RCR with pending stationary check + zero-count RCL 0. */
    type(&w, "FF+1=");
    TEST(a.prog.carry && a.prog.value == 0);
    TEST(programmer_menu_open(&w, PROG_MENU_ROL, 30, 0, true));
    key(&w, 40, 0);
    key(&w, 13, 0); /* RCL */
    TEST(a.prog.pending == PROG_OP_RCL && a.prog.carry);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    ci = pc_find_carry(&a);
    TEST(ci && txt_eq(ci->text, "Carry 1") && ci->weight == 600);
    im_free(cv.pixels);
    type(&w, "1=");
    TEST(a.prog.value == 1 && !a.prog.carry);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    ci = pc_find_carry(&a);
    TEST(ci && txt_eq(ci->text, "Carry 0") && ci->weight == 400);
    im_free(cv.pixels);

    TEST(programmer_menu_open(&w, PROG_MENU_ROR, 31, 0, true));
    TEST(a.prog_ui.menu->menu.levels[0]->menu.focus == 1);
    key(&w, 13, 0); /* RCR (checked item focused) */
    type(&w, "1=");
    TEST(a.prog.value == 0 && a.prog.carry);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    ci = pc_find_carry(&a);
    TEST(ci && txt_eq(ci->text, "Carry 1") && ci->weight == 600);
    im_free(cv.pixels);

    /* Zero-count RCL 0 preserves value and Carry 1. */
    TEST(programmer_menu_open(&w, PROG_MENU_ROL, 30, 0, true));
    TEST(a.prog_ui.menu->menu.levels[0]->menu.focus == 1);
    key(&w, 13, 0);
    type(&w, "0=");
    TEST(a.prog.value == 0);
    pc_expect_rendered(&w, &a, true);

    /* Direct rendered subtraction borrow, logical shifts, and ordinary rotations. */
    key(&w, 27, 0);
    type(&w, "0-1=");
    TEST(a.prog.value == 0xFFu);
    pc_expect_rendered(&w, &a, true);
    type(&w, "5-2=");
    TEST(a.prog.value == 3u);
    pc_expect_rendered(&w, &a, false);
    key(&w, 27, 0);
    type(&w, "80<1=");
    TEST(a.prog.value == 0);
    pc_expect_rendered(&w, &a, true);
    type(&w, "40<1=");
    TEST(a.prog.value == 0x80u);
    pc_expect_rendered(&w, &a, false);
    key(&w, 27, 0);
    type(&w, "1>1=");
    TEST(a.prog.value == 0);
    pc_expect_rendered(&w, &a, true);
    type(&w, "2>1=");
    TEST(a.prog.value == 1u);
    pc_expect_rendered(&w, &a, false);
    /* C preserves rotate_carry = true (key 30 executes RCL: 0x80 with Carry 0 -> 0x00, Carry 1). */
    key(&w, 27, 0);
    type(&w, "80");
    click(&w, 30); /* persistent RCL */
    type(&w, "1=");
    TEST(a.prog_ui.rotate_carry && a.prog.value == 0u);
    pc_expect_rendered(&w, &a, true);
    /* Restore circular mode (F4) before ordinary circular ROL/ROR assertions. */
    key(&w, 115, 0); /* F4 -> ROL/ROR */
    TEST(!a.prog_ui.rotate_carry);
    key(&w, 27, 0);
    type(&w, "80");
    click(&w, 30); /* ROL */
    type(&w, "1=");
    TEST(a.prog.value == 1u);
    pc_expect_rendered(&w, &a, true);
    click(&w, 31); /* ROR */
    type(&w, "1=");
    TEST(a.prog.value == 0x80u);
    pc_expect_rendered(&w, &a, true);
    type(&w, "2");
    click(&w, 31); /* ROR */
    type(&w, "1=");
    TEST(a.prog.value == 1u);
    pc_expect_rendered(&w, &a, false);

    /* Menu Asr on signed BYTE 0x81 -> 0xC0 (Carry 1), repeated = -> 0xE0 (Carry 0). */
    key(&w, 27, 0);
    click(&w, PROG_SIGNED); /* Signed */
    type(&w, "81");
    TEST(programmer_menu_open(&w, PROG_MENU_SHIFT_RIGHT, 9, 0, true));
    key(&w, 40, 0);
    key(&w, 13, 0); /* Asr */
    type(&w, "1=");
    TEST(a.prog.value == 0xC0u);
    pc_expect_rendered(&w, &a, true);
    key(&w, 13, 0);
    TEST(a.prog.value == 0xE0u);
    pc_expect_rendered(&w, &a, false);

    /* Ordinary CE preserves Carry 1; error recovery clears Carry 0. */
    key(&w, 27, 0);
    click(&w, PROG_SIGNED); /* Unsigned */
    type(&w, "FF+1=");
    pc_expect_rendered(&w, &a, true);
    key(&w, 0x2e, 0); /* CE */
    TEST(a.prog.value == 0);
    pc_expect_rendered(&w, &a, true);
    type(&w, "9/0=");
    TEST(a.prog.error == CALC_DIV_ZERO);
    pc_expect_rendered(&w, &a, false);
    key(&w, 0x2e, 0); /* error-clearing CE */
    TEST(a.prog.error == CALC_OK);
    pc_expect_rendered(&w, &a, false);

    /* 2. Clipboard paste (success, malformed, oversized), digit-overflow refusal, Memory recall, History recall. */
    key(&w, 27, 0);
    type(&w, "FF+1=");
    TEST(a.prog.value == 0);
    pc_expect_rendered(&w, &a, true);
    TEST(programmer_menu_open(&w, PROG_MENU_ROL, 30, 0, true));
    TEST(a.prog_ui.menu->menu.levels[0]->menu.focus == 0); /* ROL checked after F4 reset */
    key(&w, 40, 0);
    key(&w, 13, 0); /* pending RCL */
    txt_set(clipboard, sizeof clipboard, "not-a-num");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.notice && a.prog.pending == PROG_OP_RCL);
    pc_expect_rendered(&w, &a, true);
    txt_set(clipboard, sizeof clipboard, "99999999999999999999999999999");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.notice && a.prog.pending == PROG_OP_RCL);
    pc_expect_rendered(&w, &a, true);
    txt_set(clipboard, sizeof clipboard, "1");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(a.prog.value == 1 && a.prog.pending == PROG_OP_RCL);
    pc_expect_rendered(&w, &a, true);
    key(&w, 13, 0); /* 0 RCL 1 with C=1 -> 1, C=0 */
    TEST(a.prog.value == 1);
    pc_expect_rendered(&w, &a, false);

    /* Digit overflow refusal preserves operands and Carry 1. */
    key(&w, 27, 0);
    type(&w, "FF+1=");
    pc_expect_rendered(&w, &a, true);
    type(&w, "FF");
    type(&w, "F"); /* overflows BYTE */
    TEST(a.notice && a.prog.value == 0xFFu);
    pc_expect_rendered(&w, &a, true);

    /* Memory recall preserves Carry 1; Programmer history recall resets Carry 0. */
    key(&w, 27, 0);
    key(&w, 'L', IM_MOD_CTRL); /* MC */
    type(&w, "2A");
    key(&w, 'M', IM_MOD_CTRL); /* MS 42 */
    type(&w, "+D6="); /* 0x2A + 0xD6 = 0x100 -> 0, Carry 1 */
    TEST(a.prog.value == 0);
    pc_expect_rendered(&w, &a, true);
    key(&w, 'R', IM_MOD_CTRL); /* MR 0x2A preserves Carry 1 */
    TEST(a.prog.value == 0x2Au);
    pc_expect_rendered(&w, &a, true);
    TEST(history_count(&a.history) > 0);
    TEST(prog_recall(&a.prog, history_get(&a.history, 0)));
    programmer_on_recall(&a);
    pc_expect_rendered(&w, &a, false);

    /* 3. Word-narrow Ctrl+Z undo, CALC_MEMORY rollback, and v1 Store read-back restore rendered Carry 1. */
    key(&w, 27, 0);
    for (int i = 0; i < 3; i++) key(&w, 113, 0); /* BYTE -> QWORD -> DWORD -> WORD (16-bit) */
    type(&w, "FFFF+1=");
    TEST(a.prog.value == 0 && a.prog.carry && a.prog.bits == 16);
    TEST(programmer_menu_open(&w, PROG_MENU_WORD, PROG_WORD_SIZE, 0, true));
    TEST(a.prog_ui.menu->menu.levels[0]->menu.focus == 2); /* WORD checked */
    key(&w, 40, 0);
    key(&w, 13, 0); /* narrow to BYTE */
    TEST(a.prog.bits == 8 && a.prog.carry);
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.prog.bits == 16 && a.prog.carry);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    ci = pc_find_carry(&a);
    TEST(ci && txt_eq(ci->text, "Carry 1") && ci->weight == 600);
    im_free(cv.pixels);
    key(&w, 113, 0); /* WORD -> BYTE */

    /* OOM during carry-changing '=' preserves rendered Carry 0 and clean retry updates to Carry 1. */
    key(&w, 27, 0);
    type(&w, "FF+1");
    TEST(!a.prog.carry);
    int hit_oom = 0;
    for (int fail = 1; fail <= 12; fail++) {
        a.notice = NULL;
        calc_fail_allocation(fail, false);
        key(&w, 13, 0);
        calc_fail_allocation(0, false);
        if (a.notice && txt_eq(a.notice, calc_error_text(CALC_MEMORY))) {
            hit_oom++;
            TEST(!a.prog.carry && a.prog.pending == PROG_OP_ADD);
            TEST(pc_paint(&w, 100, &cv) && !a.failed);
            ci = pc_find_carry(&a);
            TEST(ci && txt_eq(ci->text, "Carry 0"));
            im_free(cv.pixels);
        } else if (a.prog.pending == PROG_OP_NONE) {
            key(&w, 27, 0);
            type(&w, "FF+1");
        }
    }
    TEST(hit_oom > 0);
    key(&w, 13, 0);
    TEST(a.prog.value == 0 && a.prog.carry);

    /* Store read-back restores rendered Carry 1. */
    {
        Store *st = store_new();
        TEST(st != NULL);
        programmer_to_store(&a, st);
        uint8_t *bytes = NULL;
        size_t len = 0;
        TEST(store_encode(st, &bytes, &len) == STORE_OK);
        Store *rt = NULL;
        TEST(store_decode(bytes, len, &rt) == STORE_OK);
        calc_free(bytes);
        Calculator b;
        im_window wb;
        TEST(calculator_init(&b, &wb));
        b.host.appearance = appearance;
        b.host.now_ms = s33_now_ms;
        dress(&wb, 0);
        TEST(calculator_switch(&wb, PROGRAMMER_PAGE));
        programmer_from_store(&b, rt);
        TEST(b.prog.carry && pc_paint(&wb, 100, &cv) && !b.failed);
        ci = pc_find_carry(&b);
        TEST(ci && txt_eq(ci->text, "Carry 1") && ci->weight == 600);
        im_free(cv.pixels);
        calculator_free(&b);
        store_free(rt);
        store_free(st);
    }

    /* 4. Live same-window DPI, text_scale (crossing wrap threshold in both directions), pane, and non-overlap checks. */
    {
        static const uint32_t ts_seq[] = {100, 125, 150, 225, 100};
        static const int dpi_seq[] = {100, 150, 200, 300, 100};
        for (size_t i = 0; i < sizeof ts_seq / sizeof ts_seq[0]; i++) {
            system_style.text_scale_percent = ts_seq[i];
            w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = (unsigned)((96 * dpi_seq[i] + 50) / 100)});
            w.event(&w, &(im_event){.kind = IM_THEME_CHANGED});
            TEST(pc_paint(&w, dpi_seq[i], &cv) && !a.failed);
            ci = pc_find_carry(&a);
            TEST(ci && ci->control == NO_CONTROL && txt_eq(ci->text, "Carry 1") && a.prog.carry);
            PadRect cr = {
                (int)(((int64_t)ci->x * a.dpi) / (96 * IM_ONE)),
                (int)(((int64_t)ci->y * a.dpi) / (96 * IM_ONE)),
                (int)(((int64_t)ci->width * a.dpi) / (96 * IM_ONE)),
                (int)(((int64_t)ci->height * a.dpi) / (96 * IM_ONE))
            };
            PadRect pk, pb, ps, pw;
            TEST(programmer_bounds(&a, PROG_VIEW_KEYS, &pk) && programmer_bounds(&a, PROG_VIEW_BITS, &pb) &&
                 programmer_bounds(&a, PROG_SIGNED, &ps) && programmer_bounds(&a, PROG_WORD_SIZE, &pw));
            TEST(!pc_rects_overlap(cr, pk) && !pc_rects_overlap(cr, pb) &&
                 !pc_rects_overlap(cr, ps) && !pc_rects_overlap(cr, pw));
            int cx = cr.x + cr.w / 2, cy = cr.y + cr.h / 2;
            TEST(programmer_hit(&a, cx, cy) == NO_CONTROL);
            im_free(cv.pixels);
        }
        /* Open/close History pane retains Carry 1. */
        key(&w, 'H', IM_MOD_ALT);
        TEST(a.pane.open && a.prog.carry);
        key(&w, 'H', IM_MOD_ALT);
        TEST(!a.pane.open && a.prog.carry);
    }

    /* 4b. Finding 1: Failed text measurement must never poison the strip width cache. */
    {
        im_appearance_defaults(&system_style);
        system_style.text_scale_percent = 150;
        a.prog_ui.strip_cache_scale = 0;
        int clean_w = 0, clean_s = 0, clean_c = 0;
        TEST(pc_paint(&w, 100, &cv) && !a.failed);
        clean_w = a.prog_ui.strip_word_w;
        clean_s = a.prog_ui.strip_signed_w;
        clean_c = a.prog_ui.strip_carry_w;
        TEST(a.prog_ui.strip_cache_scale == 150 && clean_w > 0 && clean_s > 0 && clean_c > 0);
        im_free(cv.pixels);

        int saw_miss = 0;
        pc_orig_alloc = a.host.alloc;
        a.host.alloc = pc_fail_host_alloc;
        for (int fail = 1; fail <= 16; fail++) {
            a.prog_ui.strip_cache_scale = 0;
            a.prog_ui.strip_word_w = a.prog_ui.strip_signed_w = a.prog_ui.strip_carry_w = 0;
            pc_fail_countdown = fail;
            pc_fail_hits = 0;
            int extra_fail = programmer_extra_height(&a);
            (void)extra_fail;
            pc_fail_countdown = 0;
            if (pc_fail_hits && a.prog_ui.strip_cache_scale == 0) saw_miss++;
            /* After memory recovers, repainting at the SAME scale produces exact clean widths. */
            TEST(pc_paint(&w, 100, &cv) && !a.failed);
            TEST(a.prog_ui.strip_cache_scale == 150 && a.prog_ui.strip_word_w == clean_w &&
                 a.prog_ui.strip_signed_w == clean_s && a.prog_ui.strip_carry_w == clean_c);
            im_free(cv.pixels);
        }
        a.host.alloc = pc_orig_alloc;
        TEST(saw_miss > 0);
        im_appearance_defaults(&system_style);
    }

    /* 4c. Finding 2: calculator_switch min_height matches measured wrap below 150% and at 150%. */
    {
        static const struct { uint32_t ts; int bits; bool is_signed; } cases[] = {
            {145, 64, false}, /* below 150%, Unsigned QWORD may wrap based on measured width */
            {150, 8, true}    /* at 150%, Signed BYTE */
        };
        for (size_t ci_idx = 0; ci_idx < sizeof cases / sizeof cases[0]; ci_idx++) {
            Calculator b;
            im_window wb;
            TEST(calculator_init(&b, &wb));
            b.host.appearance = appearance;
            b.host.now_ms = s33_now_ms;
            b.set_minimum = b.set_client = take_size;
            im_appearance_defaults(&system_style);
            system_style.text_scale_percent = cases[ci_idx].ts;
            dress(&wb, 0);
            b.prog.bits = cases[ci_idx].bits;
            b.prog.is_signed = cases[ci_idx].is_signed;
            TEST(calculator_switch(&wb, PROGRAMMER_PAGE));
            int sw_min_h = wb.min_height;
            TEST(pc_paint(&wb, 100, &cv) && !b.failed);
            int paint_min_h = pages[PROGRAMMER_PAGE].height + b.row.extra + programmer_extra_height(&b);
            TEST(sw_min_h == paint_min_h);
            PadRect kr;
            TEST(programmer_bounds(&b, 35, &kr) && kr.y + kr.h <= b.height);
            im_free(cv.pixels);
            calculator_free(&b);
        }
        im_appearance_defaults(&system_style);
    }

    /* 5. All 4 High Contrast palettes x Carry 0/1 x DPI {100,150,200,300} x text_scale {100,150,200,225} (128 combos):
     *    IM_SLOT_COLOR_WINDOW_TEXT only (never HIGHLIGHT). */
    {
        static const uint32_t hc_bg[4] = {0xff202020, 0xfffffaef, 0xff2d323e, 0xff000000};
        static const uint32_t hc_fg[4] = {0xffffffff, 0xff3d3d3d, 0xffb6f6f0, 0xffffffff};
        static const uint32_t hc_hi[4] = {0xff8ee3f0, 0xff903909, 0xffa1bfde, 0xff1aebff};
        static const int hc_dpi[4] = {100, 150, 200, 300};
        static const uint32_t hc_ts[4] = {100, 150, 200, 225};
        int hc_combos = 0;
        a.theme = FOLLOW_SYSTEM;
        for (int cstate = 0; cstate < 2; cstate++) {
            a.prog.carry = (cstate == 1);
            for (int hi = 0; hi < 4; hi++) {
                for (int di = 0; di < 4; di++) {
                    for (int ti = 0; ti < 4; ti++) {
                        im_appearance_defaults(&system_style);
                        system_style.palette.theme = IM_CONTRAST;
                        system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = hc_bg[hi];
                        system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = hc_fg[hi];
                        system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = hc_fg[hi];
                        system_style.palette.slot[IM_SLOT_COLOR_HIGHLIGHT] = hc_hi[hi];
                        system_style.text_scale_percent = hc_ts[ti];
                        Colors exp_c = calculator_colours(&system_style.palette, FOLLOW_SYSTEM);
                        TEST(pc_paint(&w, hc_dpi[di], &cv) && !a.failed);
                        ci = pc_find_carry(&a);
                        TEST(ci && ci->control == NO_CONTROL &&
                             txt_eq(ci->text, cstate ? "Carry 1" : "Carry 0") &&
                             ci->weight == (cstate ? 600 : 400) &&
                             ci->ink == exp_c.ink && ci->ink != hc_hi[hi]);
                        int x0 = (int)(((int64_t)ci->x * a.dpi) / (96 * IM_ONE));
                        int y0 = (int)(((int64_t)ci->y * a.dpi) / (96 * IM_ONE));
                        int pw = (int)(((int64_t)ci->width * a.dpi) / (96 * IM_ONE));
                        int ph = (int)(((int64_t)ci->height * a.dpi) / (96 * IM_ONE));
                        PadRect cr = {x0, y0, pw, ph}, pk, pb, ps, pw_r;
                        TEST(programmer_bounds(&a, PROG_VIEW_KEYS, &pk) && programmer_bounds(&a, PROG_VIEW_BITS, &pb) &&
                             programmer_bounds(&a, PROG_SIGNED, &ps) && programmer_bounds(&a, PROG_WORD_SIZE, &pw_r));
                        TEST(!pc_rects_overlap(cr, pk) && !pc_rects_overlap(cr, pb) &&
                             !pc_rects_overlap(cr, ps) && !pc_rects_overlap(cr, pw_r));
                        TEST(programmer_hit(&a, x0 + pw / 2, y0 + ph / 2) == NO_CONTROL);
                        int non_bg = s33_count_non_bg(&cv, x0, y0, x0 + pw, y0 + ph, hc_bg[hi]);
                        TEST(non_bg > 20);
                        im_free(cv.pixels);
                        hc_combos++;
                    }
                }
            }
        }
        TEST(hc_combos == 128);
        im_appearance_defaults(&system_style);
    }

    calculator_free(&a);
}

static const RowItem *ps_find_key(const Calculator *a, int control) {
    for (int i = 0; i < a->body_count; i++) {
        if (a->body[i].control == control) return &a->body[i];
    }
    return NULL;
}

static void programmer_persistent_shift_tests(void) {
    Calculator a;
    im_window w;
    TEST(calculator_init(&a, &w));
    a.host.now_ms = s33_now_ms;
    dress(&w, 0);
    TEST(calculator_switch(&w, PROGRAMMER_PAGE));
    im_appearance_defaults(&system_style);
    key(&w, 116, 0); /* HEX */
    for (int i = 0; i < 3; i++) key(&w, 113, 0); /* BYTE */
    click(&w, PROG_SIGNED); /* Unsigned */
    TEST(!a.prog_ui.shift_arithmetic && !a.prog_ui.rotate_carry);

    /* 1. Default key labels and radio menu metadata + hints across all 3 menus. */
    im_canvas cv = {0};
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    const RowItem *k9 = ps_find_key(&a, 9), *k30 = ps_find_key(&a, 30), *k31 = ps_find_key(&a, 31);
    TEST(k9 && txt_eq(k9->text, "\xc2\xbb") && txt_eq(k9->name, "Shift right"));
    TEST(k30 && txt_eq(k30->text, "ROL") && txt_eq(k30->name, "ROL"));
    TEST(k31 && txt_eq(k31->text, "ROR") && txt_eq(k31->name, "ROR"));
    im_free(cv.pixels);

    TEST(programmer_menu_open(&w, PROG_MENU_SHIFT_RIGHT, 9, 0, true));
    TEST(a.prog_ui.menu->item_count == 2);
    TEST(a.prog_ui.menu->items[0].kind == IM_MENU_RADIO && a.prog_ui.menu->items[0].checked &&
         txt_eq(a.prog_ui.menu->items[0].hint, "LSR \xc2\xb7 F3"));
    TEST(a.prog_ui.menu->items[1].kind == IM_MENU_RADIO && !a.prog_ui.menu->items[1].checked &&
         txt_eq(a.prog_ui.menu->items[1].hint, "ASR \xc2\xb7 F3"));
    key(&w, 40, 0);
    key(&w, 13, 0); /* select ASR */
    TEST(a.prog_ui.shift_arithmetic && !a.prog_ui.rotate_carry);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    k9 = ps_find_key(&a, 9);
    TEST(k9 && txt_eq(k9->text, "ASR") && txt_eq(k9->name, "Arithmetic shift right"));
    im_free(cv.pixels);

    /* One-click and '>' repeated ASR without reopening menu; reselecting checked item still executes. */
    key(&w, 27, 0);
    type(&w, "80");
    click(&w, 9); /* ASR */
    type(&w, "1=");
    TEST(a.prog.value == 0xC0u && !a.prog.carry && txt_eq(a.prog_ui.expr, "80 ASR 1 ="));
    type(&w, ">1=");
    TEST(a.prog.value == 0xE0u && !a.prog.carry);
    TEST(programmer_menu_open(&w, PROG_MENU_SHIFT_RIGHT, 9, 0, true));
    TEST(a.prog_ui.menu->items[1].checked && !a.prog_ui.menu->items[0].checked);
    TEST(a.prog_ui.menu->menu.levels[0]->menu.focus == 1);
    key(&w, 13, 0); /* reselect already-checked ASR */
    type(&w, "1=");
    TEST(a.prog.value == 0xF0u);

    /* Coupled ROL/ROR <-> RCL/RCR radio selection, separator, and 1-bit rotate menu metadata. */
    TEST(programmer_menu_open(&w, PROG_MENU_ROL, 30, 0, true));
    {
        PadRect k30_box;
        im_rect k30_mb = {0};
        TEST(programmer_bounds(&a, 30, &k30_box) && programmer_menu_box(&a, &k30_mb));
        TEST(k30_mb.bottom <= (im_fixed)(k30_box.y - 4) * IM_ONE);
    }
    TEST(a.prog_ui.menu->item_count == 4);
    TEST(a.prog_ui.menu->items[0].kind == IM_MENU_RADIO && a.prog_ui.menu->items[0].checked &&
         txt_eq(a.prog_ui.menu->items[0].hint, "ROL \xc2\xb7 F4"));
    TEST(a.prog_ui.menu->items[1].kind == IM_MENU_RADIO && !a.prog_ui.menu->items[1].checked &&
         txt_eq(a.prog_ui.menu->items[1].hint, "RCL \xc2\xb7 F4"));
    TEST(a.prog_ui.menu->items[2].kind == IM_MENU_SEPARATOR);
    TEST(a.prog_ui.menu->items[3].kind == IM_MENU_COMMAND &&
         txt_eq(a.prog_ui.menu->items[3].label, "Rotate left 1 bit through carry") &&
         txt_eq(a.prog_ui.menu->items[3].hint, "Ctrl+Shift+L"));
    key(&w, 40, 0);
    key(&w, 13, 0); /* select RCL */
    TEST(a.prog_ui.rotate_carry);
    TEST(pc_paint(&w, 100, &cv) && !a.failed);
    k30 = ps_find_key(&a, 30);
    k31 = ps_find_key(&a, 31);
    TEST(k30 && txt_eq(k30->text, "RCL") && txt_eq(k30->name, "RCL"));
    TEST(k31 && txt_eq(k31->text, "RCR") && txt_eq(k31->name, "RCR"));
    im_free(cv.pixels);
    key(&w, 27, 0);
    type(&w, "80");
    click(&w, 30); /* RCL */
    type(&w, "1=");
    TEST(a.prog.value == 0u && a.prog.carry);
    click(&w, 31); /* RCR */
    type(&w, "1=");
    TEST(a.prog.value == 0x80u && !a.prog.carry);
    type(&w, "L1=");
    TEST(a.prog.value == 0u && a.prog.carry);
    type(&w, "R1=");
    TEST(a.prog.value == 0x80u && !a.prog.carry);

    /* Pending 10 + 2 + radio selection evaluates 12 and starts shift; 8/0 + radio preserves new preference. */
    key(&w, 114, 0); /* F3 -> logical */
    key(&w, 27, 0);
    type(&w, "10+2");
    TEST(programmer_menu_open(&w, PROG_MENU_SHIFT_RIGHT, 9, 0, true));
    key(&w, 40, 0);
    key(&w, 13, 0); /* ASR */
    TEST(a.prog_ui.shift_arithmetic && a.prog.acc == 0x12u && a.prog.pending == PROG_OP_SHR_ARITHMETIC);
    key(&w, 114, 0); /* F3 -> logical */
    key(&w, 27, 0);
    type(&w, "8/0");
    TEST(programmer_menu_open(&w, PROG_MENU_SHIFT_RIGHT, 9, 0, true));
    key(&w, 40, 0);
    key(&w, 13, 0); /* ASR evaluates 8/0 -> CALC_DIV_ZERO, keeps shift_arithmetic = true */
    TEST(a.prog.error == CALC_DIV_ZERO && a.prog_ui.shift_arithmetic);
    /* Error-state policy: F3, F4, Ctrl+Shift+L/R refused, radio items disabled with preserved checked state. */
    key(&w, 114, 0);
    key(&w, 115, 0);
    key(&w, 'L', IM_MOD_CTRL | IM_MOD_SHIFT);
    key(&w, 'R', IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.prog.error == CALC_DIV_ZERO && a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);
    TEST(programmer_menu_open(&w, PROG_MENU_ROR, 31, 0, true));
    TEST(a.prog_ui.menu->items[0].disabled && !a.prog_ui.menu->items[0].checked &&
         a.prog_ui.menu->items[1].disabled && a.prog_ui.menu->items[1].checked &&
         a.prog_ui.menu->items[3].disabled && txt_eq(a.prog_ui.menu->items[3].hint, "Ctrl+Shift+R"));
    key(&w, 27, 0); /* Escape closes menu */
    key(&w, 27, 0); /* Clear error */
    TEST(a.prog.error == CALC_OK && a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);

    /* 2. F3/F4 non-mutating pending-op contract (both directions) + repeated Equals + relabeled replacement. */
    key(&w, 114, 0); /* F3 -> logical */
    key(&w, 115, 0); /* F4 -> circular */
    key(&w, 27, 0);
    type(&w, "80");
    click(&w, 9); /* pending logical » */
    TEST(a.prog.pending == PROG_OP_SHR_LOGICAL && a.prog.after_op);
    key(&w, 114, 0); /* F3 -> ASR, MUST NOT mutate pending op */
    TEST(a.prog_ui.shift_arithmetic && a.prog.pending == PROG_OP_SHR_LOGICAL && a.prog.after_op);
    type(&w, "1=");
    TEST(a.prog.value == 0x40u && a.prog.last_op == PROG_OP_SHR_LOGICAL);
    key(&w, 13, 0); /* repeated = keeps original last_op (logical) */
    TEST(a.prog.value == 0x20u);
    key(&w, 27, 0);
    type(&w, "80");
    click(&w, 9); /* now ASR */
    TEST(a.prog.pending == PROG_OP_SHR_ARITHMETIC && a.prog.after_op);
    key(&w, 114, 0); /* F3 -> logical while ASR pending */
    TEST(!a.prog_ui.shift_arithmetic && a.prog.pending == PROG_OP_SHR_ARITHMETIC);
    click(&w, 9); /* clicking relabeled key while after_op replaces pending op to logical */
    TEST(a.prog.pending == PROG_OP_SHR_LOGICAL);
    type(&w, "1=");
    TEST(a.prog.value == 0x40u);

    /* 3. Bits view refuses F3/F4, retains focus, announces notice; > / L / R still follow active mode. */
    key(&w, 114, 0); /* ASR */
    key(&w, 115, 0); /* RCL/RCR */
    click(&w, PROG_VIEW_BITS);
    a.focus = PROG_BIT_BASE + 3;
    a.notice = NULL;
    key(&w, 114, 0); /* F3 refused in Bits */
    TEST(a.prog_ui.shift_arithmetic && a.focus == PROG_BIT_BASE + 3 &&
         a.notice && txt_eq(a.notice, "Switch to Keypad to change shift mode"));
    key(&w, 115, 0); /* F4 refused in Bits */
    TEST(a.prog_ui.rotate_carry && a.focus == PROG_BIT_BASE + 3);
    key(&w, 27, 0);
    type(&w, "80>1=");
    TEST(a.prog.value == 0xC0u && !a.notice); /* ASR followed active mode in Bits view */
    click(&w, PROG_VIEW_KEYS);
    TEST(a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);

    /* 4. Mode preservation across C, CE, F5-F8, F2, Signed/Unsigned, history recall, Ctrl+Z narrow undo. */
    key(&w, 27, 0); /* C */
    key(&w, 0x2e, 0); /* CE */
    key(&w, 117, 0); key(&w, 118, 0); key(&w, 119, 0); key(&w, 116, 0); /* F6,F7,F8,F5 */
    key(&w, 113, 0); /* BYTE -> QWORD */
    type(&w, "123456");
    key(&w, 113, 0); /* QWORD -> DWORD (saves undo) */
    click(&w, PROG_SIGNED);
    TEST(programmer_undo(&w));
    TEST(a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry && a.prog.bits == 64);
    for (int i = 0; i < 3; i++) key(&w, 113, 0); /* BYTE */
    TEST(history_count(&a.history) > 0);
    TEST(prog_recall(&a.prog, history_get(&a.history, 0)));
    programmer_on_recall(&a);
    TEST(a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);

    /* 5. Atomic Ctrl+Shift+L/R and menu index 3 (idle, after_op, 10+2, 8/0 stop, full 1000-entry OOM sweep). */
    key(&w, 27, 0);
    type(&w, "80");
    key(&w, 'L', IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.prog.value == 0u && a.prog.carry && a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);
    key(&w, 'R', IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.prog.value == 0x80u && !a.prog.carry);
    TEST(programmer_menu_open(&w, PROG_MENU_ROL, 30, 0, true));
    TEST(a.prog_ui.menu->menu.levels[0]->menu.focus == 1);
    key(&w, 40, 0); key(&w, 13, 0); /* index 3: skip separator from checked index 1 */
    TEST(a.prog.value == 0u && a.prog.carry && a.prog_ui.rotate_carry);
    key(&w, 27, 0);
    type(&w, "8/0");
    key(&w, 'L', IM_MOD_CTRL | IM_MOD_SHIFT);
    TEST(a.prog.error == CALC_DIV_ZERO && a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);
    key(&w, 27, 0);
    /* Full 1,000-entry history OOM sweep with pending 10 + 2. */
    history_clear(&a.history);
    for (int i = 0; i < HISTORY_CAPACITY; i++) {
        char expr[32], res[32];
        txt_set(expr, sizeof expr, "1 + 1");
        txt_set(res, sizeof res, "2");
        if (i == 0) txt_set(expr, sizeof expr, "OLDEST");
        if (i == HISTORY_CAPACITY - 1) txt_set(expr, sizeof expr, "NEWEST");
        TEST(history_add_word(&a.history, expr, res, (HistoryWord){(uint64_t)(i & 0xFF), 16, 8, false}) == CALC_OK);
    }
    TEST(history_count(&a.history) == HISTORY_CAPACITY);
    type(&w, "10+2");
    Prog snap_p = a.prog;
    char snap_expr[256];
    txt_set(snap_expr, sizeof snap_expr, a.prog_ui.expr);
    uint64_t snap_hgen = a.history.gen, snap_lgen = a.list_gen;
    int hit_oom = 0;
    for (int fail = 1; fail <= 4; fail++) {
        calc_fail_allocation(fail, true);
        a.notice = NULL;
        key(&w, 'L', IM_MOD_CTRL | IM_MOD_SHIFT);
        calc_fail_allocation(0, false);
        if (a.notice && txt_eq(a.notice, calc_error_text(CALC_MEMORY))) {
            hit_oom++;
            TEST(history_count(&a.history) == HISTORY_CAPACITY);
            TEST(txt_eq(history_get(&a.history, HISTORY_CAPACITY - 1)->expression, "OLDEST"));
            TEST(txt_eq(history_get(&a.history, 0)->expression, "NEWEST"));
            TEST(a.history.gen == snap_hgen && a.list_gen == snap_lgen);
            TEST(a.prog.value == snap_p.value && a.prog.acc == snap_p.acc &&
                 a.prog.pending == snap_p.pending && a.prog.carry == snap_p.carry &&
                 txt_eq(a.prog_ui.expr, snap_expr));
            TEST(a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);
        } else {
            break;
        }
    }
    TEST(hit_oom > 0 && a.prog.value == 0x24u && a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);
    TEST(history_count(&a.history) == HISTORY_CAPACITY);

    /* 6. Event-driven menus: right-click, pen barrel, touch long-press/cancel, Menu key, live DPI/scale close. */
    key(&w, 27, 0);
    type(&w, "40");
    PadRect rb;
    TEST(programmer_bounds(&a, 9, &rb));
    int rx = rb.x + rb.w / 2, ry = rb.y + rb.h / 2;
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_SECONDARY, .x = rx, .y = ry});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_SECONDARY, .x = rx, .y = ry});
    TEST(programmer_menu_box(&a, NULL));
    key(&w, 27, 0);
    TEST(!programmer_menu_box(&a, NULL));
    /* Pen barrel opens menu. */
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_kind = IM_POINTER_KIND_PEN,
                            .pointer_valid_mask = IM_POINTER_HAS_PEN_FLAGS, .pen_flags = IM_PEN_FLAG_BARREL,
                            .pointer_id = 51, .x = rx, .y = ry});
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_kind = IM_POINTER_KIND_PEN, .pointer_id = 51, .x = rx, .y = ry});
    TEST(programmer_menu_box(&a, NULL));
    key(&w, 27, 0);
    /* Touch move off-button and up before 450 ms cancels without opening menu or executing op. */
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_kind = IM_POINTER_KIND_TOUCH, .pointer_id = 52, .x = rx, .y = ry});
    clock_ms += 200;
    w.event(&w, &(im_event){.kind = IM_TOUCH_MOVE, .pointer_kind = IM_POINTER_KIND_TOUCH, .pointer_id = 52, .x = rx + rb.w * 2, .y = ry});
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_kind = IM_POINTER_KIND_TOUCH, .pointer_id = 52, .x = rx + rb.w * 2, .y = ry});
    clock_ms += 400;
    w.tick(&w);
    TEST(!programmer_menu_box(&a, NULL) && a.prog.pending == PROG_OP_NONE);
    /* Menu key (VK_APPS 0x5D) opens menu on focused key 30; live DPI change closes menu preserving modes. */
    a.focus = 30;
    key(&w, 0x5D, 0);
    TEST(programmer_menu_box(&a, NULL));
    w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 288});
    TEST(!programmer_menu_box(&a, NULL) && a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);
    w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 96});

    /* 7. All 3 expanded menus at 400 DIP x text_scale {100,225}% x DPI {100,150,200,300}: natural advances, fit & >= 32 DIP rows. */
    {
        static const uint32_t m_ts[2] = {100, 225};
        static const int m_dpi[4] = {100, 150, 200, 300};
        static const ProgMenuKind kinds[3] = {PROG_MENU_SHIFT_RIGHT, PROG_MENU_ROL, PROG_MENU_ROR};
        static const int anchors[3] = {9, 30, 31};
        for (int ti = 0; ti < 2; ti++) {
            uint32_t ts = m_ts[ti];
            for (int di = 0; di < 4; di++) {
                im_appearance_defaults(&system_style);
                system_style.text_scale_percent = ts;
                a.row.text_scale = ts;
                a.dpi = 96 * m_dpi[di] / 100;
                a.width = (400 * a.dpi + 48) / 96;
                a.height = ((589 + programmer_extra_height_for(&a, 400, (int)ts)) * a.dpi + 48) / 96;
                const im_type_ramp_style *br = im_type_ramp(IM_TYPE_BODY);
                const im_type_ramp_style *cr = im_type_ramp(IM_TYPE_CAPTION);
                im_fixed bsz = (im_fixed)((int64_t)br->font_size * ts / 100);
                im_fixed csz = (im_fixed)((int64_t)cr->font_size * ts / 100);
                im_fixed bh = a.regular.hhea_height ? im_font_scale_units(&a.regular, a.regular.hhea_height, bsz)
                                                    : (im_fixed)((int64_t)br->line_height * ts / 100);
                im_fixed ch = a.regular.hhea_height ? im_font_scale_units(&a.regular, a.regular.hhea_height, csz)
                                                    : (im_fixed)((int64_t)cr->line_height * ts / 100);
                im_text_style lstyle = {.font = &a.regular, .font_size = bsz, .line_height = bh, .kerning = true, .wrap = IM_TEXT_NO_WRAP};
                im_text_style hstyle = {.font = &a.regular, .font_size = csz, .line_height = ch, .kerning = true, .wrap = IM_TEXT_NO_WRAP};
                for (int ki = 0; ki < 3; ki++) {
                    TEST(programmer_menu_open(&w, kinds[ki], anchors[ki], 0, true));
                    im_rect mb = {0};
                    TEST(programmer_menu_box(&a, &mb));
                    TEST(mb.left >= 0 && mb.top >= 0 && mb.right <= 400 * IM_ONE &&
                         mb.bottom <= (im_fixed)((int64_t)a.height * 96 * IM_ONE / a.dpi));
                    TEST(mb.right - mb.left <= 400 * IM_ONE);
                    im_menu_level *lvl = a.prog_ui.menu->menu.levels[0];
                    size_t want_count = ki == 0 ? 2u : 4u;
                    TEST(lvl != NULL && lvl->count == want_count);
                    if (lvl && lvl->count == want_count && lvl->rows) {
                        TEST(lvl->menu.layout.width <= 400 * IM_ONE);
                        bool mode_on = ki == 0 ? a.prog_ui.shift_arithmetic : a.prog_ui.rotate_carry;
                        for (size_t r = 0; r < want_count; r++) {
                            if (r == 0 || r == 1) {
                                bool want_checked = (r == 1) == mode_on;
                                TEST(lvl->items[r].kind == IM_MENU_RADIO);
                                TEST(lvl->items[r].checked == want_checked);
                                TEST(lvl->rows[r].check.right > lvl->rows[r].check.left);
                            } else if (r == 2) {
                                TEST(lvl->items[2].kind == IM_MENU_SEPARATOR);
                                TEST(lvl->rows[2].bounds.bottom > lvl->rows[2].bounds.top);
                                continue;
                            }
                            TEST(lvl->rows[r].bounds.bottom - lvl->rows[r].bounds.top >= 32 * IM_ONE);
                            TEST(lvl->rows[r].label.right > lvl->rows[r].label.left);
                            TEST(lvl->rows[r].hint.right > lvl->rows[r].hint.left);
                            TEST(lvl->rows[r].hint.left >= lvl->rows[r].label.right);
                            TEST(lvl->rows[r].hint.right <= lvl->menu.layout.width);
                            im_fixed nw_hint = 0, nh_hint = 0, nw_label = 0, nh_label = 0;
                            const char *htxt = lvl->items[r].hint;
                            const char *ltxt = lvl->items[r].label;
                            TEST(htxt && im_text_layout_measure(a.key_alloc, htxt, txt_len(htxt), &hstyle, &nw_hint, &nh_hint));
                            TEST(nw_hint <= lvl->rows[r].hint.right - lvl->rows[r].hint.left);
                            TEST(ltxt && im_text_layout_measure(a.key_alloc, ltxt, txt_len(ltxt), &lstyle, &nw_label, &nh_label));
                            im_fixed label_w = lvl->rows[r].label.right - lvl->rows[r].label.left;
                            im_fixed label_h = lvl->rows[r].label.bottom - lvl->rows[r].label.top;
                            if (ts == 100) {
                                TEST(nw_label <= label_w);
                            } else {
                                size_t llen = txt_len(ltxt);
                                im_para_run prun = {.byte_end = (uint32_t)llen, .font = &a.regular, .font_size = bsz, .kerning = true};
                                im_para_style pstyle = {.max_width = label_w, .line_height = bh, .max_lines = 0,
                                                        .trim = IM_PARA_TRIM_NONE, .wrap = IM_PARA_WRAP,
                                                        .align = IM_PARA_ALIGN_LEFT, .base_dir = IM_BIDI_BASE_LTR};
                                im_paragraph para;
                                TEST(im_paragraph_build(&para, a.key_alloc, ltxt, llen, &prun, 1, &pstyle));
                                TEST(para.line_count > 0 && para.height <= (int64_t)label_h);
                                for (uint32_t li = 0; li < para.line_count; li++) {
                                    TEST(!para.lines[li].trimmed && para.lines[li].width <= (int64_t)label_w);
                                }
                                TEST(para.lines[para.line_count - 1].byte_end == (uint32_t)llen);
                                if (ki >= 1 && r == 3) TEST(para.line_count >= 2 && label_h > bh);
                                im_paragraph_destroy(&para);
                            }
                        }
                    }
                    programmer_menu_cancel(&a);
                }
            }
        }
        im_appearance_defaults(&system_style);
        a.dpi = 96;
        a.row.text_scale = 100;
        a.width = 400;
        a.height = 589;
    }

    /* 8. 4 HC palettes x DPI {100,150,200,300} x text_scale {100,150,200,225} for ASR/RCL/RCR labels. */
    {
        static const uint32_t hc_bg[4] = {0xff202020, 0xfffffaef, 0xff2d323e, 0xff000000};
        static const uint32_t hc_fg[4] = {0xffffffff, 0xff3d3d3d, 0xffb6f6f0, 0xffffffff};
        static const int hc_dpi[4] = {100, 150, 200, 300};
        static const uint32_t hc_ts[4] = {100, 150, 200, 225};
        int combos = 0;
        a.theme = FOLLOW_SYSTEM;
        for (int hi = 0; hi < 4; hi++) {
            for (int di = 0; di < 4; di++) {
                for (int ti = 0; ti < 4; ti++) {
                    im_appearance_defaults(&system_style);
                    system_style.palette.theme = IM_CONTRAST;
                    system_style.palette.slot[IM_SLOT_COLOR_WINDOW] = hc_bg[hi];
                    system_style.palette.slot[IM_SLOT_COLOR_WINDOW_TEXT] = hc_fg[hi];
                    system_style.palette.slot[IM_SLOT_COLOR_BUTTON_TEXT] = hc_fg[hi];
                    system_style.text_scale_percent = hc_ts[ti];
                    TEST(pc_paint(&w, hc_dpi[di], &cv) && !a.failed);
                    k9 = ps_find_key(&a, 9);
                    k30 = ps_find_key(&a, 30);
                    k31 = ps_find_key(&a, 31);
                    TEST(k9 && txt_eq(k9->text, "ASR") && txt_eq(k9->name, "Arithmetic shift right"));
                    TEST(k30 && txt_eq(k30->text, "RCL") && txt_eq(k30->name, "RCL"));
                    TEST(k31 && txt_eq(k31->text, "RCR") && txt_eq(k31->name, "RCR"));
                    im_free(cv.pixels);
                    combos++;
                }
            }
        }
        TEST(combos == 64);
        im_appearance_defaults(&system_style);
    }

    /* 9. Live Calculator <-> StoreFile round-trip across all 4 combos, reset, and corrupt quarantine. */
    {
        char *dir = NULL;
        if (im_app_data_dir("Calculator-s38-test", &dir) != IM_OK || !dir) {
            TEST(false);
        } else {
            char fpath[512], dpath[540];
            txt_set(fpath, sizeof fpath, dir);
            txt_cat(fpath, sizeof fpath, "\\state.bin");
            txt_set(dpath, sizeof dpath, fpath);
            txt_cat(dpath, sizeof dpath, ".damaged");
            im_free(dir);
            (void)im_delete(fpath);
            (void)im_delete(dpath);
            for (int mask = 0; mask < 5; mask++) {
                bool want_a = mask < 4 ? ((mask & 1) != 0) : false;
                bool want_r = mask < 4 ? ((mask & 2) != 0) : false;
                if (a.prog_ui.shift_arithmetic != want_a) key(&w, 114, 0);
                if (a.prog_ui.rotate_carry != want_r) key(&w, 115, 0);
                TEST(a.prog_ui.shift_arithmetic == want_a && a.prog_ui.rotate_carry == want_r);

                StoreFile sf = {.path = fpath, .loaded = true};
                Store *st = store_new();
                TEST(st != NULL);
                programmer_to_store(&a, st);
                TEST(store_file_save(&sf, st) == FILE_SAVED);
                store_free(st);

                Store *loaded = NULL;
                StoreFile rf = {.path = fpath};
                TEST(store_file_load(&rf, &loaded) == FILE_LOADED && loaded != NULL);
                Calculator b;
                im_window wb;
                TEST(calculator_init(&b, &wb));
                b.host.now_ms = s33_now_ms;
                dress(&wb, 0);
                TEST(calculator_switch(&wb, PROGRAMMER_PAGE));
                programmer_from_store(&b, loaded);
                store_free(loaded);
                TEST(b.prog_ui.shift_arithmetic == want_a && b.prog_ui.rotate_carry == want_r);
                /* Paint restored calculator and verify key labels and RowItem.name. */
                im_canvas bcv;
                TEST(pc_paint(&wb, 100, &bcv) && !b.failed);
                const RowItem *bk9 = ps_find_key(&b, 9);
                const RowItem *bk30 = ps_find_key(&b, 30);
                const RowItem *bk31 = ps_find_key(&b, 31);
                TEST(bk9 && txt_eq(bk9->text, want_a ? "ASR" : "\xC2\xBB") &&
                     txt_eq(bk9->name, want_a ? "Arithmetic shift right" : "Shift right"));
                TEST(bk30 && txt_eq(bk30->text, want_r ? "RCL" : "ROL") &&
                     txt_eq(bk30->name, want_r ? "RCL" : "ROL"));
                TEST(bk31 && txt_eq(bk31->text, want_r ? "RCR" : "ROR") &&
                     txt_eq(bk31->name, want_r ? "RCR" : "ROR"));
                im_free(bcv.pixels);
                /* Verify all three menus reflect restored checked state and keyboard focus. */
                TEST(programmer_menu_open(&wb, PROG_MENU_SHIFT_RIGHT, 9, 0, true));
                TEST(b.prog_ui.menu->items[want_a ? 1 : 0].checked);
                TEST(b.prog_ui.menu->menu.levels[0]->menu.focus == (want_a ? 1u : 0u));
                programmer_menu_cancel(&b);
                TEST(programmer_menu_open(&wb, PROG_MENU_ROL, 30, 0, true));
                TEST(b.prog_ui.menu->items[want_r ? 1 : 0].checked);
                TEST(b.prog_ui.menu->menu.levels[0]->menu.focus == (want_r ? 1u : 0u));
                programmer_menu_cancel(&b);
                TEST(programmer_menu_open(&wb, PROG_MENU_ROR, 31, 0, true));
                TEST(b.prog_ui.menu->items[want_r ? 1 : 0].checked);
                TEST(b.prog_ui.menu->menu.levels[0]->menu.focus == (want_r ? 1u : 0u));
                programmer_menu_cancel(&b);
                /* Exercise restored effective operations (shift right, ROL/RCL, ROR/RCR) in BYTE Unsigned HEX. */
                key(&wb, 27, 0);
                key(&wb, 116, 0); /* HEX */
                while (b.prog.bits != 8) key(&wb, 113, 0); /* BYTE */
                if (b.prog.is_signed) click(&wb, PROG_SIGNED);
                type(&wb, "80");
                click(&wb, 9);
                type(&wb, "1=");
                TEST(b.prog.value == (want_a ? 0xC0u : 0x40u));
                key(&wb, 27, 0);
                type(&wb, "80");
                click(&wb, 30);
                type(&wb, "1=");
                TEST(b.prog.value == (want_r ? 0x00u : 0x01u) && b.prog.carry);
                key(&wb, 27, 0);
                type(&wb, "FF+1=2");
                click(&wb, 31);
                type(&wb, "1=");
                TEST(b.prog.value == (want_r ? 0x81u : 0x01u) && !b.prog.carry);
                calculator_free(&b);
            }
            /* Save non-default (true, true) state, truncate its final EXT_PROG_SHIFT byte, and verify quarantine. */
            if (!a.prog_ui.shift_arithmetic) key(&w, 114, 0);
            if (!a.prog_ui.rotate_carry) key(&w, 115, 0);
            TEST(a.prog_ui.shift_arithmetic && a.prog_ui.rotate_carry);
            {
                StoreFile sf = {.path = fpath, .loaded = true};
                Store *st = store_new();
                TEST(st != NULL);
                programmer_to_store(&a, st);
                TEST(store_file_save(&sf, st) == FILE_SAVED);
                store_free(st);
            }
            char *raw = NULL;
            size_t raw_len = 0;
            TEST(im_read(fpath, 1024 * 1024, &raw, &raw_len) == IM_OK && raw != NULL && raw_len >= 9);
            bool found_psh1 = false;
            if (raw && raw_len >= 9) {
                for (size_t k = 0; k + 9 <= raw_len; k++) {
                    if (raw[k] == '1' && raw[k + 1] == 'H' && raw[k + 2] == 'S' && raw[k + 3] == 'P') {
                        found_psh1 = true;
                        break;
                    }
                }
            }
            TEST(found_psh1);
            if (raw && raw_len > 1) {
                (void)im_delete(fpath);
                (void)im_delete(dpath);
                TEST(im_write(fpath, raw, raw_len - 1, false, "trunc-psh1") == IM_OK);
                Store *clean = NULL;
                StoreFile qf = {.path = fpath};
                TEST(store_file_load(&qf, &clean) == FILE_RECOVERED && clean != NULL);
                TEST(!clean->prog_shift_arith && !clean->prog_rotate_carry);
                store_free(clean);
                char *qraw = NULL;
                size_t qlen = 0;
                TEST(im_read(dpath, 1024 * 1024, &qraw, &qlen) == IM_OK && qraw != NULL);
                TEST(qlen == raw_len - 1 && qraw && memcmp(qraw, raw, raw_len - 1) == 0);
                im_free(qraw);
            }
            im_free(raw);
            (void)im_delete(fpath);
            (void)im_delete(dpath);
        }
    }

    calculator_free(&a);
}

static uint32_t s39_clip_calls, s39_clip_busy_left;
static char s39_clip_text[256];
static bool s39_wide_monitor(unsigned i, im_monitor *m) {
    if (i || !m) return false;
    *m = (im_monitor){.x = 0, .y = 0, .width = 4096, .height = 3072, .primary = true};
    return true;
}
static bool s39_contains(const char *hay, const char *needle) {
    size_t nlen = txt_len(needle);
    if (!nlen) return true;
    for (const char *p = hay; *p; p++) {
        size_t k = 0;
        while (k < nlen && p[k] && p[k] == needle[k]) k++;
        if (k == nlen) return true;
    }
    return false;
}
static uint32_t s39_clip_seq(void) { return 42u; }
static im_clipboard_error s39_clip_err_val;
static im_clipboard_error s39_clip_err(void) { return s39_clip_err_val; }
static im_host_result s39_clip_get(IM_CONTEXT void *ctx, char *buf, size_t cap, size_t *out) {
    (void)ctx;
    s39_clip_calls++;
    if (s39_clip_busy_left > 0) {
        s39_clip_busy_left--;
        s39_clip_err_val = IM_CLIPBOARD_ERR_BUSY;
        return IM_HOST_FAILED;
    }
    size_t len = txt_len(s39_clip_text);
    if (len >= cap) {
        s39_clip_err_val = IM_CLIPBOARD_ERR_OUT_OF_MEMORY;
        return IM_HOST_FAILED;
    }
    memcpy(buf, s39_clip_text, len + 1);
    *out = len;
    s39_clip_err_val = IM_CLIPBOARD_OK;
    return IM_HOST_OK;
}

static void s39_click_row(im_window *w, int ctl) {
    Calculator *a = w->user;
    PadRect r = {0};
    TEST(calculator_bounds(a, ctl, &r));
    int x = r.x + r.w / 2, y = r.y + r.h / 2;
    w->event(w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 1, .x = x, .y = y,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    w->event(w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 1, .x = x, .y = y,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
}

static void s39_open_result_menu(im_window *w, int how) {
    Calculator *a = w->user;
    PadRect rb = {0};
    TEST(calculator_bounds(a, RESULT, &rb));
    int rx = rb.x + rb.w / 2, ry = rb.y + rb.h / 2;
    if (how == 0) {
        a->focus = RESULT;
        key(w, 0x5d, 0);
    } else if (how == 1) {
        w->event(w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 2, .x = rx, .y = ry,
                                .pointer_kind = IM_POINTER_KIND_MOUSE,
                                .mouse_button = IM_MOUSE_BUTTON_SECONDARY});
        w->event(w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 2, .x = rx, .y = ry,
                                .pointer_kind = IM_POINTER_KIND_MOUSE,
                                .mouse_button = IM_MOUSE_BUTTON_SECONDARY});
    } else if (how == 2) {
        w->event(w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 3, .x = rx, .y = ry,
                                .pointer_kind = IM_POINTER_KIND_PEN,
                                .pointer_valid_mask = IM_POINTER_HAS_PEN_FLAGS,
                                .pen_flags = IM_PEN_FLAG_BARREL});
        w->event(w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 3, .x = rx, .y = ry,
                                .pointer_kind = IM_POINTER_KIND_PEN});
    } else {
        w->event(w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 4, .x = rx, .y = ry,
                                .pointer_kind = IM_POINTER_KIND_TOUCH});
        clock_ms += 600;
        w->tick(w);
        w->event(w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 4, .x = rx, .y = ry,
                                .pointer_kind = IM_POINTER_KIND_TOUCH});
    }
    TEST(a->result_menu && a->result_menu->menu.depth > 0);
}

static void s39_click_menu_item(im_window *w, size_t idx) {
    Calculator *a = w->user;
    ResultMenu *m = a->result_menu;
    TEST(m && m->menu.depth > 0);
    const im_menu_level *lvl = m->menu.levels[0];
    TEST(idx < lvl->menu.count);
    im_rect row = lvl->rows[idx].bounds;
    int px = (int)(((int64_t)(lvl->bounds.left + (row.left + row.right) / 2)) * a->dpi / (96 * IM_ONE));
    int py = (int)(((int64_t)(lvl->bounds.top + (row.top + row.bottom) / 2)) * a->dpi / (96 * IM_ONE));
    w->event(w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 5, .x = px, .y = py,
                            .pointer_kind = IM_POINTER_KIND_MOUSE,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    w->event(w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 5, .x = px, .y = py,
                            .pointer_kind = IM_POINTER_KIND_MOUSE,
                            .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
}

static void s39_mem_text(const Calculator *a, int idx, char *out, size_t cap) {
    const Num *v = memory_get(a->calc.memory, idx);
    if (!v) { out[0] = 0; return; }
    calculator_format_value(&a->format, v, memory_places(a->calc.memory, idx), out, cap);
}

static void s39_capture_state(const Calculator *a, char *expr_out, size_t expr_cap,
                              char *mem_out, size_t mem_cap, bool *fin_out, Angle *ang_out) {
    txt_set(expr_out, expr_cap, a->sci.text);
    s39_mem_text(a, 0, mem_out, mem_cap);
    *fin_out = a->sci.finished;
    *ang_out = a->sci.angle;
}

static int s39_inval_calls;
static bool (*s39_real_inval)(im_window *, int, int, int, int);
static bool s39_count_inval(im_window *w, int l, int t, int r, int b) {
    s39_inval_calls++;
    return s39_real_inval ? s39_real_inval(w, l, t, r, b) : true;
}

static bool s39_peer_help_eq(const Calculator *a, size_t idx, const char *want, bool substr) {
    if (!a->result_menu || !a->result_menu->peer_tree_ready || !a->result_menu->menu.depth) return false;
    const im_menu_level *lvl = a->result_menu->menu.levels[0];
    if (idx >= lvl->menu.count || lvl->rows[idx].peer == IM_PEER_NONE) return false;
    im_peer_info info = {0};
    if (im_peer_get_info(&a->result_menu->peer_tree, lvl->rows[idx].peer, &info) != IM_PEER_OK) return false;
    if (!info.help_text) return false;
    return substr ? s39_contains(info.help_text, want) : txt_eq(info.help_text, want);
}

static void s39_undo_via(im_window *w, int route) {
    Calculator *a = w->user;
    if (route == 0) s39_click_row(w, SCI_UNDO);
    else if (route == 1) { a->focus = SCI_UNDO; key(w, 13, 0); }
    else if (route == 2) { a->focus = SCI_UNDO; key(w, 32, 0); }
    else if (route == 3) { s39_open_result_menu(w, 0); s39_click_menu_item(w, 2); }
    else if (route == 4) { s39_open_result_menu(w, 1); s39_click_menu_item(w, 2); }
    else if (route == 5) key(w, 'Z', IM_MOD_CTRL);
}

static void s39_redo_via(im_window *w, int route) {
    Calculator *a = w->user;
    if (route == 0) s39_click_row(w, SCI_REDO);
    else if (route == 1) { a->focus = SCI_REDO; key(w, 13, 0); }
    else if (route == 2) { a->focus = SCI_REDO; key(w, 32, 0); }
    else if (route == 3) { s39_open_result_menu(w, 2); s39_click_menu_item(w, 3); }
    else if (route == 4) { s39_open_result_menu(w, 3); s39_click_menu_item(w, 3); }
    else if (route == 5) key(w, 'Y', IM_MOD_CTRL);
    else if (route == 6) key(w, 'Z', IM_MOD_CTRL | IM_MOD_SHIFT);
}

static void scientific_undo_redo_commands_tests(void) {
    Calculator a;
    im_window w;
    TEST(calculator_init(&a, &w));
    dress(&w, 0);
    a.host.now_ms = s33_now_ms;
    a.host.clipboard_get_utf8 = s39_clip_get;
    a.clipboard_error = s39_clip_err;
    a.clipboard_sequence = s39_clip_seq;
    s39_clip_calls = 0;
    s39_clip_busy_left = 0;
    s39_clip_err_val = IM_CLIPBOARD_OK;
    a.get_monitor = s39_wide_monitor;

    /* Page switch Standard -> Scientific records "page switch". */
    type(&w, "42");
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));
    TEST(scientific_undo_enabled(&a) && txt_eq(scientific_undo_action(&a), "page switch"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(!scientific_undo_enabled(&a) && scientific_redo_enabled(&a));
    TEST(txt_eq(scientific_redo_action(&a), "page switch"));

    /* ResultMenu publishes live peer help_text BEFORE Ctrl+K clears redo. */
    s39_open_result_menu(&w, 0);
    TEST(a.result_menu->item_count == 4);
    TEST(txt_eq(a.result_menu->items[0].label, "Copy"));
    TEST(a.result_menu->items[1].kind == IM_MENU_SEPARATOR);
    TEST(a.result_menu->items[2].kind == IM_MENU_COMMAND && a.result_menu->items[2].icon == IM_ICON_UNDO);
    TEST(a.result_menu->items[3].kind == IM_MENU_COMMAND && a.result_menu->items[3].icon == IM_ICON_REDO);
    TEST(s39_peer_help_eq(&a, 0, "Copy", true));
    TEST(s39_peer_help_eq(&a, 2, "Undo (Ctrl+Z): Nothing to undo", false));
    TEST(s39_peer_help_eq(&a, 3, "Ctrl+Shift+Z", true));
    TEST(s39_peer_help_eq(&a, 3, "page switch", true));
    key(&w, 27, 0);

    /* Ctrl+K continues to insert pi. */
    key(&w, 'K', IM_MOD_CTRL);
    TEST(txt_eq(a.sci.text, "\xCF\x80"));
    key(&w, 27, 0); /* clear */

    /* Seed both Undo and Redo enabled for F3 hover/press invalidation check. */
    type(&w, "1");
    type(&w, "2");
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(scientific_undo_enabled(&a) && scientific_redo_enabled(&a));
    s39_open_result_menu(&w, 0);
    /* Moving pointer across Undo (2) <-> Redo (3) and pressing triggers repaint (F3). */
    s39_real_inval = a.invalidate;
    a.invalidate = s39_count_inval;
    {
        const im_menu_level *lvl = a.result_menu->menu.levels[0];
        im_rect r2 = lvl->rows[2].bounds, r3 = lvl->rows[3].bounds;
        int x2 = (int)(((int64_t)(lvl->bounds.left + (r2.left + r2.right) / 2)) * a.dpi / (96 * IM_ONE));
        int y2 = (int)(((int64_t)(lvl->bounds.top + (r2.top + r2.bottom) / 2)) * a.dpi / (96 * IM_ONE));
        int x3 = (int)(((int64_t)(lvl->bounds.left + (r3.left + r3.right) / 2)) * a.dpi / (96 * IM_ONE));
        int y3 = (int)(((int64_t)(lvl->bounds.top + (r3.top + r3.bottom) / 2)) * a.dpi / (96 * IM_ONE));
        s39_inval_calls = 0;
        w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .pointer_id = 1, .x = x2, .y = y2,
                                .pointer_kind = IM_POINTER_KIND_MOUSE});
        TEST(s39_inval_calls > 0);
        s39_inval_calls = 0;
        w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .pointer_id = 1, .x = x3, .y = y3,
                                .pointer_kind = IM_POINTER_KIND_MOUSE});
        TEST(s39_inval_calls > 0);
        s39_inval_calls = 0;
        w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 1, .x = x3, .y = y3,
                                .pointer_kind = IM_POINTER_KIND_MOUSE,
                                .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
        TEST(s39_inval_calls > 0);
        w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 1, .x = x3, .y = y3,
                                .pointer_kind = IM_POINTER_KIND_MOUSE,
                                .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    }
    a.invalidate = s39_real_inval;
    s39_open_result_menu(&w, 0);
    /* Down arrow from Copy skips separator to Undo (index 2). */
    key(&w, 40, 0);
    TEST(a.result_menu->menu.levels[0]->menu.focus == 2u);
    {
        im_peer_info pi = {0};
        TEST(im_peer_get_info(&a.result_menu->peer_tree, a.result_menu->menu.levels[0]->rows[2].peer, &pi) == IM_PEER_OK);
        TEST((pi.state_flags & IM_PEER_STATE_ENABLED) != 0u);
    }
    key(&w, 27, 0);
    TEST(calculator_switch(&w, STANDARD_PAGE));
    s39_open_result_menu(&w, 0);
    TEST(a.result_menu->item_count == 1);
    key(&w, 27, 0);
    TEST(calculator_switch(&w, PROGRAMMER_PAGE));
    s39_open_result_menu(&w, 0);
    TEST(a.result_menu->item_count == 1);
    key(&w, 27, 0);
    TEST(calculator_switch(&w, SCIENTIFIC_PAGE));

    /* Seed Memory and History for unified table-driven test. */
    scientific_free_undo(&a);
    key(&w, 27, 0);
    type(&w, "2+3="); /* history entry 0 = 5 */
    key(&w, 'M', IM_MOD_CTRL); /* memory[0] = 5 */
    calculator_bump_list(&a);
    key(&w, 27, 0);
    type(&w, "10");
    a.pane.open = false;
    key(&w, 'H', IM_MOD_ALT);
    TEST(a.pane.open);
    a.pane.tab = PANE_TAB_MEMORY;
    side_pane_sync_layout(&w);
    pane_paint_now(&w);

    /* Full Cartesian table: every change kind (15) x every undo route (0..5) & redo route (0..6). */
    typedef struct {
        const char *kind;
        const char *want_label;
    } Case;
    static const Case cases[] = {
        {"typing",              "typing"},
        {"calculation",         "calculation"},
        {"delete",              "delete"},
        {"clear",               "clear"},
        {"angle",               "angle change"},
        {"recall_mem",          "recall"},
        {"recall_hist",         "recall"},
        {"paste_sync",          "paste"},
        {"paste_async",         "paste"},
        {"keypad_mplus_empty",  "memory add"},
        {"keypad_mminus_empty", "memory subtract"},
        {"keypad_mplus",        "memory add"},
        {"keypad_mminus",       "memory subtract"},
        {"pane_mplus",          "memory add"},
        {"pane_mminus",         "memory subtract"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        const Case *cs = &cases[i];
        for (int ri = 0; ri < 7; ri++) {
            int undo_route = ri % 6;
            int redo_route = ri;
            char e0[SCI_MAX_EXPRESSION + 1], m0[128], e1[SCI_MAX_EXPRESSION + 1], m1[128];
            char ec[SCI_MAX_EXPRESSION + 1], mc[128];
            bool f0 = false, f1 = false, fc = false;
            Angle g0 = ANGLE_DEG, g1 = ANGLE_DEG, gc = ANGLE_DEG;
            if (txt_eq(cs->kind, "keypad_mplus_empty") || txt_eq(cs->kind, "keypad_mminus_empty")) {
                memory_clear(a.calc.memory);
                calculator_bump_list(&a);
                key(&w, 27, 0);
                type(&w, "5");
            } else {
                if (!a.calc.memory->count) {
                    key(&w, 27, 0);
                    type(&w, "5");
                    key(&w, 'M', IM_MOD_CTRL);
                    calculator_bump_list(&a);
                }
                if (txt_eq(cs->kind, "calculation")) {
                    key(&w, 27, 0);
                    type(&w, "7+8");
                } else if (txt_eq(cs->kind, "delete")) {
                    key(&w, 27, 0);
                    type(&w, "12");
                } else if (txt_eq(cs->kind, "clear")) {
                    key(&w, 27, 0);
                    type(&w, "99");
                } else if (txt_eq(cs->kind, "typing")) {
                    key(&w, 27, 0);
                    type(&w, "1");
                } else if (txt_eq(cs->kind, "recall_mem") || txt_eq(cs->kind, "recall_hist") ||
                           txt_eq(cs->kind, "paste_sync") || txt_eq(cs->kind, "paste_async")) {
                    key(&w, 27, 0);
                    type(&w, "9");
                } else if (txt_eq(cs->kind, "keypad_mplus") || txt_eq(cs->kind, "keypad_mminus") ||
                           txt_eq(cs->kind, "pane_mplus") || txt_eq(cs->kind, "pane_mminus")) {
                    key(&w, 27, 0);
                    type(&w, "3");
                }
            }
            s39_capture_state(&a, e0, sizeof e0, m0, sizeof m0, &f0, &g0);
            if (txt_eq(cs->kind, "typing")) {
                type(&w, "4");
            } else if (txt_eq(cs->kind, "calculation")) {
                type(&w, "=");
            } else if (txt_eq(cs->kind, "delete")) {
                key(&w, 8, 0);
            } else if (txt_eq(cs->kind, "clear")) {
                key(&w, 27, 0);
            } else if (txt_eq(cs->kind, "angle")) {
                s39_click_row(&w, PAGE_ACTION);
            } else if (txt_eq(cs->kind, "recall_mem")) {
                key(&w, 'R', IM_MOD_CTRL);
            } else if (txt_eq(cs->kind, "recall_hist")) {
                a.pane.tab = PANE_TAB_HISTORY;
                side_pane_sync_layout(&w);
                pane_paint_now(&w);
                int hx = px_of_dip((a.pane.list_rect.left + a.pane.list_rect.right) / 2, a.dpi);
                int hy = px_of_dip(a.pane.list_rect.top + 20 * IM_ONE, a.dpi);
                w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .x = hx, .y = hy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
                w.event(&w, &(im_event){.kind = IM_POINTER_UP, .x = hx, .y = hy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
            } else if (txt_eq(cs->kind, "paste_sync")) {
                txt_set(s39_clip_text, sizeof s39_clip_text, "123");
                s39_clip_busy_left = 0;
                key(&w, 'V', IM_MOD_CTRL);
            } else if (txt_eq(cs->kind, "paste_async")) {
                txt_set(s39_clip_text, sizeof s39_clip_text, "456");
                s39_clip_calls = 0;
                s39_clip_busy_left = 2;
                key(&w, 'V', IM_MOD_CTRL);
                TEST(clipboard_pending(&a));
                clock_ms += 40;
                w.tick(&w);
                clock_ms += 40;
                w.tick(&w);
                TEST(!clipboard_pending(&a) && s39_clip_calls >= 3u);
            } else if (txt_eq(cs->kind, "keypad_mplus") || txt_eq(cs->kind, "keypad_mplus_empty")) {
                key(&w, 'P', IM_MOD_CTRL);
            } else if (txt_eq(cs->kind, "keypad_mminus") || txt_eq(cs->kind, "keypad_mminus_empty")) {
                key(&w, 'Q', IM_MOD_CTRL);
            } else if (txt_eq(cs->kind, "pane_mplus") || txt_eq(cs->kind, "pane_mminus")) {
                a.pane.tab = PANE_TAB_MEMORY;
                side_pane_sync_layout(&w);
                int hx = px_of_dip((a.pane.list_rect.left + a.pane.list_rect.right) / 2, a.dpi);
                int hy = px_of_dip(a.pane.list_rect.top + 20 * IM_ONE, a.dpi);
                w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .x = hx, .y = hy});
                pane_paint_now(&w);
                const char *btn_name = txt_eq(cs->kind, "pane_mplus") ? "Add to memory entry" : "Subtract from memory entry";
                const RowItem *mi = pane_find_item(&a.pane, btn_name);
                TEST(mi != NULL);
                if (mi) {
                    RowItem copy_mi = *mi;
                    pane_click_item(&w, &copy_mi);
                }
            }
            s39_capture_state(&a, e1, sizeof e1, m1, sizeof m1, &f1, &g1);
            TEST(scientific_undo_enabled(&a));
            TEST(txt_eq(scientific_undo_action(&a), cs->want_label));
            char tip[128];
            scientific_command_tooltip(&a, false, tip, sizeof tip);
            TEST(s39_contains(tip, cs->want_label) && s39_contains(tip, "Ctrl+Z"));

            s39_undo_via(&w, undo_route);
            s39_capture_state(&a, ec, sizeof ec, mc, sizeof mc, &fc, &gc);
            TEST(txt_eq(ec, e0) && txt_eq(mc, m0) && fc == f0 && gc == g0);
            TEST(scientific_redo_enabled(&a) && txt_eq(scientific_redo_action(&a), cs->want_label));
            scientific_command_tooltip(&a, true, tip, sizeof tip);
            TEST(s39_contains(tip, cs->want_label) && s39_contains(tip, "Ctrl+Shift+Z"));

            s39_redo_via(&w, redo_route);
            s39_capture_state(&a, ec, sizeof ec, mc, sizeof mc, &fc, &gc);
            TEST(txt_eq(ec, e1) && txt_eq(mc, m1) && fc == f1 && gc == g1);
        }
    }

    /* Concurrent delayed paste + pending Memory M+ + open Scientific ResultMenu (F9 & F14). */
    char m0[128];
    scientific_free_undo(&a);
    memory_clear(a.calc.memory);
    calculator_bump_list(&a);
    key(&w, 27, 0);
    type(&w, "5");
    key(&w, 'P', IM_MOD_CTRL); /* empty Memory -> 5 (created) */
    key(&w, 'P', IM_MOD_CTRL); /* 5 -> 10 (updated) */
    s39_mem_text(&a, 0, m0, sizeof m0);
    TEST(a.calc.memory->count == 1 && txt_eq(m0, "10"));
    /* Undo both then redo both across empty-create boundary. */
    key(&w, 'Z', IM_MOD_CTRL);
    s39_mem_text(&a, 0, m0, sizeof m0);
    TEST(a.calc.memory->count == 1 && txt_eq(m0, "5"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(a.calc.memory->count == 0);
    key(&w, 'Y', IM_MOD_CTRL);
    s39_mem_text(&a, 0, m0, sizeof m0);
    TEST(a.calc.memory->count == 1 && txt_eq(m0, "5"));
    key(&w, 'Y', IM_MOD_CTRL);
    s39_mem_text(&a, 0, m0, sizeof m0);
    TEST(a.calc.memory->count == 1 && txt_eq(m0, "10"));
    /* (a) Delayed paste completes while Memory undo pending AND ResultMenu open. */
    txt_set(s39_clip_text, sizeof s39_clip_text, "789");
    s39_clip_calls = 0;
    s39_clip_busy_left = 2;
    key(&w, 'V', IM_MOD_CTRL);
    TEST(clipboard_pending(&a));
    s39_open_result_menu(&w, 0);
    TEST(s39_peer_help_eq(&a, 2, "Undo memory add (Ctrl+Z)", false));
    clock_ms += 40;
    w.tick(&w);
    clock_ms += 40;
    w.tick(&w);
    TEST(!clipboard_pending(&a) && a.result_menu->menu.depth > 0);
    TEST(txt_eq(a.result_menu->menu.levels[0]->items[2].label, "Undo paste"));
    TEST(s39_peer_help_eq(&a, 2, "Undo paste (Ctrl+Z)", false));
    s39_click_menu_item(&w, 2);
    TEST(txt_eq(scientific_undo_action(&a), "memory add"));
    /* (b) Delayed paste Escape cancellation preserves pending Memory undo and open menu label. */
    txt_set(s39_clip_text, sizeof s39_clip_text, "321");
    s39_clip_busy_left = 5;
    key(&w, 'V', IM_MOD_CTRL);
    TEST(clipboard_pending(&a));
    s39_open_result_menu(&w, 0);
    key(&w, 27, 0); /* closes menu */
    key(&w, 27, 0); /* cancels pending paste */
    TEST(!clipboard_pending(&a) && txt_eq(scientific_undo_action(&a), "memory add"));
    /* (c) Delayed paste invalid-text failure while ResultMenu is open preserves Memory undo. */
    txt_set(s39_clip_text, sizeof s39_clip_text, "%%%bad");
    s39_clip_busy_left = 2;
    key(&w, 'V', IM_MOD_CTRL);
    TEST(clipboard_pending(&a));
    s39_open_result_menu(&w, 0);
    clock_ms += 40;
    w.tick(&w);
    clock_ms += 40;
    w.tick(&w);
    TEST(!clipboard_pending(&a) && a.notice && txt_eq(scientific_undo_action(&a), "memory add"));
    TEST(s39_peer_help_eq(&a, 2, "Undo memory add (Ctrl+Z)", false));
    key(&w, 27, 0);

    /* Non-recording actions: caret move, focus change, close/reopen pane, failed paste. */
    key(&w, 27, 0);
    type(&w, "1234");
    key(&w, 'Z', IM_MOD_CTRL); /* seed redo */
    size_t u_before = scientific_undo_count(&a), r_before = scientific_redo_count(&a);
    a.focus = RESULT;
    key(&w, 37, 0); /* Left caret */
    key(&w, 39, 0); /* Right caret */
    key(&w, 36, 0); /* Home caret */
    key(&w, 35, 0); /* End caret */
    a.focus = MODE;
    key(&w, 'H', IM_MOD_ALT); /* close pane */
    key(&w, 'H', IM_MOD_ALT); /* reopen pane */
    txt_set(s39_clip_text, sizeof s39_clip_text, "%%%bad");
    s39_clip_busy_left = 0;
    key(&w, 'V', IM_MOD_CTRL);
    TEST(scientific_undo_count(&a) == u_before && scientific_redo_count(&a) == r_before);

    /* Stacked multiple M+ on same entry undo & redo both; external remove prunes stale memory only. */
    scientific_free_undo(&a);
    memory_clear(a.calc.memory);
    key(&w, 27, 0);
    type(&w, "10");
    key(&w, 'M', IM_MOD_CTRL); /* memory[0] = 10 */
    calculator_bump_list(&a);
    key(&w, 27, 0);
    type(&w, "5");
    key(&w, 'P', IM_MOD_CTRL); /* 15 */
    key(&w, 'P', IM_MOD_CTRL); /* 20 */
    char mb[128];
    s39_mem_text(&a, 0, mb, sizeof mb);
    TEST(txt_eq(mb, "20"));
    key(&w, 'Z', IM_MOD_CTRL);
    s39_mem_text(&a, 0, mb, sizeof mb);
    TEST(txt_eq(mb, "15"));
    key(&w, 'Z', IM_MOD_CTRL);
    s39_mem_text(&a, 0, mb, sizeof mb);
    TEST(txt_eq(mb, "10"));
    key(&w, 'Y', IM_MOD_CTRL);
    s39_mem_text(&a, 0, mb, sizeof mb);
    TEST(txt_eq(mb, "15"));
    key(&w, 'Z', IM_MOD_CTRL | IM_MOD_SHIFT);
    s39_mem_text(&a, 0, mb, sizeof mb);
    TEST(txt_eq(mb, "20"));
    /* External removal prunes stale SCI_UNDO_MEMORY while keeping SCI_UNDO_EXPR! */
    memory_remove(a.calc.memory, 0);
    calculator_bump_list(&a);
    TEST(scientific_undo_enabled(&a) && txt_eq(scientific_undo_action(&a), "typing"));

    /* Stage 1 OOM refusal with route-specific focus baselines (pointer, keyboard, menu). */
    scientific_free_undo(&a);
    key(&w, 27, 0);
    type(&w, "12+");
    size_t u_oom = scientific_undo_count(&a);
    calc_fail_allocation(1, true);
    s39_click_row(&w, SCI_UNDO);
    calc_fail_allocation(0, false);
    TEST(a.focus == NO_CONTROL && scientific_undo_count(&a) == u_oom && txt_eq(a.notice, calc_error_text(CALC_MEMORY)));
    a.focus = SCI_UNDO;
    calc_fail_allocation(1, true);
    key(&w, 13, 0);
    calc_fail_allocation(0, false);
    TEST(a.focus == SCI_UNDO && scientific_undo_count(&a) == u_oom);
    s39_open_result_menu(&w, 0);
    calc_fail_allocation(1, true);
    s39_click_menu_item(&w, 2);
    calc_fail_allocation(0, false);
    TEST(a.focus == RESULT && scientific_undo_count(&a) == u_oom);
    key(&w, 'Z', IM_MOD_CTRL); /* retry succeeds */
    TEST(scientific_undo_count(&a) == u_oom - 1);

    /* Open ResultMenu intercepts Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z and suppresses repeats. */
    scientific_free_undo(&a);
    key(&w, 27, 0);
    type(&w, "8");
    type(&w, "9");
    s39_open_result_menu(&w, 0);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 'Z', .mods = IM_MOD_CTRL, .key_repeat = true});
    TEST(a.result_menu->menu.depth > 0 && txt_eq(a.sci.text, "89"));
    key(&w, 'Z', IM_MOD_CTRL);
    TEST(!a.result_menu->menu.depth && txt_eq(a.sci.text, "8") && a.focus == RESULT);

    /* Toolbar cancellation matrix: drag-out + late release, touch cancel, DPI change. */
    PadRect ub = {0};
    TEST(calculator_bounds(&a, SCI_UNDO, &ub));
    int ux = ub.x + ub.w / 2, uy = ub.y + ub.h / 2;
    size_t uc = scientific_undo_count(&a);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 1, .x = ux, .y = uy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    w.event(&w, &(im_event){.kind = IM_POINTER_MOVE, .pointer_id = 1, .x = 0, .y = 0});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 1, .x = 0, .y = 0, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    TEST(scientific_undo_count(&a) == uc);
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 9, .x = ux, .y = uy});
    w.event(&w, &(im_event){.kind = IM_TOUCH_CANCEL, .pointer_id = 9});
    TEST(scientific_undo_count(&a) == uc);
    w.event(&w, &(im_event){.kind = IM_POINTER_DOWN, .pointer_id = 1, .x = ux, .y = uy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 120});
    w.event(&w, &(im_event){.kind = IM_POINTER_UP, .pointer_id = 1, .x = ux, .y = uy, .mouse_button = IM_MOUSE_BUTTON_PRIMARY});
    TEST(scientific_undo_count(&a) == uc);
    w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 96});

    /* Focus reconciliation on last-entry consumption and exact Tab order. */
    key(&w, 27, 0);
    scientific_free_undo(&a);
    type(&w, "5");
    a.focus = MODE;
    key(&w, 9, 0);
    TEST(a.focus == PAGE_ACTION);
    key(&w, 9, 0);
    TEST(a.focus == SCI_UNDO);
    key(&w, 9, 0);
    TEST(a.focus == HISTORY); /* SCI_REDO skipped when disabled */
    a.focus = SCI_UNDO;
    key(&w, 13, 0); /* consumes last undo entry -> advances to SCI_REDO */
    TEST(a.focus == SCI_REDO);

    /* Non-activating 450 ms touch long-press tooltip discovery on SCI_REDO (both ticked and delayed timer). */
    PadRect rdb = {0};
    TEST(calculator_bounds(&a, SCI_REDO, &rdb));
    int rdx = rdb.x + rdb.w / 2, rdy = rdb.y + rdb.h / 2;
    size_t rc = scientific_redo_count(&a);
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 12, .x = rdx, .y = rdy, .pointer_kind = IM_POINTER_KIND_TOUCH});
    clock_ms += 460;
    w.tick(&w);
    TEST(a.sci_tip.tip.is_open && a.sci_tip.suppress_activate);
    PadRect rb = {0};
    TEST(calculator_bounds(&a, RESULT, &rb));
    TEST(a.sci_tip.tip.placed_rect.bottom <= (im_fixed)((int64_t)rb.y * 96 * IM_ONE / a.dpi) + IM_ONE);
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 12, .x = rdx, .y = rdy, .pointer_kind = IM_POINTER_KIND_TOUCH});
    TEST(scientific_redo_count(&a) == rc); /* release did NOT activate */
    key(&w, 27, 0);
    TEST(!a.sci_tip.tip.is_open);
    /* F1: Delayed frame timer (no tick between touch down and touch up after 500 ms). */
    w.event(&w, &(im_event){.kind = IM_TOUCH_DOWN, .pointer_id = 13, .x = rdx, .y = rdy, .pointer_kind = IM_POINTER_KIND_TOUCH});
    clock_ms += 500;
    w.event(&w, &(im_event){.kind = IM_TOUCH_UP, .pointer_id = 13, .x = rdx, .y = rdy, .pointer_kind = IM_POINTER_KIND_TOUCH});
    TEST(a.sci_tip.tip.is_open && scientific_redo_count(&a) == rc);
    key(&w, 27, 0);
    TEST(!a.sci_tip.tip.is_open);

    /* F10: 32-entry FIFO eviction verifying exact reverse LIFO order, surviving oldest entry, and labels. */
    scientific_free_undo(&a);
    key(&w, 27, 0);
    for (int k = 0; k < 35; k++) {
        char dig[2] = {(char)('0' + (k % 10)), 0};
        if (k % 3 == 2) s39_click_row(&w, PAGE_ACTION);
        else type(&w, dig);
    }
    TEST(scientific_undo_count(&a) == SCI_UNDO_CAP);
    for (int step = 0; step < SCI_UNDO_CAP; step++) {
        int orig_k = 34 - step;
        const char *want_act = (orig_k % 3 == 2) ? "angle change" : "typing";
        TEST(scientific_undo_enabled(&a) && txt_eq(scientific_undo_action(&a), want_act));
        key(&w, 'Z', IM_MOD_CTRL);
    }
    TEST(!scientific_undo_enabled(&a) && scientific_undo_count(&a) == 0);
    /* Surviving oldest entry was k=3 (typing), NOT k=0..2 (evicted). */
    TEST(a.sci.length == 2);

    /* F8: Real DPI 100..300% (96, 144, 192, 288) x text_scale 100..225% layout integrity. */
    static const int dpis[4] = {96, 144, 192, 288};
    static const uint32_t scales[4] = {100, 150, 200, 225};
    for (int di = 0; di < 4; di++) {
        w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = dpis[di]});
        a.dpi = dpis[di];
        a.width = pages[SCIENTIFIC_PAGE].width * dpis[di] / 96;
        a.height = pages[SCIENTIFIC_PAGE].height * dpis[di] / 96;
        for (int si = 0; si < 4; si++) {
            FirstRow row = {0};
            TEST(calculator_row(&a, SCIENTIFIC_PAGE, pages[SCIENTIFIC_PAGE].width, scales[si], &row));
            im_fixed deg_right = 0, undo_left = 0, redo_right = 0, hist_left = 0;
            for (int r = 0; r < row.count; r++) {
                if (row.items[r].control == PAGE_ACTION)
                    deg_right = row.items[r].x + row.items[r].width;
                if (row.items[r].control == SCI_UNDO) {
                    undo_left = row.items[r].x;
                    TEST(row.items[r].height >= 32 * IM_ONE);
                }
                if (row.items[r].control == SCI_REDO) {
                    redo_right = row.items[r].x + row.items[r].width;
                    TEST(row.items[r].height >= 32 * IM_ONE);
                }
                if (row.items[r].control == HISTORY)
                    hist_left = row.items[r].x;
            }
            TEST(undo_left >= deg_right && redo_right <= hist_left);
            TEST(row.min_width >= 200 && row.min_width <= 900);
        }
    }
    w.event(&w, &(im_event){.kind = IM_DPI_CHANGED, .dpi = 96});
    a.dpi = 96;
    a.width = pages[SCIENTIFIC_PAGE].width;
    a.height = pages[SCIENTIFIC_PAGE].height;

    /* F12: Light/Dark tooltip wraps text at 225% text_scale with zero pixels drawn outside placed_rect. */
    scientific_free_undo(&a);
    key(&w, 27, 0);
    system_style.text_scale_percent = 225;
    a.row.text_scale = 225;
    TEST(calculator_row(&a, SCIENTIFIC_PAGE, pages[SCIENTIFIC_PAGE].width, 225, &a.row));
    a.focus = SCI_REDO;
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = 13, .mods = 0}); /* disabled focus tip or synthetic hold */
    a.sci_tip.target = SCI_REDO;
    scientific_tooltip_refresh(&a);
    a.sci_tip.tip.is_open = true;
    scientific_tooltip_refresh(&a);
    {
        im_rect tr = a.sci_tip.tip.placed_rect;
        TEST(tr.right - tr.left <= 320 * IM_ONE);
        TEST(tr.bottom - tr.top > 36 * IM_ONE);
        TEST(tr.left >= 0 && tr.right <= a.width * IM_ONE);
        size_t npx = (size_t)a.width * (size_t)a.height;
        uint32_t *p_open = im_alloc(npx * sizeof *p_open);
        uint32_t *p_closed = im_alloc(npx * sizeof *p_closed);
        TEST(p_open && p_closed);
        if (p_open && p_closed) {
            im_canvas c_open = {.pixels = p_open, .width = a.width, .height = a.height,
                                .scale = 1.0f, .full_redraw = true};
            im_canvas c_closed = {.pixels = p_closed, .width = a.width, .height = a.height,
                                  .scale = 1.0f, .full_redraw = true};
            a.sci_tip.tip.is_open = true;
            calculator_paint(&w, &c_open);
            a.sci_tip.tip.is_open = false;
            calculator_paint(&w, &c_closed);
            int l = tr.left / IM_ONE - 2, t = tr.top / IM_ONE - 2;
            int r = (tr.right + IM_ONE - 1) / IM_ONE + 2, b = (tr.bottom + IM_ONE - 1) / IM_ONE + 2;
            int outside_diff = 0;
            for (int y = 0; y < a.height; y++) {
                for (int x = 0; x < a.width; x++) {
                    if (x >= l && x <= r && y >= t && y <= b) continue;
                    if (p_open[(size_t)y * (size_t)a.width + (size_t)x] !=
                        p_closed[(size_t)y * (size_t)a.width + (size_t)x])
                        outside_diff++;
                }
            }
            TEST(outside_diff == 0);
        }
        im_free(p_open);
        im_free(p_closed);
    }
    system_style.text_scale_percent = 100;
    scientific_tooltip_dismiss(&a);

    calculator_free(&a);
}

int im_main(void) {
    int count = 0;
    char **args = im_args(&count);
    if (args && count == 3 && im_equal(args[1], "--clipboard-isolated")) {
        clipboard_isolated_tests(args[2]);
        im_args_free(args);
        return failures ? 1 : 0;
    }
    track_pages = args && count == 2 && im_equal(args[1], "--track-pages");
    bool live_only = track_pages || (args && count == 2 && im_equal(args[1], "--live-pages"));
    bool fit_dark = args && count == 2 && im_equal(args[1], "--fit-dark");
    bool fit_light = args && count == 2 && im_equal(args[1], "--fit-light");
    bool controls = args && count == 2 && im_equal(args[1], "--controls");
    const char *themes[] = {"--redraw-light", "--redraw-dark", "--redraw-contrast", "--redraw-small-light",
                            "--redraw-small-dark", "--redraw-small-contrast"};
    int redrawn = -1;
    for (int i = 0; i < 6; i++)
        if (args && count == 2 && im_equal(args[1], themes[i])) redrawn = i;
    im_args_free(args);
    if (redrawn >= 0) {
        if (redrawn < 3) partial_redraw(redrawn);
        else partial_small(redrawn - 3);
        TEST(im_window_open_count() == 0);
        return failures ? 1 : 0;
    }
    if (fit_dark || fit_light) {
        fitting(fit_light);
        TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
        return failures ? 1 : 0;
    }
    live_pages();
    if (live_only) return failures ? 1 : 0;
    live_erase();
    small_keys();
    small_goes_on();
    small_ends();
    small_tests();
    clipboard_tests();
    clipboard_async_tests();
    erase_tests();
    interactions();
    pane_tests();
    pane_small_tests();
    pane_round1_tests();
    scientific_tests();
    scientific_undo_redo_tests();
    guide_window_keys();
    if (!controls) {
        fitting(false);
        fitting(true);
    }
    routing();
    test_activation();
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) return 1;
    TEST(txt_eq(a.shown, "0") && !std_has_memory(&a.calc) && history_count(&a.history) == 0);
    TEST(a.host.clipboard_get_utf8 && a.host.clipboard_set_utf8);
    a.host.clipboard_get_utf8 = read_text;
    a.host.clipboard_set_utf8 = write_text;
    a.clipboard_sequence = test_clipboard_sequence;
    a.clipboard_error = test_clipboard_error;
    test_clip_err = IM_CLIPBOARD_ERR_BUSY;
    test_clip_seq = 1u;
    a.host.now_ms = test_time;
    clock_ms = 10000;
    TEST(!calculator_enabled(&a, 0) && !calculator_enabled(&a, 1));
    key(&w, 9, IM_MOD_SHIFT);
    TEST(a.focus == calculator_last_key(&a));
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = '7'});
    type(&w, "7");
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = '7'});
    type(&w, "7");
    w.event(&w, &(im_event){.kind = IM_KEY_UP, .key = '7'});
    TEST(txt_eq(a.shown, "7"));
    key(&w, 27, 0);
    click(&w, 4);
    TEST(std_has_memory(&a.calc));
    click(&w, 0);
    TEST(!std_has_memory(&a.calc));
    Num huge = num_from_decimal_exact("1", 1, false, 1233),
        tiny = num_from_decimal_exact("1", 1, false, -1233);
    TEST(memory_write(a.calc.memory, MEM_STORE, 0, &huge) == CALC_OK);
    TEST(std_paste(&a.calc, &tiny) == CALC_OK);
    click(&w, 2);
    TEST(a.notice && txt_eq(a.notice, "Overflow"));
    int order = 1;
    TEST(num_cmp(memory_get(a.calc.memory, 0), &huge, &order) == CALC_OK && !order);
    num_free(&huge);
    num_free(&tiny);
    click(&w, 0);
    key(&w, 27, 0);
    type(&w, "10+");
    txt_set(clipboard, sizeof clipboard, "1,234.5");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(reads == 1 && txt_eq(a.shown, "1,234.5"));
    key(&w, 13, 0);
    TEST(txt_eq(a.shown, "1,244.5"));
    key(&w, 'C', IM_MOD_CTRL);
    TEST(writes == 1 && txt_eq(clipboard, "1244.5") && txt_eq(a.notice, "Copied"));
    busy = true;
    click(&w, RESULT);
    TEST(writes == 2 && clipboard_pending(&a) && !a.notice);
    for (int t = 0; t < 62; t++) {
        clock_ms += 25;
        calculator_tick(&w);
    }
    TEST(!clipboard_pending(&a) && txt_eq(a.notice, "Copy failed. Try again."));
    key(&w, 'V', IM_MOD_CTRL);
    TEST(reads == 2 && clipboard_pending(&a));
    for (int t = 0; t < 62; t++) {
        clock_ms += 25;
        calculator_tick(&w);
    }
    TEST(!clipboard_pending(&a) && txt_eq(a.shown, "1,244.5"));
    busy = false;
    int writes_after_busy = writes;
    txt_set(clipboard, sizeof clipboard, "1,2");
    key(&w, 'V', IM_MOD_CTRL);
    TEST(txt_eq(a.shown, "1,244.5"));
    key(&w, 27, 0);
    type(&w, "123");
    point(&w, 8, IM_POINTER_DOWN);
    point(&w, 7, IM_POINTER_MOVE);
    point(&w, 8, IM_POINTER_UP);
    TEST(txt_eq(a.shown, "123"));
    point(&w, 8, IM_TOUCH_DOWN);
    a.repeat_at = im_host_now_ms(&a.host);
    w.tick(&w);
    point(&w, 8, IM_TOUCH_UP);
    TEST(txt_eq(a.shown, "12"));
    point(&w, 8, IM_POINTER_DOWN);
    point(&w, 8, IM_POINTER_CANCEL);
    point(&w, 8, IM_POINTER_UP);
    TEST(txt_eq(a.shown, "12"));
    w.event(&w,
            &(im_event){.kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 296, .y = 18});
    w.event(&w,
            &(im_event){.kind = IM_POINTER_UP, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 296, .y = 18});
    TEST(a.theme == FOLLOW_SYSTEM && txt_eq(a.shown, "12"));
    for (int y = 34; y <= 35; y++) {
        w.event(&w, &(im_event){
                        .kind = IM_POINTER_DOWN, .mouse_button = IM_MOUSE_BUTTON_PRIMARY, .x = 296, .y = y});
        TEST(a.down == HISTORY);
        w.event(&w, &(im_event){.kind = IM_POINTER_CANCEL});
    }
    type(&w, "/0=");
    key(&w, 'C', IM_MOD_CTRL);
    TEST(a.calc.error == CALC_DIV_ZERO && writes == writes_after_busy);
    key(&w, 27, 0);
    for (int route = 0; route < 4; route++) {
        for (int i = 0; i < pad_count(PAD_STD); i++) {
            sequence(&w, route, "\0334");
            route_key(&w, 4, route);
            sequence(&w, route, "\0337");
            Standard other;
            if (!std_init(&other, NULL)) {
                TEST(false);
                continue;
            }
            std_key(&other, STD_KEY_4);
            std_key(&other, STD_KEY_MS);
            std_key(&other, STD_KEY_C);
            std_key(&other, STD_KEY_7);
            std_key(&other, (StdKey)pad_key(PAD_STD, i)->action);
            size_t count = history_count(&a.history);
            route_key(&w, i, route);
            TEST(txt_eq(a.calc.display, other.display) && a.calc.pending == other.pending);
            TEST(txt_eq(a.calc.expression, other.expression) && a.calc.error == other.error);
            TEST(a.calc.memory->count == other.memory->count);
            if (other.memory->count) {
                int order = 1;
                TEST(num_cmp(memory_get(a.calc.memory, 0), memory_get(other.memory, 0), &order) == CALC_OK &&
                     order == 0);
            }
            TEST(history_count(&a.history) <= count + 1);
            std_free(&other);
            if (std_has_memory(&a.calc)) route_key(&w, 0, route);
        }
    }
    key(&w, 27, 0);
    key(&w, 9, 0);
    TEST(a.focus == MODE);
    key(&w, 9, 0);
    key(&w, 9, 0);
    key(&w, 9, 0);
    TEST(a.focus == RESULT);
    key(&w, 9, 0);
    int focus = a.focus;
    key(&w, 13, 0);
    TEST(a.focus == focus && std_has_memory(&a.calc));
    TEST(w.backdrop == IM_BACKDROP_MICA);
    TEST(!w.event(&w, &(im_event){.kind = IM_THEME_CHANGED}));
    TEST(im_font_glyph_index(&a.regular, '1') != 0);
    im_glyph_metrics glyph;
    TEST(im_font_glyph_metrics(&a.regular, im_font_glyph_index(&a.regular, '1'), &glyph));
    TEST(im_font_scale_units(&a.regular, glyph.advance_width, 16 * IM_ONE) == 565248);
    test_digits(&a);
    test_fallback(&a);
    test_advances(&a);
    w.event(&w, &(im_event){.kind = IM_KEY_DOWN, .key = '7'});
    TEST(w.event(&w, &(im_event){.kind = IM_WINDOW_FOCUS_LOST}));
    TEST(!a.held['7'] && !a.skip_text);
    test_appearance(&w);
    test_paint(&w);
    row_states(&w);
    pages_test(&w);
    calculator_free(&a);
    memory_entry_arith_tests();
    scientific_live_preview_tests();
    scientific_diagnostic_tests();
    programmer_tests();
    programmer_carry_indicator_tests();
    programmer_persistent_shift_tests();
    scientific_undo_redo_commands_tests();
    clipboard_pending_indicator_tests();
    TEST(calc_live_bytes() == 0 && im_window_open_count() == 0);
    return failures ? 1 : 0;
}
