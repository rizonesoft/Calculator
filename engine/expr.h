/* Scientific mode: an expression evaluator with precedence and parentheses.
 *
 *   + - * / (also the x and division signs), binary mod (remainder), ^ (right to left, -2^2 is -4),
 *   postfix %, ! and ² (% divides by 100), implicit multiplication (2pi, 3(4+1)), constants pi and e,
 *   ans, functions sqrt cbrt root(x,n) abs exp ln log (base 10) sin cos tan asin acos atan,
 *   and the square root sign binding to a primary operand. Trigonometry uses the angle mode. */
#pragma once
#include "func.h"
#include "history.h"
#include "memory.h"

#define SCI_MAX_EXPRESSION (HISTORY_EXPR_MAX - 1)
#define SCI_MAX_DEPTH 100   /* each nested pair of brackets uses 2 */

typedef enum {
    SCI_DIAG_NONE = 0,
    SCI_DIAG_MISSING_OPERAND,
    SCI_DIAG_UNKNOWN_FUNCTION,
    SCI_DIAG_WRONG_ARGC,
    SCI_DIAG_INVALID_DOMAIN
} SciDiagKind;

typedef enum {
    SCI_SUB_NONE = 0,
    SCI_SUB_AFTER_OP,
    SCI_SUB_EMPTY_PARENS,
    SCI_SUB_EMPTY_FUNC,
    SCI_SUB_HERE,
    SCI_DOM_SQRT,
    SCI_DOM_LN,
    SCI_DOM_LOG,
    SCI_DOM_ASIN,
    SCI_DOM_ACOS,
    SCI_DOM_FACT,
    SCI_DOM_ROOT_ZERO,
    SCI_DOM_ROOT_EVEN,
    SCI_DOM_POW_NEG,
    SCI_DOM_GENERIC
} SciDiagSub;

typedef struct {
    SciDiagKind kind;
    SciDiagSub sub;
    uint8_t expected_argc;
    char subject[16];
    size_t span_start;
    size_t span_end;
    size_t caret_pos;
    bool has_span;
} SciDiagDetail;

/* Evaluates text; ans may be NULL (then "ans" is 0). The result is poisoned on error:
 * CALC_SYNTAX for malformed text, otherwise the error of the calculation. */
Num expr_eval(const char *text, size_t length, Angle angle, const Num *ans);
/* Like expr_eval, distinguishing CALC_UNFINISHED from CALC_SYNTAX and recording the error byte offset. */
Num expr_eval_at(const char *text, size_t length, Angle angle, const Num *ans, size_t *out_error_pos);
/* Like expr_eval_at, also populating structured diagnostic details and offending span. */
Num expr_eval_diag(const char *text, size_t length, Angle angle, const Num *ans, size_t *out_error_pos,
                   SciDiagDetail *out_diag);
/* Validates full expression grammar independently of arithmetic errors (for example 1/0+garbage fails).
 * Returns CALC_OK, CALC_SYNTAX, CALC_UNFINISHED, CALC_OVERFLOW, or CALC_MEMORY. */
int expr_validate(const char *text, size_t length, size_t *out_error_pos);
/* Like expr_validate, also populating structured diagnostic details on syntax errors. */
int expr_validate_diag(const char *text, size_t length, size_t *out_error_pos, SciDiagDetail *out_diag);
/* Formats a structured diagnostic (or fallback error) into out. Zero heap allocation. */
void sci_diag_format(const SciDiagDetail *diag, int fallback_error, char *out, size_t cap);

typedef struct {
    char text[SCI_MAX_EXPRESSION + 1];
    size_t length;
    size_t caret;
    size_t error_pos;
    bool has_error_pos;
    SciDiagDetail error_diag;
    Angle angle;
    Num ans;
    Num prev_ans;                  /* ans before the most recent successful sci_equals */
    bool has_prev_ans;
    Angle prev_angle;
    int error;
    bool finished;                 /* the text was just evaluated */
    char display[NUM_TEXT_MAX];    /* the last result or the error */
    Memory *memory;                /* borrowed, may be NULL for expression-only use */
    History *history;              /* may be NULL */
} Scientific;

bool sci_init(Scientific *s, History *history, Memory *memory);
int sci_recall_expression(Scientific *s, const HistoryEntry *entry);
int sci_recall(Scientific *s, const Num *saved);
int sci_recall_at(Scientific *s, const Num *saved);
int sci_memory(Scientific *s, MemoryKey key, int index);
int sci_memory_at(Scientific *s, MemoryKey key, int index);
void sci_free(Scientific *s);
void sci_set_angle(Scientific *s, Angle angle);
void sci_set_caret(Scientific *s, size_t pos);
/* delta: -1 left one codepoint, +1 right one codepoint, -2 Home, +2 End. */
void sci_move_caret(Scientific *s, int delta);
/* Clears error, error_pos, has_error_pos, and error_diag at the owning engine layer. */
void sci_clear_error(Scientific *s);
/* Reopens a finished expression for editing while restoring prev_ans when available. */
void sci_reopen(Scientific *s);
/* Recomputes error_pos for an errored unfinished expression without mutating state. */
bool sci_diagnose_error(const Scientific *s, size_t *out_pos);
/* Like sci_diagnose_error, also populating structured diagnostic details and offending span. */
bool sci_diagnose_error_detail(const Scientific *s, size_t *out_pos, SciDiagDetail *out_diag);
/* End-based editing wrappers (always append or delete at the end when unfinished). */
void sci_insert(Scientific *s, const char *text);
void sci_backspace(Scientific *s);
/* Caret-based editing operations (operate at s->caret). sci_try_insert_at is atomic on overflow. */
int sci_try_insert_at(Scientific *s, const char *text);
void sci_insert_at(Scientific *s, const char *text);
void sci_backspace_at(Scientific *s);
void sci_ce_at(Scientific *s);
void sci_erase_at(Scientific *s);
int sci_paste_expression(Scientific *s, const char *text, size_t length);
int sci_paste_expression_diag(Scientific *s, const char *text, size_t length, SciDiagDetail *out_diag);
void sci_clear(Scientific *s);
/* Evaluates the text; on success the result becomes ans (saving prior ans in prev_ans) and is recorded
 * in the history. Returns the error. Auto-closes valid open brackets on success only; preserves original
 * text on error, and when memory runs out (CALC_MEMORY) nothing at all is changed. */
int sci_equals(Scientific *s);

/* Status returned by sci_preview. */
typedef enum {
    PREVIEW_EMPTY = 0,
    PREVIEW_SUPPRESSED,
    PREVIEW_INCOMPLETE,
    PREVIEW_ERROR,
    PREVIEW_BUDGET,
    PREVIEW_MEMORY,
    PREVIEW_OK
} SciPreviewStatus;

enum {
    SCI_PREVIEW_MAX_OPS = 128,
    SCI_PREVIEW_MAX_ALLOCS = 8000,
    SCI_PREVIEW_MAX_STEPS = 4000
};

/* Budget for sci_preview. max_ops is enforced by Parser.ops/Parser.max_ops in engine/expr.c;
 * max_allocs, max_steps, and should_abort/ctx are enforced by CalcAbort in engine/big.c. */
typedef struct {
    uint32_t max_ops;
    uint32_t max_allocs;
    uint32_t max_steps;
    bool (*should_abort)(void *ctx);
    void *ctx;
} SciPreviewBudget;

/* Evaluates a live preview of s without mutating s, its history, or its memory.
 * On every non-PREVIEW_OK exit, out is emptied and *out_val (if non-NULL) is zeroed.
 * On PREVIEW_OK, *out_val (if non-NULL) transfers ownership to the caller, who calls num_free(). */
SciPreviewStatus sci_preview(const Scientific *s, const SciPreviewBudget *budget, char *out, size_t cap,
                             Num *out_val);
