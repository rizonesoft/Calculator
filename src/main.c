#include "standard.h"

int im_main(void) {
    if (im_has_argument(L"--design-state")) return 2; /* Capture producer belongs to D01 T02 §9. */
    Calculator app;
    im_window window;
    if (!calculator_init(&app, &window)) return 1;
    bool ok = im_window_run(&window, im_has_argument(L"--one-frame"));
    calculator_free(&app);
    return ok && !app.failed ? 0 : 3;
}
