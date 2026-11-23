/* Powers, roots, factorial, modulo and the transcendental functions on Num.
 * Results smaller than about 1e-1169 do not fit the number bound (64 digits need a denominator
 * of 10^(exponent+64)), so exp(-2800) is an overflow error while exp(2800) is fine.
 * Everything is exact where the answer is exact (sqrt(16), 2^10, sin 30 degrees
 * is computed, but 0.5 comes out as exactly 0.5 after rounding), otherwise
 * computed with fixed-point big-integer series to at least 64 digits.
 * Because pi is held to 64 digits, a radian argument within 1e-62 (relative) of a nonzero multiple
 * of pi/2, up to a billion quarter turns, is taken to be that multiple, so sin(pi) is 0 and tan(pi/2) is a divide by zero. */
#pragma once
#include "num.h"

typedef enum { ANGLE_DEG, ANGLE_RAD, ANGLE_GRAD } Angle;

Num num_pi(void);
Num num_e(void);
Num num_pow(const Num *x, const Num *y);   /* 0^0 is 1; 0^negative is a divide by zero */
Num num_sqrt(const Num *x);
Num num_root(const Num *x, const Num *n);  /* n-th root; odd integer n allows a negative x */
Num num_fact(const Num *x);
Num num_mod(const Num *a, const Num *b);   /* remainder with the sign of a */
Num num_exp(const Num *x);
Num num_ln(const Num *x);
Num num_log10(const Num *x);
Num num_sin(const Num *x, Angle angle);
Num num_cos(const Num *x, Angle angle);
Num num_tan(const Num *x, Angle angle);
Num num_asin(const Num *x, Angle angle);
Num num_acos(const Num *x, Angle angle);
Num num_atan(const Num *x, Angle angle);
