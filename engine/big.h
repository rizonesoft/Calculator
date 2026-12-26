/* Arbitrary precision integers with a hard size bound.
 *
 * A value that failed (out of memory, too large, divide by zero) is "poisoned":
 * it carries an error code, every operation on it returns the same error, and
 * freeing it is always safe. So a long computation checks the error once, at
 * the end. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    CALC_OK = 0,
    CALC_DIV_ZERO,
    CALC_INVALID,
    CALC_OVERFLOW,
    CALC_MEMORY,
    CALC_SYNTAX,
    CALC_UNDEFINED,
    CALC_UNFINISHED,
    CALC_ABORTED
};

/* Text for the display, such as "Cannot divide by zero". */
const char *calc_error_text(int error);

#define BIG_MAX_BITS 16384

/* Magnitude, little endian 32 bit limbs, no leading zero limb. Zero has n == 0. */
typedef struct {
    uint32_t *limbs;
    uint32_t n;
    uint32_t cap;
    int err;
} Big;

/* ALLOCATION CONTRACT. All memory the engine uses, and every block it hands to a caller
 * (the text from big_to_decimal), comes from calc_alloc and is released with calc_free. Never pass
 * such a block to im_free: it points just past a hidden header. calc_alloc returns zeroed memory,
 * or NULL when memory is short, when the size plus the header would overflow, or when a test limit
 * is reached. calc_free(NULL) does nothing.
 * The hooks let a test make the Nth allocation fail (and optionally every one after it) and cap
 * the bytes in use. */
void *calc_alloc(size_t bytes);
void calc_free(void *memory);
void calc_fail_allocation(long number, bool onwards);   /* counts from now; 0 turns it off */
size_t calc_live_bytes(void);
long calc_allocation_count(void);                       /* allocations since the last call that armed or reset */
void calc_set_memory_limit(size_t bytes);               /* 0 for no limit */

/* Cooperative abort context for bounded pure-C evaluation (orthogonal to calc_fail_allocation).
 * should_abort is always invoked outside the allocation accounting spinlock. */
typedef struct {
    uint32_t allocs;
    uint32_t max_allocs;
    uint32_t steps;
    uint32_t max_steps;
    bool (*should_abort)(void *ctx);
    void *ctx;
    bool aborted;
} CalcAbort;

void calc_set_thread_id(uint64_t (*fn)(void));          /* optional thread-id hook for per-thread abort slots */
CalcAbort *calc_set_abort(CalcAbort *abort);            /* returns previous context for scoped restore */
bool calc_should_abort(void);

void big_free(Big *a);
Big big_error(int err);                                 /* a poisoned value */
uint32_t big_bits(const Big *a);
/* A failed (poisoned) value is never zero, one or equal to anything. */
static inline bool big_is_zero(const Big *a) { return a->n == 0 && !a->err; }
static inline bool big_is_one(const Big *a) { return a->n == 1 && a->limbs[0] == 1; }

Big big_from_u64(uint64_t value);
Big big_copy(const Big *a);
/* Orders a and b into *order (-1, 0, 1); returns their error and leaves *order alone when either failed. */
int big_cmp(const Big *a, const Big *b, int *order);
Big big_add(const Big *a, const Big *b);
Big big_sub(const Big *a, const Big *b);                /* requires a >= b */
Big big_mul(const Big *a, const Big *b);
Big big_mul_small(const Big *a, uint32_t m);
Big big_divmod_small(const Big *a, uint32_t d, uint32_t *remainder); /* remainder may be NULL */
Big big_shl(const Big *a, uint32_t bits);
Big big_shr(const Big *a, uint32_t bits);
void big_divmod(const Big *a, const Big *b, Big *quotient, Big *remainder); /* either output may be NULL */
Big big_div(const Big *a, const Big *b);
Big big_pow10(uint32_t digits);
Big big_pow(const Big *a, uint32_t exponent);
Big big_gcd(const Big *a, const Big *b);
Big big_isqrt(const Big *a);
Big big_iroot(const Big *a, uint32_t k);                /* floor of the k-th root, k >= 1 */
bool big_to_u64(const Big *a, uint64_t *value);         /* false when it does not fit */

/* Decimal digits of a, in memory from calc_alloc (free with calc_free), or NULL on failure. */
char *big_to_decimal(const Big *a, size_t *length);
Big big_from_decimal(const char *digits, size_t length);

/* Signed integer. */
typedef struct {
    Big m;
    bool neg;
} Int;

void int_free(Int *a);
Int int_from_i64(int64_t value);
Int int_from_big(Big magnitude, bool negative);         /* takes ownership */
Int int_copy(const Int *a);
Int int_neg(const Int *a);
Int int_add(const Int *a, const Int *b);
Int int_sub(const Int *a, const Int *b);
Int int_mul(const Int *a, const Int *b);
Int int_div(const Int *a, const Int *b);                /* truncates toward zero */
static inline int int_err(const Int *a) { return a->m.err; }
static inline bool int_is_zero(const Int *a) { return a->m.n == 0 && !a->m.err; }
