#include "standard.h"
#include <impossible/file.h>
#include "../engine/text.h"

static bool fixture(im_window *window) {
    Calculator *app = window->user;
    const char *ops[] = {"8*120=", "24*12=", "960+288=", "*1.15="};
    const char *want[] = {"960", "288", "1,248", "1,435.20"};
    for (int i = 0; i < 4; i++) {
        for (const char *s = ops[i]; *s; s++) {
            int key = pad_lookup(PAD_STD, *s);
            PadRect r;
            if (!calculator_bounds(app, key, &r)) return false;
            im_event event = {.kind = IM_POINTER_DOWN, .x = r.x + r.w / 2, .y = r.y + r.h / 2};
            window->event(window, &event);
            event.kind = IM_POINTER_UP;
            window->event(window, &event);
        }
        if (!txt_eq(app->shown, want[i])) return false;
    }
    return history_count(&app->history) == 4 && !app->calc.has_memory;
}

static void capture(im_window *window, im_canvas *canvas) {
    Calculator *a = window->user;
    calculator_paint(window, canvas);
    if (window->painted || a->failed) return;
    /* Save a separate diagnostic from the same native renderer at the reference scale.
     * The acceptance gate always compares the actual client, never this offscreen buffer. */
    if (a->dpi != 96 && a->dpi > 0) {
        im_canvas probe = {.width = 320, .height = 478, .scale = 1.0f};
        probe.pixels = im_alloc(320 * 478 * 4);
        if (!probe.pixels) {
            a->failed = true;
            return;
        }
        Calculator diagnostic = *a;
        im_window sample = *window;
        sample.user = &diagnostic;
        sample.painted = true;
        calculator_paint(&sample, &probe);
        if (diagnostic.failed ||
            im_write("renderer96.bgra", probe.pixels, 320 * 478 * 4, false, "diagnostic") != IM_OK)
            a->failed = true;
        im_free(probe.pixels);
    }
    int dimensions[] = {canvas->width, canvas->height, a->dpi};
    if (im_write("dimensions.bin", dimensions, sizeof dimensions, false, "size") != IM_OK ||
        im_write("standard.bgra", canvas->pixels, (size_t)canvas->width * canvas->height * 4, false, "frame") !=
            IM_OK)
        a->failed = true;
}

int im_main(void) {
    Calculator app;
    im_window window;
    if (!calculator_init(&app, &window)) return 1;
    bool test = im_has_argument(L"--capture-standard");
    if (test) {
        app.light = im_has_argument(L"--light");
        if (!fixture(&window)) {
            calculator_free(&app);
            return 2;
        }
        window.paint = capture;
    }
    bool ok = im_window_run(&window, test || im_has_argument(L"--one-frame"));
    calculator_free(&app);
    return ok && !app.failed ? 0 : 3;
}
