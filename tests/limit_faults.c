/* The real window with one planted fault. Each must break the limit that is there to find it. */
#include "../src/standard.h"
#include <impossible/text.h>
#include <impossible/thread.h>

static char fault;
static im_window extra[64];
static int actions, opened;

/* On a busy computer a start counts by its own work, of which this holds a part. */
enum { LATE_START = 2000 };

static uint32_t now(im_window *w) { return im_host_now_ms(&((Calculator *)w->user)->host); }

static void wait_ms(im_window *w, uint32_t ms) {
    uint32_t start = now(w);
    while (now(w) - start < ms) {}
}

static void nothing(void *context) { (void)context; }

static void blank(im_window *w, im_canvas *canvas) {
    (void)w;
    for (int i = 0; i < canvas->width * canvas->height; i++) canvas->pixels[i] = 0;
}

/* Memory at every action; a thread's handle or a hidden window with its icon at every twentieth. */
static bool leaking(im_window *w, const im_event *e) {
    if (e->kind == IM_POINTER_DOWN || e->kind == IM_TEXT_INPUT) {
        bool now_and_then = ++actions % 20 == 0;
        if (fault == 'm') {
            volatile char *more = im_alloc(4096);
            if (more) more[0] = 1;
        }
        if (fault == 'h' && now_and_then) {
            im_thread *thread;
            im_thread_start(&thread, nothing, NULL);
        }
        if (fault == 'o' && now_and_then && opened < 64) {
            static const uint32_t icon[16 * 16];
            im_window *more = &extra[opened++];
            *more = (im_window){.title = L"Leak", .width = 80, .height = 80, .paint = blank};
            if (im_window_open(more, false)) im_window_set_icon_rgba(more, icon, 16, 16);
        }
    }
    return calculator_event(w, e);
}

static bool whole(im_window *w, const im_event *e) {
    bool handled = calculator_event(w, e);
    im_window_invalidate(w, 0, 0, w->last_width, w->last_height);
    wait_ms(w, 50);
    return handled;
}

static void busy(im_window *w) {
    calculator_tick(w);
    im_window_invalidate(w, 0, 0, w->last_width, w->last_height);
    im_window_request_frame(w, 50);
}

/* The key looks right at once, but the readout keeps its old number for a while. */
static char old[sizeof((Calculator *)0)->shown];
static uint32_t late;

static void remind(im_window *w) {
    int32_t left = (int32_t)(late - now(w));
    if (late && left > 0) im_window_request_frame(w, (uint32_t)left);
}

static bool numbered(im_window *w, const im_event *e) {
    Calculator *a = w->user;
    char before[sizeof old];
    memcpy(before, a->shown, sizeof before);
    bool handled = calculator_event(w, e);
    if (e->kind == IM_POINTER_UP && !txt_eq(before, a->shown)) {
        memcpy(old, before, sizeof old);
        late = now(w) + 200;
    }
    remind(w); /* each event may have set the timer anew */
    return handled;
}

static void swap(Calculator *a) {
    char kept[sizeof old];
    memcpy(kept, a->shown, sizeof kept);
    memcpy(a->shown, old, sizeof old);
    memcpy(old, kept, sizeof old);
}

static void stale(im_window *w, im_canvas *canvas) {
    bool wrong = late && (int32_t)(now(w) - late) < 0;
    if (wrong) swap(w->user);
    calculator_paint(w, canvas);
    if (wrong) swap(w->user);
}

static void catch_up(im_window *w) {
    calculator_tick(w);
    im_window_invalidate(w, 0, 0, w->last_width, w->last_height);
    remind(w); /* the timer may be a little early */
}

static bool stopped(im_window *w, const im_event *e) {
    if (e->kind == IM_POINTER_DOWN) wait_ms(w, 60000);
    return calculator_event(w, e);
}

static void stopped_picture(im_window *w, im_canvas *canvas) {
    if (((Calculator *)w->user)->down != NO_CONTROL) wait_ms(w, 60000);
    calculator_paint(w, canvas);
}

/* The operator that waits for a number has no ring. */
static void unringed(im_window *w, im_canvas *canvas) {
    Calculator *a = w->user;
    bool waits = a->calc.after_op;
    a->calc.after_op = false;
    calculator_paint(w, canvas);
    a->calc.after_op = waits;
}

/* A first picture of the background alone, and the keys long after it. */
static int pictures;
static void background(im_window *w, im_canvas *canvas) {
    if (pictures++) {
        calculator_paint(w, canvas);
        return;
    }
    for (int i = 0; i < canvas->width * canvas->height; i++)
        canvas->pixels[i] = 0xff202020u + 0x010101u * (uint32_t)(i / canvas->width / 8 + i % canvas->width / 8);
    im_window_request_frame(w, 1);
}

static void slow_keys(im_window *w) {
    if (pictures == 1) wait_ms(w, LATE_START);
    calculator_tick(w);
    im_window_invalidate(w, 0, 0, w->last_width, w->last_height);
}

/* A window that hangs in its first picture. */
static void frozen(im_window *w, im_canvas *canvas) {
    wait_ms(w, 60000);
    calculator_paint(w, canvas);
}

/* A plus that takes away. */
static bool wrong_sum(im_window *w, const im_event *e) {
    im_event other = *e;
    if (e->kind == IM_TEXT_INPUT && e->codepoint == '+') other.codepoint = '-';
    return calculator_event(w, &other);
}

/* No fault: the text size of a person who needs it larger. */
static im_host_result (*usual)(void *, im_appearance *);
static im_host_result large_text(void *context, im_appearance *out) {
    im_host_result found = usual(context, out);
    out->text_scale_percent = 200;
    return found;
}

int im_main(void) {
    int count = 0;
    char **args = im_args(&count);
    if (!args || count != 2) return 2;
    fault = args[1][0];
    im_args_free(args);
    Calculator app;
    im_window window;
    if (!calculator_init(&app, &window)) return 1;
    if (fault == 'd') wait_ms(&window, LATE_START);
    if (fault == 'n') wait_ms(&window, 60000);
    if (fault == 'e') {
        usual = app.host.appearance;
        app.host.appearance = large_text;
    }
    if (fault == 'p') window.paint = stopped_picture;
    window.event = fault == 'w'   ? whole
                   : fault == 'r' ? numbered
                   : fault == 'x' ? stopped
                   : fault == 'a' ? wrong_sum
                                  : leaking;
    if (fault == 'r') {
        window.paint = stale;
        window.tick = catch_up;
    }
    if (fault == 'u') window.paint = unringed;
    if (fault == 'f') window.paint = frozen;
    if (fault == 'b') {
        window.paint = background;
        window.tick = slow_keys;
    }
    if (fault == 't') window.tick = busy;
    if (!im_window_open(&window, false)) return 1;
    if (fault == 't') im_window_request_frame(&window, 50);
    im_window_run_loop();
    calculator_free(&app);
    return 0;
}
