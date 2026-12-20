#include "standard.h"
#include <impossible/text.h>

int im_main(void) {
    int count = 0;
    char **args = im_args(&count);
    if (!args) return 1;
    bool once = count == 2 && im_equal(args[1], "--one-frame");
    im_args_free(args);
    if (count != 1 && !once) return 2;
    Calculator app;
    im_window window;
    if (!calculator_init(&app, &window)) return 1;
    calculator_system_numbers(&app);
    bool ok = im_window_run(&window, once);
    calculator_free(&app);
    return ok && !app.failed && !app.key_failed ? 0 : 3;
}
