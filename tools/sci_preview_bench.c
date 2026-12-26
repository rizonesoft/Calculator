/* Persistent stdin/stdout Scientific live-preview benchmark host (Linux/POSIX).
 * Mirrors `qalc -t` interactive pipe boundaries: one long-lived process, `set angle deg`,
 * warmup expression, then one line-delimited preview evaluation per stdin line. */
#include <stdio.h>
#include <string.h>
#include "engine.h"
#include "../engine/text.h"

static void append_token_expr(Scientific *sc, const char *line) {
    char mapped[SCI_MAX_EXPRESSION * 4 + 1];
    size_t out = 0;
    for (size_t i = 0; line[i] && out + 4 < sizeof mapped;) {
        if (strncmp(line + i, "sqrt(", 5) == 0) {
            static const char rad[] = "\xe2\x88\x9a(";
            size_t rn = sizeof rad - 1;
            memcpy(mapped + out, rad, rn);
            out += rn;
            i += 5;
        } else if (line[i] == '*') {
            mapped[out++] = '\xc3';
            mapped[out++] = '\x97';
            i++;
        } else if (line[i] == '/') {
            mapped[out++] = '\xc3';
            mapped[out++] = '\xb7';
            i++;
        } else if (line[i] == '-') {
            mapped[out++] = '\xe2';
            mapped[out++] = '\x88';
            mapped[out++] = '\x92';
            i++;
        } else {
            mapped[out++] = line[i++];
        }
    }
    mapped[out] = 0;
    sci_insert_at(sc, mapped);
}

int im_main(void) {
    Scientific sc;
    sci_init(&sc, NULL, NULL);
    sci_set_angle(&sc, ANGLE_DEG);

    char line[SCI_MAX_EXPRESSION + 64];
    char out[NUM_TEXT_MAX];
    while (fgets(line, sizeof line, stdin)) {
        size_t n = strlen(line);
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (n == 0) continue;
        if (strncmp(line, "set ", 4) == 0) continue;
        sci_clear(&sc);
        sci_set_angle(&sc, ANGLE_DEG);
        append_token_expr(&sc, line);
        Num v = {0};
        SciPreviewStatus st = sci_preview(&sc, NULL, out, sizeof out, &v);
        num_free(&v);
        if (st == PREVIEW_OK) {
            fputs(out, stdout);
            fputc('\n', stdout);
        } else {
            fputs("ERR\n", stdout);
        }
        fflush(stdout);
    }
    sci_free(&sc);
    return 0;
}
