#include "num.h"
#include "text.h"
#include <impossible/base.h>

Num num_error(int err) {
    Num x = {0};
    x.n.m.err = err;
    return x;
}

int num_err(const Num *x) {
    return x->n.m.err ? x->n.m.err : x->d.err;
}

void num_free(Num *x) {
    int_free(&x->n);
    big_free(&x->d);
}

Num num_from_i64(int64_t value) {
    Num x = {int_from_i64(value), big_from_u64(1)};
    return x;
}

Num num_zero(void) {
    return num_from_i64(0);
}

Num num_copy(const Num *x) {
    if (num_err(x)) return num_error(num_err(x));
    Num r = {int_copy(&x->n), big_copy(&x->d)};
    return r;
}

/* Reduces and bounds n / d, taking both over. With soft set, a value whose exact form is too
 * large (either part past NUM_MAX_BITS) is rounded to 64 significant digits, and only an error if
 * even that does not fit. Nothing is rounded while the exact value fits, so an input such as
 * 1170 + 1e-436 keeps its offset. */
static Num make(Int n, Big d, bool soft) {
    int err = int_err(&n) ? int_err(&n) : d.err;
    if (!err && big_is_zero(&d)) err = CALC_DIV_ZERO;
    if (!err && big_is_zero(&n.m)) {
        int_free(&n);
        big_free(&d);
        return num_zero();
    }
    if (!err && !big_is_one(&d)) {
        Big g = big_gcd(&n.m, &d);
        if (g.err) err = g.err;
        else if (!big_is_one(&g)) {
            Big nq = big_div(&n.m, &g), dq = big_div(&d, &g);
            big_free(&n.m);
            big_free(&d);
            n.m = nq;
            d = dq;
            err = nq.err ? nq.err : dq.err;
        }
        big_free(&g);
    }
    if (err) {
        int_free(&n);
        big_free(&d);
        return num_error(err);
    }
    bool too_big = big_bits(&n.m) > NUM_MAX_BITS || big_bits(&d) > NUM_MAX_BITS;
    Num x = {n, d};
    if (soft && too_big) {
        Num r = num_round_sig(&x, NUM_FUNC_DIGITS);
        num_free(&x);
        return r;
    }
    if (too_big) {
        num_free(&x);
        return num_error(CALC_OVERFLOW);
    }
    return x;
}

Num num_make(Int n, Big d) {
    return make(n, d, true);
}

static int err_of(const Num *a, const Num *b) {
    int e = num_err(a);
    return e ? e : num_err(b);
}

static Int scale(const Int *a, const Big *k) {
    return int_from_big(big_mul(&a->m, k), a->neg);
}

static Num add_or_sub(const Num *a, const Num *b, bool subtract, bool soft) {
    int err = err_of(a, b);
    if (err) return num_error(err);
    Int n;
    Big d;
    int same_den = 0;
    big_cmp(&a->d, &b->d, &same_den);
    if (same_den == 0) {
        n = subtract ? int_sub(&a->n, &b->n) : int_add(&a->n, &b->n);
        d = big_copy(&a->d);
    } else {
        Int x = scale(&a->n, &b->d), y = scale(&b->n, &a->d);
        n = subtract ? int_sub(&x, &y) : int_add(&x, &y);
        int_free(&x);
        int_free(&y);
        d = big_mul(&a->d, &b->d);
    }
    return make(n, d, soft);
}

Num num_sum_exact(const Num *a, const Num *b, bool subtract) {
    return add_or_sub(a, b, subtract, false);
}

Num num_add(const Num *a, const Num *b) {
    return add_or_sub(a, b, false, true);
}

Num num_sub(const Num *a, const Num *b) {
    return add_or_sub(a, b, true, true);
}

Num num_mul(const Num *a, const Num *b) {
    int err = err_of(a, b);
    if (err) return num_error(err);
    return make(int_mul(&a->n, &b->n), big_mul(&a->d, &b->d), true);
}

Num num_div(const Num *a, const Num *b) {
    int err = err_of(a, b);
    if (err) return num_error(err);
    if (num_is_zero(b)) return num_error(CALC_DIV_ZERO);
    Int n = int_from_big(big_mul(&a->n.m, &b->d), a->n.neg != b->n.neg);
    return make(n, big_mul(&a->d, &b->n.m), true);
}

Num num_neg(const Num *a) {
    if (num_err(a)) return num_error(num_err(a));
    Num r = {int_neg(&a->n), big_copy(&a->d)};
    return r;
}

Num num_abs(const Num *a) {
    return num_is_neg(a) ? num_neg(a) : num_copy(a);
}

bool num_is_zero(const Num *a) {
    return !num_err(a) && int_is_zero(&a->n);
}

bool num_is_neg(const Num *a) {
    return !num_err(a) && a->n.neg;
}

bool num_is_integer(const Num *a) {
    return !num_err(a) && big_is_one(&a->d);
}

int num_cmp(const Num *a, const Num *b, int *order) {
    int err = err_of(a, b);
    if (err) return err;
    *order = 0;
    if (a->n.neg != b->n.neg) {
        *order = a->n.neg ? -1 : 1;
        return CALC_OK;
    }
    if (num_is_zero(a) && num_is_zero(b)) return CALC_OK;
    Big x = big_mul(&a->n.m, &b->d), y = big_mul(&b->n.m, &a->d);
    int c = 0;
    err = big_cmp(&x, &y, &c);
    big_free(&x);
    big_free(&y);
    if (err) return err;
    *order = a->n.neg ? -c : c;
    return CALC_OK;
}

Num num_trunc(const Num *a) {
    if (num_err(a)) return num_error(num_err(a));
    return make(int_from_big(big_div(&a->n.m, &a->d), a->n.neg), big_from_u64(1), false);
}

Num num_floor(const Num *a) {
    if (num_err(a)) return num_error(num_err(a));
    Big q, r;
    big_divmod(&a->n.m, &a->d, &q, &r);
    if (a->n.neg && !big_is_zero(&r)) {
        Big one = big_from_u64(1), up = big_add(&q, &one);
        big_free(&one);
        big_free(&q);
        q = up;
    }
    big_free(&r);
    return make(int_from_big(q, a->n.neg), big_from_u64(1), false);
}

bool num_to_i64(const Num *a, int64_t *value) {
    uint64_t m;
    if (!num_is_integer(a) || !big_to_u64(&a->n.m, &m)) return false;
    if (a->n.neg ? m > (uint64_t)INT64_MAX + 1 : m > (uint64_t)INT64_MAX) return false;
    *value = a->n.neg ? (int64_t)(0 - m) : (int64_t)m;
    return true;
}

/* Decimal digits of a (0 for zero); the error when memory ran out. */
static int digit_count(const Big *a, size_t *digits) {
    *digits = 0;
    if (a->err) return a->err;
    if (big_is_zero(a)) return CALC_OK;
    char *text = big_to_decimal(a, digits);
    if (!text) return CALC_MEMORY;
    calc_free(text);
    return CALC_OK;
}

/* Finds q with exactly `sig` digits and s such that |x| is about q / 10^s, rounding half up.
 * The decimal position is decided by the value before rounding: x * 10^s must itself have `sig`
 * digits, otherwise rounding at that position would only have carried up to the right length
 * (10 - 4e-31 would show as 10). Rounding that carries into a new digit, 99.99 to 10.00, is
 * is written as 10^(sig-1) with s one less. x must be nonzero. */
static int scaled_digits(const Num *x, int sig, Big *q_out, int *s_out) {
    int64_t estimate = ((int64_t)big_bits(&x->n.m) - (int64_t)big_bits(&x->d)) * 30103 / 100000;
    int s = sig - 1 - (int)estimate;
    for (int tries = 0; tries < 8; tries++) {
        Big power = big_pow10((uint32_t)(s < 0 ? -s : s));
        Big num = big_copy(&x->n.m), den = big_copy(&x->d);
        Big scaled = s >= 0 ? big_mul(&num, &power) : big_copy(&num);
        Big divisor = s >= 0 ? big_copy(&den) : big_mul(&den, &power);
        Big twice = big_shl(&scaled, 1), half = big_shl(&divisor, 1);
        Big sum = big_add(&twice, &divisor);
        Big q = big_div(&sum, &half), floor_q = big_div(&scaled, &divisor);
        Big *parts[] = {&power, &num, &den, &scaled, &divisor, &twice, &half, &sum};
        int err = q.err ? q.err : floor_q.err;
        for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
            if (!err) err = parts[i]->err;
            big_free(parts[i]);
        }
        size_t floor_digits = 0, rounded_digits = 0;
        if (!err) err = digit_count(&floor_q, &floor_digits);
        if (!err) err = digit_count(&q, &rounded_digits);
        big_free(&floor_q);
        if (err) {
            big_free(&q);
            return err;
        }
        if (floor_digits == (size_t)sig) {
            if (rounded_digits == (size_t)sig + 1) {      /* 99.99 rounded up to 100.0 */
                Big ten = big_divmod_small(&q, 10, NULL);
                big_free(&q);
                q = ten;
                s--;
                if (q.err) return q.err;
            }
            *q_out = q;
            *s_out = s;
            return CALC_OK;
        }
        big_free(&q);
        s += sig - (int)floor_digits;
    }
    return CALC_OVERFLOW;
}

Num num_round_sig(const Num *a, int digits) {
    if (num_err(a)) return num_error(num_err(a));
    if (num_is_zero(a)) return num_zero();
    Big q;
    int s;
    int err = scaled_digits(a, digits, &q, &s);
    if (err) return num_error(err);
    if (s >= 0) return make(int_from_big(q, a->n.neg), big_pow10((uint32_t)s), false);
    Big power = big_pow10((uint32_t)-s), scaled = big_mul(&q, &power);
    big_free(&q);
    big_free(&power);
    return make(int_from_big(scaled, a->n.neg), big_from_u64(1), false);
}

Num num_from_ratio(const Int *n, const Big *d) {
    return num_from_ratio_sig(n, d, NUM_FUNC_DIGITS);
}

Num num_from_ratio_sig(const Int *n, const Big *d, int sig) {
    Num x = {int_copy(n), big_copy(d)};
    if (!num_err(&x) && big_is_zero(&x.d)) {
        num_free(&x);
        x = num_error(CALC_DIV_ZERO);
    }
    Num r = num_round_sig(&x, sig);
    num_free(&x);
    return r;
}

Num num_from_fixed(const Int *v, int digits) {
    Big d = big_pow10((uint32_t)digits);
    Num r = num_from_ratio(v, &d);
    big_free(&d);
    return r;
}

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static Num from_decimal(Big mantissa, bool neg, int64_t scale10, bool soft) {
    if (mantissa.err) {
        int err = mantissa.err;
        big_free(&mantissa);
        return num_error(err);
    }
    if (big_is_zero(&mantissa)) {
        big_free(&mantissa);
        return num_zero();
    }
    if (scale10 > 10000 || scale10 < -5000) {
        big_free(&mantissa);
        return num_error(CALC_OVERFLOW);
    }
    Big den = scale10 > 0 ? big_pow10((uint32_t)scale10) : big_from_u64(1);
    if (scale10 < 0) {
        Big power = big_pow10((uint32_t)-scale10), scaled = big_mul(&mantissa, &power);
        big_free(&power);
        big_free(&mantissa);
        mantissa = scaled;
    }
    return make(int_from_big(mantissa, neg), den, soft);
}

Num num_from_decimal_exact(const char *digits, size_t count, bool neg, int power) {
    if (!digits || !count) return num_error(CALC_SYNTAX);
    if (count > BIG_MAX_BITS * 3 / 10) return num_error(CALC_OVERFLOW);
    for (size_t i = 0; i < count; i++) if (!is_digit(digits[i])) return num_error(CALC_SYNTAX);
    return from_decimal(big_from_decimal(digits, count), neg, -(int64_t)power, false);
}

Num num_parse(const char *s, size_t len) {
    size_t i = 0;
    bool neg = false;
    if (i < len && (s[i] == '+' || s[i] == '-')) neg = s[i++] == '-';
    size_t int_start = i;
    while (i < len && is_digit(s[i])) i++;
    size_t int_len = i - int_start, frac_start = 0, frac_len = 0;
    if (i < len && s[i] == '.') {
        frac_start = ++i;
        while (i < len && is_digit(s[i])) i++;
        frac_len = i - frac_start;
    }
    if (int_len + frac_len == 0) return num_error(CALC_SYNTAX);
    int64_t exponent = 0;
    bool exponent_huge = false;
    if (i < len && (s[i] == 'e' || s[i] == 'E')) {
        bool exp_neg = false;
        i++;
        if (i < len && (s[i] == '+' || s[i] == '-')) exp_neg = s[i++] == '-';
        size_t exp_start = i;
        while (i < len && is_digit(s[i])) {
            if (exponent > 100000) exponent_huge = true;
            else exponent = exponent * 10 + (s[i] - '0');
            i++;
        }
        if (i == exp_start) return num_error(CALC_SYNTAX);
        if (exp_neg) exponent = -exponent;
    }
    if (i != len) return num_error(CALC_SYNTAX);
    size_t total = int_len + frac_len;
    if (total > BIG_MAX_BITS * 3 / 10) return num_error(CALC_OVERFLOW);
    char *digits = calc_alloc(total);
    if (!digits) return num_error(CALC_MEMORY);
    memcpy(digits, s + int_start, int_len);
    memcpy(digits + int_len, s + frac_start, frac_len);
    Big mantissa = big_from_decimal(digits, total);
    calc_free(digits);
    if (!mantissa.err && !big_is_zero(&mantissa) && (exponent_huge || exponent > 5000 || exponent < -5000)) {
        big_free(&mantissa);
        return num_error(CALC_OVERFLOW);
    }
    return from_decimal(mantissa, neg, (int64_t)frac_len - exponent, true);
}

int num_to_text(const Num *x, char *out, size_t cap) {
    return num_format_sig(x, NUM_SHOWN_DIGITS, NUM_SHOWN_DIGITS, out, cap);
}

int num_format_sig(const Num *x, int precision, int plain_limit, char *out, size_t cap) {
    if (!out || !cap) return CALC_INVALID;
    out[0] = 0;
    if (!x || precision < 1 || precision > NUM_SHOWN_DIGITS ||
        plain_limit < 1 || plain_limit > NUM_SHOWN_DIGITS) return CALC_INVALID;
    if (num_err(x)) return num_err(x);
    if (num_is_zero(x)) {
        if (cap < 2) return CALC_OVERFLOW;
        txt_set(out, cap, "0");
        return CALC_OK;
    }
    Big q;
    int s;
    int err = scaled_digits(x, precision, &q, &s);
    if (err) return err;
    size_t len = 0;
    char *digits = big_to_decimal(&q, &len);
    big_free(&q);
    if (!digits) return CALC_MEMORY;
    while (len > 1 && digits[len - 1] == '0') {
        len--;
        s--;
    }
    int point = (int)len - s;   /* value = 0.DIGITS * 10^point */
    int e10 = point - 1;
    char text[NUM_TEXT_MAX];
    text[0] = 0;
    if (x->n.neg) txt_cat_char(text, sizeof text, '-');
    if (e10 < -7 || e10 >= plain_limit) {
        txt_cat_char(text, sizeof text, digits[0]);
        if (len > 1) {
            txt_cat_char(text, sizeof text, '.');
            for (size_t i = 1; i < len; i++) txt_cat_char(text, sizeof text, digits[i]);
        }
        txt_cat(text, sizeof text, e10 < 0 ? "e-" : "e+");
        char number[24];
        txt_from_u64(number, sizeof number, (uint64_t)(e10 < 0 ? -e10 : e10));
        txt_cat(text, sizeof text, number);
    } else if (point <= 0) {
        txt_cat(text, sizeof text, "0.");
        for (int i = 0; i < -point; i++) txt_cat_char(text, sizeof text, '0');
        for (size_t i = 0; i < len; i++) txt_cat_char(text, sizeof text, digits[i]);
    } else {
        for (size_t i = 0; i < len || (int)i < point; i++) {
            if ((int)i == point) txt_cat_char(text, sizeof text, '.');
            txt_cat_char(text, sizeof text, i < len ? digits[i] : '0');
        }
    }
    calc_free(digits);
    if (txt_len(text) >= cap) return CALC_OVERFLOW;
    txt_set(out, cap, text);
    return CALC_OK;
}
