#include "../src/standard.h"
#include "../engine/text.h"

static int failures, reads, writes;
static char clipboard[256];
static bool busy;
#define TEST(x)                                                                                                   \
    do {                                                                                                          \
        if (!(x)) {                                                                                               \
            im_print("Failed: " #x "\n");                                                                         \
            failures++;                                                                                           \
        }                                                                                                         \
    } while (0)

static im_host_result read_text(void *ctx, char *buf, size_t cap, size_t *len) {
    (void)ctx;
    reads++;
    if (busy) return IM_HOST_FAILED;
    *len = txt_len(clipboard);
    txt_set(buf, cap, clipboard);
    return IM_HOST_OK;
}
static im_host_result write_text(void *ctx, const char *buf, size_t n) {
    (void)ctx;
    writes++;
    if (busy || n >= sizeof clipboard) return IM_HOST_FAILED;
    txt_set(clipboard, sizeof clipboard, buf);
    return IM_HOST_OK;
}
static void key(im_window *w, int vk, int mods) {
    w->event(w, &(im_event){.kind = IM_KEY_DOWN, .key = vk, .mods = (uint32_t)mods});
    w->event(w, &(im_event){.kind = IM_KEY_UP, .key = vk});
}
static void type(im_window *w, const char *text) {
    while (*text)
        w->event(w, &(im_event){.kind = IM_TEXT_INPUT, .codepoint = (uint32_t)*text++});
}
static void point(im_window *w, int index, im_event_kind kind) {
    PadRect r;
    if (!calculator_bounds(w->user, index, &r)) {
        TEST(false);
        return;
    }
    w->event(w, &(im_event){.kind = kind, .x = r.x + r.w / 2, .y = r.y + r.h / 2});
}
static void click(im_window *w, int index) {
    point(w, index, IM_POINTER_DOWN);
    point(w, index, IM_POINTER_UP);
}
static int colored(const im_canvas *canvas, int x, int y, int side, uint32_t base) {
    int n = 0;
    for (int row = y; row < y + side; row++)
        for (int col = x; col < x + side; col++)
            if ((canvas->pixels[row * canvas->width + col] & 0xffffff) != (base & 0xffffff)) n++;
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
        uint32_t base = canvas.pixels[width / 2];
        if (i == 5) TEST((base & 0xffffff) == 0x111111);
        int side = 20 * dpi / 96;
        TEST(colored(&canvas, width - 36 * dpi / 96, 8 * dpi / 96, side, base) > 10);
        TEST(colored(&canvas, width - 36 * dpi / 96, 45 * dpi / 96, side, base) > 10);
        PadRect r;
        TEST(calculator_bounds(a, 5, &r) && r.x == (9 * dpi + 48) / 96);
        TEST(r.y == (194 * dpi + 48) / 96);
        im_free(canvas.pixels);
    }
}

int im_main(void) {
    Calculator a;
    im_window w;
    if (!calculator_init(&a, &w)) return 1;
    TEST(txt_eq(a.shown, "0") && !std_has_memory(&a.calc) && history_count(&a.history) == 0);
    TEST(a.host.clipboard_get_utf8 && a.host.clipboard_set_utf8);
    a.host.clipboard_get_utf8 = read_text;
    a.host.clipboard_set_utf8 = write_text;
    TEST(!calculator_enabled(&a, 0) && !calculator_enabled(&a, 1));
    key(&w, 9, IM_MOD_SHIFT);
    TEST(a.focus == RESULT);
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
    TEST(writes == 1 && txt_eq(clipboard, "1,244.5") && txt_eq(a.notice, "Copied"));
    busy = true;
    click(&w, RESULT);
    TEST(writes == 2 && txt_eq(a.notice, "Copy failed"));
    key(&w, 'V', IM_MOD_CTRL);
    TEST(reads == 2 && txt_eq(a.shown, "1,244.5"));
    busy = false;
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
    click(&w, THEME);
    TEST(a.light && txt_eq(a.shown, "12"));
    type(&w, "/0=");
    key(&w, 'C', IM_MOD_CTRL);
    TEST(a.calc.error == CALC_DIV_ZERO && writes == 2);
    key(&w, 27, 0);
    for (int i = 0; i < 29; i++) {
        key(&w, 27, 0);
        type(&w, "4");
        click(&w, 4);
        Standard other;
        TEST(std_init(&other, NULL));
        std_key(&other, STD_KEY_4);
        std_key(&other, STD_KEY_MS);
        std_key(&other, (StdKey)pad_key(PAD_STD, i)->action);
        click(&w, i);
        TEST(txt_eq(a.calc.display, other.display) && a.calc.pending == other.pending);
        std_free(&other);
        click(&w, 0);
    }
    key(&w, 27, 0);
    key(&w, 9, 0);
    int focus = a.focus;
    key(&w, 13, 0);
    TEST(a.focus == focus && std_has_memory(&a.calc));
    test_paint(&w);
    calculator_free(&a);
    return failures ? 1 : 0;
}
