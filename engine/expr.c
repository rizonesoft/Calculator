#include "expr.h"
#include "text.h"
#include <impossible/base.h>

typedef struct {
    const char *start, *p, *end;
    int depth;
    const char *number_end;     /* end of the last number literal, so 1 2 is not 1 times 2 */
    Angle angle;
    const Num *ans;
    size_t err_pos;
    bool has_err;
    bool distinguish_unfinished;
    bool syntax_only;
    uint32_t ops;
    uint32_t max_ops;
} Parser;

static bool parser_step(Parser *P) {
    if (P->max_ops && P->ops >= P->max_ops) return false;
    P->ops++;
    return !calc_should_abort();
}

typedef Num (*Binary)(const Num *, const Num *);

static Num parse_expr(Parser *P);
static Num parse_unary(Parser *P);

static Num fail_at(Parser *P, int err, const char *where) {
    if (!P->has_err) {
        size_t len = (size_t)(P->end - P->start);
        size_t pos = where >= P->start ? (size_t)(where - P->start) : 0;
        P->err_pos = pos <= len ? pos : len;
        P->has_err = true;
    }
    return num_error(err);
}

static Num eof_err(Parser *P) {
    return fail_at(P, P->distinguish_unfinished ? CALC_UNFINISHED : CALC_SYNTAX, P->end);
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

static Num eval_binary(Parser *P, Binary fn, Num a, Num b) {
    if (P->syntax_only) {
        int ea = num_err(&a), eb = num_err(&b);
        num_free(&a);
        num_free(&b);
        return ea ? num_error(ea) : eb ? num_error(eb) : num_zero();
    }
    if (!parser_step(P)) {
        num_free(&a);
        num_free(&b);
        return num_error(CALC_ABORTED);
    }
    Num r = fn(&a, &b);
    num_free(&a);
    num_free(&b);
    return r;
}

static Num eval_unary(Parser *P, Num (*fn)(const Num *), Num a) {
    if (P->syntax_only) {
        int ea = num_err(&a);
        num_free(&a);
        return ea ? num_error(ea) : num_zero();
    }
    if (!parser_step(P)) {
        num_free(&a);
        return num_error(CALC_ABORTED);
    }
    Num r = fn(&a);
    num_free(&a);
    return r;
}

static Num eval_percent(Parser *P, Num a) {
    if (P->syntax_only) {
        int ea = num_err(&a);
        num_free(&a);
        return ea ? num_error(ea) : num_zero();
    }
    if (!parser_step(P)) {
        num_free(&a);
        return num_error(CALC_ABORTED);
    }
    Num hundred = num_from_i64(100);
    Num r = num_div(&a, &hundred);
    num_free(&hundred);
    num_free(&a);
    return r;
}

static Num with_angle(Num (*fn)(const Num *, Angle), Parser *P, Num a) {
    if (P->syntax_only) {
        int ea = num_err(&a);
        num_free(&a);
        return ea ? num_error(ea) : num_zero();
    }
    if (!parser_step(P)) {
        num_free(&a);
        return num_error(CALC_ABORTED);
    }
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
        const char *sign = NULL;
        size_t sign_len = 0;
        if (r < P->end && (*r == '+' || *r == '-')) {
            sign = r;
            sign_len = 1;
            r++;
        } else if ((size_t)(P->end - r) >= 3 && memcmp(r, "\xE2\x88\x92", 3) == 0) {
            sign = r;
            sign_len = 3;
            r += 3;
        }
        if (r < P->end && is_digit(*r)) {
            while (r < P->end && is_digit(*r)) r++;
            q = r;
            if (sign_len == 3) {
                char buf[SCI_MAX_EXPRESSION + 1];
                size_t pre = (size_t)(sign - start);
                size_t post = (size_t)(q - (sign + 3));
                size_t norm_len = pre + 1 + post;
                if (norm_len > SCI_MAX_EXPRESSION) {
                    P->p = q;
                    P->number_end = q;
                    return fail_at(P, CALC_OVERFLOW, start);
                }
                memcpy(buf, start, pre);
                buf[pre] = '-';
                memcpy(buf + pre + 1, sign + 3, post);
                buf[norm_len] = 0;
                P->p = q;
                P->number_end = q;
                Num v = num_parse(buf, norm_len);
                if (P->syntax_only) {
                    int e = num_err(&v);
                    if (e == CALC_SYNTAX || e == CALC_MEMORY) {
                        if (!P->has_err) fail_at(P, e, start);
                        return v;
                    }
                    num_free(&v);
                    return num_zero();
                }
                if (num_err(&v) && !P->has_err) fail_at(P, num_err(&v), start);
                return v;
            }
        }
    }
    P->p = q;
    P->number_end = q;
    Num v = num_parse(start, (size_t)(q - start));
    if (P->syntax_only) {
        int e = num_err(&v);
        if (e == CALC_SYNTAX || e == CALC_MEMORY) {
            if (!P->has_err) fail_at(P, e, start);
            return v;
        }
        num_free(&v);
        return num_zero();
    }
    if (num_err(&v) && !P->has_err) fail_at(P, num_err(&v), start);
    return v;
}

static Num call_function(Parser *P, const char *name, const char *word_start, Num a, Num b, int argc) {
    bool two = txt_eq(name, "root");
    if (argc != (two ? 2 : 1)) {
        num_free(&a);
        num_free(&b);
        return fail_at(P, CALC_SYNTAX, word_start);
    }
    if (two) return eval_binary(P, num_root, a, b);
    num_free(&b);
    if (txt_eq(name, "sqrt")) return eval_unary(P, num_sqrt, a);
    if (txt_eq(name, "cbrt")) return eval_unary(P, cube, a);
    if (txt_eq(name, "abs")) return eval_unary(P, num_abs, a);
    if (txt_eq(name, "exp")) return eval_unary(P, num_exp, a);
    if (txt_eq(name, "ln")) return eval_unary(P, num_ln, a);
    if (txt_eq(name, "log")) return eval_unary(P, num_log10, a);
    if (txt_eq(name, "sin")) return with_angle(num_sin, P, a);
    if (txt_eq(name, "cos")) return with_angle(num_cos, P, a);
    if (txt_eq(name, "tan")) return with_angle(num_tan, P, a);
    if (txt_eq(name, "asin")) return with_angle(num_asin, P, a);
    if (txt_eq(name, "acos")) return with_angle(num_acos, P, a);
    if (txt_eq(name, "atan")) return with_angle(num_atan, P, a);
    num_free(&a);
    return fail_at(P, CALC_SYNTAX, word_start);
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
    const char *word_start = P->p;
    char name[16];
    size_t n = word_at(P->p, P->end, name, sizeof name);
    if (n >= sizeof name) return fail_at(P, CALC_SYNTAX, word_start);
    P->p += n;
    if (txt_eq(name, "pi")) return num_pi();
    if (txt_eq(name, "e")) return num_e();
    if (txt_eq(name, "ans")) return P->ans ? num_copy(P->ans) : num_zero();
    if (!is_function_name(name)) return fail_at(P, CALC_SYNTAX, word_start);
    if (txt_eq(name, "log") && P->end - P->p >= 3 && P->p[0] == '1' && P->p[1] == '0' && P->p[2] == '(') P->p += 2;
    skip_space(P);
    if (!match(P, "(")) return P->p >= P->end ? eof_err(P) : fail_at(P, CALC_SYNTAX, P->p);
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
        return P->p >= P->end ? eof_err(P) : fail_at(P, CALC_SYNTAX, P->p);
    }
    if (num_err(&a) || num_err(&b)) {
        Num bad = num_error(num_err(&a) ? num_err(&a) : num_err(&b));
        num_free(&a);
        num_free(&b);
        return bad;
    }
    return call_function(P, name, word_start, a, b, argc);
}

static Num parse_primary(Parser *P) {
    if (calc_should_abort()) return fail_at(P, CALC_ABORTED, P->p);
    skip_space(P);
    if (P->p >= P->end) return eof_err(P);
    char c = *P->p;
    if (is_digit(c) || c == '.') return parse_number(P);
    if (c == '(') {
        P->p++;
        Num v = parse_expr(P);
        skip_space(P);
        if (!num_err(&v) && !match(P, ")")) {
            num_free(&v);
            return P->p >= P->end ? eof_err(P) : fail_at(P, CALC_SYNTAX, P->p);
        }
        return v;
    }
    if (match(P, "\xCF\x80")) return num_pi();                  /* pi sign */
    const char *rad = P->p;
    if (match(P, "\xE2\x88\x9A")) {                             /* square root sign */
        if (++P->depth > SCI_MAX_DEPTH) {
            P->depth--;
            return fail_at(P, CALC_SYNTAX, rad);
        }
        Num arg = parse_primary(P);
        P->depth--;
        return eval_unary(P, num_sqrt, arg);
    }
    if (is_letter(c)) return parse_word(P);
    return fail_at(P, CALC_SYNTAX, P->p);
}

static Num parse_postfix(Parser *P) {
    Num v = parse_primary(P);
    for (;;) {
        skip_space(P);
        if (num_err(&v)) return v;
        if (match(P, "!")) v = eval_unary(P, num_fact, v);
        else if (match(P, "%")) v = eval_percent(P, v);
        else if (match(P, "²")) {
            if (P->syntax_only) {
                int ev = num_err(&v);
                num_free(&v);
                v = ev ? num_error(ev) : num_zero();
            } else {
                if (!parser_step(P)) {
                    num_free(&v);
                    return num_error(CALC_ABORTED);
                }
                Num square = num_mul(&v, &v);
                num_free(&v);
                v = square;
            }
        } else return v;
    }
}

static Num parse_power(Parser *P) {
    Num base = parse_postfix(P);
    skip_space(P);
    if (num_err(&base) || !match(P, "^")) return base;
    return eval_binary(P, num_pow, base, parse_unary(P));      /* the exponent may have its own sign and power */
}

static Num parse_unary(Parser *P) {
    if (++P->depth > SCI_MAX_DEPTH) {
        P->depth--;
        return fail_at(P, CALC_SYNTAX, P->p);
    }
    skip_space(P);
    Num r;
    if (match(P, "-") || match(P, "\xE2\x88\x92")) r = eval_unary(P, num_neg, parse_unary(P));   /* hyphen or minus sign */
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
        else if (txt_eq(name, "mod")) {
            P->p += 3;
            fn = num_mod;
        }
        else if (starts_operand(P) && !(right_after_number(P) && (is_digit(*P->p) || *P->p == '.'))) fn = num_mul;
        else return left;
        left = eval_binary(P, fn, left, parse_unary(P));
    }
}

static Num parse_expr(Parser *P) {
    if (++P->depth > SCI_MAX_DEPTH) {
        P->depth--;
        return fail_at(P, CALC_SYNTAX, P->p);
    }
    Num left = parse_term(P);
    for (;;) {
        skip_space(P);
        if (num_err(&left)) break;
        Binary fn;
        if (match(P, "+")) fn = num_add;
        else if (match(P, "-") || match(P, "\xE2\x88\x92")) fn = num_sub;
        else break;
        left = eval_binary(P, fn, left, parse_term(P));
    }
    P->depth--;
    return left;
}

static Num eval_internal_budget(const char *text, size_t length, Angle angle, const Num *ans,
                                bool distinguish_unfinished, bool syntax_only, uint32_t max_ops,
                                size_t *out_error_pos, bool *out_ops_aborted) {
    if (out_ops_aborted) *out_ops_aborted = false;
    if (length > SCI_MAX_EXPRESSION) {
        if (out_error_pos) *out_error_pos = length;
        return num_error(CALC_OVERFLOW);
    }
    Parser P = {text, text, text + length, 0, NULL, angle, ans, 0, false, distinguish_unfinished, syntax_only, 0,
                max_ops};
    Num r = parse_expr(&P);
    skip_space(&P);
    if (!num_err(&r) && P.p != P.end) {
        num_free(&r);
        r = fail_at(&P, CALC_SYNTAX, P.p);
    }
    if (out_error_pos) *out_error_pos = P.has_err ? P.err_pos : length;
    if (out_ops_aborted && num_err(&r) == CALC_ABORTED) *out_ops_aborted = true;
    return r;
}

static Num eval_internal(const char *text, size_t length, Angle angle, const Num *ans,
                         bool distinguish_unfinished, bool syntax_only, size_t *out_error_pos) {
    return eval_internal_budget(text, length, angle, ans, distinguish_unfinished, syntax_only, 0, out_error_pos, NULL);
}

Num expr_eval(const char *text, size_t length, Angle angle, const Num *ans) {
    return eval_internal(text, length, angle, ans, false, false, NULL);
}

Num expr_eval_at(const char *text, size_t length, Angle angle, const Num *ans, size_t *out_error_pos) {
    return eval_internal(text, length, angle, ans, true, false, out_error_pos);
}

int expr_validate(const char *text, size_t length, size_t *out_error_pos) {
    if (!text) {
        if (out_error_pos) *out_error_pos = 0;
        return CALC_SYNTAX;
    }
    Num r = eval_internal(text, length, ANGLE_DEG, NULL, true, true, out_error_pos);
    int err = num_err(&r);
    num_free(&r);
    return err;
}

static bool numeric_char(char c) {
    return (c >= '0' && c <= '9') || c == '.';
}

static size_t snap_caret(const Scientific *s, size_t pos) {
    if (pos > s->length) pos = s->length;
    while (pos > 0 && ((unsigned char)s->text[pos] & 0xC0) == 0x80) pos--;
    return pos;
}

void sci_set_caret(Scientific *s, size_t pos) {
    if (!s) return;
    s->caret = snap_caret(s, pos);
}

void sci_move_caret(Scientific *s, int delta) {
    if (!s) return;
    size_t pos = snap_caret(s, s->caret);
    if (delta == -2) pos = 0;
    else if (delta == 2) pos = s->length;
    else if (delta < 0 && pos > 0) {
        do {
            pos--;
        } while (pos > 0 && ((unsigned char)s->text[pos] & 0xC0) == 0x80);
    } else if (delta > 0 && pos < s->length) {
        do {
            pos++;
        } while (pos < s->length && ((unsigned char)s->text[pos] & 0xC0) == 0x80);
    }
    s->caret = pos;
}

static bool valid_utf8_text(const char *text, size_t length) {
    size_t i = 0;
    while (i < length) {
        unsigned char c = (unsigned char)text[i];
        if (c == 0 || (c < 32 && c != '\t')) return false;
        if (c < 0x80) {
            i++;
            continue;
        }
        uint32_t cp = 0;
        size_t need = 0;
        uint32_t min_cp = 0;
        if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1Fu; need = 2; min_cp = 0x80u;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0Fu; need = 3; min_cp = 0x800u;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07u; need = 4; min_cp = 0x10000u;
        } else {
            return false;
        }
        if (i + need > length) return false;
        for (size_t j = 1; j < need; j++) {
            unsigned char b = (unsigned char)text[i + j];
            if ((b & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (b & 0x3Fu);
        }
        if (cp < min_cp || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) return false;
        i += need;
    }
    return true;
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
    num_free(&s->prev_ans);
    s->has_prev_ans = false;
}

void sci_set_angle(Scientific *s, Angle angle) {
    s->angle = angle;
}

void sci_reopen(Scientific *s) {
    if (!s || !s->finished) return;
    s->finished = false;
    if (s->has_prev_ans) {
        num_free(&s->ans);
        s->ans = s->prev_ans;
        s->prev_ans = (Num){0};
        s->has_prev_ans = false;
    }
    s->error = CALC_OK;
    s->error_pos = 0;
    s->has_error_pos = false;
    if (num_to_text(&s->ans, s->display, sizeof s->display) != CALC_OK)
        txt_set(s->display, sizeof s->display, "0");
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

static void clear_error_pos(Scientific *s) {
    s->error_pos = 0;
    s->has_error_pos = false;
}

static int sci_insert_internal(Scientific *s, const char *text, bool allow_continue) {
    if (!s || !text) return CALC_INVALID;
    size_t add_len = txt_len(text);
    bool was_finished = s->finished;
    bool continues = was_finished && allow_continue && continues_result(text);
    bool pad_space = continues && is_letter(text[0]);
    size_t prefix_len = continues ? (size_t)(3 + (pad_space ? 1 : 0)) : 0;
    size_t base_len = was_finished ? prefix_len : s->length;
    if (add_len > SCI_MAX_EXPRESSION || base_len > SCI_MAX_EXPRESSION ||
        add_len > SCI_MAX_EXPRESSION - base_len) {
        return CALC_OVERFLOW;
    }
    if (was_finished) {
        num_free(&s->prev_ans);
        s->prev_ans = (Num){0};
        s->has_prev_ans = false;
        s->text[0] = 0;
        s->length = 0;
        s->caret = 0;
        s->finished = false;
        if (continues) {
            memcpy(s->text, pad_space ? "ans " : "ans", prefix_len);
            s->length = prefix_len;
            s->caret = prefix_len;
            s->text[s->length] = 0;
        }
    }
    s->caret = snap_caret(s, s->caret);
    s->error = CALC_OK;
    clear_error_pos(s);
    if (add_len > 0) {
        memmove(s->text + s->caret + add_len, s->text + s->caret, s->length - s->caret);
        memmove(s->text + s->caret, text, add_len);
        s->caret += add_len;
        s->length += add_len;
        s->text[s->length] = 0;
    }
    return CALC_OK;
}

int sci_try_insert_at(Scientific *s, const char *text) {
    return sci_insert_internal(s, text, true);
}

void sci_insert_at(Scientific *s, const char *text) {
    (void)sci_try_insert_at(s, text);
}

void sci_insert(Scientific *s, const char *text) {
    if (!s->finished) s->caret = s->length;
    sci_insert_at(s, text);
}

void sci_backspace_at(Scientific *s) {
    if (s->finished) {
        sci_reopen(s);
        s->caret = s->length;
    }
    s->caret = snap_caret(s, s->caret);
    s->error = CALC_OK;
    clear_error_pos(s);
    if (s->caret == 0) return;
    size_t start = s->caret;
    do {
        start--;
    } while (start > 0 && ((unsigned char)s->text[start] & 0xC0) == 0x80);
    size_t drop = s->caret - start;
    memmove(s->text + start, s->text + s->caret, s->length - s->caret);
    s->caret = start;
    s->length -= drop;
    s->text[s->length] = 0;
}

void sci_backspace(Scientific *s) {
    if (!s->finished) s->caret = s->length;
    sci_backspace_at(s);
}

void sci_ce_at(Scientific *s) {
    if (!s) return;
    if (s->finished) {
        sci_clear(s);
        return;
    }
    s->caret = snap_caret(s, s->caret);
    if (s->caret > 0 && numeric_char(s->text[s->caret - 1])) {
        do {
            sci_backspace_at(s);
        } while (s->caret > 0 && numeric_char(s->text[s->caret - 1]));
    } else if (s->caret > 0) {
        sci_backspace_at(s);
    }
}

void sci_erase_at(Scientific *s) {
    if (!s) return;
    if (s->finished) {
        sci_reopen(s);
        s->caret = s->length;
    }
    s->caret = snap_caret(s, s->caret);
    bool function = s->caret > 0 && s->text[s->caret - 1] == '(';
    sci_backspace_at(s);
    if (function && s->caret >= 3 && !memcmp(s->text + s->caret - 3, "\xE2\x88\x9A", 3)) {
        sci_backspace_at(s);
        return;
    }
    while (function && s->caret > 0 && s->text[s->caret - 1] >= 'a' && s->text[s->caret - 1] <= 'z')
        sci_backspace_at(s);
}

void sci_clear(Scientific *s) {
    s->length = 0;
    s->caret = 0;
    s->text[0] = 0;
    s->error = CALC_OK;
    clear_error_pos(s);
    num_free(&s->prev_ans);
    s->prev_ans = (Num){0};
    s->has_prev_ans = false;
    s->finished = false;
    txt_set(s->display, sizeof s->display, "0");
}

static bool needs_operand_at(const char *text, size_t n, bool include_open) {
    while (n && (text[n - 1] == ' ' || text[n - 1] == '\t'))
        n--;
    if (!n) return false;
    if (include_open && text[n - 1] == '(') return true;
    static const char *const operators[] = {",", "+", "-", "*", "/", "^", "−", "×", "÷", "√"};
    for (size_t i = 0; i < sizeof operators / sizeof *operators; i++) {
        size_t len = txt_len(operators[i]);
        if (n >= len && !memcmp(text + n - len, operators[i], len)) return true;
    }
    char word[4];
    return n >= 3 && word_at(text + n - 3, text + n, word, sizeof word) == 3 && txt_eq(word, "mod");
}

static bool is_self_contained_group(const char *text, size_t length) {
    while (length && (*text == ' ' || *text == '\t')) {
        text++;
        length--;
    }
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\t'))
        length--;
    if (length < 2 || text[length - 1] != ')') return false;
    size_t open_at = 0;
    if (text[0] == '(') {
        open_at = 0;
    } else if (is_letter(text[0])) {
        char name[16];
        size_t n = word_at(text, text + length, name, sizeof name);
        if (!n || n >= sizeof name || !is_function_name(name)) return false;
        open_at = n;
        if (txt_eq(name, "log") && length - open_at >= 3 && text[open_at] == '1' && text[open_at + 1] == '0' &&
            text[open_at + 2] == '(')
            open_at += 2;
        if (open_at >= length || text[open_at] != '(') return false;
    } else {
        return false;
    }
    int depth = 0;
    for (size_t i = open_at; i < length; i++) {
        if (text[i] == '(') depth++;
        else if (text[i] == ')') depth--;
        if (depth == 0 && i + 1 < length) return false;
        if (depth < 0) return false;
    }
    return depth == 0;
}

int sci_paste_expression(Scientific *s, const char *text, size_t length) {
    if (!s || !text || !length) return CALC_SYNTAX;
    if (!valid_utf8_text(text, length)) return CALC_SYNTAX;
    size_t ep = 0;
    int err = expr_validate(text, length, &ep);
    if (err) return err;
    size_t used = s->finished ? 0 : s->length;
    bool wrap = !s->finished && s->length > 0;
    if (wrap && is_self_contained_group(text, length)) {
        size_t caret = snap_caret(s, s->caret);
        size_t ts = 0;
        while (ts < length && (text[ts] == ' ' || text[ts] == '\t')) ts++;
        bool merge_ident = caret > 0 && is_letter(s->text[caret - 1]) && ts < length && is_letter(text[ts]);
        if (!merge_ident) wrap = false;
    }
    size_t need = length + (wrap ? 2 : 0);
    if (need > SCI_MAX_EXPRESSION || need > SCI_MAX_EXPRESSION - used) return CALC_OVERFLOW;
    char buf[SCI_MAX_EXPRESSION + 1];
    if (wrap) {
        buf[0] = '(';
        memcpy(buf + 1, text, length);
        buf[length + 1] = ')';
        buf[length + 2] = 0;
    } else {
        memcpy(buf, text, length);
        buf[length] = 0;
    }
    return sci_insert_internal(s, buf, false);
}

bool sci_diagnose_error(const Scientific *s, size_t *out_pos) {
    if (!s || s->finished || !s->error || !s->length) return false;
    int depth = 0;
    for (size_t i = 0; i < s->length; i++) {
        if (s->text[i] == '(') depth++;
        if (s->text[i] == ')') depth--;
        if (depth < 0) break;
    }
    char closed[SCI_MAX_EXPRESSION + 1];
    const char *eval_text = s->text;
    size_t eval_len = s->length;
    if (depth > 0 && (size_t)depth <= SCI_MAX_EXPRESSION - s->length) {
        memcpy(closed, s->text, s->length);
        for (int i = 0; i < depth; i++) closed[s->length + (size_t)i] = ')';
        eval_len = s->length + (size_t)depth;
        closed[eval_len] = 0;
        eval_text = closed;
    }
    size_t ep = eval_len;
    Num r = eval_internal(eval_text, eval_len, s->angle, &s->ans, true, false, &ep);
    int err = num_err(&r);
    num_free(&r);
    if (!err || err == CALC_MEMORY) return false;
    if (ep > s->length) ep = s->length;
    if (out_pos) *out_pos = snap_caret(s, ep);
    return true;
}

int sci_equals(Scientific *s) {
    if (s->length == 0) return CALC_OK;
    int depth = 0;
    for (size_t i = 0; i < s->length; i++) {
        if (s->text[i] == '(') depth++;
        if (s->text[i] == ')') depth--;
        if (depth < 0) break;
    }
    char closed[SCI_MAX_EXPRESSION + 1];
    const char *eval_text = s->text;
    size_t eval_len = s->length;
    if (depth > 0) {
        if ((size_t)depth > SCI_MAX_EXPRESSION - s->length) {
            s->finished = false;
            s->error = CALC_OVERFLOW;
            s->error_pos = s->length;
            s->caret = s->length;
            s->has_error_pos = true;
            txt_set(s->display, sizeof s->display, calc_error_text(CALC_OVERFLOW));
            return CALC_OVERFLOW;
        }
        memcpy(closed, s->text, s->length);
        for (int i = 0; i < depth; i++) closed[s->length + (size_t)i] = ')';
        eval_len = s->length + (size_t)depth;
        closed[eval_len] = 0;
        eval_text = closed;
    }
    size_t ep = eval_len;
    Num r = eval_internal(eval_text, eval_len, s->angle, &s->ans, true, false, &ep);
    int err = num_err(&r);
    char shown[NUM_TEXT_MAX];
    if (!err) err = num_to_text(&r, shown, sizeof shown);
    if (err == CALC_MEMORY) {                  /* nothing is changed when memory runs out */
        num_free(&r);
        return err;
    }
    if (err) {
        if (depth > 0 && err == CALC_SYNTAX && ep == s->length && needs_operand_at(s->text, s->length, false))
            err = CALC_UNFINISHED;
        s->finished = false;
        s->error = err;
        s->error_pos = ep <= s->length ? ep : s->length;
        s->caret = snap_caret(s, s->error_pos);
        s->has_error_pos = true;
        txt_set(s->display, sizeof s->display, calc_error_text(err));
        num_free(&r);
        return err;
    }
    err = history_add_scientific(s->history, eval_text, shown, &r, &s->ans, s->angle);
    if (err) {
        num_free(&r);
        return err;
    }
    if (eval_text == closed) {
        memcpy(s->text, closed, eval_len + 1);
        s->length = eval_len;
    }
    txt_set(s->display, sizeof s->display, shown);
    num_free(&s->prev_ans);
    s->prev_ans = s->ans;
    s->has_prev_ans = true;
    s->prev_angle = s->angle;
    s->ans = r;
    s->error = CALC_OK;
    clear_error_pos(s);
    s->caret = s->length;
    s->finished = true;
    return CALC_OK;
}

static bool is_bare_literal(const char *text, size_t len) {
    size_t i = 0, end = len;
    while (i < end && (text[i] == ' ' || text[i] == '\t')) i++;
    while (end > i && (text[end - 1] == ' ' || text[end - 1] == '\t')) end--;
    if (i == end) return false;
    if (text[i] == '-') i++;
    else if (end - i >= 3 && memcmp(text + i, "\xE2\x88\x92", 3) == 0) i += 3;
    if (i == end) return false;
    size_t digits = 0;
    bool dot = false;
    for (; i < end; i++) {
        if (is_digit(text[i])) digits++;
        else if (text[i] == '.' && !dot) dot = true;
        else return false;
    }
    return digits > 0;
}

SciPreviewStatus sci_preview(const Scientific *s, const SciPreviewBudget *budget, char *out, size_t cap,
                             Num *out_val) {
    if (out && cap) out[0] = 0;
    if (out_val) *out_val = (Num){0};
    if (!s || s->length == 0 || s->length > SCI_MAX_EXPRESSION) return PREVIEW_EMPTY;
    size_t start = 0, end = s->length;
    while (start < end && (s->text[start] == ' ' || s->text[start] == '\t')) start++;
    while (end > start && (s->text[end - 1] == ' ' || s->text[end - 1] == '\t')) end--;
    if (start == end) return PREVIEW_EMPTY;
    if (is_bare_literal(s->text, s->length)) return PREVIEW_SUPPRESSED;
    int depth = 0;
    for (size_t i = 0; i < s->length; i++) {
        if (s->text[i] == '(') depth++;
        if (s->text[i] == ')') depth--;
        if (depth < 0) return PREVIEW_ERROR;
    }
    char closed[SCI_MAX_EXPRESSION + 1];
    const char *eval_text = s->text;
    size_t eval_len = s->length;
    if (depth > 0) {
        if ((size_t)depth > SCI_MAX_EXPRESSION - s->length) return PREVIEW_INCOMPLETE;
        memcpy(closed, s->text, s->length);
        for (int i = 0; i < depth; i++) closed[s->length + (size_t)i] = ')';
        eval_len = s->length + (size_t)depth;
        closed[eval_len] = 0;
        eval_text = closed;
    }
    uint32_t max_ops = budget ? budget->max_ops : (uint32_t)SCI_PREVIEW_MAX_OPS;
    CalcAbort ab = {
        .max_allocs = budget ? budget->max_allocs : (uint32_t)SCI_PREVIEW_MAX_ALLOCS,
        .max_steps = budget ? budget->max_steps : (uint32_t)SCI_PREVIEW_MAX_STEPS,
        .should_abort = budget ? budget->should_abort : NULL,
        .ctx = budget ? budget->ctx : NULL,
    };
    CalcAbort *prev = calc_set_abort(&ab);
    size_t ep = eval_len;
    bool ops_aborted = false;
    Num r = eval_internal_budget(eval_text, eval_len, s->angle, &s->ans, true, false, max_ops, &ep, &ops_aborted);
    int err = num_err(&r);
    if (!err && !ab.aborted && out && cap) {
        if (ab.should_abort && ab.should_abort(ab.ctx)) {
            ab.aborted = true;
            err = CALC_ABORTED;
        } else {
            err = num_to_text(&r, out, cap);
            if (!err && !ab.aborted && ab.should_abort && ab.should_abort(ab.ctx)) {
                ab.aborted = true;
                err = CALC_ABORTED;
            }
        }
    }
    bool aborted = ab.aborted || ops_aborted || err == CALC_ABORTED;
    calc_set_abort(prev);
    if (aborted) {
        num_free(&r);
        if (out && cap) out[0] = 0;
        return PREVIEW_BUDGET;
    }
    if (err == CALC_MEMORY) {
        num_free(&r);
        if (out && cap) out[0] = 0;
        return PREVIEW_MEMORY;
    }
    if (err) {
        num_free(&r);
        if (out && cap) out[0] = 0;
        if (err == CALC_UNFINISHED ||
            (depth > 0 && err == CALC_SYNTAX && ep == s->length && needs_operand_at(s->text, s->length, true)))
            return PREVIEW_INCOMPLETE;
        return PREVIEW_ERROR;
    }
    if (out_val) *out_val = r;
    else num_free(&r);
    return PREVIEW_OK;
}

/* Insert an independent exact operand. Later list edits and ans changes must
 * not affect this calculation. Reject a fraction that cannot fit intact. */
static int insert_saved_at(Scientific *s, const Num *v) {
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
        sci_insert_at(s, v->n.neg ? "(-" : "(");
        sci_insert_at(s, n);
        if (fraction) {
            sci_insert_at(s, "/");
            sci_insert_at(s, d);
        }
        sci_insert_at(s, ")");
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

int sci_recall_at(Scientific *s, const Num *saved) {
    if (!s || !saved) return CALC_INVALID;
    if (!s->finished) {
        s->caret = snap_caret(s, s->caret);
        if (s->caret < s->length || needs_operand_at(s->text, s->caret, true)) return insert_saved_at(s, saved);
    }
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
    num_free(&s->prev_ans);
    s->prev_ans = (Num){0};
    s->has_prev_ans = false;
    s->error = CALC_OK;
    clear_error_pos(s);
    txt_set(s->display, sizeof s->display, shown);
    txt_set(s->text, sizeof s->text, "ans");
    s->length = 3;
    s->caret = 3;
    s->finished = true;
    return CALC_OK;
}

int sci_recall(Scientific *s, const Num *saved) {
    return sci_recall_at(s, saved);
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

int sci_memory_at(Scientific *s, MemoryKey key, int index) {
    if (!s || !s->memory || (key != MEM_ADD && key != MEM_SUBTRACT)) return CALC_INVALID;
    if (s->error) return s->error;
    if (!s->memory->count || !memory_get(s->memory, index)) return CALC_INVALID;
    if (s->finished) return memory_update_at(s->memory, key, index, &s->ans, 0);
    Num current = s->length ? expr_eval(s->text, s->length, s->angle, &s->ans) : num_zero();
    int err = num_err(&current);
    if (!err) err = memory_update_at(s->memory, key, index, &current, 0);
    num_free(&current);
    return err;
}
