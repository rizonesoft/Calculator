#include "expr.h"
#include "text.h"
#include <impossible/base.h>

typedef struct {
    const char *p, *end;
    int depth;
    const char *number_end;     /* end of the last number literal, so 1 2 is not 1 times 2 */
    Angle angle;
    const Num *ans;
} Parser;

typedef Num (*Binary)(const Num *, const Num *);

static Num parse_expr(Parser *P);
static Num parse_unary(Parser *P);

static Num syntax(void) {
    return num_error(CALC_SYNTAX);
}

static void skip_space(Parser *P) {
    while (P->p < P->end && (*P->p == ' ' || *P->p == '\t')) P->p++;
}

/* Consumes the exact bytes of token when the text continues with them. */
static bool match(Parser *P, const char *token) {
    size_t n = txt_len(token);
    if ((size_t)(P->end - P->p) < n || memcmp(P->p, token, n) != 0) return false;
    P->p += n;
    return true;
}

/* True when nothing but blanks lies between the last number and here. */
static bool right_after_number(const Parser *P) {
    if (!P->number_end) return false;
    for (const char *q = P->number_end; q < P->p; q++) {
        if (*q != ' ' && *q != '\t') return false;
    }
    return P->number_end <= P->p;
}

static bool is_letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static char lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

/* The letters starting at p, as lower case text; their count. */
static size_t word_at(const char *p, const char *end, char *out, size_t cap) {
    size_t n = 0;
    while (p + n < end && is_letter(p[n])) {
        if (n + 1 < cap) out[n] = lower(p[n]);
        n++;
    }
    out[n < cap ? n : cap - 1] = 0;
    return n;
}

static Num binary(Binary fn, Num a, Num b) {
    Num r = fn(&a, &b);
    num_free(&a);
    num_free(&b);
    return r;
}

static Num unary(Num (*fn)(const Num *), Num a) {
    Num r = fn(&a);
    num_free(&a);
    return r;
}

static Num with_angle(Num (*fn)(const Num *, Angle), Parser *P, Num a) {
    Num r = fn(&a, P->angle);
    num_free(&a);
    return r;
}

static Num cube(const Num *x) {
    Num three = num_from_i64(3), r = num_root(x, &three);
    num_free(&three);
    return r;
}

/* Reads a number such as 12, 3.5, .5 or 2e-3; "2e" is 2 times e, not an exponent. */
static Num parse_number(Parser *P) {
    const char *start = P->p, *q = P->p;
    while (q < P->end && is_digit(*q)) q++;
    if (q < P->end && *q == '.') {
        q++;
        while (q < P->end && is_digit(*q)) q++;
    }
    if (q < P->end && (*q == 'e' || *q == 'E')) {
        const char *r = q + 1;
        if (r < P->end && (*r == '+' || *r == '-')) r++;
        if (r < P->end && is_digit(*r)) {
            while (r < P->end && is_digit(*r)) r++;
            q = r;
        }
    }
    P->p = q;
    P->number_end = q;
    return num_parse(start, (size_t)(q - start));
}

static Num call_function(Parser *P, const char *name, Num a, Num b, int argc) {
    bool two = txt_eq(name, "root");
    if (argc != (two ? 2 : 1)) {
        num_free(&a);
        num_free(&b);
        return syntax();
    }
    if (two) return binary(num_root, a, b);
    num_free(&b);
    if (txt_eq(name, "sqrt")) return unary(num_sqrt, a);
    if (txt_eq(name, "cbrt")) return unary(cube, a);
    if (txt_eq(name, "abs")) return unary(num_abs, a);
    if (txt_eq(name, "exp")) return unary(num_exp, a);
    if (txt_eq(name, "ln")) return unary(num_ln, a);
    if (txt_eq(name, "log")) return unary(num_log10, a);
    if (txt_eq(name, "sin")) return with_angle(num_sin, P, a);
    if (txt_eq(name, "cos")) return with_angle(num_cos, P, a);
    if (txt_eq(name, "tan")) return with_angle(num_tan, P, a);
    if (txt_eq(name, "asin")) return with_angle(num_asin, P, a);
    if (txt_eq(name, "acos")) return with_angle(num_acos, P, a);
    if (txt_eq(name, "atan")) return with_angle(num_atan, P, a);
    num_free(&a);
    return syntax();
}

static bool is_function_name(const char *name) {
    static const char *const names[] = {"sqrt", "cbrt", "root", "abs", "exp", "ln", "log",
                                        "sin", "cos", "tan", "asin", "acos", "atan"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (txt_eq(name, names[i])) return true;
    }
    return false;
}

static Num parse_postfix(Parser *P);

static Num parse_word(Parser *P) {
    char name[16];
    size_t n = word_at(P->p, P->end, name, sizeof name);
    if (n >= sizeof name) return syntax();
    P->p += n;
    if (txt_eq(name, "pi")) return num_pi();
    if (txt_eq(name, "e")) return num_e();
    if (txt_eq(name, "ans")) return P->ans ? num_copy(P->ans) : num_zero();
    if (!is_function_name(name)) return syntax();
    if (txt_eq(name, "log") && P->end - P->p >= 3 && P->p[0] == '1' && P->p[1] == '0' && P->p[2] == '(') P->p += 2;
    skip_space(P);
    if (!match(P, "(")) return syntax();
    Num a = parse_expr(P), b = num_zero();
    int argc = 1;
    skip_space(P);
    if (!num_err(&a) && match(P, ",")) {
        num_free(&b);
        b = parse_expr(P);
        argc = 2;
        skip_space(P);
    }
    if (!num_err(&a) && !num_err(&b) && !match(P, ")")) {
        num_free(&a);
        num_free(&b);
        return syntax();
    }
    if (num_err(&a) || num_err(&b)) {
        Num bad = num_error(num_err(&a) ? num_err(&a) : num_err(&b));
        num_free(&a);
        num_free(&b);
        return bad;
    }
    return call_function(P, name, a, b, argc);
}

static Num parse_primary(Parser *P) {
    skip_space(P);
    if (P->p >= P->end) return syntax();
    char c = *P->p;
    if (is_digit(c) || c == '.') return parse_number(P);
    if (c == '(') {
        P->p++;
        Num v = parse_expr(P);
        skip_space(P);
        if (!num_err(&v) && !match(P, ")")) {
            num_free(&v);
            return syntax();
        }
        return v;
    }
    if (match(P, "\xCF\x80")) return num_pi();                  /* pi sign */
    if (match(P, "\xE2\x88\x9A")) return unary(num_sqrt, parse_postfix(P));   /* square root sign */
    if (is_letter(c)) return parse_word(P);
    return syntax();
}

static Num parse_postfix(Parser *P) {
    Num v = parse_primary(P);
    for (;;) {
        skip_space(P);
        if (num_err(&v)) return v;
        if (match(P, "!")) v = unary(num_fact, v);
        else if (match(P, "²")) {
            Num square = num_mul(&v, &v);
            num_free(&v);
            v = square;
        } else return v;
    }
}

static Num parse_power(Parser *P) {
    Num base = parse_postfix(P);
    skip_space(P);
    if (num_err(&base) || !match(P, "^")) return base;
    return binary(num_pow, base, parse_unary(P));      /* the exponent may have its own sign and power */
}

static Num parse_unary(Parser *P) {
    if (++P->depth > SCI_MAX_DEPTH) {
        P->depth--;
        return syntax();
    }
    skip_space(P);
    Num r;
    if (match(P, "-") || match(P, "\xE2\x88\x92")) r = unary(num_neg, parse_unary(P));   /* hyphen or minus sign */
    else if (match(P, "+")) r = parse_unary(P);
    else r = parse_power(P);
    P->depth--;
    return r;
}

/* True when the text continues with something that can start an operand (implicit multiplication). */
static bool starts_operand(Parser *P) {
    if (P->p >= P->end) return false;
    char c = *P->p;
    if (is_digit(c) || c == '.' || c == '(') return true;
    if ((size_t)(P->end - P->p) >= 2 && memcmp(P->p, "\xCF\x80", 2) == 0) return true;
    if ((size_t)(P->end - P->p) >= 3 && memcmp(P->p, "\xE2\x88\x9A", 3) == 0) return true;
    return is_letter(c);
}

static Num parse_term(Parser *P) {
    Num left = parse_unary(P);
    for (;;) {
        skip_space(P);
        if (num_err(&left)) return left;
        Binary fn;
        char name[8];
        word_at(P->p, P->end, name, sizeof name);
        if (match(P, "*") || match(P, "\xC3\x97")) fn = num_mul;
        else if (match(P, "/") || match(P, "\xC3\xB7")) fn = num_div;
        else if (match(P, "%")) fn = num_mod;
        else if (txt_eq(name, "mod")) {
            P->p += 3;
            fn = num_mod;
        }
        else if (starts_operand(P) && !(right_after_number(P) && (is_digit(*P->p) || *P->p == '.'))) fn = num_mul;
        else return left;
        left = binary(fn, left, parse_unary(P));
    }
}

static Num parse_expr(Parser *P) {
    if (++P->depth > SCI_MAX_DEPTH) {
        P->depth--;
        return syntax();
    }
    Num left = parse_term(P);
    for (;;) {
        skip_space(P);
        if (num_err(&left)) break;
        Binary fn;
        if (match(P, "+")) fn = num_add;
        else if (match(P, "-") || match(P, "\xE2\x88\x92")) fn = num_sub;
        else break;
        left = binary(fn, left, parse_term(P));
    }
    P->depth--;
    return left;
}

Num expr_eval(const char *text, size_t length, Angle angle, const Num *ans) {
    if (length > SCI_MAX_EXPRESSION) return num_error(CALC_OVERFLOW);
    Parser P = {text, text + length, 0, NULL, angle, ans};
    Num r = parse_expr(&P);
    skip_space(&P);
    if (!num_err(&r) && P.p != P.end) {
        num_free(&r);
        return syntax();
    }
    return r;
}

bool sci_init(Scientific *s, History *history, Memory *memory) {
    memset(s, 0, sizeof *s);
    s->ans = num_zero();
    s->history = history;
    s->memory = memory;
    s->angle = ANGLE_DEG;
    txt_set(s->display, sizeof s->display, "0");
    if (num_err(&s->ans)) {
        num_free(&s->ans);
        return false;
    }
    return true;
}

void sci_free(Scientific *s) {
    num_free(&s->ans);
}

void sci_set_angle(Scientific *s, Angle angle) {
    s->angle = angle;
}

/* True when text begins with an operator that continues from the previous result:
 * + * / ^ % ! x and the division sign, the word mod, or a lone minus (hyphen or minus sign).
 * Blanks before it do not matter. */
static bool continues_result(const char *text) {
    static const char *const operators[] = {"+", "*", "/", "^", "%", "!", "²", "\xC3\x97", "\xC3\xB7"};
    while (*text == ' ' || *text == '\t') text++;
    for (size_t i = 0; i < sizeof operators / sizeof operators[0]; i++) {
        size_t n = 0;
        while (operators[i][n] && text[n] == operators[i][n]) n++;
        if (!operators[i][n]) return true;
    }
    char word[8];
    if (word_at(text, text + txt_len(text), word, sizeof word) == 3 && txt_eq(word, "mod")) return true;
    return txt_eq(text, "-") || txt_eq(text, "\xE2\x88\x92");
}

void sci_insert(Scientific *s, const char *text) {
    if (s->finished) {
        /* After a result, an operator continues from it and anything else starts afresh. */
        bool continues = continues_result(text);
        s->text[0] = 0;
        s->length = 0;
        s->finished = false;
        if (continues) {
            sci_insert(s, "ans");
            if (is_letter(text[0])) sci_insert(s, " ");       /* ans mod 2, not ansmod2 */
        }
    }
    s->error = CALC_OK;
    size_t bytes = txt_utf8_prefix(text, SCI_MAX_EXPRESSION - s->length);
    memmove(s->text + s->length, text, bytes);
    s->length += bytes;
    s->text[s->length] = 0;
}

void sci_backspace(Scientific *s) {
    s->finished = false;
    s->error = CALC_OK;
    if (s->length == 0) return;
    do {
        s->length--;
    } while (s->length > 0 && ((unsigned char)s->text[s->length] & 0xC0) == 0x80);
    s->text[s->length] = 0;
}

void sci_clear(Scientific *s) {
    s->length = 0;
    s->text[0] = 0;
    s->error = CALC_OK;
    s->finished = false;
    txt_set(s->display, sizeof s->display, "0");
}

int sci_equals(Scientific *s) {
    if (s->length == 0) return CALC_OK;
    Num r = expr_eval(s->text, s->length, s->angle, &s->ans);
    int err = num_err(&r);
    char shown[NUM_TEXT_MAX];
    if (!err) err = num_to_text(&r, shown, sizeof shown);
    if (err == CALC_MEMORY) {                  /* nothing is changed when memory runs out */
        num_free(&r);
        return err;
    }
    if (err) {
        s->finished = false;
        s->error = err;
        txt_set(s->display, sizeof s->display, calc_error_text(err));
        num_free(&r);
        return err;
    }
    err = history_add_scientific(s->history, s->text, shown, &r, &s->ans, s->angle);
    if (err) {
        num_free(&r);
        return err;
    }
    txt_set(s->display, sizeof s->display, shown);
    num_free(&s->ans);
    s->ans = r;
    s->error = CALC_OK;
    s->finished = true;
    return CALC_OK;
}

static bool needs_operand(const Scientific *s) {
    if (s->finished) return false;
    size_t n = s->length;
    while (n && (s->text[n - 1] == ' ' || s->text[n - 1] == '\t'))
        n--;
    if (!n) return false;
    static const char *const operators[] = {"(", ",", "+", "-", "*", "/", "%", "^", "−", "×", "÷", "√"};
    for (size_t i = 0; i < sizeof operators / sizeof *operators; i++) {
        size_t len = txt_len(operators[i]);
        if (n >= len && !memcmp(s->text + n - len, operators[i], len)) return true;
    }
    char word[4];
    return n >= 3 && word_at(s->text + n - 3, s->text + n, word, sizeof word) == 3 && txt_eq(word, "mod");
}

/* Insert an independent exact operand. Later list edits and ans changes must
 * not affect this calculation. Reject a fraction that cannot fit intact. */
static int insert_saved(Scientific *s, const Num *v) {
    size_t digits = 0, divisor = 0;
    char *n = big_to_decimal(&v->n.m, &digits);
    if (!n) return CALC_MEMORY;
    bool fraction = !big_is_one(&v->d);
    char *d = fraction ? big_to_decimal(&v->d, &divisor) : NULL;
    int err = CALC_OK;
    size_t required = 2 + digits + v->n.neg + divisor + fraction;
    if (fraction && !d)
        err = CALC_MEMORY;
    else if (required > SCI_MAX_EXPRESSION - s->length)
        err = CALC_OVERFLOW;
    else {
        sci_insert(s, v->n.neg ? "(-" : "(");
        sci_insert(s, n);
        if (fraction) {
            sci_insert(s, "/");
            sci_insert(s, d);
        }
        sci_insert(s, ")");
    }
    calc_free(n);
    calc_free(d);
    return err;
}

int sci_recall_expression(Scientific *s, const HistoryEntry *entry) {
    if (!s || !entry || entry->mode != HISTORY_SCIENTIFIC) return CALC_INVALID;
    Num ans = num_copy(&entry->previous);
    int err = num_err(&ans);
    if (err) {
        num_free(&ans);
        return err;
    }
    sci_clear(s);
    num_free(&s->ans);
    s->ans = ans;
    s->angle = entry->angle;
    sci_insert(s, entry->expression);
    return CALC_OK;
}

int sci_recall(Scientific *s, const Num *saved) {
    if (!s || !saved) return CALC_INVALID;
    if (needs_operand(s)) return insert_saved(s, saved);
    Num copy = num_copy(saved);
    char shown[NUM_TEXT_MAX];
    int err = num_err(&copy);
    if (!err) err = num_to_text(&copy, shown, sizeof shown);
    if (err) {
        num_free(&copy);
        return err;
    }
    num_free(&s->ans);
    s->ans = copy;
    s->error = CALC_OK;
    txt_set(s->display, sizeof s->display, shown);
    txt_set(s->text, sizeof s->text, "ans");
    s->length = 3;
    s->finished = true;
    return CALC_OK;
}

int sci_memory(Scientific *s, MemoryKey key, int index) {
    if (!s || !memory_enabled(s->memory, key)) return CALC_INVALID;
    if (key == MEM_CLEAR) {
        memory_clear(s->memory);
        return CALC_OK;
    }
    if (s->error) return s->error;
    if (key == MEM_RECALL) return sci_recall(s, memory_get(s->memory, index));
    if (s->finished) return memory_write(s->memory, key, index, &s->ans);
    Num current = s->length ? expr_eval(s->text, s->length, s->angle, &s->ans) : num_zero();
    int err = memory_write(s->memory, key, index, &current);
    num_free(&current);
    return err;
}
