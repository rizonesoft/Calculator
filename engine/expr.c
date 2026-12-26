#include "expr.h"
#include "text.h"
#include <impossible/base.h>

typedef struct {
    const char *start;
    const char *end;
    const char *label;
    SciDiagSub sub;
} PrevOp;

typedef struct {
    const char *start, *p, *end, *orig_end;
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
    PrevOp prev_op;
    SciDiagDetail diag;
} Parser;

static size_t snap_utf8_raw(const char *text, size_t len, size_t pos) {
    if (pos >= len) return len;
    while (pos > 0 && ((unsigned char)text[pos] & 0xC0) == 0x80) pos--;
    return pos;
}

static size_t ptr_off(const Parser *P, const char *q) {
    size_t orig_len = (size_t)(P->orig_end - P->start);
    if (!q || q < P->start) return 0;
    size_t off = (size_t)(q - P->start);
    return off <= orig_len ? off : orig_len;
}

static void trim_span(const Parser *P, const char *s, const char *e, size_t *out_s, size_t *out_e) {
    while (s < e && (*s == ' ' || *s == '\t')) s++;
    while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
    size_t orig_len = (size_t)(P->orig_end - P->start);
    size_t a = snap_utf8_raw(P->start, orig_len, ptr_off(P, s));
    size_t b = snap_utf8_raw(P->start, orig_len, ptr_off(P, e));
    if (b < a) b = a;
    *out_s = a;
    *out_e = b;
}

static void set_diag(Parser *P, SciDiagKind kind, SciDiagSub sub, uint8_t expected_argc, const char *subject,
                     size_t span_start, size_t span_end, size_t caret_pos, bool has_span) {
    if (P->diag.kind != SCI_DIAG_NONE) return;
    size_t orig_len = (size_t)(P->orig_end - P->start);
    P->diag.kind = kind;
    P->diag.sub = sub;
    P->diag.expected_argc = expected_argc;
    P->diag.subject[0] = 0;
    if (subject) {
        size_t n = txt_len(subject);
        if (n >= sizeof P->diag.subject) n = sizeof P->diag.subject - 1;
        memcpy(P->diag.subject, subject, n);
        P->diag.subject[n] = 0;
    }
    if (has_span) {
        size_t a = snap_utf8_raw(P->start, orig_len, span_start);
        size_t b = snap_utf8_raw(P->start, orig_len, span_end);
        size_t c = snap_utf8_raw(P->start, orig_len, caret_pos);
        if (b < a) b = a;
        P->diag.span_start = a;
        P->diag.span_end = b;
        P->diag.caret_pos = c;
        P->diag.has_span = true;
    } else {
        P->diag.span_start = 0;
        P->diag.span_end = 0;
        P->diag.caret_pos = 0;
        P->diag.has_span = false;
    }
}

static void clamp_unknown_name(const char *start, size_t raw_len, char *out, size_t cap) {
    if (!cap) return;
    size_t n = raw_len > 12 ? 12 : raw_len;
    if (n >= cap) n = cap - 1;
    for (size_t i = 0; i < n; i++) {
        char ch = start[i];
        out[i] = (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch;
    }
    if (raw_len > 12 && n + 3 < cap) {
        out[n++] = '\xE2';
        out[n++] = '\x80';
        out[n++] = '\xA6';
    }
    out[n] = 0;
}

static const char *norm_op_label(const char *tok) {
    if (!tok) return "";
    if (txt_eq(tok, "*")) return "\xC3\x97";
    if (txt_eq(tok, "/")) return "\xC3\xB7";
    if (txt_eq(tok, "-")) return "\xE2\x88\x92";
    return tok;
}

static void set_missing_diag(Parser *P, const char *fallback_pos) {
    if (P->prev_op.sub == SCI_SUB_AFTER_OP && P->prev_op.label && P->prev_op.label[0]) {
        size_t a = 0, b = 0;
        trim_span(P, P->prev_op.start, P->prev_op.end, &a, &b);
        size_t caret = fallback_pos >= P->orig_end ? ptr_off(P, fallback_pos) : b;
        set_diag(P, SCI_DIAG_MISSING_OPERAND, SCI_SUB_AFTER_OP, 0, norm_op_label(P->prev_op.label), a, b, caret, true);
    } else if (P->prev_op.sub == SCI_SUB_HERE || (fallback_pos < P->end && *fallback_pos == ',')) {
        size_t pos = ptr_off(P, fallback_pos);
        set_diag(P, SCI_DIAG_MISSING_OPERAND, SCI_SUB_HERE, 0, NULL, pos, pos, pos, true);
    } else if (P->prev_op.sub == SCI_SUB_EMPTY_PARENS) {
        size_t a = ptr_off(P, P->prev_op.start);
        size_t b = fallback_pos < P->orig_end ? ptr_off(P, fallback_pos + 1) : ptr_off(P, P->orig_end);
        set_diag(P, SCI_DIAG_MISSING_OPERAND, SCI_SUB_EMPTY_PARENS, 0, NULL, a, b, a + 1, true);
    }
}

static void set_domain_diag(Parser *P, SciDiagSub sub, const char *s, const char *e) {
    size_t a = 0, b = 0;
    trim_span(P, s, e, &a, &b);
    set_diag(P, SCI_DIAG_INVALID_DOMAIN, sub, 0, NULL, a, b, b, true);
}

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

static Num call_function(Parser *P, const char *name, const char *word_start, const char *call_end,
                         const char *arg1_start, const char *arg1_end, const char *arg2_start, const char *arg2_end,
                         Num a, Num b, int argc) {
    bool two = txt_eq(name, "root");
    if (argc != (two ? 2 : 1)) {
        size_t s0 = 0, s1 = 0;
        trim_span(P, word_start, call_end, &s0, &s1);
        size_t caret = call_end > word_start && call_end <= P->orig_end && call_end[-1] == ')'
                           ? ptr_off(P, call_end - 1)
                           : s1;
        set_diag(P, SCI_DIAG_WRONG_ARGC, SCI_SUB_NONE, two ? 2 : 1, name, s0, s1, caret, true);
        num_free(&a);
        num_free(&b);
        return fail_at(P, CALC_SYNTAX, word_start);
    }
    if (two) {
        bool b_zero = !P->syntax_only && !num_err(&a) && !num_err(&b) && num_is_zero(&b);
        bool b_even_int = !P->syntax_only && !num_err(&a) && !num_err(&b) && !b_zero &&
                          num_is_integer(&b) && !(b.n.m.n && (b.n.m.limbs[0] & 1));
        Num r = eval_binary(P, num_root, a, b);
        if (!P->syntax_only && num_err(&r) == CALC_INVALID) {
            if (b_zero) set_domain_diag(P, SCI_DOM_ROOT_ZERO, arg2_start, arg2_end);
            else if (b_even_int) set_domain_diag(P, SCI_DOM_ROOT_EVEN, arg1_start, arg1_end);
            else set_domain_diag(P, SCI_DOM_GENERIC, arg2_start, arg2_end);
        }
        return r;
    }
    num_free(&b);
    if (txt_eq(name, "sqrt")) {
        Num r = eval_unary(P, num_sqrt, a);
        if (!P->syntax_only && num_err(&r) == CALC_INVALID) set_domain_diag(P, SCI_DOM_SQRT, arg1_start, arg1_end);
        return r;
    }
    if (txt_eq(name, "cbrt")) return eval_unary(P, cube, a);
    if (txt_eq(name, "abs")) return eval_unary(P, num_abs, a);
    if (txt_eq(name, "exp")) return eval_unary(P, num_exp, a);
    if (txt_eq(name, "ln")) {
        Num r = eval_unary(P, num_ln, a);
        if (!P->syntax_only && num_err(&r) == CALC_INVALID) set_domain_diag(P, SCI_DOM_LN, arg1_start, arg1_end);
        return r;
    }
    if (txt_eq(name, "log")) {
        Num r = eval_unary(P, num_log10, a);
        if (!P->syntax_only && num_err(&r) == CALC_INVALID) set_domain_diag(P, SCI_DOM_LOG, arg1_start, arg1_end);
        return r;
    }
    if (txt_eq(name, "sin")) return with_angle(num_sin, P, a);
    if (txt_eq(name, "cos")) return with_angle(num_cos, P, a);
    if (txt_eq(name, "tan")) return with_angle(num_tan, P, a);
    if (txt_eq(name, "asin")) {
        Num r = with_angle(num_asin, P, a);
        if (!P->syntax_only && num_err(&r) == CALC_INVALID) set_domain_diag(P, SCI_DOM_ASIN, arg1_start, arg1_end);
        return r;
    }
    if (txt_eq(name, "acos")) {
        Num r = with_angle(num_acos, P, a);
        if (!P->syntax_only && num_err(&r) == CALC_INVALID) set_domain_diag(P, SCI_DOM_ACOS, arg1_start, arg1_end);
        return r;
    }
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
    if (n >= sizeof name) {
        char clamped[16];
        clamp_unknown_name(word_start, n, clamped, sizeof clamped);
        set_diag(P, SCI_DIAG_UNKNOWN_FUNCTION, SCI_SUB_NONE, 0, clamped, ptr_off(P, word_start),
                 ptr_off(P, word_start + n), ptr_off(P, word_start + n), true);
        return fail_at(P, CALC_SYNTAX, word_start);
    }
    P->p += n;
    const char *word_end = P->p;
    if (txt_eq(name, "pi")) return num_pi();
    if (txt_eq(name, "e")) return num_e();
    if (txt_eq(name, "ans")) return P->ans ? num_copy(P->ans) : num_zero();
    if (!is_function_name(name)) {
        char clamped[16];
        clamp_unknown_name(word_start, n, clamped, sizeof clamped);
        set_diag(P, SCI_DIAG_UNKNOWN_FUNCTION, SCI_SUB_NONE, 0, clamped, ptr_off(P, word_start),
                 ptr_off(P, word_end), ptr_off(P, word_end), true);
        return fail_at(P, CALC_SYNTAX, word_start);
    }
    bool two = txt_eq(name, "root");
    if (txt_eq(name, "log") && P->end - P->p >= 3 && P->p[0] == '1' && P->p[1] == '0' && P->p[2] == '(') P->p += 2;
    skip_space(P);
    if (!match(P, "(")) {
        set_diag(P, SCI_DIAG_MISSING_OPERAND, SCI_SUB_EMPTY_FUNC, 0, name, ptr_off(P, word_start),
                 ptr_off(P, word_end), ptr_off(P, P->p), true);
        return P->p >= P->end ? eof_err(P) : fail_at(P, CALC_SYNTAX, P->p);
    }
    const char *open_p = P->p - 1;
    skip_space(P);
    if (P->p >= P->end) {
        set_diag(P, SCI_DIAG_MISSING_OPERAND, SCI_SUB_EMPTY_FUNC, 0, name, ptr_off(P, word_start),
                 ptr_off(P, P->orig_end), ptr_off(P, P->orig_end), true);
        return eof_err(P);
    }
    if (*P->p == ')') {
        if (P->p < P->orig_end) {
            set_diag(P, SCI_DIAG_WRONG_ARGC, SCI_SUB_NONE, two ? 2 : 1, name, ptr_off(P, word_start),
                     ptr_off(P, P->p + 1), ptr_off(P, P->p), true);
        } else {
            set_diag(P, SCI_DIAG_MISSING_OPERAND, SCI_SUB_EMPTY_FUNC, 0, name, ptr_off(P, word_start),
                     ptr_off(P, P->orig_end), ptr_off(P, P->orig_end), true);
        }
        return fail_at(P, CALC_SYNTAX, P->p);
    }
    PrevOp saved = P->prev_op;
    P->prev_op = (PrevOp){open_p, open_p + 1, "(", SCI_SUB_EMPTY_PARENS};
    const char *arg1_start = P->p;
    Num a = parse_expr(P), b = num_zero();
    const char *arg1_end = P->p;
    const char *arg2_start = NULL, *arg2_end = NULL;
    int argc = 1;
    skip_space(P);
    if (!num_err(&a) && P->p < P->end && *P->p == ',') {
        if (!two) {
            set_diag(P, SCI_DIAG_WRONG_ARGC, SCI_SUB_NONE, 1, name, ptr_off(P, word_start), ptr_off(P, P->p + 1),
                     ptr_off(P, P->p + 1), true);
            P->prev_op = saved;
            num_free(&a);
            num_free(&b);
            return fail_at(P, CALC_SYNTAX, word_start);
        }
        const char *comma = P->p++;
        P->prev_op = (PrevOp){comma, comma + 1, ",", SCI_SUB_AFTER_OP};
        num_free(&b);
        skip_space(P);
        arg2_start = P->p;
        b = parse_expr(P);
        arg2_end = P->p;
        argc = 2;
        skip_space(P);
        if (!num_err(&b) && P->p < P->end && *P->p == ',') {
            set_diag(P, SCI_DIAG_WRONG_ARGC, SCI_SUB_NONE, 2, name, ptr_off(P, P->p), ptr_off(P, P->p + 1),
                     ptr_off(P, P->p + 1), true);
            P->prev_op = saved;
            num_free(&a);
            num_free(&b);
            return fail_at(P, CALC_SYNTAX, P->p);
        }
    }
    P->prev_op = saved;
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
    return call_function(P, name, word_start, P->p, arg1_start, arg1_end, arg2_start, arg2_end, a, b, argc);
}

static Num parse_primary(Parser *P) {
    if (calc_should_abort()) return fail_at(P, CALC_ABORTED, P->p);
    skip_space(P);
    if (P->p >= P->end) {
        set_missing_diag(P, P->end);
        return eof_err(P);
    }
    char c = *P->p;
    if (is_digit(c) || c == '.') return parse_number(P);
    if (c == '(') {
        const char *open_p = P->p++;
        skip_space(P);
        if (P->p < P->end && *P->p == ')') {
            set_diag(P, SCI_DIAG_MISSING_OPERAND, SCI_SUB_EMPTY_PARENS, 0, NULL, ptr_off(P, open_p),
                     P->p < P->orig_end ? ptr_off(P, P->p + 1) : ptr_off(P, P->orig_end), ptr_off(P, open_p + 1),
                     true);
            return fail_at(P, CALC_SYNTAX, P->p);
        }
        PrevOp saved = P->prev_op;
        P->prev_op = (PrevOp){open_p, open_p + 1, "(", SCI_SUB_EMPTY_PARENS};
        Num v = parse_expr(P);
        P->prev_op = saved;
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
        PrevOp saved = P->prev_op;
        P->prev_op = (PrevOp){rad, P->p, "\xE2\x88\x9A", SCI_SUB_AFTER_OP};
        skip_space(P);
        const char *arg_s = P->p;
        Num arg = parse_primary(P);
        const char *arg_e = P->p;
        P->prev_op = saved;
        P->depth--;
        Num r = eval_unary(P, num_sqrt, arg);
        if (!P->syntax_only && num_err(&r) == CALC_INVALID) set_domain_diag(P, SCI_DOM_SQRT, arg_s, arg_e);
        return r;
    }
    if (is_letter(c)) return parse_word(P);
    if (c == ')' || c == ',') set_missing_diag(P, P->p);
    return fail_at(P, CALC_SYNTAX, P->p);
}

static Num parse_postfix(Parser *P) {
    skip_space(P);
    const char *op_start = P->p;
    Num v = parse_primary(P);
    for (;;) {
        skip_space(P);
        if (num_err(&v)) return v;
        if (match(P, "!")) {
            const char *bang_end = P->p;
            v = eval_unary(P, num_fact, v);
            if (!P->syntax_only && num_err(&v) == CALC_INVALID) set_domain_diag(P, SCI_DOM_FACT, op_start, bang_end);
        } else if (match(P, "%")) v = eval_percent(P, v);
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
    skip_space(P);
    const char *base_start = P->p;
    Num base = parse_postfix(P);
    skip_space(P);
    if (num_err(&base)) return base;
    const char *op_start = P->p;
    if (!match(P, "^")) return base;
    PrevOp saved = P->prev_op;
    P->prev_op = (PrevOp){op_start, P->p, "^", SCI_SUB_AFTER_OP};
    Num exp = parse_unary(P);
    const char *exp_end = P->p;
    P->prev_op = saved;
    Num r = eval_binary(P, num_pow, base, exp);      /* the exponent may have its own sign and power */
    if (!P->syntax_only && num_err(&r) == CALC_INVALID) set_domain_diag(P, SCI_DOM_POW_NEG, base_start, exp_end);
    return r;
}

static Num parse_unary(Parser *P) {
    if (++P->depth > SCI_MAX_DEPTH) {
        P->depth--;
        return fail_at(P, CALC_SYNTAX, P->p);
    }
    skip_space(P);
    const char *op_start = P->p;
    Num r;
    if (match(P, "-") || match(P, "\xE2\x88\x92")) {
        PrevOp saved = P->prev_op;
        P->prev_op = (PrevOp){op_start, P->p, "\xE2\x88\x92", SCI_SUB_AFTER_OP};
        r = eval_unary(P, num_neg, parse_unary(P));   /* hyphen or minus sign */
        P->prev_op = saved;
    } else if (match(P, "+")) {
        PrevOp saved = P->prev_op;
        P->prev_op = (PrevOp){op_start, P->p, "+", SCI_SUB_AFTER_OP};
        r = parse_unary(P);
        P->prev_op = saved;
    } else r = parse_power(P);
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
        const char *op_start = P->p;
        const char *op_label = NULL;
        char name[8];
        word_at(P->p, P->end, name, sizeof name);
        if (match(P, "*") || match(P, "\xC3\x97")) { fn = num_mul; op_label = "\xC3\x97"; }
        else if (match(P, "/") || match(P, "\xC3\xB7")) { fn = num_div; op_label = "\xC3\xB7"; }
        else if (txt_eq(name, "mod")) {
            P->p += 3;
            fn = num_mod;
            op_label = "mod";
        }
        else if (starts_operand(P) && !(right_after_number(P) && (is_digit(*P->p) || *P->p == '.'))) fn = num_mul;
        else return left;
        PrevOp saved = P->prev_op;
        if (op_label) P->prev_op = (PrevOp){op_start, P->p, op_label, SCI_SUB_AFTER_OP};
        left = eval_binary(P, fn, left, parse_unary(P));
        P->prev_op = saved;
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
        const char *op_start = P->p;
        const char *op_label = NULL;
        if (match(P, "+")) { fn = num_add; op_label = "+"; }
        else if (match(P, "-") || match(P, "\xE2\x88\x92")) { fn = num_sub; op_label = "\xE2\x88\x92"; }
        else break;
        PrevOp saved = P->prev_op;
        P->prev_op = (PrevOp){op_start, P->p, op_label, SCI_SUB_AFTER_OP};
        left = eval_binary(P, fn, left, parse_term(P));
        P->prev_op = saved;
    }
    P->depth--;
    return left;
}

static Num eval_internal_budget_diag(const char *text, size_t length, size_t orig_len, Angle angle, const Num *ans,
                                     bool distinguish_unfinished, bool syntax_only, uint32_t max_ops,
                                     size_t *out_error_pos, bool *out_ops_aborted, bool *out_has_err,
                                     SciDiagDetail *out_diag) {
    if (out_ops_aborted) *out_ops_aborted = false;
    if (out_has_err) *out_has_err = false;
    if (out_diag) memset(out_diag, 0, sizeof *out_diag);
    if (length > SCI_MAX_EXPRESSION) {
        if (out_error_pos) *out_error_pos = length;
        return num_error(CALC_OVERFLOW);
    }
    if (orig_len > length) orig_len = length;
    Parser P = {text, text, text + length, text + orig_len, 0, NULL, angle, ans, 0, false, distinguish_unfinished,
                syntax_only, 0, max_ops, {0}, {0}};
    Num r = parse_expr(&P);
    skip_space(&P);
    if (!num_err(&r) && P.p != P.end) {
        num_free(&r);
        r = fail_at(&P, CALC_SYNTAX, P.p);
    }
    if (out_error_pos) *out_error_pos = P.has_err ? P.err_pos : length;
    if (out_ops_aborted && num_err(&r) == CALC_ABORTED) *out_ops_aborted = true;
    if (out_has_err) *out_has_err = P.has_err;
    if (out_diag && num_err(&r)) *out_diag = P.diag;
    return r;
}

static Num eval_internal_budget(const char *text, size_t length, Angle angle, const Num *ans,
                                bool distinguish_unfinished, bool syntax_only, uint32_t max_ops,
                                size_t *out_error_pos, bool *out_ops_aborted) {
    return eval_internal_budget_diag(text, length, length, angle, ans, distinguish_unfinished, syntax_only, max_ops,
                                     out_error_pos, out_ops_aborted, NULL, NULL);
}

static Num eval_internal(const char *text, size_t length, Angle angle, const Num *ans,
                         bool distinguish_unfinished, bool syntax_only, size_t *out_error_pos) {
    return eval_internal_budget_diag(text, length, length, angle, ans, distinguish_unfinished, syntax_only, 0,
                                     out_error_pos, NULL, NULL, NULL);
}

Num expr_eval(const char *text, size_t length, Angle angle, const Num *ans) {
    return eval_internal(text, length, angle, ans, false, false, NULL);
}

Num expr_eval_at(const char *text, size_t length, Angle angle, const Num *ans, size_t *out_error_pos) {
    return eval_internal(text, length, angle, ans, true, false, out_error_pos);
}

Num expr_eval_diag(const char *text, size_t length, Angle angle, const Num *ans, size_t *out_error_pos,
                   SciDiagDetail *out_diag) {
    return eval_internal_budget_diag(text, length, length, angle, ans, true, false, 0, out_error_pos, NULL, NULL,
                                     out_diag);
}

int expr_validate_diag(const char *text, size_t length, size_t *out_error_pos, SciDiagDetail *out_diag) {
    if (out_diag) memset(out_diag, 0, sizeof *out_diag);
    if (!text) {
        if (out_error_pos) *out_error_pos = 0;
        return CALC_SYNTAX;
    }
    Num r = eval_internal_budget_diag(text, length, length, ANGLE_DEG, NULL, true, true, 0, out_error_pos, NULL, NULL,
                                      out_diag);
    int err = num_err(&r);
    num_free(&r);
    return err;
}

int expr_validate(const char *text, size_t length, size_t *out_error_pos) {
    return expr_validate_diag(text, length, out_error_pos, NULL);
}

void sci_diag_format(const SciDiagDetail *diag, int fallback_error, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = 0;
    if (diag && diag->kind == SCI_DIAG_MISSING_OPERAND) {
        if (diag->sub == SCI_SUB_AFTER_OP && diag->subject[0]) {
            txt_set(out, cap, "Enter a number after ");
            txt_cat(out, cap, diag->subject);
            return;
        }
        if (diag->sub == SCI_SUB_EMPTY_PARENS) {
            txt_set(out, cap, "Enter a value inside ()");
            return;
        }
        if (diag->sub == SCI_SUB_EMPTY_FUNC && diag->subject[0]) {
            txt_set(out, cap, "Enter a value for ");
            txt_cat(out, cap, diag->subject);
            txt_cat(out, cap, "()");
            return;
        }
        txt_set(out, cap, "Enter a number here");
        return;
    }
    if (diag && diag->kind == SCI_DIAG_UNKNOWN_FUNCTION) {
        if (diag->subject[0]) {
            txt_set(out, cap, "Unknown function: ");
            txt_cat(out, cap, diag->subject);
            return;
        }
        txt_set(out, cap, "Unknown function");
        return;
    }
    if (diag && diag->kind == SCI_DIAG_WRONG_ARGC) {
        txt_set(out, cap, diag->subject[0] ? diag->subject : "Function");
        txt_cat(out, cap, diag->expected_argc == 2 ? " expects 2 arguments" : " expects 1 argument");
        return;
    }
    if (diag && diag->kind == SCI_DIAG_INVALID_DOMAIN) {
        switch (diag->sub) {
        case SCI_DOM_SQRT: txt_set(out, cap, "sqrt requires value \xE2\x89\xA5 0"); return;
        case SCI_DOM_LN: txt_set(out, cap, "ln requires value > 0"); return;
        case SCI_DOM_LOG: txt_set(out, cap, "log requires value > 0"); return;
        case SCI_DOM_ASIN: txt_set(out, cap, "asin requires \xE2\x88\x92""1 to 1"); return;
        case SCI_DOM_ACOS: txt_set(out, cap, "acos requires \xE2\x88\x92""1 to 1"); return;
        case SCI_DOM_FACT: txt_set(out, cap, "Factorial requires whole number \xE2\x89\xA5 0"); return;
        case SCI_DOM_ROOT_ZERO: txt_set(out, cap, "root degree cannot be 0"); return;
        case SCI_DOM_ROOT_EVEN: txt_set(out, cap, "Even root requires value \xE2\x89\xA5 0"); return;
        case SCI_DOM_POW_NEG: txt_set(out, cap, "Negative base needs integer power"); return;
        default: break;
        }
    }
    txt_set(out, cap, fallback_error == CALC_SYNTAX ? "Invalid input" : calc_error_text(fallback_error));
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

void sci_clear_error(Scientific *s) {
    if (!s) return;
    s->error = CALC_OK;
    s->error_pos = 0;
    s->has_error_pos = false;
    memset(&s->error_diag, 0, sizeof s->error_diag);
}

void sci_set_angle(Scientific *s, Angle angle) {
    if (!s) return;
    bool changed = s->angle != angle;
    s->angle = angle;
    if (changed && !s->finished && s->error) sci_clear_error(s);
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
    sci_clear_error(s);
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
    memset(&s->error_diag, 0, sizeof s->error_diag);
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

int sci_paste_expression_diag(Scientific *s, const char *text, size_t length, SciDiagDetail *out_diag) {
    if (out_diag) memset(out_diag, 0, sizeof *out_diag);
    if (!s || !text || !length) return CALC_SYNTAX;
    if (!valid_utf8_text(text, length)) return CALC_SYNTAX;
    size_t ep = 0;
    int err = expr_validate_diag(text, length, &ep, out_diag);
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

int sci_paste_expression(Scientific *s, const char *text, size_t length) {
    return sci_paste_expression_diag(s, text, length, NULL);
}

static bool sci_eval_with_diag(const Scientific *s, Num *out_val, char closed[SCI_MAX_EXPRESSION + 1],
                               size_t *out_eval_len, bool *out_auto_closed, size_t *out_ep, bool *out_has_err,
                               SciDiagDetail *out_diag, int *out_err) {
    int depth = 0;
    for (size_t i = 0; i < s->length; i++) {
        if (s->text[i] == '(') depth++;
        if (s->text[i] == ')') depth--;
        if (depth < 0) break;
    }
    const char *eval_text = s->text;
    size_t eval_len = s->length;
    bool auto_closed = false;
    if (depth > 0) {
        if ((size_t)depth > SCI_MAX_EXPRESSION - s->length) {
            *out_err = CALC_OVERFLOW;
            *out_ep = s->length;
            *out_has_err = false;
            if (out_diag) memset(out_diag, 0, sizeof *out_diag);
            *out_auto_closed = false;
            *out_eval_len = s->length;
            *out_val = num_error(CALC_OVERFLOW);
            return false;
        }
        memcpy(closed, s->text, s->length);
        for (int i = 0; i < depth; i++) closed[s->length + (size_t)i] = ')';
        eval_len = s->length + (size_t)depth;
        closed[eval_len] = 0;
        eval_text = closed;
        auto_closed = true;
    }
    size_t ep = eval_len;
    bool has_err = false;
    SciDiagDetail diag = {0};
    Num r = eval_internal_budget_diag(eval_text, eval_len, s->length, s->angle, &s->ans, true, false, 0, &ep, NULL,
                                      &has_err, &diag);
    int err = num_err(&r);
    if (err && err != CALC_MEMORY && depth > 0 && err == CALC_SYNTAX && ep == s->length &&
        needs_operand_at(s->text, s->length, false))
        err = CALC_UNFINISHED;
    *out_val = r;
    *out_eval_len = eval_len;
    *out_auto_closed = auto_closed;
    *out_ep = ep;
    *out_has_err = has_err;
    if (out_diag) *out_diag = diag;
    *out_err = err;
    return true;
}

bool sci_diagnose_error_detail(const Scientific *s, size_t *out_pos, SciDiagDetail *out_diag) {
    if (out_diag) memset(out_diag, 0, sizeof *out_diag);
    if (!s || s->finished || !s->error || !s->length) return false;
    char closed[SCI_MAX_EXPRESSION + 1];
    size_t eval_len = 0, ep = s->length;
    bool auto_closed = false, has_err = false;
    SciDiagDetail diag = {0};
    int err = CALC_OK;
    Num r = {0};
    sci_eval_with_diag(s, &r, closed, &eval_len, &auto_closed, &ep, &has_err, &diag, &err);
    num_free(&r);
    if (!err || err == CALC_MEMORY || err != s->error) return false;
    if (ep > s->length) ep = s->length;
    if (out_pos) *out_pos = snap_caret(s, ep);
    if (out_diag) *out_diag = diag;
    return true;
}

bool sci_diagnose_error(const Scientific *s, size_t *out_pos) {
    return sci_diagnose_error_detail(s, out_pos, NULL);
}

int sci_equals(Scientific *s) {
    if (s->length == 0) return CALC_OK;
    char closed[SCI_MAX_EXPRESSION + 1];
    size_t eval_len = 0, ep = s->length;
    bool auto_closed = false, has_err = false;
    SciDiagDetail diag = {0};
    int err = CALC_OK;
    Num r = {0};
    if (!sci_eval_with_diag(s, &r, closed, &eval_len, &auto_closed, &ep, &has_err, &diag, &err)) {
        num_free(&r);
        s->finished = false;
        s->error = CALC_OVERFLOW;
        s->error_pos = s->length;
        s->caret = s->length;
        s->has_error_pos = true;
        memset(&s->error_diag, 0, sizeof s->error_diag);
        txt_set(s->display, sizeof s->display, calc_error_text(CALC_OVERFLOW));
        return CALC_OVERFLOW;
    }
    const char *eval_text = auto_closed ? closed : s->text;
    char shown[NUM_TEXT_MAX];
    if (!err) err = num_to_text(&r, shown, sizeof shown);
    if (err == CALC_MEMORY) {                  /* nothing is changed when memory runs out */
        num_free(&r);
        return err;
    }
    if (err) {
        s->finished = false;
        s->error = err;
        s->error_pos = ep <= s->length ? ep : s->length;
        s->error_diag = diag;
        size_t caret_target = diag.has_span ? (diag.caret_pos <= s->length ? diag.caret_pos : s->length) : s->error_pos;
        s->caret = snap_caret(s, caret_target);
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
    if (auto_closed) {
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
