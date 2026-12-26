#include "standard.h"
#include "func.h"
#include "text.h"
#include <impossible/base.h>

/* Each key is one transaction. The handlers work on a copy of the state (t->n), and any number
 * that changes is a newly built value. Only when everything, display text included, has been
 * built does the key commit, by moving the new values in; if memory runs out first, the new
 * values are freed and the calculator is exactly as it was. */
enum { F_ACC, F_CUR, F_LAST, F_COUNT };

typedef struct {
    Standard n;
    unsigned replaced;      /* bit per number field holding a value built by this key */
    int err;                /* set when memory ran out: the key is abandoned */
    int shown_error;        /* a calculation error the key ends in (the calculator shows it) */
    bool record;
    MemoryKey memory_key;
    bool write_memory;
    char record_expression[HISTORY_EXPR_MAX], record_result[HISTORY_RESULT_MAX];
} Tx;

static Num *field(Standard *s, int f) {
    return f == F_ACC ? &s->acc : f == F_CUR ? &s->cur : &s->last_operand;
}

static const char *op_symbol(StdOp op) {
    switch (op) {
    case STD_OP_ADD: return " + ";
    case STD_OP_SUBTRACT: return " - ";
    case STD_OP_MULTIPLY: return " \xC3\x97 ";
    case STD_OP_DIVIDE: return " \xC3\xB7 ";
    default: return " ";
    }
}

static Num apply(const Num *a, StdOp op, const Num *b) {
    switch (op) {
    case STD_OP_ADD: return num_add(a, b);
    case STD_OP_SUBTRACT: return num_sub(a, b);
    case STD_OP_MULTIPLY: return num_mul(a, b);
    case STD_OP_DIVIDE:
        if (num_is_zero(a) && num_is_zero(b)) return num_error(CALC_UNDEFINED);
        return num_div(a, b);
    default: return num_copy(b);
    }
}

/* Puts a value in a number field of the new state; false when the key must stop. */
static bool store(Tx *t, int f, Num v) {
    int err = num_err(&v);
    if (err) {
        num_free(&v);
        if (!t->err) t->err = err;
        return false;
    }
    Num *slot = field(&t->n, f);
    if (t->replaced & (1u << f)) num_free(slot);
    *slot = v;
    t->replaced |= 1u << f;
    return true;
}

static const Num *get(Tx *t, int f) {
    return field(&t->n, f);
}

static bool format(Tx *t, const Num *x, char *out, size_t cap) {
    int err = num_to_text(x, out, cap);
    if (err && !t->err) t->err = err;
    return !err;
}

static bool zero_all(Tx *t) {
    return store(t, F_ACC, num_zero()) && store(t, F_CUR, num_zero()) && store(t, F_LAST, num_zero());
}

/* C: everything but the memory list. */
static bool clear_calculation(Tx *t) {
    Standard *w = &t->n;
    if (!zero_all(t)) return false;
    w->entry[0] = '0';
    w->entry[1] = 0;
    w->entering = true;
    w->pending = w->last_op = STD_OP_NONE;
    w->left_text[0] = 0;
    w->after_op = false;
    w->error = CALC_OK;
    w->operand_text[0] = 0;
    w->expression[0] = 0;
    return true;
}

/* A calculation error (divide by zero, ...): the calculator shows it and starts over. */
static void fail(Tx *t, int err) {
    if (!clear_calculation(t)) return;
    t->n.entering = false;
    /* Failed steps are visible until the next edit, never added to history. */
    txt_set(t->n.expression, sizeof t->n.expression, t->record_expression);
    t->n.error = err;
    t->shown_error = err;
}

/* A computed value becomes the current number, or its calculation error is shown. */
static bool settle(Tx *t, int f, Num v) {
    int err = num_err(&v);
    if (err && err != CALC_MEMORY) {
        num_free(&v);
        fail(t, err);
        return false;
    }
    if (!store(t, f, v)) return false;
    if (f == F_CUR) t->n.entering = false;
    return true;
}

/* Rebuilds "acc op operand" for the preview line. */
static bool show_pending(Tx *t) {
    Standard *w = &t->n;
    char text[NUM_TEXT_MAX];
    w->expression[0] = 0;
    if (w->pending != STD_OP_NONE) {
        if (!format(t, &w->acc, text, sizeof text)) return false;
        txt_cat(w->expression, sizeof w->expression, w->left_text[0] ? w->left_text : text);
        txt_cat(w->expression, sizeof w->expression, op_symbol(w->pending));
    }
    if (txt_len(w->expression) + txt_len(w->operand_text) >= HISTORY_EXPR_MAX) {
        t->err = CALC_OVERFLOW;
        return false;
    }
    txt_cat(w->expression, sizeof w->expression, w->operand_text);
    size_t n = txt_len(w->expression);
    if (n && w->expression[n - 1] == ' ') w->expression[n - 1] = 0;   /* "5 +" while waiting for the next number */
    return true;
}

/* The number being typed, or the current one. */
static bool value(Tx *t, Num *x) {
    const Standard *w = &t->n;
    *x = w->entering ? num_parse(w->entry, txt_len(w->entry)) : num_copy(&w->cur);
    int err = num_err(x);
    if (err) {
        num_free(x);
        if (!t->err) t->err = err;
        return false;
    }
    return true;
}

static void start_entry(Tx *t) {
    Standard *w = &t->n;
    w->entry[0] = '0';
    w->entry[1] = 0;
    w->entering = true;
    w->after_op = false;
    w->operand_text[0] = 0;
    if (w->pending == STD_OP_NONE) w->expression[0] = 0;   /* a new calculation */
}

static void key_digit(Tx *t, int digit) {
    Standard *w = &t->n;
    if (!w->entering) start_entry(t);
    size_t length = txt_len(w->entry), digits = 0;
    for (size_t i = 0; i < length; i++) digits += w->entry[i] >= '0' && w->entry[i] <= '9';
    if (digits >= STD_ENTRY_DIGITS) return;
    if (txt_eq(w->entry, "0")) length = 0;
    w->entry[length] = (char)('0' + digit);
    w->entry[length + 1] = 0;
}

static void key_point(Tx *t) {
    Standard *w = &t->n;
    if (!w->entering) start_entry(t);
    for (const char *p = w->entry; *p; p++) {
        if (*p == '.') return;
    }
    txt_cat_char(w->entry, sizeof w->entry, '.');
}

/* Unary functions replace the current number at once and are written into the preview. */
static void key_unary(Tx *t, StdKey key) {
    Standard *w = &t->n;
    Num x, result;
    if (!value(t, &x)) return;
    const char *before;
    switch (key) {
    case STD_KEY_NEGATE: result = num_neg(&x); before = "negate("; break;
    case STD_KEY_RECIPROCAL: {
        Num one = num_from_i64(1);
        result = num_div(&one, &x);
        num_free(&one);
        before = "1/(";
        break;
    }
    case STD_KEY_SQUARE: result = num_mul(&x, &x); before = "sqr("; break;
    default: result = num_sqrt(&x); before = "\xE2\x88\x9A("; break;
    }
    char inner[sizeof w->operand_text];
    bool ok = true;
    if (w->operand_text[0]) txt_set(inner, sizeof inner, w->operand_text);
    else ok = format(t, &x, inner, sizeof inner);
    num_free(&x);
    if (!ok) {
        num_free(&result);
        return;
    }
    if (num_err(&result) && txt_len(before) + txt_len(inner) + 1 < sizeof t->record_expression) {
        txt_set(t->record_expression, sizeof t->record_expression, before);
        txt_cat(t->record_expression, sizeof t->record_expression, inner);
        txt_cat(t->record_expression, sizeof t->record_expression, ")");
    }
    if (!settle(t, F_CUR, result)) return;
    if (txt_len(before) + txt_len(inner) + 1 >= sizeof w->operand_text) {
        t->err = CALC_OVERFLOW;
        return;
    }
    txt_set(w->operand_text, sizeof w->operand_text, before);
    txt_cat(w->operand_text, sizeof w->operand_text, inner);
    txt_cat(w->operand_text, sizeof w->operand_text, ")");
    w->after_op = false;
    show_pending(t);
}

static void key_negate(Tx *t) {
    Standard *w = &t->n;
    if (!w->entering) {
        key_unary(t, STD_KEY_NEGATE);
        return;
    }
    if (w->entry[0] == '-') {
        memmove(w->entry, w->entry + 1, txt_len(w->entry));
        return;
    }
    for (const char *p = w->entry; *p; p++) {
        if (*p >= '1' && *p <= '9') {         /* a nonzero entry; -0 is never shown */
            memmove(w->entry + 1, w->entry, txt_len(w->entry) + 1);
            w->entry[0] = '-';
            return;
        }
    }
}

/* Writes "left op right =" into the preview and keeps the history line for the commit. A side
 * written as sqr(...) or the like is given as text; otherwise its number is shown. */
static bool describe(Tx *t, const Num *left, const char *left_text, StdOp op, const Num *right, const char *right_text, const Num *result) {
    Standard *w = &t->n;
    char l[NUM_TEXT_MAX], r[NUM_TEXT_MAX], out[NUM_TEXT_MAX];
    if (!format(t, left, l, sizeof l) || !format(t, right, r, sizeof r) || (!num_err(result) && !format(t, result, out, sizeof out))) return false;
    if (txt_len(left_text ? left_text : l) + txt_len(op_symbol(op)) +
        txt_len(right_text ? right_text : r) >= HISTORY_EXPR_MAX) {
        t->err = CALC_OVERFLOW;
        return false;
    }
    txt_set(t->record_expression, sizeof t->record_expression, left_text ? left_text : l);
    txt_cat(t->record_expression, sizeof t->record_expression, op_symbol(op));
    txt_cat(t->record_expression, sizeof t->record_expression, right_text ? right_text : r);
    if (num_err(result)) {
        txt_cat(t->record_expression, sizeof t->record_expression, " =");
        return true;
    }
    txt_set(t->record_result, sizeof t->record_result, out);
    t->record = true;
    txt_set(w->expression, sizeof w->expression, t->record_expression);
    txt_cat(w->expression, sizeof w->expression, " =");
    return true;
}

static void key_operator(Tx *t, StdOp op) {
    Standard *w = &t->n;
    if (w->after_op) {                        /* 5 + x changes + to x */
        w->pending = op;
        show_pending(t);
        return;
    }
    Num x;
    if (!value(t, &x)) return;
    Num result = w->pending != STD_OP_NONE ? apply(get(t, F_ACC), w->pending, &x) : num_copy(&x);
    if (num_err(&result) && num_err(&result) != CALC_MEMORY)
        describe(t, get(t, F_ACC), w->left_text[0] ? w->left_text : NULL, w->pending, &x,
                 w->operand_text[0] ? w->operand_text : NULL, &result);
    num_free(&x);
    if (!settle(t, F_ACC, result)) return;
    if (!settle(t, F_CUR, num_copy(get(t, F_ACC)))) return;
    /* A chained operator starts a new step with the computed subtotal. */
    txt_set(w->left_text, sizeof w->left_text, w->pending == STD_OP_NONE ? w->operand_text : "");
    w->pending = op;
    w->entering = false;
    w->after_op = true;
    w->operand_text[0] = 0;
    show_pending(t);
}

static void key_equals(Tx *t) {
    Standard *w = &t->n;
    Num x, result;
    if (!value(t, &x)) return;
    const char *written = w->operand_text[0] ? w->operand_text : NULL;    /* how the shown number was reached */
    bool ok = true;
    if (w->pending != STD_OP_NONE) {
        StdOp op = w->pending;
        result = apply(get(t, F_ACC), op, &x);
        if (num_err(&result) != CALC_MEMORY)
            ok = describe(t, get(t, F_ACC), w->left_text[0] ? w->left_text : NULL, op, &x, written, &result);
        if (ok && !num_err(&result)) {
            ok = store(t, F_LAST, num_copy(&x));
            if (ok) w->last_op = op;
        }
    } else if (w->last_op != STD_OP_NONE) {   /* repeat the last operation on what is shown, which is the left side */
        result = apply(&x, w->last_op, get(t, F_LAST));
        if (num_err(&result) != CALC_MEMORY) ok = describe(t, &x, written, w->last_op, get(t, F_LAST), NULL, &result);
    } else {
        result = num_copy(&x);
        char text[NUM_TEXT_MAX];
        ok = format(t, &x, text, sizeof text);
        if (ok) {
            txt_set(w->expression, sizeof w->expression, text);
            txt_cat(w->expression, sizeof w->expression, " =");
        }
    }
    num_free(&x);
    if (!ok) {
        num_free(&result);
        return;
    }
    if (!settle(t, F_CUR, result)) return;
    w->pending = STD_OP_NONE;
    w->left_text[0] = 0;
    w->after_op = false;
    w->operand_text[0] = 0;
}

static void key_percent(Tx *t) {
    Standard *w = &t->n;
    Num x, hundred = num_from_i64(100), result;
    if (!value(t, &x)) {
        num_free(&hundred);
        return;
    }
    if (w->pending == STD_OP_ADD || w->pending == STD_OP_SUBTRACT) {
        Num part = num_mul(get(t, F_ACC), &x);
        result = num_div(&part, &hundred);
        num_free(&part);
    } else if (w->pending != STD_OP_NONE) {
        result = num_div(&x, &hundred);
    } else {
        result = num_zero();
    }
    num_free(&x);
    num_free(&hundred);
    if (!settle(t, F_CUR, result)) return;
    if (!format(t, get(t, F_CUR), w->operand_text, sizeof w->operand_text)) return;
    w->after_op = false;
    show_pending(t);
}

static void key_backspace(Tx *t) {
    Standard *w = &t->n;
    if (!w->entering) return;
    size_t length = txt_len(w->entry);
    w->entry[length - 1] = 0;
    if (length == 1 || txt_eq(w->entry, "-")) txt_set(w->entry, sizeof w->entry, "0");
}

static void key_memory(Tx *t, StdKey key) {
    Num x;
    if (!value(t, &x) || !store(t, F_CUR, x)) return;
    t->n.entering = false;
    t->write_memory = true;
    t->memory_key = key == STD_KEY_MS ? MEM_STORE : key == STD_KEY_MPLUS ? MEM_ADD : MEM_SUBTRACT;
}

static void refresh(Tx *t) {
    Standard *w = &t->n;
    if (w->error) txt_set(w->display, sizeof w->display, calc_error_text(w->error));
    else if (w->entering) txt_set(w->display, sizeof w->display, w->entry);
    else format(t, &w->cur, w->display, sizeof w->display);
}

static int commit_key(Standard *s, Tx *t) {
    if (!t->err) refresh(t);
    if (!t->err && t->write_memory) {
        /* Evaluate without consuming the operation, repeating equals or recording history. */
        if (t->n.pending == STD_OP_NONE) {
            t->err = memory_write(s->memory, t->memory_key, 0, &t->n.cur);
        } else {
            Num result = apply(&t->n.acc, t->n.pending, &t->n.cur);
            t->err = memory_write(s->memory, t->memory_key, 0, &result);
            num_free(&result);
        }
    }
    if (!t->err && t->record)
        t->err = history_add(s->history, HISTORY_STANDARD, t->record_expression, t->record_result, &t->n.cur);
    if (t->err) {                              /* abandon the key: free what it built, change nothing */
        for (int f = 0; f < F_COUNT; f++) {
            if (t->replaced & (1u << f)) num_free(field(&t->n, f));
        }
        return t->err;
    }
    for (int f = 0; f < F_COUNT; f++) {
        if (t->replaced & (1u << f)) num_free(field(s, f));
    }
    *s = t->n;
    return t->shown_error;
}

static int inject_value(Standard *s, const Num *operand, bool keep_repeat) {
    if (!s || !operand) return CALC_INVALID;
    Tx t = {.n = *s};
    if (!store(&t, F_CUR, num_copy(operand))) return commit_key(s, &t);
    t.n.error = CALC_OK;
    if (!keep_repeat) t.n.last_op = STD_OP_NONE;
    t.n.entering = t.n.after_op = false;
    t.n.operand_text[0] = 0;
    show_pending(&t);
    return commit_key(s, &t);
}

int std_paste(Standard *s, const Num *operand) {
    return inject_value(s, operand, false);
}

int std_memory_at(Standard *s, MemoryKey key, int index, uint8_t places) {
    if (!s || !s->memory || (key != MEM_ADD && key != MEM_SUBTRACT) || places > NUM_SHOWN_DIGITS)
        return CALC_INVALID;
    if (s->error) return s->error;
    if (s->after_op) return CALC_UNFINISHED;
    if (!s->memory->count || !memory_get(s->memory, index)) return CALC_INVALID;
    Tx t = {.n = *s};
    Num x;
    if (value(&t, &x) && store(&t, F_CUR, x)) {
        t.n.entering = false;
        refresh(&t);
    }
    if (!t.err) {
        if (t.n.pending == STD_OP_NONE) {
            t.err = memory_update_at(s->memory, key, index, &t.n.cur, places);
        } else {
            Num result = apply(&t.n.acc, t.n.pending, &t.n.cur);
            int rerr = num_err(&result);
            t.err = rerr ? rerr : memory_update_at(s->memory, key, index, &result, places);
            num_free(&result);
        }
    }
    if (t.err) {
        for (int f = 0; f < F_COUNT; f++) {
            if (t.replaced & (1u << f)) num_free(field(&t.n, f));
        }
        return t.err;
    }
    for (int f = 0; f < F_COUNT; f++) {
        if (t.replaced & (1u << f)) num_free(field(s, f));
    }
    *s = t.n;
    return CALC_OK;
}

int std_recall_value(Standard *s, const Num *operand) {
    return inject_value(s, operand, true);
}

int std_recall(Standard *s, int index) {
    const Num *value = memory_get(s->memory, index);
    if (!value || s->error) return CALC_INVALID;
    return std_paste(s, value);
}

int std_key(Standard *s, StdKey key) {
    if (key == STD_KEY_MC) {
        if (!std_has_memory(s)) return CALC_INVALID;
        memory_clear(s->memory);
        return CALC_OK;
    }
    if (key == STD_KEY_MR) return std_recall(s, 0);
    if (key >= STD_KEY_MS && key <= STD_KEY_MMINUS) {
        if (s->error) return s->error;
        if (s->after_op) return CALC_UNFINISHED;
    }
    if ((int)key < STD_KEY_0 || (int)key > STD_KEY_MMINUS) return CALC_OK;     /* not a key */
    Tx t = {0};
    t.n = *s;
    bool run = true;
    if (s->error) {
        if (key == STD_KEY_CE || key == STD_KEY_C || key == STD_KEY_BACKSPACE) key = STD_KEY_C;
        else if (key <= STD_KEY_POINT) run = clear_calculation(&t);    /* a digit starts afresh */
        else return CALC_OK;
    }
    if (run) {
        switch (key) {
        case STD_KEY_POINT: key_point(&t); break;
        case STD_KEY_NEGATE: key_negate(&t); break;
        case STD_KEY_ADD: key_operator(&t, STD_OP_ADD); break;
        case STD_KEY_SUBTRACT: key_operator(&t, STD_OP_SUBTRACT); break;
        case STD_KEY_MULTIPLY: key_operator(&t, STD_OP_MULTIPLY); break;
        case STD_KEY_DIVIDE: key_operator(&t, STD_OP_DIVIDE); break;
        case STD_KEY_PERCENT: key_percent(&t); break;
        case STD_KEY_RECIPROCAL:
        case STD_KEY_SQUARE:
        case STD_KEY_SQRT: key_unary(&t, key); break;
        case STD_KEY_EQUALS: key_equals(&t); break;
        case STD_KEY_CE: start_entry(&t); break;
        case STD_KEY_C: clear_calculation(&t); break;
        case STD_KEY_BACKSPACE: key_backspace(&t); break;
        case STD_KEY_MS:
        case STD_KEY_MPLUS:
        case STD_KEY_MMINUS: key_memory(&t, key); break;
        default: key_digit(&t, (int)key - STD_KEY_0); break;
        }
    }
    return commit_key(s, &t);
}

bool std_init(Standard *s, History *history) {
    memset(s, 0, sizeof *s);
    s->acc = num_zero();
    s->cur = num_zero();
    s->last_operand = num_zero();
    s->memory = calc_alloc(sizeof(Memory));
    s->history = history;
    if (num_err(&s->acc) || num_err(&s->cur) || num_err(&s->last_operand) || !s->memory) {
        std_free(s);
        return false;
    }
    s->entry[0] = '0';
    s->entering = true;
    s->display[0] = '0';
    return true;
}

void std_free(Standard *s) {
    num_free(&s->acc);
    num_free(&s->cur);
    num_free(&s->last_operand);
    memory_clear(s->memory);
    calc_free(s->memory);
    s->memory = NULL;
}
