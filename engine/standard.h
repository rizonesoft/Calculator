/* Standard mode: a desk calculator with immediate execution, driven by key events.
 * 2 + 3 x shows 5 as soon as x is pressed; = repeats the last operation. */
#pragma once
#include "history.h"
#include "num.h"

#define STD_ENTRY_DIGITS 32

typedef enum {
    STD_KEY_0, STD_KEY_1, STD_KEY_2, STD_KEY_3, STD_KEY_4,
    STD_KEY_5, STD_KEY_6, STD_KEY_7, STD_KEY_8, STD_KEY_9,
    STD_KEY_POINT, STD_KEY_NEGATE,
    STD_KEY_ADD, STD_KEY_SUBTRACT, STD_KEY_MULTIPLY, STD_KEY_DIVIDE,
    STD_KEY_PERCENT, STD_KEY_RECIPROCAL, STD_KEY_SQUARE, STD_KEY_SQRT,
    STD_KEY_EQUALS, STD_KEY_CE, STD_KEY_C, STD_KEY_BACKSPACE,
    STD_KEY_MC, STD_KEY_MR, STD_KEY_MS, STD_KEY_MPLUS, STD_KEY_MMINUS
} StdKey;

typedef enum { STD_OP_NONE, STD_OP_ADD, STD_OP_SUBTRACT, STD_OP_MULTIPLY, STD_OP_DIVIDE } StdOp;

typedef struct {
    Num acc;                /* left operand of the pending operation */
    Num cur;                /* the value shown when no entry is being typed */
    Num last_operand;       /* for repeated equals */
    Num memory;
    char entry[48];         /* the number being typed */
    bool entering;
    StdOp pending, last_op;
    bool after_op;          /* the last key was an operator */
    bool has_memory;
    int error;              /* CALC_OK or the error shown */
    char operand_text[96];  /* operand written as sqr(...), 1/(...) after a unary key */
    char expression[200];
    char display[NUM_TEXT_MAX];
    History *history;       /* may be NULL */
} Standard;

/* False when memory ran out; nothing is left allocated then. */
bool std_init(Standard *s, History *history);
void std_free(Standard *s);
/* Returns the calculation error the key ended in (shown by the calculator, CALC_OK otherwise), or
 * CALC_MEMORY when memory ran out, in which case the calculator is exactly as it was before the key. */
int std_key(Standard *s, StdKey key);
/* Replace only the current operand. Pending binary work and memory survive. */
int std_paste(Standard *s, const Num *operand);

static inline const char *std_display(const Standard *s) { return s->display; }
static inline const char *std_expression(const Standard *s) { return s->expression; }
static inline int std_error(const Standard *s) { return s->error; }
static inline bool std_has_memory(const Standard *s) { return s->has_memory; }
