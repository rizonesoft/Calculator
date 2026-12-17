/* Exact rational numbers: numerator / denominator, reduced, denominator >= 1.
 *
 * Add, subtract, multiply and divide are exact. Numerator and denominator are
 * each bounded to NUM_MAX_BITS bits (about 1230 digits); past that the result
 * is an overflow error.
 * When the exact form is too large to hold, the value is rounded to 64 significant digits first.
 * Errors are carried in the value like in Big: check with num_err at the end. */
#pragma once
#include "big.h"

#define NUM_MAX_BITS 4096
#define NUM_TEXT_MAX 96     /* room for any text num_to_text writes */
#define NUM_SHOWN_DIGITS 32 /* significant digits shown */
#define NUM_FUNC_DIGITS 64  /* significant digits kept from functions such as sin and ln */

typedef struct {
    Int n;
    Big d;
} Num;

Num num_error(int err);
int num_err(const Num *x);
void num_free(Num *x);
Num num_zero(void);
Num num_from_i64(int64_t value);
Num num_copy(const Num *x);

/* Refuse overflow instead of rounding a stored rational. */
Num num_sum_exact(const Num *a, const Num *b, bool subtract);
Num num_add(const Num *a, const Num *b);
Num num_sub(const Num *a, const Num *b);
Num num_mul(const Num *a, const Num *b);
Num num_div(const Num *a, const Num *b);
Num num_neg(const Num *a);
Num num_abs(const Num *a);

/* Orders a and b into *order (-1, 0, 1); returns their error and leaves *order alone when either failed. */
int num_cmp(const Num *a, const Num *b, int *order);
bool num_is_zero(const Num *a);
bool num_is_neg(const Num *a);
bool num_is_integer(const Num *a);
/* Integer part, toward zero / toward minus infinity. */
Num num_trunc(const Num *a);
Num num_floor(const Num *a);
bool num_to_i64(const Num *a, int64_t *value);   /* only when it is an integer that fits */

/* Rounds half away from zero to this many significant digits. */
Num num_round_sig(const Num *a, int digits);
/* Reads [+-]digits[.digits][e[+-]digits]; the whole text must match. */
Num num_parse(const char *text, size_t length);
/* Convert signed coefficient times 10^power. Refuse overflow after reduction, without rounding. */
Num num_from_decimal_exact(const char *digits, size_t count, bool neg, int power);
/* Writes at most NUM_SHOWN_DIGITS significant digits, plain or like 1.5e+40. Returns CALC_OK, or
 * an error with writable output left empty. A short buffer returns CALC_OVERFLOW. */
int num_format_sig(const Num *x, int precision, int plain_limit, char *out, size_t cap);
int num_to_text(const Num *a, char *out, size_t cap);

/* Builds a value from an integer and a denominator, both taken over. */
Num num_make(Int n, Big d);
/* Value of v / 10^digits rounded to NUM_FUNC_DIGITS significant digits. */
Num num_from_fixed(const Int *v, int digits);
/* Value of n / d (d not zero) rounded to NUM_FUNC_DIGITS significant digits. The parts may be
 * larger than NUM_MAX_BITS; only the rounded result is bounded. */
Num num_from_ratio(const Int *n, const Big *d);
Num num_from_ratio_sig(const Int *n, const Big *d, int sig);   /* the same, to this many digits */
