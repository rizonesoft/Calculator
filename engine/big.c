#include "big.h"
#include <stdatomic.h>
#include <limits.h>
#include <impossible/base.h>

const char *calc_error_text(int error) {
    switch (error) {
    case CALC_OK: return "";
    case CALC_DIV_ZERO: return "Cannot divide by zero";
    case CALC_INVALID: return "Invalid input";
    case CALC_OVERFLOW: return "Overflow";
    case CALC_MEMORY: return "Out of memory";
    case CALC_UNDEFINED: return "Result is undefined";
    case CALC_UNFINISHED: return "Unfinished expression";
    case CALC_SYNTAX: return "Syntax error";
    case CALC_ABORTED: return "Aborted";
    default: return "Error";
    }
}

static Big fail(int err) {
    Big b = {0};
    b.err = err;
    return b;
}

/* Every block carries its size so the test limit can count bytes in use. */
#define HEADER 16
/* Reserve under one lock. Never call the host allocator while holding it. */
static atomic_flag accounting = ATOMIC_FLAG_INIT;

static void acquire_budget(void) {
    while (atomic_flag_test_and_set_explicit(&accounting, memory_order_acquire)) {}
}

static void release_budget(void) {
    atomic_flag_clear_explicit(&accounting, memory_order_release);
}

static long allocations, fail_number;
static bool fail_onwards;
static size_t live_bytes, byte_limit;
typedef struct {
    _Atomic uint64_t tid;
    _Atomic uintptr_t ptr;
} AbortSlot;
enum { CALC_ABORT_SLOTS = 16 };
static AbortSlot abort_slots[CALC_ABORT_SLOTS];
static atomic_flag abort_lock = ATOMIC_FLAG_INIT;
static _Atomic uintptr_t thread_id_fn;

void calc_set_thread_id(uint64_t (*fn)(void)) {
    atomic_store_explicit(&thread_id_fn, (uintptr_t)fn, memory_order_release);
}

static uint64_t current_tid(void) {
    uint64_t (*fn)(void) = (uint64_t (*)(void))atomic_load_explicit(&thread_id_fn, memory_order_acquire);
    if (!fn) return 1u;
    uint64_t id = fn();
    return id ? id : 1u;
}

static CalcAbort *get_thread_abort(void) {
    uint64_t tid = current_tid();
    for (int i = 0; i < CALC_ABORT_SLOTS; i++) {
        if (atomic_load_explicit(&abort_slots[i].tid, memory_order_acquire) == tid)
            return (CalcAbort *)atomic_load_explicit(&abort_slots[i].ptr, memory_order_relaxed);
    }
    return NULL;
}

CalcAbort *calc_set_abort(CalcAbort *abort) {
    uint64_t tid = current_tid();
    while (atomic_flag_test_and_set_explicit(&abort_lock, memory_order_acquire)) {}
    int found = -1, empty = -1;
    for (int i = 0; i < CALC_ABORT_SLOTS; i++) {
        uint64_t stid = atomic_load_explicit(&abort_slots[i].tid, memory_order_relaxed);
        if (stid == tid) { found = i; break; }
        if (stid == 0 && empty < 0) empty = i;
    }
    CalcAbort *prev = NULL;
    if (found >= 0) {
        prev = (CalcAbort *)atomic_load_explicit(&abort_slots[found].ptr, memory_order_relaxed);
        if (abort) {
            atomic_store_explicit(&abort_slots[found].ptr, (uintptr_t)abort, memory_order_relaxed);
        } else {
            atomic_store_explicit(&abort_slots[found].ptr, 0, memory_order_relaxed);
            atomic_store_explicit(&abort_slots[found].tid, 0, memory_order_release);
        }
    } else if (abort && empty >= 0) {
        atomic_store_explicit(&abort_slots[empty].ptr, (uintptr_t)abort, memory_order_relaxed);
        atomic_store_explicit(&abort_slots[empty].tid, tid, memory_order_release);
    }
    atomic_flag_clear_explicit(&abort_lock, memory_order_release);
    return prev;
}

bool calc_should_abort(void) {
    CalcAbort *ab = get_thread_abort();
    if (!ab) return false;
    if (ab->aborted) return true;
    if (ab->max_steps && ab->steps >= ab->max_steps) {
        ab->aborted = true;
        return true;
    }
    ab->steps++;
    if (ab->should_abort && (ab->steps & 63u) == 1u && ab->should_abort(ab->ctx)) {
        ab->aborted = true;
        return true;
    }
    return false;
}

void calc_fail_allocation(long number, bool onwards) {
    acquire_budget();
    allocations = 0;
    fail_number = number;
    fail_onwards = onwards;
    release_budget();
}

size_t calc_live_bytes(void) {
    acquire_budget();
    size_t bytes = live_bytes;
    release_budget();
    return bytes;
}

long calc_allocation_count(void) {
    acquire_budget();
    long count = allocations;
    release_budget();
    return count;
}

void calc_set_memory_limit(size_t bytes) {
    acquire_budget();
    byte_limit = bytes;
    release_budget();
}

static void return_bytes(size_t bytes) {
    acquire_budget();
    live_bytes -= bytes;
    release_budget();
}

void *calc_alloc(size_t bytes) {
    CalcAbort *ab = get_thread_abort();
    if (ab) {
        if (ab->aborted) return NULL;
        if (ab->max_allocs && ab->allocs >= ab->max_allocs) {
            ab->aborted = true;
            return NULL;
        }
        ab->allocs++;
        if (ab->should_abort && (ab->allocs & 63u) == 1u && ab->should_abort(ab->ctx)) {
            ab->aborted = true;
            return NULL;
        }
    }
    acquire_budget();
    if (allocations < LONG_MAX) allocations++;
    size_t limit = byte_limit ? byte_limit : SIZE_MAX;
    bool fits = bytes <= SIZE_MAX - HEADER && bytes <= limit && live_bytes <= limit - bytes;
    bool inject = fail_number > 0 && (allocations == fail_number || (fail_onwards && allocations > fail_number));
    if (fits) live_bytes += bytes;
    release_budget();
    if (!fits) return NULL;
    unsigned char *block = inject ? NULL : im_alloc(bytes + HEADER);
    if (!block) {
        return_bytes(bytes);
        return NULL;
    }
    memcpy(block, &bytes, sizeof bytes);
    return block + HEADER;
}

void calc_free(void *memory) {
    if (!memory) return;
    unsigned char *block = (unsigned char *)memory - HEADER;
    size_t bytes;
    memcpy(&bytes, block, sizeof bytes);
    im_free(block);
    return_bytes(bytes);
}

Big big_error(int err) {
    return fail(err);
}

static Big alloc(uint32_t limbs) {
    Big b = {0};
    CalcAbort *ab = get_thread_abort();
    if (ab && ab->aborted) return fail(CALC_ABORTED);
    if (limbs == 0) return b;
    if (limbs > BIG_MAX_BITS / 16 + 8) return fail(CALC_OVERFLOW);
    b.limbs = calc_alloc((size_t)limbs * sizeof(uint32_t));
    if (!b.limbs) return fail(ab && ab->aborted ? CALC_ABORTED : CALC_MEMORY);
    b.cap = limbs;
    return b;
}

void big_free(Big *a) {
    calc_free(a->limbs);
    *a = (Big){0};
}

uint32_t big_bits(const Big *a) {
    if (a->n == 0) return 0;
    return (a->n - 1) * 32 + (32 - (uint32_t)__builtin_clz(a->limbs[a->n - 1]));
}

/* Trims leading zero limbs and enforces the size bound. */
static Big finish(Big b) {
    if (b.err) return b;
    while (b.n && b.limbs[b.n - 1] == 0) b.n--;
    if (big_bits(&b) > BIG_MAX_BITS) {
        big_free(&b);
        return fail(CALC_OVERFLOW);
    }
    return b;
}

#define PROPAGATE(a, b) \
    do { \
        if ((a)->err) return fail((a)->err); \
        if ((b)->err) return fail((b)->err); \
    } while (0)

Big big_from_u64(uint64_t value) {
    Big r = alloc(value ? 2 : 0);
    if (r.err || !value) return r;
    r.limbs[0] = (uint32_t)value;
    r.limbs[1] = (uint32_t)(value >> 32);
    r.n = 2;
    return finish(r);
}

Big big_copy(const Big *a) {
    if (a->err) return fail(a->err);
    Big r = alloc(a->n);
    if (r.err || !a->n) return r;
    memcpy(r.limbs, a->limbs, (size_t)a->n * sizeof(uint32_t));
    r.n = a->n;
    return r;
}

int big_cmp(const Big *a, const Big *b, int *order) {
    if (a->err) return a->err;
    if (b->err) return b->err;
    *order = 0;
    if (a->n != b->n) {
        *order = a->n < b->n ? -1 : 1;
        return CALC_OK;
    }
    for (uint32_t i = a->n; i-- > 0;) {
        if (a->limbs[i] != b->limbs[i]) {
            *order = a->limbs[i] < b->limbs[i] ? -1 : 1;
            return CALC_OK;
        }
    }
    return CALC_OK;
}

Big big_add(const Big *a, const Big *b) {
    PROPAGATE(a, b);
    uint32_t n = (a->n > b->n ? a->n : b->n) + 1;
    Big r = alloc(n);
    if (r.err) return r;
    uint64_t carry = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint64_t sum = carry;
        if (i < a->n) sum += a->limbs[i];
        if (i < b->n) sum += b->limbs[i];
        r.limbs[i] = (uint32_t)sum;
        carry = sum >> 32;
    }
    r.n = n;
    return finish(r);
}

Big big_sub(const Big *a, const Big *b) {
    PROPAGATE(a, b);
    Big r = alloc(a->n);
    if (r.err) return r;
    int64_t borrow = 0;
    for (uint32_t i = 0; i < a->n; i++) {
        int64_t diff = (int64_t)a->limbs[i] - borrow - (i < b->n ? (int64_t)b->limbs[i] : 0);
        borrow = diff < 0;
        r.limbs[i] = (uint32_t)diff;
    }
    r.n = a->n;
    return finish(r);
}

Big big_mul(const Big *a, const Big *b) {
    PROPAGATE(a, b);
    if (!a->n || !b->n) return (Big){0};
    if (big_bits(a) + big_bits(b) - 1 > BIG_MAX_BITS) return fail(CALC_OVERFLOW);
    Big r = alloc(a->n + b->n);
    if (r.err) return r;
    for (uint32_t i = 0; i < a->n; i++) {
        if ((i & 15u) == 0 && calc_should_abort()) {
            big_free(&r);
            return fail(CALC_ABORTED);
        }
        uint64_t carry = 0;
        for (uint32_t j = 0; j < b->n; j++) {
            uint64_t t = (uint64_t)a->limbs[i] * b->limbs[j] + r.limbs[i + j] + carry;
            r.limbs[i + j] = (uint32_t)t;
            carry = t >> 32;
        }
        r.limbs[i + b->n] = (uint32_t)carry;
    }
    r.n = a->n + b->n;
    return finish(r);
}

Big big_mul_small(const Big *a, uint32_t m) {
    if (a->err) return fail(a->err);
    if (!a->n || !m) return (Big){0};
    Big r = alloc(a->n + 1);
    if (r.err) return r;
    uint64_t carry = 0;
    for (uint32_t i = 0; i < a->n; i++) {
        uint64_t t = (uint64_t)a->limbs[i] * m + carry;
        r.limbs[i] = (uint32_t)t;
        carry = t >> 32;
    }
    r.limbs[a->n] = (uint32_t)carry;
    r.n = a->n + 1;
    return finish(r);
}

Big big_divmod_small(const Big *a, uint32_t d, uint32_t *remainder) {
    if (remainder) *remainder = 0;
    if (a->err) return fail(a->err);
    if (d == 0) return fail(CALC_DIV_ZERO);
    Big r = alloc(a->n);
    if (r.err) return r;
    uint64_t rem = 0;
    for (uint32_t i = a->n; i-- > 0;) {
        uint64_t cur = (rem << 32) | a->limbs[i];
        r.limbs[i] = (uint32_t)(cur / d);
        rem = cur % d;
    }
    r.n = a->n;
    if (remainder) *remainder = (uint32_t)rem;
    return finish(r);
}

Big big_shl(const Big *a, uint32_t bits) {
    if (a->err) return fail(a->err);
    if (!a->n) return (Big){0};
    if (bits > BIG_MAX_BITS || big_bits(a) + bits > BIG_MAX_BITS) return fail(CALC_OVERFLOW);
    uint32_t limbs = bits / 32, shift = bits % 32;
    Big r = alloc(a->n + limbs + 1);
    if (r.err) return r;
    for (uint32_t i = 0; i < a->n; i++) {
        uint64_t v = (uint64_t)a->limbs[i] << shift;
        r.limbs[i + limbs] |= (uint32_t)v;
        r.limbs[i + limbs + 1] |= (uint32_t)(v >> 32);
    }
    r.n = a->n + limbs + 1;
    return finish(r);
}

Big big_shr(const Big *a, uint32_t bits) {
    if (a->err) return fail(a->err);
    uint32_t limbs = bits / 32, shift = bits % 32;
    if (limbs >= a->n) return (Big){0};
    Big r = alloc(a->n - limbs);
    if (r.err) return r;
    for (uint32_t i = limbs; i < a->n; i++) {
        uint64_t v = a->limbs[i];
        if (i + 1 < a->n) v |= (uint64_t)a->limbs[i + 1] << 32;
        r.limbs[i - limbs] = (uint32_t)(v >> shift);
    }
    r.n = a->n - limbs;
    return finish(r);
}

/* Knuth algorithm D. Requires b->n >= 2 and a->n >= b->n. */
static void divmod_knuth(const Big *a, const Big *b, Big *q, Big *r) {
    uint32_t n = b->n, m = a->n;
    uint32_t s = (uint32_t)__builtin_clz(b->limbs[n - 1]);
    Big un = alloc(m + 1), vn = alloc(n), qq = alloc(m - n + 1), rr = alloc(n);
    int err = un.err ? un.err : vn.err ? vn.err : qq.err ? qq.err : rr.err;
    if (err) {
        big_free(&un);
        big_free(&vn);
        big_free(&qq);
        big_free(&rr);
        *q = fail(err);
        *r = fail(err);
        return;
    }
    for (uint32_t i = n; i-- > 1;) vn.limbs[i] = (b->limbs[i] << s) | (s ? b->limbs[i - 1] >> (32 - s) : 0);
    vn.limbs[0] = b->limbs[0] << s;
    un.limbs[m] = s ? a->limbs[m - 1] >> (32 - s) : 0;
    for (uint32_t i = m; i-- > 1;) un.limbs[i] = (a->limbs[i] << s) | (s ? a->limbs[i - 1] >> (32 - s) : 0);
    un.limbs[0] = a->limbs[0] << s;

    uint64_t top = vn.limbs[n - 1], second = vn.limbs[n - 2];
    for (uint32_t j = m - n + 1; j-- > 0;) {
        if ((j & 15u) == 0 && calc_should_abort()) {
            big_free(&un);
            big_free(&vn);
            big_free(&qq);
            big_free(&rr);
            *q = fail(CALC_ABORTED);
            *r = fail(CALC_ABORTED);
            return;
        }
        uint64_t num = ((uint64_t)un.limbs[j + n] << 32) | un.limbs[j + n - 1];
        uint64_t qhat = num / top, rhat = num % top;
        while ((qhat >> 32) || qhat * second > ((rhat << 32) | un.limbs[j + n - 2])) {
            qhat--;
            rhat += top;
            if (rhat >> 32) break;
        }
        int64_t borrow = 0;
        for (uint32_t i = 0; i < n; i++) {
            uint64_t p = qhat * vn.limbs[i];
            int64_t t = (int64_t)un.limbs[i + j] - borrow - (int64_t)(p & 0xFFFFFFFFu);
            un.limbs[i + j] = (uint32_t)t;
            borrow = (int64_t)(p >> 32) - (t >> 32);
        }
        int64_t t = (int64_t)un.limbs[j + n] - borrow;
        un.limbs[j + n] = (uint32_t)t;
        if (t < 0) {
            qhat--;
            uint64_t carry = 0;
            for (uint32_t i = 0; i < n; i++) {
                uint64_t sum = (uint64_t)un.limbs[i + j] + vn.limbs[i] + carry;
                un.limbs[i + j] = (uint32_t)sum;
                carry = sum >> 32;
            }
            un.limbs[j + n] += (uint32_t)carry;
        }
        qq.limbs[j] = (uint32_t)qhat;
    }
    for (uint32_t i = 0; i < n; i++) rr.limbs[i] = s ? (un.limbs[i] >> s) | (un.limbs[i + 1] << (32 - s)) : un.limbs[i];
    qq.n = m - n + 1;
    rr.n = n;
    big_free(&un);
    big_free(&vn);
    *q = finish(qq);
    *r = finish(rr);
}

void big_divmod(const Big *a, const Big *b, Big *quotient, Big *remainder) {
    Big q = {0}, r = {0};
    if (a->err || b->err) {
        q = fail(a->err ? a->err : b->err);
        r = fail(q.err);
    } else if (b->n == 0) {
        q = fail(CALC_DIV_ZERO);
        r = fail(CALC_DIV_ZERO);
    } else {
        int order = 0;
        big_cmp(a, b, &order);
        if (order < 0) {
            r = big_copy(a);
        } else if (b->n == 1) {
            uint32_t rem;
            q = big_divmod_small(a, b->limbs[0], &rem);
            r = big_from_u64(rem);
        } else {
            divmod_knuth(a, b, &q, &r);
        }
        if (q.err || r.err) {            /* one half failing must not leave the other looking valid */
            int err = q.err ? q.err : r.err;
            big_free(&q);
            big_free(&r);
            q = fail(err);
            r = fail(err);
        }
    }
    if (quotient) *quotient = q; else big_free(&q);
    if (remainder) *remainder = r; else big_free(&r);
}

Big big_div(const Big *a, const Big *b) {
    Big q;
    big_divmod(a, b, &q, NULL);
    return q;
}

/* a = a * m + add, in place; a must have a spare limb. */
static void mul_add_in_place(Big *a, uint32_t m, uint32_t add) {
    uint64_t carry = add;
    for (uint32_t i = 0; i < a->n; i++) {
        uint64_t t = (uint64_t)a->limbs[i] * m + carry;
        a->limbs[i] = (uint32_t)t;
        carry = t >> 32;
    }
    if (carry) a->limbs[a->n++] = (uint32_t)carry;
}

static uint32_t div_small_in_place(Big *a, uint32_t d) {
    uint64_t rem = 0;
    for (uint32_t i = a->n; i-- > 0;) {
        uint64_t cur = (rem << 32) | a->limbs[i];
        a->limbs[i] = (uint32_t)(cur / d);
        rem = cur % d;
    }
    while (a->n && a->limbs[a->n - 1] == 0) a->n--;
    return (uint32_t)rem;
}

Big big_pow10(uint32_t digits) {
    if (digits > BIG_MAX_BITS * 3 / 10) return fail(CALC_OVERFLOW);
    Big r = alloc(digits / 9 + 3);
    if (r.err) return r;
    r.limbs[0] = 1;
    r.n = 1;
    uint32_t pow_iter = 0;
    for (uint32_t k = digits; k >= 9; k -= 9) {
        if ((pow_iter++ & 63u) == 0 && calc_should_abort()) {
            big_free(&r);
            return fail(CALC_ABORTED);
        }
        mul_add_in_place(&r, 1000000000u, 0);
    }
    uint32_t rest = digits % 9, scale = 1;
    while (rest--) scale *= 10;
    mul_add_in_place(&r, scale, 0);
    return finish(r);
}

Big big_pow(const Big *a, uint32_t exponent) {
    if (a->err) return fail(a->err);
    Big result = big_from_u64(1), base = big_copy(a);
    while (exponent && !result.err && !base.err) {
        if (calc_should_abort()) {
            big_free(&base);
            big_free(&result);
            return fail(CALC_ABORTED);
        }
        if (exponent & 1) {
            Big t = big_mul(&result, &base);
            big_free(&result);
            result = t;
        }
        exponent >>= 1;
        if (exponent) {
            Big t = big_mul(&base, &base);
            big_free(&base);
            base = t;
        }
    }
    int err = result.err ? result.err : base.err;
    big_free(&base);
    if (err) {
        big_free(&result);
        return fail(err);
    }
    return result;
}

Big big_gcd(const Big *a, const Big *b) {
    PROPAGATE(a, b);
    Big x = big_copy(a), y = big_copy(b);
    while (!x.err && !y.err && !big_is_zero(&y)) {
        if (calc_should_abort()) {
            big_free(&y);
            big_free(&x);
            return fail(CALC_ABORTED);
        }
        Big r;
        big_divmod(&x, &y, NULL, &r);
        big_free(&x);
        x = y;
        y = r;
    }
    int err = x.err ? x.err : y.err;
    big_free(&y);
    if (err) {
        big_free(&x);
        return fail(err);
    }
    return x;
}

Big big_iroot(const Big *a, uint32_t k) {
    if (a->err) return fail(a->err);
    if (!a->n || k == 1) return big_copy(a);
    if (k >= big_bits(a)) return big_from_u64(1);
    Big one = big_from_u64(1);
    Big x = big_shl(&one, (big_bits(a) + k - 1) / k);   /* at or above the root */
    big_free(&one);
    for (;;) {
        if (calc_should_abort()) {
            big_free(&x);
            return fail(CALC_ABORTED);
        }
        Big p = big_pow(&x, k - 1);
        Big t = big_div(a, &p);
        Big u = big_mul_small(&x, k - 1);
        Big v = big_add(&u, &t);
        Big y = big_divmod_small(&v, k, NULL);
        big_free(&p);
        big_free(&t);
        big_free(&u);
        big_free(&v);
        int order = 0;
        int err = y.err ? y.err : x.err;
        if (!err) big_cmp(&y, &x, &order);
        if (err || order >= 0) {
            big_free(&y);
            if (err) {
                big_free(&x);
                return fail(err);
            }
            return x;
        }
        big_free(&x);
        x = y;
    }
}

Big big_isqrt(const Big *a) {
    return big_iroot(a, 2);
}

bool big_to_u64(const Big *a, uint64_t *value) {
    if (a->err || a->n > 2) return false;
    *value = 0;
    if (a->n > 0) *value = a->limbs[0];
    if (a->n > 1) *value |= (uint64_t)a->limbs[1] << 32;
    return true;
}

char *big_to_decimal(const Big *a, size_t *length) {
    if (a->err) return NULL;
    size_t cap = (size_t)a->n * 10 + 16;
    char *out = calc_alloc(cap);
    Big t = big_copy(a);
    if (!out || t.err) {
        calc_free(out);
        big_free(&t);
        return NULL;
    }
    size_t pos = cap - 1;           /* out[cap - 1] stays the terminating zero */
    while (t.n) {
        if (calc_should_abort()) {
            calc_free(out);
            big_free(&t);
            return NULL;
        }
        uint32_t chunk = div_small_in_place(&t, 1000000000u);
        for (int i = 0; i < 9; i++) {
            out[--pos] = (char)('0' + chunk % 10);
            chunk /= 10;
        }
    }
    big_free(&t);
    while (pos < cap - 2 && out[pos] == '0') pos++;
    if (pos == cap - 1) out[--pos] = '0';
    size_t len = cap - 1 - pos;
    memmove(out, out + pos, len + 1);
    if (length) *length = len;
    return out;
}

Big big_from_decimal(const char *digits, size_t length) {
    if (length > BIG_MAX_BITS * 3 / 10) return fail(CALC_OVERFLOW);
    Big r = alloc((uint32_t)(length / 9) + 3);
    if (r.err) return r;
    size_t i = 0;
    while (i < length) {
        if (calc_should_abort()) {
            big_free(&r);
            return fail(CALC_ABORTED);
        }
        size_t take = length - i < 9 ? length - i : 9;
        uint32_t chunk = 0, scale = 1;
        for (size_t k = 0; k < take; k++) {
            chunk = chunk * 10 + (uint32_t)(digits[i + k] - '0');
            scale *= 10;
        }
        mul_add_in_place(&r, scale, chunk);
        i += take;
    }
    return finish(r);
}

/* Signed integers */

void int_free(Int *a) {
    big_free(&a->m);
    a->neg = false;
}

Int int_from_big(Big magnitude, bool negative) {
    Int r = {magnitude, negative && magnitude.n != 0};
    return r;
}

Int int_from_i64(int64_t value) {
    uint64_t mag = value < 0 ? 0 - (uint64_t)value : (uint64_t)value;
    return int_from_big(big_from_u64(mag), value < 0);
}

Int int_copy(const Int *a) {
    return int_from_big(big_copy(&a->m), a->neg);
}

Int int_neg(const Int *a) {
    return int_from_big(big_copy(&a->m), !a->neg);
}

static Int add_signed(const Int *a, const Int *b, bool b_neg) {
    if (a->m.err) return int_from_big(fail(a->m.err), false);
    if (b->m.err) return int_from_big(fail(b->m.err), false);
    if (a->neg == b_neg) return int_from_big(big_add(&a->m, &b->m), a->neg);
    int c = 0;
    big_cmp(&a->m, &b->m, &c);
    if (c == 0) return (Int){0};
    if (c > 0) return int_from_big(big_sub(&a->m, &b->m), a->neg);
    return int_from_big(big_sub(&b->m, &a->m), b_neg);
}

Int int_add(const Int *a, const Int *b) {
    return add_signed(a, b, b->neg);
}

Int int_sub(const Int *a, const Int *b) {
    return add_signed(a, b, !b->neg);
}

Int int_mul(const Int *a, const Int *b) {
    return int_from_big(big_mul(&a->m, &b->m), a->neg != b->neg);
}

Int int_div(const Int *a, const Int *b) {
    return int_from_big(big_div(&a->m, &b->m), a->neg != b->neg);
}
