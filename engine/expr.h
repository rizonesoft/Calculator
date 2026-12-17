/* Scientific mode: an expression evaluator with precedence and parentheses.
 *
 *   + - * / (also the x and division signs), mod and %, ^ (right to left, -2^2 is -4),
 *   postfix ! and ², implicit multiplication (2pi, 3(4+1)), constants pi and e, ans,
 *   functions sqrt cbrt root(x,n) abs exp ln log (base 10) sin cos tan asin acos atan,
 *   and the square root sign before a number. Trigonometry uses the angle mode. */
#pragma once
#include "func.h"
#include "history.h"
#include "memory.h"

#define SCI_MAX_EXPRESSION (HISTORY_EXPR_MAX - 1)
#define SCI_MAX_DEPTH 100   /* each nested pair of brackets uses 2 */

/* Evaluates text; ans may be NULL (then "ans" is 0). The result is poisoned on error:
 * CALC_SYNTAX for malformed text, otherwise the error of the calculation. */
Num expr_eval(const char *text, size_t length, Angle angle, const Num *ans);

typedef struct {
    char text[SCI_MAX_EXPRESSION + 1];
    size_t length;
    Angle angle;
    Num ans;
    int error;
    bool finished;                 /* the text was just evaluated */
    char display[NUM_TEXT_MAX];    /* the last result or the error */
    Memory *memory;                /* borrowed, may be NULL for expression-only use */
    History *history;              /* may be NULL */
} Scientific;

bool sci_init(Scientific *s, History *history, Memory *memory);
int sci_recall_expression(Scientific *s, const HistoryEntry *entry);
int sci_recall(Scientific *s, const Num *saved);
int sci_memory(Scientific *s, MemoryKey key, int index);
void sci_free(Scientific *s);
void sci_set_angle(Scientific *s, Angle angle);
/* Appends text (a key, or a pasted expression); text past the length limit is dropped. */
void sci_insert(Scientific *s, const char *text);
void sci_backspace(Scientific *s);   /* removes the last character, or the last whole UTF-8 sign */
void sci_clear(Scientific *s);
/* Evaluates the text; on success the result becomes ans and is recorded in the history. Returns the
 * error. A calculation error is shown and kept in s->error; when memory runs out (CALC_MEMORY)
 * nothing at all is changed. */
int sci_equals(Scientific *s);
