#include "func.h"
#include <impossible/base.h>

#define BASE_DIGITS 90      /* working digits beyond the argument's own size */
#define PI_DIGITS 100       /* significant digits of the constant pi, more than any function result */
#define RAD_BASE_DIGITS 110 /* radian trig must see pi's own error (about 1e-99) */
#define MAX_WORK_DIGITS 1500
#define EXP_LIMIT 2900      /* e^2900 is about 10^1259, past the number bound */

/* Fixed point: a value v is held as the integer v * 10^D. */
typedef struct {
    int D;
    Big S;
} Fx;

static Fx fx_open(int D) {
    Fx f = {D, big_pow10((uint32_t)D)};
    return f;
}

static void fx_close(Fx *f) {
    big_free(&f->S);
}

static void replace(Big *dst, Big src) {
    big_free(dst);
    *dst = src;
}

static void replace_int(Int *dst, Int src) {
    int_free(dst);
    *dst = src;
}

/* Rough log10 of |x|. */
static int mag_digits(const Num *x) {
    if (num_is_zero(x)) return 0;
    return ((int)big_bits(&x->n.m) - (int)big_bits(&x->d)) * 30103 / 100000;
}

static int abs_int(int v) {
    return v < 0 ? -v : v;
}

static int clamp_digits(int d) {
    return d > MAX_WORK_DIGITS ? MAX_WORK_DIGITS : d;
}

/* a * b / S */
static Big bmul(const Fx *f, const Big *a, const Big *b) {
    Big p = big_mul(a, b);
    Big q = big_div(&p, &f->S);
    big_free(&p);
    return q;
}

/* Integer part of x * 10^D, keeping the sign. */
static Int fx_from_num(const Fx *f, const Num *x) {
    Big t = big_mul(&x->n.m, &f->S);
    Big q = big_div(&t, &x->d);
    big_free(&t);
    return int_from_big(q, x->n.neg);
}

/* Sum of a series whose terms are `power` times a small reciprocal: atan(a) when
 * hyper is false, atanh(a) when true. Needs 0 <= a < 1/2. */
static Big atan_series(const Fx *f, const Big *a, bool hyper) {
    Big a2 = bmul(f, a, a), power = big_copy(a), sum = big_copy(a);
    for (uint32_t k = 1; k < 20000 && !big_is_zero(&power) && !sum.err; k++) {
        replace(&power, bmul(f, &power, &a2));
        Big term = big_divmod_small(&power, 2 * k + 1, NULL);
        replace(&sum, (hyper || !(k & 1)) ? big_add(&sum, &term) : big_sub(&sum, &term));
        big_free(&term);
    }
    int err = a2.err ? a2.err : power.err ? power.err : sum.err;
    big_free(&a2);
    big_free(&power);
    if (err) {
        big_free(&sum);
        return big_error(err);
    }
    return sum;
}

/* S / n as the first term of atan(1/n), summed. */
static Big atan_inverse(const Big *S, uint32_t n) {
    uint32_t nn = n * n;
    Big power = big_divmod_small(S, n, NULL), sum = big_copy(&power);
    for (uint32_t k = 1; !big_is_zero(&power) && !sum.err; k++) {
        replace(&power, big_divmod_small(&power, nn, NULL));
        Big term = big_divmod_small(&power, 2 * k + 1, NULL);
        replace(&sum, (k & 1) ? big_sub(&sum, &term) : big_add(&sum, &term));
        big_free(&term);
    }
    int err = power.err ? power.err : sum.err;
    big_free(&power);
    if (err) {
        big_free(&sum);
        return big_error(err);
    }
    return sum;
}

/* pi * 10^D by Machin's formula, with ten guard digits. */
static Big pi_fx(int D) {
    Big S = big_pow10((uint32_t)D + 10);
    Big a = atan_inverse(&S, 5), b = atan_inverse(&S, 239);
    Big a16 = big_mul_small(&a, 16), b4 = big_mul_small(&b, 4);
    Big pi = big_sub(&a16, &b4), guard = big_pow10(10);
    Big r = big_div(&pi, &guard);
    big_free(&S);
    big_free(&a);
    big_free(&b);
    big_free(&a16);
    big_free(&b4);
    big_free(&pi);
    big_free(&guard);
    return r;
}

/* e^v for v >= 0, scaled. Halves v until it is at most 1/2, sums the Taylor series and squares back. */
static Big exp_fx(const Fx *f, const Big *v) {
    Big half = big_shr(&f->S, 1), r = big_copy(v);
    uint32_t halvings = 0;
    for (;;) {
        int order = 0;
        if (big_cmp(&r, &half, &order) != CALC_OK || order <= 0) break;
        replace(&r, big_shr(&r, 1));
        halvings++;
    }
    Big sum = big_copy(&f->S), term = big_copy(&f->S);
    for (uint32_t k = 1; k < 20000 && !big_is_zero(&term) && !sum.err; k++) {
        Big t = bmul(f, &term, &r);
        replace(&term, big_divmod_small(&t, k, NULL));
        big_free(&t);
        replace(&sum, big_add(&sum, &term));
    }
    for (uint32_t i = 0; i < halvings && !sum.err; i++) replace(&sum, bmul(f, &sum, &sum));
    int err = half.err ? half.err : r.err ? r.err : term.err ? term.err : sum.err;
    big_free(&half);
    big_free(&r);
    big_free(&term);
    if (err) {
        big_free(&sum);
        return big_error(err);
    }
    return sum;
}

/* sin and cos of r in [0, pi/2], scaled, by Taylor series. The partial sums of the cosine
 * series dip below zero while r is above sqrt(2), so the sum is signed. */
static void sincos_small(const Fx *f, const Big *r, Big *sin_out, Big *cos_out) {
    Big r2 = bmul(f, r, r);
    for (int pass = 0; pass < 2; pass++) {
        bool is_cos = pass == 1;
        Big term = is_cos ? big_copy(&f->S) : big_copy(r);
        Int sum = int_from_big(big_copy(&term), false);
        for (uint32_t k = 1; k < 20000 && !big_is_zero(&term) && !int_err(&sum); k++) {
            uint32_t a = is_cos ? 2 * k - 1 : 2 * k;
            Big t = bmul(f, &term, &r2);
            replace(&term, big_divmod_small(&t, a * (a + 1), NULL));
            big_free(&t);
            Int signed_term = int_from_big(big_copy(&term), k & 1);
            replace_int(&sum, int_add(&sum, &signed_term));
            int_free(&signed_term);
        }
        int err = term.err ? term.err : int_err(&sum);
        big_free(&term);
        Big result = err ? big_error(err) : sum.neg ? (Big){0} : big_copy(&sum.m);   /* a result of -1e-90 is 0 */
        int_free(&sum);
        *(is_cos ? cos_out : sin_out) = result;
    }
    big_free(&r2);
}

/* 0, 1 or -1 as a scaled value. */
static Int axis_value(const Fx *f, int sign) {
    return int_from_big(sign ? big_copy(&f->S) : (Big){0}, sign < 0);
}

/* sin and cos of theta >= 0 (scaled radians): reduces by quarter turns with pi to f->D digits, then
 * the series. The constant pi has PI_DIGITS digits, so theta within (k + 1) * 1e-98 of the k-th
 * quarter turn (k up to a billion, k >= 1) is that quarter turn: sin(pi) is 0, and an argument
 * that differs from pi/2 by more than the constant's own error is not snapped.
 * *lack is how many more digits the remainder needs for 70 of its leading digits to be certain
 * (its error is about q ulps, q being the number of quarter turns removed); the caller repeats
 * with that many more digits. */
static void fx_sincos(const Fx *f, const Big *theta, Int *sin_out, Int *cos_out, int *lack) {
    Big pi = pi_fx(f->D), half_pi = big_shr(&pi, 1), q, r;
    big_free(&pi);
    big_divmod(theta, &half_pi, &q, &r);
    uint32_t quarter = 0;
    Big turns = big_divmod_small(&q, 4, &quarter);
    Big gap = big_sub(&half_pi, &r);
    int err = q.err ? q.err : r.err ? r.err : turns.err ? turns.err : gap.err;
    big_free(&turns);
    int axis = -1;
    *lack = 0;
    if (!err) {
        uint32_t count = big_bits(&q) <= 30 ? q.n ? q.limbs[0] : 0 : 0xFFFFFFFFu;
        Big unit = big_pow10((uint32_t)(f->D - 98));
        Big low = big_mul_small(&unit, count + 1), high = big_mul_small(&unit, count + 2);
        int to_low = 0, to_high = 0;
        err = big_cmp(&r, &low, &to_low);
        if (!err) err = big_cmp(&gap, &high, &to_high);
        big_free(&unit);
        big_free(&low);
        big_free(&high);
        if (!err && count != 0xFFFFFFFFu) {
            if (count > 0 && to_low <= 0) axis = (int)quarter;
            else if (to_high <= 0) axis = (int)((quarter + 1) % 4);
        }
        int order = 0;
        if (!err) err = big_cmp(&r, &gap, &order);
        if (!err && axis < 0) {
            uint32_t near_bits = big_bits(order <= 0 ? &r : &gap);
            int certain = (int)(near_bits * 30103 / 100000), needed = (int)(big_bits(&q) * 30103 / 100000) + 72;
            if (certain < needed) *lack = needed - certain;
        }
    }
    Big s = {0}, c = {0};
    if (!err && axis < 0) sincos_small(f, &r, &s, &c);
    big_free(&half_pi);
    big_free(&q);
    big_free(&r);
    big_free(&gap);
    if (err) {                               /* nothing below may look like a result */
        *sin_out = int_from_big(big_error(err), false);
        *cos_out = int_from_big(big_error(err), false);
        return;
    }
    if (axis >= 0) {
        *sin_out = axis_value(f, axis == 1 ? 1 : axis == 3 ? -1 : 0);
        *cos_out = axis_value(f, axis == 0 ? 1 : axis == 2 ? -1 : 0);
        return;
    }
    switch (quarter) {
    case 0: *sin_out = int_from_big(s, false); *cos_out = int_from_big(c, false); break;
    case 1: *sin_out = int_from_big(c, false); *cos_out = int_from_big(s, true); break;
    case 2: *sin_out = int_from_big(s, true); *cos_out = int_from_big(c, true); break;
    default: *sin_out = int_from_big(c, true); *cos_out = int_from_big(s, false); break;
    }
}

/* atan of a signed scaled value. */
static Int fx_atan(const Fx *f, const Int *v) {
    Big a = big_copy(&v->m), ss = big_mul(&f->S, &f->S);
    bool inverted = false;
    int order = 0;
    big_cmp(&a, &f->S, &order);
    if (order > 0) {
        replace(&a, big_div(&ss, &a));
        inverted = true;
    }
    for (int h = 0; h < 3; h++) {            /* atan a = 2 atan(a / (1 + sqrt(1 + a^2))) */
        Big a2 = big_mul(&a, &a), total = big_add(&ss, &a2), root = big_isqrt(&total);
        Big den = big_add(&f->S, &root), num = big_mul(&a, &f->S);
        replace(&a, big_div(&num, &den));
        big_free(&a2);
        big_free(&total);
        big_free(&root);
        big_free(&den);
        big_free(&num);
    }
    Big series = atan_series(f, &a, false);
    Int result = int_from_big(big_shl(&series, 3), false);
    big_free(&series);
    big_free(&a);
    big_free(&ss);
    if (inverted) {
        Big pi = pi_fx(f->D);
        Int half = int_from_big(big_shr(&pi, 1), false), diff = int_sub(&half, &result);
        big_free(&pi);
        int_free(&half);
        replace_int(&result, diff);
    }
    if (v->neg) replace_int(&result, int_neg(&result));
    return result;
}

static Big ln2_fx(const Fx *f) {
    Big third = big_divmod_small(&f->S, 3, NULL), at = atan_series(f, &third, true);
    Big r = big_shl(&at, 1);
    big_free(&third);
    big_free(&at);
    return r;
}

/* ln of x > 0, scaled. Writes x = m * 2^k with m in (1/2, 2), then ln m = 2 atanh((m-1)/(m+1)). */
static Int fx_ln(const Fx *f, const Num *x) {
    int64_t k = (int64_t)big_bits(&x->n.m) - (int64_t)big_bits(&x->d);
    Big n = big_copy(&x->n.m), d = big_copy(&x->d);
    if (k > 0) replace(&d, big_shl(&d, (uint32_t)k));
    if (k < 0) replace(&n, big_shl(&n, (uint32_t)-k));
    int order = 0;
    big_cmp(&n, &d, &order);
    bool below = order < 0;
    Big diff = below ? big_sub(&d, &n) : big_sub(&n, &d), sum = big_add(&n, &d);
    Big scaled = big_mul(&diff, &f->S), z = big_div(&scaled, &sum);
    Big at = atan_series(f, &z, true);
    Int result = int_from_big(big_shl(&at, 1), below);
    if (k != 0) {
        Big ln2 = ln2_fx(f), whole = big_mul_small(&ln2, (uint32_t)(k < 0 ? -k : k));
        Int term = int_from_big(whole, k < 0);
        replace_int(&result, int_add(&result, &term));
        int_free(&term);
        big_free(&ln2);
    }
    big_free(&n);
    big_free(&d);
    big_free(&diff);
    big_free(&sum);
    big_free(&scaled);
    big_free(&z);
    big_free(&at);
    return result;
}

static Num one(void) {
    return num_from_i64(1);
}

Num num_pi(void) {
    Big pi = pi_fx(PI_DIGITS), scale = big_pow10(PI_DIGITS);
    Int v = int_from_big(pi, false);
    Num r = num_from_ratio_sig(&v, &scale, PI_DIGITS);
    int_free(&v);
    big_free(&scale);
    return r;
}

Num num_e(void) {
    Fx f = fx_open(80);
    Big e = exp_fx(&f, &f.S);
    Int v = int_from_big(e, false);
    Num r = num_from_fixed(&v, f.D);
    int_free(&v);
    fx_close(&f);
    return r;
}

/* x compared with a small integer; the error when x failed or memory ran out. */
static int compare_int(const Num *x, int64_t v, int *order) {
    Num n = num_from_i64(v);
    int err = num_cmp(x, &n, order);
    num_free(&n);
    return err;
}

/* e^t for a signed scaled t. */
static Num exp_of(const Fx *f, const Int *t) {
    int err = int_err(t);
    if (err) return num_error(err);
    Big limit = big_mul_small(&f->S, EXP_LIMIT);
    int order = 0;
    err = big_cmp(&t->m, &limit, &order);
    big_free(&limit);
    if (err) return num_error(err);
    if (order >= 0) return num_error(CALC_OVERFLOW);
    Big e = exp_fx(f, &t->m);
    if (!t->neg) {
        Int v = int_from_big(e, false);
        Num r = num_from_fixed(&v, f->D);
        int_free(&v);
        return r;
    }
    Int one_scaled = int_from_big(big_copy(&f->S), false);
    Num r = num_from_ratio(&one_scaled, &e);                  /* 1 / e^|t| */
    int_free(&one_scaled);
    big_free(&e);
    return r;
}

Num num_exp(const Num *x) {
    if (num_err(x)) return num_error(num_err(x));
    Fx f = fx_open(clamp_digits(BASE_DIGITS + abs_int(mag_digits(x))));
    Int t = fx_from_num(&f, x);
    Num r = exp_of(&f, &t);
    int_free(&t);
    fx_close(&f);
    return r;
}

/* Digits needed for ln x: the size of x and how close it is to 1. */
static int ln_digits(const Num *x, int *err) {
    Num o = one(), d = num_sub(x, &o);
    *err = num_err(&d);
    int closeness = *err ? 0 : -mag_digits(&d);
    num_free(&o);
    num_free(&d);
    return clamp_digits(BASE_DIGITS + abs_int(mag_digits(x)) + (closeness > 0 ? closeness : 0));
}

Num num_ln(const Num *x) {
    if (num_err(x)) return num_error(num_err(x));
    if (num_is_zero(x) || num_is_neg(x)) return num_error(CALC_INVALID);
    int order = 0, err = compare_int(x, 1, &order);
    if (err) return num_error(err);
    if (order == 0) return num_zero();
    int digits_err;
    int digits = ln_digits(x, &digits_err);
    if (digits_err) return num_error(digits_err);
    Fx f = fx_open(digits);
    Int v = fx_ln(&f, x);
    Num r = num_from_fixed(&v, f.D);
    int_free(&v);
    fx_close(&f);
    return r;
}

Num num_log10(const Num *x) {
    if (num_err(x)) return num_error(num_err(x));
    if (num_is_zero(x) || num_is_neg(x)) return num_error(CALC_INVALID);
    Num ten = num_from_i64(10);
    int digits_err;
    int digits = ln_digits(x, &digits_err);
    if (digits_err) {
        num_free(&ten);
        return num_error(digits_err);
    }
    Fx f = fx_open(digits);
    Int a = fx_ln(&f, x), b = fx_ln(&f, &ten);
    Int scaled = int_mul(&a, &(Int){f.S, false}), q = int_div(&scaled, &b);
    Num r = num_from_fixed(&q, f.D);
    num_free(&ten);
    int_free(&a);
    int_free(&b);
    int_free(&scaled);
    int_free(&q);
    fx_close(&f);
    return r;
}

/* Exact k-th root of a nonnegative rational: *exact says whether there is one (and *out holds it).
 * Returns the error when memory ran out, so a failure is never taken for "not exact". */
static int exact_root(const Num *x, uint32_t k, bool *exact, Num *out) {
    Big rn = big_iroot(&x->n.m, k), rd = big_iroot(&x->d, k);
    Big pn = big_pow(&rn, k), pd = big_pow(&rd, k);
    int on = 0, od = 0;
    int err = rn.err ? rn.err : rd.err ? rd.err : pn.err ? pn.err : pd.err;
    if (!err) err = big_cmp(&pn, &x->n.m, &on);
    if (!err) err = big_cmp(&pd, &x->d, &od);
    *exact = !err && on == 0 && od == 0;
    if (*exact) {
        *out = num_make(int_from_big(rn, false), rd);
        rn = (Big){0};
        rd = (Big){0};
    }
    big_free(&rn);
    big_free(&rd);
    big_free(&pn);
    big_free(&pd);
    return err;
}

/* x^y for an integer y; x is not zero. */
static Num pow_int(const Num *x, const Num *y) {
    bool odd = y->n.m.limbs[0] & 1;
    int to_plus = 0, to_minus = 0, err = compare_int(x, 1, &to_plus);
    if (!err) err = compare_int(x, -1, &to_minus);
    if (err) return num_error(err);
    if (to_plus == 0) return one();
    if (to_minus == 0) return odd ? num_from_i64(-1) : one();
    /* Square and multiply over the bits of y. Whether the result fits is decided by the arithmetic
     * itself: a value too large to hold exactly is rounded to 64 digits, and only one that does not
     * fit even then is an overflow. So 1.0001^8192 works and 2^1e10 stops after a dozen squarings. */
    Num result = num_from_i64(1), base = num_copy(x);
    uint32_t bits = big_bits(&y->n.m);
    for (uint32_t i = 0; i < bits && !num_err(&result) && !num_err(&base); i++) {
        if ((y->n.m.limbs[i / 32] >> (i % 32)) & 1) {
            Num t = num_mul(&result, &base);
            num_free(&result);
            result = t;
        }
        if (i + 1 < bits) {
            Num t = num_mul(&base, &base);
            num_free(&base);
            base = t;
        }
    }
    err = num_err(&result) ? num_err(&result) : num_err(&base);
    num_free(&base);
    if (err) {
        num_free(&result);
        return num_error(err);
    }
    if (y->n.neg) {
        Num o = one(), inv = num_div(&o, &result);
        num_free(&o);
        num_free(&result);
        return inv;
    }
    return result;
}

Num num_pow(const Num *x, const Num *y) {
    int err = num_err(x) ? num_err(x) : num_err(y);
    if (err) return num_error(err);
    if (num_is_zero(y)) return one();
    if (num_is_zero(x)) return num_is_neg(y) ? num_error(CALC_DIV_ZERO) : num_zero();
    if (num_is_integer(y)) return pow_int(x, y);
    if (num_is_neg(x)) return num_error(CALC_INVALID);
    int order = 0;
    err = compare_int(x, 1, &order);
    if (err) return num_error(err);
    if (order == 0) return one();
    if (y->d.n == 1 && y->d.limbs[0] <= 1024 && big_bits(&y->n.m) <= 20) {
        Num root;
        bool exact;
        err = exact_root(x, y->d.limbs[0], &exact, &root);
        if (err) return num_error(err);
        if (exact) {
            Num p = {y->n, big_from_u64(1)};   /* p.n only borrows y's numerator */
            Num r = num_err(&root) ? num_error(num_err(&root)) : pow_int(&root, &p);
            big_free(&p.d);
            num_free(&root);
            return r;
        }
    }
    /* x^y = e^(y ln x) */
    int digits_err;
    int work = ln_digits(x, &digits_err) + abs_int(mag_digits(y));
    if (digits_err) return num_error(digits_err);
    Fx f = fx_open(clamp_digits(work));
    Int l = fx_ln(&f, x);
    Int numer = int_mul(&l, &y->n), denom = int_from_big(big_copy(&y->d), false);
    Int t = int_div(&numer, &denom);
    Num r = exp_of(&f, &t);
    int_free(&l);
    int_free(&numer);
    int_free(&denom);
    int_free(&t);
    fx_close(&f);
    return r;
}

Num num_sqrt(const Num *x) {
    if (num_err(x)) return num_error(num_err(x));
    if (num_is_neg(x)) return num_error(CALC_INVALID);
    if (num_is_zero(x)) return num_zero();
    Num exact;
    bool is_exact;
    int err = exact_root(x, 2, &is_exact, &exact);
    if (err) return num_error(err);
    if (is_exact) return exact;
    int D = clamp_digits(70 + abs_int(mag_digits(x)));
    Big scale = big_pow10((uint32_t)(2 * D)), scaled = big_mul(&x->n.m, &scale);
    Big q = big_div(&scaled, &x->d), root = big_isqrt(&q);
    Int v = int_from_big(root, false);
    Num r = num_from_fixed(&v, D);
    int_free(&v);
    big_free(&scale);
    big_free(&scaled);
    big_free(&q);
    return r;
}

Num num_root(const Num *x, const Num *n) {
    int err = num_err(x) ? num_err(x) : num_err(n);
    if (err) return num_error(err);
    if (num_is_zero(n)) return num_error(CALC_INVALID);
    Num o = one(), inv = num_div(&o, n), r;
    num_free(&o);
    if (!num_is_neg(x)) {
        r = num_pow(x, &inv);
    } else if (num_is_integer(n) && (n->n.m.limbs[0] & 1)) {
        Num magnitude = num_abs(x), root = num_pow(&magnitude, &inv);
        r = num_neg(&root);
        num_free(&magnitude);
        num_free(&root);
    } else {
        r = num_error(CALC_INVALID);
    }
    num_free(&inv);
    return r;
}

Num num_fact(const Num *x) {
    if (num_err(x)) return num_error(num_err(x));
    if (!num_is_integer(x) || num_is_neg(x)) return num_error(CALC_INVALID);
    uint32_t n = x->n.m.n ? x->n.m.limbs[0] : 0;
    if (x->n.m.n > 1 || n > 1000) return num_error(CALC_OVERFLOW);
    Big r = big_from_u64(1);
    for (uint32_t i = 2; i <= n && !r.err; i++) {
        replace(&r, big_mul_small(&r, i));
        if (big_bits(&r) > NUM_MAX_BITS) replace(&r, big_error(CALC_OVERFLOW));
    }
    return num_make(int_from_big(r, false), big_from_u64(1));
}

Num num_mod(const Num *a, const Num *b) {
    int err = num_err(a) ? num_err(a) : num_err(b);
    if (err) return num_error(err);
    if (num_is_zero(b)) return num_error(CALC_DIV_ZERO);
    /* |a| mod |b| = ((|an| bd) mod (|bn| ad)) / (ad bd), exact; the sign is a's. */
    Big x = big_mul(&a->n.m, &b->d), y = big_mul(&b->n.m, &a->d), den = big_mul(&a->d, &b->d), rest;
    big_divmod(&x, &y, NULL, &rest);
    big_free(&x);
    big_free(&y);
    return num_make(int_from_big(rest, a->n.neg), den);
}

/* Trigonometry */

typedef enum { TRIG_SIN, TRIG_COS, TRIG_TAN } Trig;

static Num trig_exact(Trig kind, int quarter) {
    static const int sin_at[4] = {0, 1, 0, -1}, cos_at[4] = {1, 0, -1, 0};
    if (kind == TRIG_TAN) return (quarter & 1) ? num_error(CALC_DIV_ZERO) : num_zero();
    return num_from_i64(kind == TRIG_SIN ? sin_at[quarter] : cos_at[quarter]);
}

/* The tangent or the sine or cosine of scaled s and c, as a number. */
static Num trig_result(Trig kind, Int *s, Int *c, const Fx *f) {
    if (kind == TRIG_TAN) {
        int err = int_err(c) ? int_err(c) : int_err(s);
        if (!err && int_is_zero(c)) err = CALC_DIV_ZERO;
        if (err) return num_error(err);
        Int scaled = int_mul(s, &(Int){f->S, false}), q = int_div(&scaled, c);
        Num r = num_from_fixed(&q, f->D);
        int_free(&scaled);
        int_free(&q);
        return r;
    }
    return num_from_fixed(kind == TRIG_SIN ? s : c, f->D);
}

/* Degrees and gradians. The argument is reduced exactly, as a rational number of the unit's own
 * quarter turns: x = k quarters + rem with |rem| at most half a quarter. A negative argument is
 * handled by the sign of rem, never by adding a turn, so no digit is lost. Only the small remainder
 * becomes radians, and the working precision comes from the exact remainder before any rounding. */
static Num trig_turns(Trig kind, const Num *x, int64_t full) {
    Num quarter = num_from_i64(full / 4), half = num_from_i64(1), two = num_from_i64(2);
    Num one_half = num_div(&half, &two), t = num_div(x, &quarter), shifted = num_add(&t, &one_half);
    Num k = num_floor(&shifted), moved = num_mul(&k, &quarter), rem = num_sub(x, &moved);
    Num four = num_from_i64(4), k_mod = num_mod(&k, &four);
    int64_t kmod = 0;
    int err = num_err(&rem) ? num_err(&rem) : num_err(&k_mod);
    if (!err && !num_to_i64(&k_mod, &kmod)) err = CALC_INVALID;
    Num *parts[] = {&quarter, &half, &two, &one_half, &t, &shifted, &k, &moved, &four, &k_mod};
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) num_free(parts[i]);
    if (err) {
        num_free(&rem);
        return num_error(err);
    }
    int turn = (int)(((kmod % 4) + 4) % 4);
    if (num_is_zero(&rem)) {
        num_free(&rem);
        return trig_exact(kind, turn);
    }
    bool negative = num_is_neg(&rem);
    int digits = clamp_digits(BASE_DIGITS + (mag_digits(&rem) < 0 ? -mag_digits(&rem) : 0));
    Fx f = fx_open(digits);
    Big pi = pi_fx(f.D), top = big_mul(&rem.n.m, &pi), bottom = big_mul_small(&rem.d, (uint32_t)(full / 2));
    Big theta = big_div(&top, &bottom), sin_small, cos_small;     /* |rem| * pi / (full / 2) */
    sincos_small(&f, &theta, &sin_small, &cos_small);
    big_free(&pi);
    big_free(&top);
    big_free(&bottom);
    big_free(&theta);
    num_free(&rem);
    Int sr = int_from_big(sin_small, negative), cr = int_from_big(cos_small, false), s, c;
    switch (turn) {
    case 0: s = int_copy(&sr); c = int_copy(&cr); break;
    case 1: s = int_copy(&cr); c = int_neg(&sr); break;
    case 2: s = int_neg(&sr); c = int_neg(&cr); break;
    default: s = int_neg(&cr); c = int_copy(&sr); break;
    }
    Num r = trig_result(kind, &s, &c, &f);
    int_free(&sr);
    int_free(&cr);
    int_free(&s);
    int_free(&c);
    fx_close(&f);
    return r;
}

static Num trig(Trig kind, const Num *x, Angle angle) {
    if (num_err(x)) return num_error(num_err(x));
    if (angle != ANGLE_RAD) return trig_turns(kind, x, angle == ANGLE_DEG ? 360 : 400);
    if (num_is_zero(x)) return trig_exact(kind, 0);
    int digits = clamp_digits(RAD_BASE_DIGITS + abs_int(mag_digits(x)));
    Num r = num_error(CALC_OVERFLOW);
    for (int pass = 0; pass < 6; pass++) {
        Fx f = fx_open(digits);
        Int v = fx_from_num(&f, x), s, c;
        Big theta = v.m;
        int lack;
        fx_sincos(&f, &theta, &s, &c, &lack);
        big_free(&theta);
        if (lack > 0 && digits < MAX_WORK_DIGITS) {
            /* The remainder is too close to an axis for its leading digits to be certain: use more. */
            digits = clamp_digits(digits + lack + 10);
            int_free(&s);
            int_free(&c);
            fx_close(&f);
            continue;
        }
        if (v.neg) replace_int(&s, int_neg(&s));    /* sin(-x) = -sin x, cos(-x) = cos x */
        num_free(&r);
        r = trig_result(kind, &s, &c, &f);
        int_free(&s);
        int_free(&c);
        fx_close(&f);
        break;
    }
    return r;
}

Num num_sin(const Num *x, Angle angle) {
    return trig(TRIG_SIN, x, angle);
}

Num num_cos(const Num *x, Angle angle) {
    return trig(TRIG_COS, x, angle);
}

Num num_tan(const Num *x, Angle angle) {
    return trig(TRIG_TAN, x, angle);
}

typedef enum { INV_SIN, INV_COS, INV_TAN } Inverse;

static Num inverse(Inverse kind, const Num *x, Angle angle) {
    if (num_err(x)) return num_error(num_err(x));
    int extra = 0;                  /* digits lost to the distance from 1, where sqrt(1 - x^2) cancels */
    if (kind != INV_TAN) {
        Num magnitude = num_abs(x);
        int order = 0, err = compare_int(&magnitude, 1, &order);
        Num o = one(), distance = num_sub(&o, &magnitude);
        if (!err) err = num_err(&distance);
        if (!err && order <= 0 && !num_is_zero(&distance)) extra = -mag_digits(&distance);
        num_free(&o);
        num_free(&distance);
        num_free(&magnitude);
        if (err) return num_error(err);
        if (order > 0) return num_error(CALC_INVALID);
        if (extra < 0) extra = 0;
    }
    Fx f = fx_open(clamp_digits(BASE_DIGITS + abs_int(mag_digits(x)) + extra));
    Big pi = pi_fx(f.D);
    Int v = fx_from_num(&f, x), half_pi = int_from_big(big_shr(&pi, 1), false), angle_value;
    if (kind == INV_TAN) {
        angle_value = fx_atan(&f, &v);
    } else {                        /* asin v = atan(v / sqrt(1 - v^2)) */
        Big ss = big_mul(&f.S, &f.S), vv = big_mul(&v.m, &v.m), rest = big_sub(&ss, &vv), root = big_isqrt(&rest);
        if (big_is_zero(&root)) {
            angle_value = int_from_big(big_copy(&half_pi.m), v.neg);
        } else {
            Int numer = int_mul(&v, &(Int){f.S, false}), ratio = int_div(&numer, &(Int){root, false});
            angle_value = fx_atan(&f, &ratio);
            int_free(&numer);
            int_free(&ratio);
        }
        big_free(&ss);
        big_free(&vv);
        big_free(&rest);
        big_free(&root);
        if (kind == INV_COS) replace_int(&angle_value, int_sub(&half_pi, &angle_value));
    }
    if (angle != ANGLE_RAD) {       /* radians to degrees or gradians: * 180 (or 200) / pi */
        Int turn = int_from_i64(angle == ANGLE_DEG ? 180 : 200), pi_int = int_from_big(big_copy(&pi), false);
        Int t = int_mul(&angle_value, &turn), u = int_mul(&t, &(Int){f.S, false});
        replace_int(&angle_value, int_div(&u, &pi_int));
        int_free(&turn);
        int_free(&pi_int);
        int_free(&t);
        int_free(&u);
    }
    Num r = num_from_fixed(&angle_value, f.D);
    int_free(&v);
    int_free(&half_pi);
    int_free(&angle_value);
    big_free(&pi);
    fx_close(&f);
    return r;
}

Num num_asin(const Num *x, Angle angle) {
    return inverse(INV_SIN, x, angle);
}

Num num_acos(const Num *x, Angle angle) {
    return inverse(INV_COS, x, angle);
}

Num num_atan(const Num *x, Angle angle) {
    return inverse(INV_TAN, x, angle);
}
