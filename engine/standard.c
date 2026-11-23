#include "standard.h"
#include "func.h"
#include "text.h"
#include <impossible/base.h>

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
    case STD_OP_DIVIDE: return num_div(a, b);
    default: return num_copy(b);
    }
}

static void put(Num *dst, Num value) {
    num_free(dst);
    *dst = value;
}

static void format(const Num *x, char *out, size_t cap) {
    num_to_text(x, out, cap);
}

static void refresh(Standard *s) {
    if (s->error) txt_set(s->display, sizeof s->display, calc_error_text(s->error));
    else if (s->entering) txt_set(s->display, sizeof s->display, s->entry);
    else format(&s->cur, s->display, sizeof s->display);
}

static void clear_calculation(Standard *s) {
    put(&s->acc, num_zero());
    put(&s->cur, num_zero());
    s->entry[0] = '0';
    s->entry[1] = 0;
    s->entering = true;
    s->pending = s->last_op = STD_OP_NONE;
    s->after_op = false;
    s->error = CALC_OK;
    s->operand_text[0] = 0;
    s->expression[0] = 0;
}

static void fail(Standard *s, int err) {
    clear_calculation(s);
    s->entering = false;
    s->error = err;
}

/* Rebuilds "acc op operand" for the preview line. */
static void show_pending(Standard *s) {
    char text[NUM_TEXT_MAX];
    s->expression[0] = 0;
    if (s->pending != STD_OP_NONE) {
        format(&s->acc, text, sizeof text);
        txt_cat(s->expression, sizeof s->expression, text);
        txt_cat(s->expression, sizeof s->expression, op_symbol(s->pending));
    }
    txt_cat(s->expression, sizeof s->expression, s->operand_text);
    size_t n = txt_len(s->expression);
    if (n && s->expression[n - 1] == ' ') s->expression[n - 1] = 0;   /* "5 +" while waiting for the next number */
}

static Num value(const Standard *s) {
    return s->entering ? num_parse(s->entry, txt_len(s->entry)) : num_copy(&s->cur);
}

/* Takes a computed value as the current number, or shows its error. */
static bool set_current(Standard *s, Num v) {
    int err = num_err(&v);
    if (err) {
        num_free(&v);
        fail(s, err);
        return false;
    }
    put(&s->cur, v);
    s->entering = false;
    return true;
}

static void start_entry(Standard *s) {
    s->entry[0] = '0';
    s->entry[1] = 0;
    s->entering = true;
    s->after_op = false;
    s->operand_text[0] = 0;
    if (s->pending == STD_OP_NONE) s->expression[0] = 0;   /* a new calculation */
}

static void key_digit(Standard *s, int digit) {
    if (!s->entering) start_entry(s);
    size_t length = txt_len(s->entry), digits = 0;
    for (size_t i = 0; i < length; i++) digits += s->entry[i] >= '0' && s->entry[i] <= '9';
    if (digits >= STD_ENTRY_DIGITS) return;
    if (txt_eq(s->entry, "0")) length = 0;
    s->entry[length] = (char)('0' + digit);
    s->entry[length + 1] = 0;
}

static void key_point(Standard *s) {
    if (!s->entering) start_entry(s);
    for (const char *p = s->entry; *p; p++) {
        if (*p == '.') return;
    }
    txt_cat_char(s->entry, sizeof s->entry, '.');
}

/* Unary functions replace the current number at once and are written into the preview. */
static void key_unary(Standard *s, StdKey key) {
    Num x = value(s), result;
    const char *before, *after = ")";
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
    char inner[sizeof s->operand_text];
    if (s->operand_text[0]) txt_set(inner, sizeof inner, s->operand_text);
    else format(&x, inner, sizeof inner);
    num_free(&x);
    if (!set_current(s, result)) return;
    txt_set(s->operand_text, sizeof s->operand_text, before);
    txt_cat(s->operand_text, sizeof s->operand_text, inner);
    txt_cat(s->operand_text, sizeof s->operand_text, after);
    s->after_op = false;
    show_pending(s);
}

static void key_negate(Standard *s) {
    if (!s->entering) {
        key_unary(s, STD_KEY_NEGATE);
        return;
    }
    if (s->entry[0] == '-') {
        memmove(s->entry, s->entry + 1, txt_len(s->entry));
        return;
    }
    for (const char *p = s->entry; *p; p++) {
        if (*p >= '1' && *p <= '9') {         /* a nonzero entry; -0 is never shown */
            memmove(s->entry + 1, s->entry, txt_len(s->entry) + 1);
            s->entry[0] = '-';
            return;
        }
    }
}

static void key_operator(Standard *s, StdOp op) {
    if (s->after_op) {                        /* 5 + x changes + to x */
        s->pending = op;
        show_pending(s);
        return;
    }
    Num x = value(s);
    Num result = s->pending != STD_OP_NONE ? apply(&s->acc, s->pending, &x) : num_copy(&x);
    num_free(&x);
    int err = num_err(&result);
    if (err) {
        num_free(&result);
        fail(s, err);
        return;
    }
    put(&s->cur, num_copy(&result));
    put(&s->acc, result);
    s->pending = op;
    s->entering = false;
    s->after_op = true;
    s->operand_text[0] = 0;
    show_pending(s);
}

static void record(Standard *s, const Num *left, StdOp op, const Num *right, const Num *result) {
    char l[NUM_TEXT_MAX], r[NUM_TEXT_MAX], out[NUM_TEXT_MAX], text[HISTORY_EXPR_MAX];
    format(left, l, sizeof l);
    format(right, r, sizeof r);
    format(result, out, sizeof out);
    txt_set(text, sizeof text, l);
    txt_cat(text, sizeof text, op_symbol(op));
    txt_cat(text, sizeof text, s->operand_text[0] ? s->operand_text : r);
    txt_set(s->expression, sizeof s->expression, text);
    txt_cat(s->expression, sizeof s->expression, " =");
    if (s->history) history_add(s->history, text, out);
}

static void key_equals(Standard *s) {
    Num x = value(s), result;
    if (s->pending != STD_OP_NONE) {
        StdOp op = s->pending;
        result = apply(&s->acc, op, &x);
        if (!num_err(&result)) {
            record(s, &s->acc, op, &x, &result);
            s->last_op = op;
            put(&s->last_operand, num_copy(&x));
        }
    } else if (s->last_op != STD_OP_NONE) {   /* repeat the last operation on what is shown */
        result = apply(&x, s->last_op, &s->last_operand);
        if (!num_err(&result)) record(s, &x, s->last_op, &s->last_operand, &result);
    } else {
        result = num_copy(&x);
        char text[NUM_TEXT_MAX];
        format(&x, text, sizeof text);
        txt_set(s->expression, sizeof s->expression, text);
        txt_cat(s->expression, sizeof s->expression, " =");
    }
    num_free(&x);
    if (!set_current(s, result)) return;
    s->pending = STD_OP_NONE;
    s->after_op = false;
    s->operand_text[0] = 0;
}

static void key_percent(Standard *s) {
    Num x = value(s), hundred = num_from_i64(100), result;
    if (s->pending == STD_OP_ADD || s->pending == STD_OP_SUBTRACT) {
        Num part = num_mul(&s->acc, &x);
        result = num_div(&part, &hundred);
        num_free(&part);
    } else if (s->pending != STD_OP_NONE) {
        result = num_div(&x, &hundred);
    } else {
        result = num_zero();
    }
    num_free(&x);
    num_free(&hundred);
    if (!set_current(s, result)) return;
    format(&s->cur, s->operand_text, sizeof s->operand_text);
    s->after_op = false;
    show_pending(s);
}

static void key_backspace(Standard *s) {
    if (!s->entering) return;
    size_t length = txt_len(s->entry);
    s->entry[length - 1] = 0;
    if (length == 1 || txt_eq(s->entry, "-")) txt_set(s->entry, sizeof s->entry, "0");
}

static void key_memory(Standard *s, StdKey key) {
    if (key == STD_KEY_MC) {
        put(&s->memory, num_zero());
        s->has_memory = false;
        return;
    }
    if (key == STD_KEY_MR) {
        put(&s->cur, num_copy(&s->memory));
        s->entering = false;
        s->after_op = false;
        s->operand_text[0] = 0;
        return;
    }
    Num x = value(s), result;
    if (key == STD_KEY_MS) result = num_copy(&x);
    else if (key == STD_KEY_MPLUS) result = num_add(&s->memory, &x);
    else result = num_sub(&s->memory, &x);
    int err = num_err(&result);
    if (err) {
        num_free(&x);
        num_free(&result);
        fail(s, err);
        return;
    }
    put(&s->memory, result);
    s->has_memory = true;
    put(&s->cur, x);                          /* the shown number stays, no longer being typed */
    s->entering = false;
}

void std_key(Standard *s, StdKey key) {
    if ((int)key < STD_KEY_0 || (int)key > STD_KEY_MMINUS) return;     /* not a key */
    if (s->error) {
        if (key == STD_KEY_CE || key == STD_KEY_C || key == STD_KEY_BACKSPACE) key = STD_KEY_C;
        else if (key <= STD_KEY_POINT) clear_calculation(s);   /* a digit starts afresh */
        else return;
    }
    switch (key) {
    case STD_KEY_POINT: key_point(s); break;
    case STD_KEY_NEGATE: key_negate(s); break;
    case STD_KEY_ADD: key_operator(s, STD_OP_ADD); break;
    case STD_KEY_SUBTRACT: key_operator(s, STD_OP_SUBTRACT); break;
    case STD_KEY_MULTIPLY: key_operator(s, STD_OP_MULTIPLY); break;
    case STD_KEY_DIVIDE: key_operator(s, STD_OP_DIVIDE); break;
    case STD_KEY_PERCENT: key_percent(s); break;
    case STD_KEY_RECIPROCAL:
    case STD_KEY_SQUARE:
    case STD_KEY_SQRT: key_unary(s, key); break;
    case STD_KEY_EQUALS: key_equals(s); break;
    case STD_KEY_CE:
        start_entry(s);
        break;
    case STD_KEY_C: clear_calculation(s); break;
    case STD_KEY_BACKSPACE: key_backspace(s); break;
    case STD_KEY_MC:
    case STD_KEY_MR:
    case STD_KEY_MS:
    case STD_KEY_MPLUS:
    case STD_KEY_MMINUS: key_memory(s, key); break;
    default: key_digit(s, (int)key - STD_KEY_0); break;
    }
    refresh(s);
}

bool std_init(Standard *s, History *history) {
    memset(s, 0, sizeof *s);
    s->acc = num_zero();
    s->cur = num_zero();
    s->last_operand = num_zero();
    s->memory = num_zero();
    s->history = history;
    if (num_err(&s->acc) || num_err(&s->cur) || num_err(&s->last_operand) || num_err(&s->memory)) {
        std_free(s);
        return false;
    }
    clear_calculation(s);
    refresh(s);
    return true;
}

void std_free(Standard *s) {
    num_free(&s->acc);
    num_free(&s->cur);
    num_free(&s->last_operand);
    num_free(&s->memory);
}
