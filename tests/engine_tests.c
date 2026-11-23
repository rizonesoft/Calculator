/* Engine tests: a Windows console program. It prints each failed check with its line
 * and exits non-zero when any failed.
 *
 * The reference values for the scientific functions come from mpmath 1.4.1 at 1400
 * digits (the 1e300 arguments need that many to be exact), rounded to 32 significant
 * digits and written the way the engine prints them. The generator is the short
 * Python script reproduced in the comment above reference_table. */
#include <impossible/base.h>
#include "engine.h"
#include "text.h"

static int checks, failures;

static void say(const char *text) {
    im_print(text);
}

static void say_number(uint64_t v) {
    char t[24];
    txt_from_u64(t, sizeof t, v);
    say(t);
}

static void fail_at(int line, const char *what, const char *got, const char *want) {
    failures++;
    if (failures > 30) return;           /* the count says the rest */
    say("FAIL line ");
    say_number((uint64_t)line);
    say(": ");
    say(what);
    if (got) {
        say("\n  got:  ");
        say(got);
        say("\n  want: ");
        say(want);
    }
    say("\n");
}

#define CHECK(cond) do { checks++; if (!(cond)) fail_at(__LINE__, #cond, NULL, NULL); } while (0)
#define CHECK_TEXT(got, want) \
    do { \
        checks++; \
        const char *got_ = (got), *want_ = (want); \
        if (!txt_eq(got_, want_)) fail_at(__LINE__, #got, got_, want_); \
    } while (0)

/* Evaluates an expression and returns the text the display would show, or "!" and the error text. */
static const char *eval_with(const char *text, Angle angle, const Num *ans) {
    static char out[160];
    Num r = expr_eval(text, txt_len(text), angle, ans);
    if (num_err(&r)) {
        txt_set(out, sizeof out, "!");
        txt_cat(out, sizeof out, calc_error_text(num_err(&r)));
    } else {
        int err = num_to_text(&r, out, sizeof out);
        if (err) {
            txt_set(out, sizeof out, "!");
            txt_cat(out, sizeof out, calc_error_text(err));
        }
    }
    num_free(&r);
    return out;
}

static const char *eval(const char *text) {
    return eval_with(text, ANGLE_RAD, NULL);
}

static const char *text_of(const Num *x) {
    static char out[160];
    int err = num_to_text(x, out, sizeof out);
    if (err) {
        txt_set(out, sizeof out, "!");
        txt_cat(out, sizeof out, calc_error_text(err));
    }
    return out;
}

static Num parse(const char *s) {
    return num_parse(s, txt_len(s));
}

/* -1, 0 or 1, or 99 when either value failed, so a failure can never pass for an ordering. */
static int order_big(const Big *a, const Big *b) {
    int order = 0;
    return big_cmp(a, b, &order) ? 99 : order;
}

static int order_num(const Num *a, const Num *b) {
    int order = 0;
    return num_cmp(a, b, &order) ? 99 : order;
}

static uint32_t lcg_state = 12345;

static uint32_t next_random(void) {
    lcg_state = lcg_state * 1664525u + 1013904223u;
    return lcg_state;
}

/* A number of this many limbs with awkward bit patterns mixed in. */
static Big random_big(uint32_t limbs) {
    Big r = big_from_u64(1);
    for (uint32_t i = 0; i < limbs; i++) {
        uint32_t pick = next_random() % 6, limb = next_random();
        if (pick == 0) limb = 0xFFFFFFFFu;
        if (pick == 1) limb = 0;
        if (pick == 2) limb = 0x80000000u;
        Big shifted = big_shl(&r, 32), part = big_from_u64(limb);
        big_free(&r);
        r = big_add(&shifted, &part);
        big_free(&shifted);
        big_free(&part);
    }
    return r;
}

static void test_big(void) {
    uint32_t sizes[] = {1, 2, 3, 5, 9, 17, 40};
    for (int round = 0; round < 60; round++) {
        Big a = random_big(sizes[next_random() % 7]), b = random_big(sizes[next_random() % 7]), q, r;
        big_divmod(&a, &b, &q, &r);
        Big qb = big_mul(&q, &b), back = big_add(&qb, &r);
        CHECK(!q.err && !r.err);
        CHECK(order_big(&back, &a) == 0);       /* q * b + r == a */
        CHECK(order_big(&r, &b) < 0);           /* r < b */
        Big g = big_gcd(&a, &b), ra, rb, ca, cb;
        big_divmod(&a, &g, &ca, &ra);
        big_divmod(&b, &g, &cb, &rb);
        Big co = big_gcd(&ca, &cb);
        CHECK(g.err == CALC_OK && !big_is_zero(&g));         /* a gcd of zero would "divide" nothing */
        CHECK(ra.err == CALC_OK && rb.err == CALC_OK && ra.n == 0 && rb.n == 0);   /* really divides both */
        CHECK(big_is_one(&co));                              /* and is the greatest: the cofactors share nothing */
        CHECK(order_big(&g, &a) <= 0 && order_big(&g, &b) <= 0);
        big_free(&ca);
        big_free(&cb);
        big_free(&co);
        Big s = big_isqrt(&a), s2 = big_mul(&s, &s), up = big_from_u64(1), s_up = big_add(&s, &up);
        Big up2 = big_mul(&s_up, &s_up);
        CHECK(order_big(&s2, &a) <= 0 && order_big(&up2, &a) > 0);   /* s^2 <= a < (s+1)^2 */
        Big c = big_iroot(&a, 3), c3 = big_pow(&c, 3), c_up = big_add(&c, &up), c_up3 = big_pow(&c_up, 3);
        CHECK(order_big(&c3, &a) <= 0 && order_big(&c_up3, &a) > 0);
        size_t length = 0;
        char *digits = big_to_decimal(&a, &length);
        CHECK(digits != NULL);
        Big again = big_from_decimal(digits, length);
        CHECK(order_big(&again, &a) == 0);
        calc_free(digits);
        Big *all[] = {&a, &b, &q, &r, &qb, &back, &g, &ra, &rb, &s, &s2, &up, &s_up, &up2, &c, &c3, &c_up, &c_up3, &again};
        for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) big_free(all[i]);
    }
    Big ten = big_pow10(30);
    size_t length;
    char *digits = big_to_decimal(&ten, &length);
    CHECK_TEXT(digits, "1000000000000000000000000000000");
    calc_free(digits);
    big_free(&ten);
    /* known gcds, so a constant answer cannot pass */
    static const uint64_t pairs[][3] = {{12, 18, 6}, {7, 3, 1}, {0, 5, 5}, {5, 0, 5}, {270, 192, 6}, {1000000007, 998244353, 1}, {1ull << 40, 1ull << 33, 1ull << 33}};
    for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
        Big x = big_from_u64(pairs[i][0]), y = big_from_u64(pairs[i][1]), g = big_gcd(&x, &y);
        uint64_t got = 12345;
        CHECK(big_to_u64(&g, &got) && got == pairs[i][2]);
        big_free(&x);
        big_free(&y);
        big_free(&g);
    }
    Big zero = {0}, one = big_from_u64(1), q, r;
    big_divmod(&one, &zero, &q, &r);
    CHECK(q.err == CALC_DIV_ZERO && r.err == CALC_DIV_ZERO);
    big_free(&one);
    Big huge = big_pow10(4900), square = big_mul(&huge, &huge);
    CHECK(huge.err == CALC_OK);
    CHECK(square.err == CALC_OVERFLOW);
    Big too_big = big_pow10(5000);
    CHECK(too_big.err == CALC_OVERFLOW);
    Big shifted = big_shl(&huge, 200);
    CHECK(shifted.err == CALC_OVERFLOW);
    Big again_poisoned = big_add(&square, &huge);
    CHECK(again_poisoned.err == CALC_OVERFLOW);   /* an error carries through later operations */
    big_free(&huge);
    big_free(&square);
    big_free(&shifted);
    big_free(&again_poisoned);
    Int a = int_from_i64(-5), b = int_from_i64(3), sum = int_add(&a, &b), diff = int_sub(&a, &b), prod = int_mul(&a, &b), quot = int_div(&a, &b);
    CHECK(sum.neg && sum.m.limbs[0] == 2 && diff.neg && diff.m.limbs[0] == 8 && prod.neg && prod.m.limbs[0] == 15);
    CHECK(quot.neg && quot.m.limbs[0] == 1);
    Int none = int_from_i64(0), neg_zero = int_neg(&none);
    CHECK(!neg_zero.neg);
    Int *ints[] = {&a, &b, &sum, &diff, &prod, &quot, &none, &neg_zero};
    for (size_t i = 0; i < sizeof ints / sizeof ints[0]; i++) int_free(ints[i]);
}

static void test_numbers(void) {
    Num a = parse("0.1"), b = parse("0.2"), c = parse("0.3"), sum = num_add(&a, &b);
    CHECK_TEXT(text_of(&sum), "0.3");
    CHECK(order_num(&sum, &c) == 0);            /* exactly equal, not nearly */
    Num one = parse("1"), three = parse("3"), third = num_div(&one, &three), whole = num_mul(&third, &three);
    CHECK_TEXT(text_of(&third), "0.33333333333333333333333333333333");
    CHECK_TEXT(text_of(&whole), "1");
    CHECK(order_num(&whole, &one) == 0);
    Num two = parse("2"), two_thirds = num_div(&two, &three);
    CHECK_TEXT(text_of(&two_thirds), "0.66666666666666666666666666666667");
    Num zero_div = num_div(&one, &(Num){{{0}, false}, {0}});
    CHECK(num_err(&zero_div) == CALC_DIV_ZERO);
    Num *list[] = {&a, &b, &c, &sum, &one, &three, &third, &whole, &two, &two_thirds, &zero_div};
    for (size_t i = 0; i < sizeof list / sizeof list[0]; i++) num_free(list[i]);

    static const char *const forms[][2] = {
        {"0", "0"}, {"-0", "0"}, {"0.000", "0"}, {"007", "7"}, {"-12.50", "-12.5"}, {".5", "0.5"}, {"5.", "5"}, {"+3", "3"},
        {"1e3", "1000"}, {"1E3", "1000"}, {"2.5e-3", "0.0025"}, {"123456789012345678901234567890", "123456789012345678901234567890"},
        {"12345678901234567890123456789012", "12345678901234567890123456789012"},
        {"123456789012345678901234567890123", "1.2345678901234567890123456789012e+32"},   /* rounded to 32 digits */
        {"99999999999999999999999999999999.9", "1e+32"},
        {"0.0000001", "0.0000001"}, {"0.00000001", "1e-8"}, {"0.000000123456", "0.000000123456"}, {"-0.0000000123", "-1.23e-8"},
        {"1e31", "10000000000000000000000000000000"}, {"1e32", "1e+32"}, {"1.5e300", "1.5e+300"}, {"1e-1000", "1e-1000"},
        {"0.99999999999999999999999999999999999", "1"}, {"3.14159265358979323846264338327950288", "3.1415926535897932384626433832795"},
        {"0e99999", "0"},
    };
    for (size_t i = 0; i < sizeof forms / sizeof forms[0]; i++) {
        Num x = parse(forms[i][0]);
        CHECK_TEXT(num_err(&x) ? "error" : text_of(&x), forms[i][1]);
        num_free(&x);
    }
    static const char *const bad[] = {"", ".", "-", "e5", "1e", "1e+", "1..2", "1.2.3", "abc", "1 2", "--1", "1e5.5"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        Num x = parse(bad[i]);
        CHECK(num_err(&x) == CALC_SYNTAX);
        num_free(&x);
    }
    Num huge_exponent = parse("1e99999"), tiny_exponent = parse("1e-99999"), edge = parse("1e1233"), past_edge = parse("1e1234");
    CHECK(num_err(&huge_exponent) == CALC_OVERFLOW && num_err(&tiny_exponent) == CALC_OVERFLOW);
    CHECK(num_err(&edge) == CALC_OK && num_err(&past_edge) == CALC_OVERFLOW);
    num_free(&huge_exponent);
    num_free(&tiny_exponent);
    num_free(&edge);
    num_free(&past_edge);
    /* very long input: 6000 digits cannot fit, 1200 digits can */
    char *many = im_alloc(6001);
    memset(many, '7', 6000);
    Num too_long = num_parse(many, 6000), fits = num_parse(many, 1200);
    CHECK(num_err(&too_long) == CALC_OVERFLOW && num_err(&fits) == CALC_OK);
    num_free(&too_long);
    num_free(&fits);
    im_free(many);
    /* floor, trunc, round */
    Num m = parse("-2.5"), fl = num_floor(&m), tr = num_trunc(&m), p = parse("2.5"), pfl = num_floor(&p);
    CHECK_TEXT(text_of(&fl), "-3");
    CHECK_TEXT(text_of(&tr), "-2");
    CHECK_TEXT(text_of(&pfl), "2");
    Num r1 = parse("0.12345"), r2 = num_round_sig(&r1, 3), r3 = parse("-0.12355"), r4 = num_round_sig(&r3, 4);
    CHECK_TEXT(text_of(&r2), "0.123");
    CHECK_TEXT(text_of(&r4), "-0.1236");      /* half rounds away from zero */
    int64_t v = 0;
    Num i1 = parse("-9223372036854775808"), i2 = parse("9223372036854775808");
    CHECK(num_to_i64(&i1, &v) && v == INT64_MIN);
    CHECK(!num_to_i64(&i2, &v) && !num_to_i64(&p, &v));
    Num *more[] = {&m, &fl, &tr, &p, &pfl, &r1, &r2, &r3, &r4, &i1, &i2};
    for (size_t i = 0; i < sizeof more / sizeof more[0]; i++) num_free(more[i]);
    /* overflow of arithmetic itself */
    Num big = parse("1e1233"), product = num_mul(&big, &big), tiny = parse("1e-1233"), under = num_mul(&tiny, &tiny);
    CHECK(num_err(&product) == CALC_OVERFLOW && num_err(&under) == CALC_OVERFLOW);
    Num *last[] = {&big, &product, &tiny, &under};
    for (size_t i = 0; i < sizeof last / sizeof last[0]; i++) num_free(last[i]);
}

/* Keys for the Standard tests: digits, . + - * / =, n negate, % percent, i 1/x, x square, v root,
 * E CE, C clear, < backspace, m MS, p M+, u M-, R MR, Z MC. */
static StdKey std_key_of(char c) {
    if (c >= '0' && c <= '9') return (StdKey)(STD_KEY_0 + (c - '0'));
    switch (c) {
    case '.': return STD_KEY_POINT;
    case '+': return STD_KEY_ADD;
    case '-': return STD_KEY_SUBTRACT;
    case '*': return STD_KEY_MULTIPLY;
    case '/': return STD_KEY_DIVIDE;
    case '=': return STD_KEY_EQUALS;
    case 'n': return STD_KEY_NEGATE;
    case '%': return STD_KEY_PERCENT;
    case 'i': return STD_KEY_RECIPROCAL;
    case 'x': return STD_KEY_SQUARE;
    case 'v': return STD_KEY_SQRT;
    case 'E': return STD_KEY_CE;
    case 'C': return STD_KEY_C;
    case '<': return STD_KEY_BACKSPACE;
    case 'm': return STD_KEY_MS;
    case 'p': return STD_KEY_MPLUS;
    case 'u': return STD_KEY_MMINUS;
    case 'R': return STD_KEY_MR;
    default: return STD_KEY_MC;
    }
}

static void press(Standard *s, const char *keys) {
    for (; *keys; keys++) std_key(s, std_key_of(*keys));
}

/* The display after pressing keys on a fresh calculator; the expression too when given. */
static const char *typed(const char *keys) {
    static char out[160];
    Standard s;
    History h;
    history_init(&h);
    CHECK(std_init(&s, &h));
    press(&s, keys);
    txt_set(out, sizeof out, std_display(&s));
    std_free(&s);
    return out;
}

static const char *typed_expression(const char *keys) {
    static char out[240];
    Standard s;
    History h;
    history_init(&h);
    CHECK(std_init(&s, &h));
    press(&s, keys);
    txt_set(out, sizeof out, std_expression(&s));
    std_free(&s);
    return out;
}

static void test_standard(void) {
    static const char *const cases[][2] = {
        {"", "0"}, {"3+4=", "7"}, {"0.1+0.2=", "0.3"}, {"1/3*3=", "1"}, {"10/4=", "2.5"}, {"5-8=", "-3"},
        {"2+3*4=", "20"},                    /* immediate execution: 2+3 is 5 before the times */
        {"2*3+4=", "10"}, {"2+3*", "5"}, {"5+", "5"}, {"5+3", "3"}, {"5+3+", "8"},
        {"5+*3=", "15"},                     /* a second operator replaces the first */
        {"5+=", "10"}, {"5*=", "25"}, {"9*9==", "729"}, {"2*3==", "18"}, {"2+3==", "8"}, {"2+3=5=", "8"}, {"2+3=+4=", "9"},
        {"100/8/5=", "2.5"}, {"5=", "5"}, {"=", "0"}, {"7n", "-7"}, {"7nn", "7"}, {"0n", "0"}, {"7n+3=", "-4"}, {"7=n", "-7"},
        {"9v", "3"}, {"2v", "1.4142135623730950488016887242097"}, {"4i", "0.25"}, {"3i", "0.33333333333333333333333333333333"},
        {"5x", "25"}, {"5xx", "625"}, {"2vx", "2"}, {"1000000000000000000000x", "1e+42"},
        {"1/0=", "Cannot divide by zero"}, {"0/0=", "Cannot divide by zero"}, {"0i", "Cannot divide by zero"},
        {"9nv", "Invalid input"}, {"5/0=3", "3"}, {"5/0=C", "0"}, {"5/0=+7=", "7"}, {"5/0=.", "0."},
        {"1/0=+", "Cannot divide by zero"},  /* operators do nothing in the error state */
        {"1/0=<", "0"},
        {"200+10%", "20"}, {"200+10%=", "220"}, {"200-10%=", "180"}, {"50*10%", "0.1"}, {"50*10%=", "5"}, {"5%", "0"},
        {"123<<", "1"}, {"5<", "0"}, {"<", "0"}, {"12.5<", "12."}, {"12.5<<", "12"}, {"7n<", "0"}, {"123<<<<", "0"},
        {"007", "7"}, {".5", "0.5"}, {"1.2.3", "1.23"}, {"0.0", "0.0"}, {"0.1+0.2-0.3=", "0"}, {"-", "0"},
        {"12E", "0"}, {"5+12E3=", "8"}, {"12+3C", "0"}, {"12+3C4=", "4"},
        {"100m200+300=R", "100"}, {"100mZR", "0"}, {"100m40uR", "60"}, {"100m40pR", "140"}, {"2m3*R=", "6"}, {"5mpR", "10"},
        {"123456789012345678901234567890123456789", "12345678901234567890123456789012"},   /* entry stops at 32 digits */
        {"99999999999999999999999999999999*99999999999999999999999999999999=", "9.9999999999999999999999999999998e+63"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) CHECK_TEXT(typed(cases[i][0]), cases[i][1]);

    /* the preview line */
    CHECK_TEXT(typed_expression("5+"), "5 +");
    CHECK_TEXT(typed_expression("5+3="), "5 + 3 =");
    CHECK_TEXT(typed_expression("5+3x"), "5 + sqr(3)");
    CHECK_TEXT(typed_expression("5+3x="), "5 + sqr(3) =");
    CHECK_TEXT(typed_expression("9v"), "\xE2\x88\x9A(9)");
    CHECK_TEXT(typed_expression("4ii"), "1/(1/(4))");
    CHECK_TEXT(typed_expression("2*3="), "2 \xC3\x97 3 =");
    CHECK_TEXT(typed_expression("2*3=="), "6 \xC3\x97 3 =");
    CHECK_TEXT(typed_expression("2+3=4"), "");
    CHECK_TEXT(typed_expression("7C"), "");

    /* a value that is not a key does nothing */
    Standard s;
    History h;
    history_init(&h);
    CHECK(std_init(&s, &h));
    press(&s, "42");
    std_key(&s, (StdKey)-1);
    std_key(&s, (StdKey)1000);
    CHECK_TEXT(std_display(&s), "42");
    std_free(&s);
    CHECK(std_init(&s, &h));

    /* a bounded entry, long input and many keys */
    for (int i = 0; i < 20000; i++) std_key(&s, STD_KEY_9);
    CHECK(txt_len(std_display(&s)) == 32);
    for (int i = 0; i < 20000; i++) std_key(&s, i % 2 ? STD_KEY_POINT : STD_KEY_BACKSPACE);
    CHECK(std_error(&s) == CALC_OK);
    std_key(&s, STD_KEY_C);
    /* squaring again and again must reach an overflow error, not run for ever or crash */
    for (int i = 0; i < 12; i++) std_key(&s, STD_KEY_9);
    int presses = 0;
    while (!std_error(&s) && presses < 40) {
        std_key(&s, STD_KEY_SQUARE);
        presses++;
    }
    CHECK(std_error(&s) == CALC_OVERFLOW && presses < 20);
    CHECK_TEXT(std_display(&s), "Overflow");
    std_key(&s, STD_KEY_4);
    CHECK_TEXT(std_display(&s), "4");
    std_free(&s);

    /* memory indicator and value */
    CHECK(std_init(&s, &h));
    CHECK(!std_has_memory(&s));
    press(&s, "100m");
    CHECK(std_has_memory(&s));
    CHECK_TEXT(text_of(&s.memory), "100");
    press(&s, "200+300=R");
    CHECK_TEXT(std_display(&s), "100");
    press(&s, "p");
    CHECK_TEXT(text_of(&s.memory), "200");
    press(&s, "Z");
    CHECK(!std_has_memory(&s));
    std_free(&s);

    /* history */
    history_init(&h);
    CHECK(std_init(&s, &h));
    press(&s, "3+4=");
    CHECK(history_count(&h) == 1);
    CHECK_TEXT(history_get(&h, 0)->expression, "3 + 4");
    CHECK_TEXT(history_get(&h, 0)->result, "7");
    press(&s, "=");
    CHECK(history_count(&h) == 2);
    CHECK_TEXT(history_get(&h, 0)->expression, "7 + 4");
    CHECK_TEXT(history_get(&h, 0)->result, "11");
    press(&s, "2*3x=");
    CHECK_TEXT(history_get(&h, 0)->expression, "2 \xC3\x97 sqr(3)");
    CHECK_TEXT(history_get(&h, 0)->result, "18");
    press(&s, "1/0=");
    CHECK(history_count(&h) == 3);        /* an error is not recorded */
    std_free(&s);
}

static void test_history(void) {
    History h;
    history_init(&h);
    CHECK(history_count(&h) == 0 && history_get(&h, 0) == NULL);
    char name[24];
    for (uint64_t i = 1; i <= 60; i++) {
        txt_from_u64(name, sizeof name, i);
        history_add(&h, name, name);
    }
    CHECK(history_count(&h) == HISTORY_CAPACITY);        /* the ring is bounded */
    CHECK_TEXT(history_get(&h, 0)->expression, "60");
    CHECK_TEXT(history_get(&h, HISTORY_CAPACITY - 1)->expression, "11");   /* the oldest 10 are gone */
    CHECK(history_get(&h, HISTORY_CAPACITY) == NULL);
    char long_text[500];
    memset(long_text, 'x', sizeof long_text - 1);
    long_text[sizeof long_text - 1] = 0;
    history_add(&h, long_text, long_text);
    CHECK(txt_len(history_get(&h, 0)->expression) == HISTORY_EXPR_MAX - 1);
    CHECK(txt_len(history_get(&h, 0)->result) == HISTORY_RESULT_MAX - 1);
    history_clear(&h);
    CHECK(history_count(&h) == 0 && history_get(&h, 0) == NULL);
    history_add(&h, "a", "b");
    CHECK(history_count(&h) == 1);
}

typedef struct {
    const char *expression;
    char angle;        /* R radians, D degrees, G gradians */
    const char *expected;
} Reference;

/* Reference values, produced by this script (run with mpmath installed):
 *   mp.dps = 1400; for each (expression, angle, mpmath value) round to 32 significant digits
 *   half up and print plain, or as d.ddde+N when the exponent is below -7 or above 31.
 * Degrees and gradians are converted with pi/180 and pi/200 at that precision. */
static const Reference reference_table[] = {
    {"sin(1)", 'R', "0.8414709848078965066525023216303"},
    {"cos(1)", 'R', "0.54030230586813971740093660744298"},
    {"tan(1)", 'R', "1.5574077246549022305069748074584"},
    {"sin(0.5)", 'R', "0.47942553860420300027328793521557"},
    {"cos(2)", 'R', "-0.41614683654714238699756822950076"},
    {"sin(-3)", 'R', "-0.14112000805986722210074480280811"},
    {"sin(100)", 'R', "-0.50636564110975879365655761045979"},
    {"cos(1000000)", 'R', "0.93675212753314478693853253507492"},
    {"sin(1e10)", 'R', "-0.48750602508751069152779429434811"},
    {"sin(1e300)", 'R', "-0.9857504251603769966090475314299"},
    {"tan(1.5707963267948966)", 'R', "51998506188720270.660194741661227"},
    {"sin(1e-30)", 'R', "1e-30"},
    {"sin(30)", 'D', "0.5"},
    {"cos(60)", 'D', "0.5"},
    {"tan(45)", 'D', "1"},
    {"sin(1)", 'D', "0.017452406437283512819418978516316"},
    {"cos(89.5)", 'D', "0.0087265354983739349648882139735844"},
    {"tan(89.99)", 'D', "5729.5778931305902363893418143585"},
    {"sin(390)", 'D', "0.5"},
    {"cos(-120)", 'D', "-0.5"},
    {"sin(1234567.5)", 'D', "0.7933533402912351645797769615013"},
    {"sin(50)", 'G', "0.70710678118654752440084436210485"},
    {"tan(25)", 'G', "0.4142135623730950488016887242097"},
    {"cos(123.4)", 'G', "-0.35934539600589068285136473661906"},
    {"asin(0.3)", 'R', "0.30469265401539750797200296122753"},
    {"acos(0.3)", 'R', "1.2661036727794991112593187304122"},
    {"atan(2)", 'R', "1.1071487177940905030170654601785"},
    {"asin(-0.9999)", 'R', "-1.5566540733173837416350814658221"},
    {"acos(-0.5)", 'R', "2.0943951023931954923084289221863"},
    {"atan(-1000)", 'R', "-1.5697963271282297525647978820048"},
    {"atan(1e-20)", 'R', "1e-20"},
    {"atan(1e40)", 'R', "1.5707963267948966192313216916398"},
    {"asin(0.5)", 'D', "30"},
    {"acos(0.5)", 'D', "60"},
    {"atan(1)", 'D', "45"},
    {"atan(0.7)", 'G', "38.880022442842957896580990033842"},
    {"asin(1)", 'D', "90"},
    {"acos(-1)", 'D', "180"},
    {"ln(2)", 'R', "0.69314718055994530941723212145818"},
    {"ln(10)", 'R', "2.3025850929940456840179914546844"},
    {"ln(0.5)", 'R', "-0.69314718055994530941723212145818"},
    {"ln(1e100)", 'R', "230.25850929940456840179914546844"},
    {"ln(1.0000000001)", 'R', "9.9999999995000000000333333333308e-11"},
    {"ln(123456789)", 'R', "18.631401766168018033193933347963"},
    {"ln(1e-300)", 'R', "-690.77552789821370520539743640531"},
    {"log(2)", 'R', "0.30102999566398119521373889472449"},
    {"log(1000)", 'R', "3"},
    {"log(0.001)", 'R', "-3"},
    {"log(12345.678)", 'R', "4.0915149455092012746551105421561"},
    {"exp(1)", 'R', "2.7182818284590452353602874713527"},
    {"exp(-1)", 'R', "0.36787944117144232159552377016146"},
    {"exp(10)", 'R', "22026.465794806716516957900645284"},
    {"exp(100)", 'R', "2.68811714181613544841262555158e+43"},
    {"exp(0.5)", 'R', "1.6487212707001281468486507878142"},
    {"exp(-100)", 'R', "3.7200759760208359629596958038631e-44"},
    {"exp(2800)", 'R', "1.0581550991483813355791999656866e+1216"},
    {"exp(1e-20)", 'R', "1.00000000000000000001"},
    {"2^0.5", 'R', "1.4142135623730950488016887242097"},
    {"2^(1/3)", 'R', "1.2599210498948731647672106072782"},
    {"10^0.3", 'R', "1.9952623149688796013524553967395"},
    {"7^7.5", 'R', "2178889.9719680661286734721425993"},
    {"0.5^2.5", 'R', "0.17677669529663688110021109052621"},
    {"2^-0.5", 'R', "0.70710678118654752440084436210485"},
    {"1.0001^10000.5", 'R', "2.7182818307240535902527477152808"},
    {"sqrt(2)", 'R', "1.4142135623730950488016887242097"},
    {"sqrt(3)", 'R', "1.7320508075688772935274463415059"},
    {"sqrt(0.5)", 'R', "0.70710678118654752440084436210485"},
    {"sqrt(1e-20)", 'R', "1e-10"},
    {"sqrt(12345678901234567890)", 'R', "3513641828.8201442530936541725558"},
    {"cbrt(2)", 'R', "1.2599210498948731647672106072782"},
    {"cbrt(-27)", 'R', "-3"},
    {"root(32,5)", 'R', "2"},
    {"root(10,7)", 'R', "1.389495494373137637129985217353"},
    {"root(-8,3)", 'R', "-2"},
    {"pi", 'R', "3.1415926535897932384626433832795"},
    {"e", 'R', "2.7182818284590452353602874713527"},
    {"2pi", 'R', "6.283185307179586476925286766559"},
    {"sqrt(pi)", 'R', "1.7724538509055160272981674833411"},
    {"5!!", 'R', "6.6895029134491270575881180540904e+198"},
    {"2^4095", 'R', "5.2219444070657625334587635535831e+1232"},
    {"2e", 'R', "5.4365636569180904707205749427053"},
    {"tan(100)", 'D', "-5.671281819617709530994418439864"},
    {"sin(30)", 'R', "-0.98803162409286178998774890729446"},
    {"(1/3)^1000", 'R', "7.5638913231040998047574498974057e-478"},
    {"(2/3)^3", 'R', "0.2962962962962962962962962962963"},
    {"20!", 'R', "2432902008176640000"},
    {"25!", 'R', "15511210043330985984000000"},
    {"30!", 'R', "2.6525285981219105863630848e+32"},
    {"170!", 'R', "7.2574156153079989673967282111293e+306"},
    {"450!", 'R', "1.7333687331126326593447131461046e+1000"},
};

/* Near the points where a function is singular or flat, the working precision has to follow the
 * distance from that point. Generated like the table above, at 3000 digits: acos and asin near 1,
 * ln and log near 1, tan, sin and cos near an axis in degrees, gradians and radians, and mod on
 * numbers past 1000 bits. */
static const Reference singular_table[] = {
    {"acos(1-1e-100)", 'R', "1.4142135623730950488016887242097e-50"},
    {"asin(1-1e-100)", 'R', "1.5707963267948966192313216916398"},
    {"acos(-1+1e-80)", 'R', "3.1415926535897932384626433832795"},
    {"asin(-1+1e-60)", 'R', "-1.5707963267948966192313216916383"},
    {"acos(1-1e-30)", 'R', "1.4142135623730950488016887242098e-15"},
    {"asin(1-1e-7)", 'R', "1.5703491131956698812456876557601"},
    {"acos(1-1e-100)", 'D', "8.1028468454139546259967927190607e-49"},
    {"asin(1-1e-100)", 'G', "100"},
    {"acos(0.5+1e-100)", 'R', "1.0471975511965977461542144610932"},
    {"ln(1+1e-100)", 'R', "1e-100"},
    {"ln(1-1e-80)", 'R', "-1e-80"},
    {"ln(1+1e-5)", 'R', "0.0000099999500003333308333533331666681"},
    {"log(1+1e-60)", 'R', "4.3429448190325182765112891891661e-61"},
    {"log(1-1e-70)", 'R', "-4.3429448190325182765112891891661e-71"},
    {"atan(1e-100)", 'R', "1e-100"},
    {"tan(1e-100)", 'R', "1e-100"},
    {"asin(1e-100)", 'R', "1e-100"},
    {"tan(90+1e-70)", 'D', "-5.7295779513082320876798154814105e+71"},
    {"tan(90-1e-70)", 'D', "5.7295779513082320876798154814105e+71"},
    {"sin(-1e-100)", 'D', "-1.7453292519943295769236907684886e-102"},
    {"cos(90+1e-80)", 'D', "-1.7453292519943295769236907684886e-82"},
    {"cos(90-1e-80)", 'D', "1.7453292519943295769236907684886e-82"},
    {"sin(180-1e-90)", 'D', "1.7453292519943295769236907684886e-92"},
    {"sin(180+1e-90)", 'D', "-1.7453292519943295769236907684886e-92"},
    {"tan(270+1e-60)", 'D', "-5.7295779513082320876798154814105e+61"},
    {"tan(100+1e-60)", 'G', "-6.3661977236758134307553505349006e+61"},
    {"sin(200+1e-70)", 'G', "-1.5707963267948966192313216916398e-72"},
    {"cos(100-1e-70)", 'G', "1.5707963267948966192313216916398e-72"},
    {"sin(-1e-100)", 'G', "-1.5707963267948966192313216916398e-102"},
    {"sin(3.14159265358979323846264338327950288419716939937510582097494)", 'R', "4.5923078164062862089986280348253e-60"},
    {"cos(1.5707963267948966192313216916397514420985846996875529104874)", 'R', "7.2296153908203143104499314017413e-59"},
    {"tan(1.57079632679489661923132169163975144209858469968755291048)", 'R', "1.3382767216432853387549591586858e+56"},
    {"(2^1025-1) mod 2^1025", 'R', "3.595386269724631815458610381578e+308"},
    {"-(2^1025-1) mod 2^1025", 'R', "-3.595386269724631815458610381578e+308"},
    {"(2^1025-1) mod (2^1024+1)", 'R', "1.797693134862315907729305190789e+308"},
};

static Angle angle_of(char c) {
    return c == 'D' ? ANGLE_DEG : c == 'G' ? ANGLE_GRAD : ANGLE_RAD;
}

static void check_references(const Reference *table, size_t count) {
    for (size_t i = 0; i < count; i++) {
        const Reference *r = &table[i];
        const char *got = eval_with(r->expression, angle_of(r->angle), NULL);
        checks++;
        if (!txt_eq(got, r->expected)) {
            char what[80];
            txt_set(what, sizeof what, r->expression);
            txt_cat(what, sizeof what, " in mode ");
            txt_cat_char(what, sizeof what, r->angle);
            fail_at(__LINE__, what, got, r->expected);
        }
    }
}

static void test_reference_values(void) {
    check_references(reference_table, sizeof reference_table / sizeof reference_table[0]);
    check_references(singular_table, sizeof singular_table / sizeof singular_table[0]);
}

static void test_expressions(void) {
    static const char *const cases[][2] = {
        {"2+3*4", "14"}, {"(2+3)*4", "20"}, {"2^3^2", "512"}, {"-2^2", "-4"}, {"2^-2", "0.25"}, {"2*-3", "-6"}, {"--3", "3"}, {"+4", "4"},
        {"10-4-3", "3"}, {"100/10/5", "2"}, {"2^2^3", "256"}, {"10 mod 3", "1"}, {"-10 mod 3", "-1"}, {"10 MOD -3", "1"},
        {"5.5 mod 2", "1.5"}, {"10%4", "2"}, {"1e3", "1000"}, {"2e-3", "0.002"}, {"2.5E2", "250"}, {".5+.5", "1"},
        {"3!", "6"}, {"0!", "1"}, {"1!", "1"}, {"2^3!", "64"}, {"(1+2)!", "6"}, 
        {"3(4+1)", "15"}, {"2(3)(4)", "24"}, {"(2)3", "6"}, 
        {" 1 + 2 ", "3"}, {"1 \t+\t 2", "3"}, {"\xCF\x80", "3.1415926535897932384626433832795"},
        {"\xE2\x88\x9A" "9", "3"}, {"\xE2\x88\x9A(16)+1", "5"}, {"6\xC3\xB7" "2", "3"}, {"3\xC3\x97" "4", "12"}, {"7\xE2\x88\x92" "2", "5"},
        {"0.1+0.2", "0.3"}, {"0.1+0.2-0.3", "0"}, {"1/3*3", "1"}, {"SIN(0)", "0"}, {"Sqrt(16)", "4"}, {"sqrt(16)", "4"}, {"abs(-5.5)", "5.5"},
        {"log10(1000)", "3"}, {"root(27,3)", "3"}, {"root(2,1)", "2"}, {"root(-8,3)", "-2"},
        {"10^1233", "1e+1233"}, {"2^4096", "1.0443888814131525066917527107166e+1233"},   /* too big exactly, so held to 64 digits */
         {"10^-1232", "1e-1232"},
        {"ln(exp(5))", "5"}, {"exp(ln(10))", "10"}, {"log(10^5)", "5"}, {"sqrt(2)^2", "2"}, {"sin(30)^2+cos(30)^2", "1"},
        {"0^0", "1"}, {"0^5", "0"}, {"(-2)^3", "-8"}, {"(-2)^2", "4"}, {"(-2)^-3", "-0.125"}, {"2^0", "1"}, {"1^1000000000000", "1"},
        {"(-1)^1000000000001", "-1"}, {"(-1)^1000000000000", "1"}, {"4^0.5", "2"}, {"8^(1/3)", "2"}, {"0.25^0.5", "0.5"}, {"27^(2/3)", "9"},
        {"2^10", "1024"}, {"0.5^3", "0.125"},
        {"ans", "0"}, {"ans+1", "1"},
        {"sin(0)", "0"}, {"cos(0)", "1"}, {"tan(0)", "0"}, {"asin(0)", "0"}, {"atan(0)", "0"}, {"acos(1)", "0"}, {"ln(1)", "0"}, {"exp(0)", "1"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) CHECK_TEXT(eval(cases[i][0]), cases[i][1]);

    static const char *const errors[][2] = {
        {"1/0", "!Cannot divide by zero"}, {"0/0", "!Cannot divide by zero"}, {"5 mod 0", "!Cannot divide by zero"}, {"0^-1", "!Cannot divide by zero"},
        {"sqrt(-1)", "!Invalid input"}, {"(-8)^(1/3)", "!Invalid input"}, {"(-2)^0.5", "!Invalid input"}, {"root(-4,2)", "!Invalid input"},
        {"root(4,0)", "!Invalid input"}, {"ln(0)", "!Invalid input"}, {"ln(-1)", "!Invalid input"}, {"log(0)", "!Invalid input"},
        {"asin(2)", "!Invalid input"}, {"acos(-1.5)", "!Invalid input"}, {"(-1)!", "!Invalid input"}, {"0.5!", "!Invalid input"}, {"(-3)!", "!Invalid input"},
        {"2^4097", "!Overflow"}, {"10^1234", "!Overflow"}, {"10^-1234", "!Overflow"}, {"537!", "!Overflow"}, {"1001!", "!Overflow"}, {"1e30!", "!Overflow"},
        {"exp(2900)", "!Overflow"}, {"exp(-2900)", "!Overflow"}, {"exp(99999)", "!Overflow"}, {"10^1232*100", "!Overflow"}, {"1/10^1232/100", "!Overflow"},
        {"9^9^9^9", "!Overflow"}, {"9^9^9", "!Overflow"}, {"2^1e10", "!Overflow"}, {"10^(10^10)", "!Overflow"}, {"(2^4095)^2", "!Overflow"},
        {"1.5^100000", "!Overflow"}, {"0.5^5000", "!Overflow"}, {"5^100000.5", "!Overflow"}, {"1e1234", "!Overflow"},
        {"", "!Syntax error"}, {"   ", "!Syntax error"}, {"(", "!Syntax error"}, {")", "!Syntax error"}, {"1+", "!Syntax error"}, {"*2", "!Syntax error"},
        {"(1+2", "!Syntax error"}, {"1+2)", "!Syntax error"}, {"1 2", "!Syntax error"}, {"1.5.2", "!Syntax error"}, {"2 .5", "!Syntax error"},
        {"foo(1)", "!Syntax error"}, {"sin", "!Syntax error"}, {"sin()", "!Syntax error"}, {"sin(1,2)", "!Syntax error"}, {"root(4)", "!Syntax error"},
        {"1+*2", "!Syntax error"}, {"2^", "!Syntax error"}, {"^2", "!Syntax error"}, {"$", "!Syntax error"}, {"1 + # 2", "!Syntax error"},
        {"sin(1", "!Syntax error"}, {"3 mod", "!Syntax error"}, {"pie", "!Syntax error"}, 
        {"1/(1-1)", "!Cannot divide by zero"},
    };
    for (size_t i = 0; i < sizeof errors / sizeof errors[0]; i++) CHECK_TEXT(eval(errors[i][0]), errors[i][1]);

    /* ans */
    Num forty_two = parse("42");
    CHECK_TEXT(eval_with("ans+1", ANGLE_RAD, &forty_two), "43");
    CHECK_TEXT(eval_with("2ans", ANGLE_RAD, &forty_two), "84");
    num_free(&forty_two);

    /* the angle mode */
    CHECK_TEXT(eval_with("sin(30)", ANGLE_DEG, NULL), "0.5");
    CHECK_TEXT(eval_with("sin(100)", ANGLE_GRAD, NULL), "1");
    CHECK_TEXT(eval_with("cos(90)", ANGLE_DEG, NULL), "0");           /* exact at quarter turns */
    CHECK_TEXT(eval_with("cos(100)", ANGLE_GRAD, NULL), "0");
    CHECK_TEXT(eval_with("sin(180)", ANGLE_DEG, NULL), "0");
    CHECK_TEXT(eval_with("sin(360)", ANGLE_DEG, NULL), "0");
    CHECK_TEXT(eval_with("sin(-90)", ANGLE_DEG, NULL), "-1");
    CHECK_TEXT(eval_with("cos(180)", ANGLE_DEG, NULL), "-1");
    CHECK_TEXT(eval_with("sin(270)", ANGLE_DEG, NULL), "-1");
    CHECK_TEXT(eval_with("sin(36e30)", ANGLE_DEG, NULL), "0");         /* a whole number of turns */
    CHECK_TEXT(eval_with("tan(45)", ANGLE_DEG, NULL), "1");
    CHECK_TEXT(eval_with("tan(135)", ANGLE_DEG, NULL), "-1");
    CHECK_TEXT(eval_with("tan(180)", ANGLE_DEG, NULL), "0");
    CHECK_TEXT(eval_with("tan(90)", ANGLE_DEG, NULL), "!Cannot divide by zero");
    CHECK_TEXT(eval_with("tan(-90)", ANGLE_DEG, NULL), "!Cannot divide by zero");
    CHECK_TEXT(eval_with("tan(270)", ANGLE_DEG, NULL), "!Cannot divide by zero");
    CHECK_TEXT(eval_with("tan(450)", ANGLE_DEG, NULL), "!Cannot divide by zero");
    CHECK_TEXT(eval_with("tan(100)", ANGLE_GRAD, NULL), "!Cannot divide by zero");
    CHECK_TEXT(eval_with("asin(1)", ANGLE_DEG, NULL), "90");
    CHECK_TEXT(eval_with("asin(-1)", ANGLE_DEG, NULL), "-90");
    CHECK_TEXT(eval_with("acos(0)", ANGLE_DEG, NULL), "90");
    CHECK_TEXT(eval_with("atan(1)", ANGLE_GRAD, NULL), "50");
    CHECK_TEXT(eval_with("asin(1)", ANGLE_RAD, NULL), "1.5707963267948966192313216916398");
    CHECK_TEXT(eval_with("acos(-1)", ANGLE_RAD, NULL), "3.1415926535897932384626433832795");
    CHECK_TEXT(eval_with("sin(pi)", ANGLE_RAD, NULL), "0");           /* pi is held to 64 digits, so these are taken as exact */
    CHECK_TEXT(eval_with("cos(pi/2)", ANGLE_RAD, NULL), "0");
    CHECK_TEXT(eval_with("cos(pi)", ANGLE_RAD, NULL), "-1");
    CHECK_TEXT(eval_with("sin(3pi/2)", ANGLE_RAD, NULL), "-1");
    CHECK_TEXT(eval_with("sin(-pi/2)", ANGLE_RAD, NULL), "-1");
    CHECK_TEXT(eval_with("sin(1000pi)", ANGLE_RAD, NULL), "0");
    CHECK_TEXT(eval_with("tan(pi)", ANGLE_RAD, NULL), "0");
    CHECK_TEXT(eval_with("tan(pi/2)", ANGLE_RAD, NULL), "!Cannot divide by zero");
    CHECK_TEXT(eval_with("sin(3.14159265358979)", ANGLE_RAD, NULL), "3.2384626433832795028841971693937e-15");   /* a 15 digit pi is not pi */
    CHECK_TEXT(eval_with("sin(pi/6)", ANGLE_RAD, NULL), "0.5");
    CHECK_TEXT(eval_with("cos(pi/3)", ANGLE_RAD, NULL), "0.5");

    /* depth and length limits */
    char *deep = im_alloc(4000);
    size_t n = 0;
    for (int i = 0; i < 40; i++) deep[n++] = '(';
    deep[n++] = '1';
    for (int i = 0; i < 40; i++) deep[n++] = ')';
    deep[n] = 0;
    CHECK_TEXT(eval(deep), "1");                       /* 40 levels is fine */
    n = 0;
    for (int i = 0; i < 1000; i++) deep[n++] = '(';
    deep[n++] = '1';
    for (int i = 0; i < 1000; i++) deep[n++] = ')';
    deep[n] = 0;
    CHECK(txt_len(deep) > SCI_MAX_EXPRESSION);
    CHECK_TEXT(eval(deep), "!Overflow");               /* too long */
    n = 0;
    for (int i = 0; i < 400; i++) deep[n++] = '(';
    deep[n++] = '1';
    for (int i = 0; i < 400; i++) deep[n++] = ')';
    deep[n] = 0;
    CHECK_TEXT(eval(deep), "!Syntax error");           /* within the length limit but nested too deeply */
    n = 0;
    for (int i = 0; i < 1000; i++) deep[n++] = '-';
    deep[n++] = '1';
    deep[n] = 0;
    CHECK_TEXT(eval(deep), "!Syntax error");           /* a thousand signs */
    n = 0;
    for (int i = 0; i < 500; i++) {
        deep[n++] = '1';
        deep[n++] = '+';
    }
    deep[n++] = '1';
    deep[n] = 0;
    CHECK_TEXT(eval(deep), "501");                     /* 1001 characters, within the limit */
    memset(deep, '1', 1000);
    deep[1000] = 0;
    CHECK_TEXT(eval(deep), "1.1111111111111111111111111111111e+999");   /* a 1000 digit number fits */
    memset(deep, '1', 1025);
    deep[1025] = 0;
    CHECK_TEXT(eval(deep), "!Overflow");               /* past the length limit */
    memset(deep, '1', 3000);
    deep[3000] = 0;
    CHECK_TEXT(eval(deep), "!Overflow");
    n = 0;
    for (int i = 0; i < 40; i++) {
        deep[n++] = '2';
        deep[n++] = '^';
    }
    deep[n++] = '2';
    deep[n] = 0;
    CHECK_TEXT(eval(deep), "!Overflow");               /* a tower of powers stops at the bound */
    n = 0;
    for (int i = 0; i < 300; i++) {
        deep[n++] = '2';
        deep[n++] = '^';
    }
    deep[n++] = '2';
    deep[n] = 0;
    CHECK_TEXT(eval(deep), "!Syntax error");           /* and a tower too tall to parse is refused */
    im_free(deep);
}

static void test_scientific_state(void) {
    Scientific s;
    History h;
    history_init(&h);
    CHECK(sci_init(&s, &h));
    CHECK_TEXT(s.display, "0");
    sci_insert(&s, "2+3");
    sci_equals(&s);
    CHECK_TEXT(s.display, "5");
    CHECK(history_count(&h) == 1);
    CHECK_TEXT(history_get(&h, 0)->expression, "2+3");
    CHECK_TEXT(history_get(&h, 0)->result, "5");
    sci_insert(&s, "*4");                      /* an operator after a result continues from it */
    CHECK_TEXT(s.text, "ans*4");
    sci_equals(&s);
    CHECK_TEXT(s.display, "20");
    sci_insert(&s, "7");                       /* a digit starts afresh */
    CHECK_TEXT(s.text, "7");
    sci_insert(&s, "\xC3\x97");
    sci_insert(&s, "2");
    CHECK_TEXT(s.text, "7\xC3\x97" "2");
    sci_backspace(&s);
    sci_backspace(&s);
    CHECK_TEXT(s.text, "7");                   /* the multiplication sign goes as one */
    sci_clear(&s);
    sci_insert(&s, "sin(30)");
    sci_equals(&s);
    CHECK_TEXT(s.display, "0.5");              /* degrees by default */
    sci_set_angle(&s, ANGLE_RAD);
    sci_equals(&s);
    CHECK_TEXT(s.display, "-0.98803162409286178998774890729446");
    sci_clear(&s);
    sci_insert(&s, "1/0");
    sci_equals(&s);
    CHECK(s.error == CALC_DIV_ZERO);
    CHECK_TEXT(s.display, "Cannot divide by zero");
    CHECK_TEXT(s.text, "1/0");                 /* the text stays for editing */
    sci_backspace(&s);
    CHECK(s.error == CALC_OK);
    sci_insert(&s, "(");
    sci_equals(&s);
    CHECK(s.error == CALC_SYNTAX);
    for (int i = 0; i < 3000; i++) sci_insert(&s, "9");
    CHECK(s.length == SCI_MAX_EXPRESSION);
    sci_equals(&s);
    CHECK(s.error != CALC_OK);
    sci_free(&s);
}

static const char *prog_text(const Prog *p, int base) {
    static char out[100];
    prog_format(p, base, out, sizeof out);
    return out;
}

static void prog_press(Prog *p, const char *keys) {
    for (; *keys; keys++) {
        char c = *keys;
        if (c >= '0' && c <= '9') prog_key(p, (ProgKey)(PROG_KEY_0 + (c - '0')));
        else if (c >= 'A' && c <= 'F') prog_key(p, (ProgKey)(PROG_KEY_A + (c - 'A')));
        else if (c == '&') prog_key(p, PROG_KEY_AND);
        else if (c == '|') prog_key(p, PROG_KEY_OR);
        else if (c == '^') prog_key(p, PROG_KEY_XOR);
        else if (c == '~') prog_key(p, PROG_KEY_NOT);
        else if (c == '<') prog_key(p, PROG_KEY_SHL);
        else if (c == '>') prog_key(p, PROG_KEY_SHR_LOGICAL);
        else if (c == '+') prog_key(p, PROG_KEY_ADD);
        else if (c == '-') prog_key(p, PROG_KEY_SUBTRACT);
        else if (c == '*') prog_key(p, PROG_KEY_MULTIPLY);
        else if (c == '/') prog_key(p, PROG_KEY_DIVIDE);
        else if (c == '%') prog_key(p, PROG_KEY_MOD);
        else if (c == 'n') prog_key(p, PROG_KEY_NEGATE);
        else if (c == '=') prog_key(p, PROG_KEY_EQUALS);
        else if (c == 'c') prog_key(p, PROG_KEY_CLEAR);
        else if (c == 'e') prog_key(p, PROG_KEY_CE);
        else if (c == 'b') prog_key(p, PROG_KEY_BACKSPACE);
    }
}

static uint64_t calc(int bits, bool is_signed, ProgOp op, uint64_t a, uint64_t b, bool *carry) {
    int error = 0;
    return prog_calc(bits, is_signed, op, a, b, carry, &error);
}

static void test_shifts(void) {
    int widths[] = {8, 16, 32, 64};
    for (int wi = 0; wi < 4; wi++) {
        int w = widths[wi];
        uint64_t mask = prog_mask(w), top = (uint64_t)1 << (w - 1), pattern = (top | 1 | (w > 8 ? 0xF0 : 0)) & mask;
        uint64_t counts[] = {0, 1, (uint64_t)w - 1, (uint64_t)w, (uint64_t)w + 1, 2 * (uint64_t)w, 1000, 0x8000000000000000ull, ~(uint64_t)0};
        for (size_t ci = 0; ci < sizeof counts / sizeof counts[0]; ci++) {
            uint64_t n = counts[ci], count = n & mask;     /* the count is a word too */
            bool carry = false;
            uint64_t shl = calc(w, false, PROG_OP_SHL, pattern, n, &carry);
            CHECK(shl == (count >= (uint64_t)w ? 0 : (pattern << count) & mask));
            uint64_t shr = calc(w, false, PROG_OP_SHR_LOGICAL, pattern, n, &carry);
            CHECK(shr == (count >= (uint64_t)w ? 0 : pattern >> count));
            uint64_t asr = calc(w, false, PROG_OP_SHR_ARITHMETIC, pattern, n, &carry);
            uint64_t want_asr = count >= (uint64_t)w ? mask : count == 0 ? pattern : ((pattern >> count) | (mask & ~(mask >> count)));
            CHECK(asr == want_asr);                         /* the pattern has its top bit set */
            uint64_t asr_pos = calc(w, false, PROG_OP_SHR_ARITHMETIC, pattern & ~top, n, &carry);
            CHECK(asr_pos == (count >= (uint64_t)w ? 0 : (pattern & ~top) >> count));
            uint64_t rol = calc(w, false, PROG_OP_ROL, pattern, n, &carry), ror = calc(w, false, PROG_OP_ROR, pattern, n, &carry);
            uint64_t m = count % (uint64_t)w;
            CHECK(rol == (m == 0 ? pattern : ((pattern << m) | (pattern >> (w - m))) & mask));
            CHECK(ror == (m == 0 ? pattern : ((pattern >> m) | (pattern << (w - m))) & mask));
            CHECK(calc(w, false, PROG_OP_ROR, rol, n, &carry) == pattern);   /* ror undoes rol */
            bool c1 = false, c2 = true;
            uint64_t rcl = calc(w, false, PROG_OP_RCL, pattern, n, &c1);
            uint64_t back = calc(w, false, PROG_OP_RCR, rcl, n, &c1);
            CHECK(back == pattern && !c1);                  /* rcr undoes rcl, carry included */
            CHECK(calc(w, false, PROG_OP_RCL, pattern, (uint64_t)w + 1, &c2) == pattern && c2);   /* a full turn */
        }
    }
    bool carry = false;
    CHECK(calc(8, false, PROG_OP_SHL, 0x81, 1, &carry) == 0x02 && carry);
    CHECK(calc(8, false, PROG_OP_SHL, 0x81, 8, &carry) == 0 && carry);       /* bit 0 was the last out */
    CHECK(calc(8, false, PROG_OP_SHL, 0x81, 9, &carry) == 0 && !carry);
    CHECK(calc(8, false, PROG_OP_SHL, 0x81, 0, &carry) == 0x81 && !carry);   /* a count of 0 leaves the carry alone */
    CHECK(calc(8, false, PROG_OP_SHR_LOGICAL, 0x81, 1, &carry) == 0x40 && carry);
    CHECK(calc(8, false, PROG_OP_SHR_LOGICAL, 0x80, 8, &carry) == 0 && carry);
    CHECK(calc(8, false, PROG_OP_SHR_ARITHMETIC, 0x80, 7, &carry) == 0xFF && !carry);
    CHECK(calc(8, false, PROG_OP_SHR_ARITHMETIC, 0x80, 8, &carry) == 0xFF && carry);
    CHECK(calc(8, false, PROG_OP_SHR_ARITHMETIC, 0x80, 100, &carry) == 0xFF && carry);
    CHECK(calc(8, false, PROG_OP_SHR_ARITHMETIC, 0x40, 100, &carry) == 0 && !carry);
    CHECK(calc(8, false, PROG_OP_ROL, 0x81, 1, &carry) == 0x03 && carry);
    CHECK(calc(8, false, PROG_OP_ROL, 0x81, 8, &carry) == 0x81);
    CHECK(calc(8, false, PROG_OP_ROL, 0x81, 9, &carry) == 0x03);
    CHECK(calc(8, false, PROG_OP_ROR, 0x01, 1, &carry) == 0x80 && carry);
    carry = false;
    CHECK(calc(8, false, PROG_OP_RCL, 0x80, 1, &carry) == 0x00 && carry);
    CHECK(calc(8, false, PROG_OP_RCL, 0x00, 1, &carry) == 0x01 && !carry);   /* the carry came round into bit 0 */
    carry = false;
    CHECK(calc(8, false, PROG_OP_RCR, 0x01, 1, &carry) == 0x00 && carry);
    CHECK(calc(8, false, PROG_OP_RCR, 0x00, 1, &carry) == 0x80 && !carry);
    carry = false;
    CHECK(calc(8, false, PROG_OP_RCL, 0x80, 9, &carry) == 0x80 && !carry);   /* a turn of nine bits */
    CHECK(calc(64, false, PROG_OP_ROL, 0x8000000000000001ull, 64, &carry) == 0x8000000000000001ull);
    CHECK(calc(64, false, PROG_OP_ROL, 0x8000000000000001ull, 1, &carry) == 3);
    CHECK(calc(64, false, PROG_OP_SHR_ARITHMETIC, 0x8000000000000000ull, 63, &carry) == ~(uint64_t)0);
    CHECK(calc(64, false, PROG_OP_SHL, 1, 63, &carry) == 0x8000000000000000ull);
    CHECK(calc(64, false, PROG_OP_SHL, 1, 64, &carry) == 0);
}

static void test_programmer(void) {
    bool carry = false;
    CHECK(calc(8, false, PROG_OP_AND, 15, 6, &carry) == 6);
    CHECK(calc(8, false, PROG_OP_OR, 0xF0, 0x0F, &carry) == 0xFF);
    CHECK(calc(8, false, PROG_OP_XOR, 15, 9, &carry) == 6);
    CHECK(calc(8, false, PROG_OP_NAND, 0xFF, 0x0F, &carry) == 0xF0);
    CHECK(calc(8, false, PROG_OP_NOR, 0xF0, 0x0C, &carry) == 0x03);
    CHECK(calc(16, false, PROG_OP_NAND, 0xFFFF, 0xFFFF, &carry) == 0);
    CHECK(calc(8, false, PROG_OP_ADD, 200, 100, &carry) == 44 && carry);      /* wraps within the word */
    CHECK(calc(8, false, PROG_OP_SUBTRACT, 1, 2, &carry) == 255 && carry);
    CHECK(calc(8, false, PROG_OP_MULTIPLY, 16, 17, &carry) == 16);
    CHECK(calc(32, false, PROG_OP_MULTIPLY, 0xFFFFFFFF, 0xFFFFFFFF, &carry) == 1);
    CHECK(calc(64, false, PROG_OP_MULTIPLY, ~(uint64_t)0, ~(uint64_t)0, &carry) == 1);
    CHECK(calc(8, false, PROG_OP_DIVIDE, 200, 7, &carry) == 28);
    CHECK(calc(8, false, PROG_OP_MOD, 200, 7, &carry) == 4);
    CHECK(calc(8, true, PROG_OP_DIVIDE, 0xF9, 2, &carry) == 0xFD);            /* -7 / 2 = -3 */
    CHECK(calc(8, true, PROG_OP_MOD, 0xF9, 2, &carry) == 0xFF);               /* -7 mod 2 = -1 */
    CHECK(calc(8, true, PROG_OP_DIVIDE, 0x80, 0xFF, &carry) == 0x80);         /* minimum / -1 wraps */
    CHECK(calc(64, true, PROG_OP_DIVIDE, 0x8000000000000000ull, ~(uint64_t)0, &carry) == 0x8000000000000000ull);
    CHECK(calc(8, true, PROG_OP_MOD, 0x80, 0xFF, &carry) == 0);
    int error = 0;
    CHECK(prog_calc(8, false, PROG_OP_DIVIDE, 5, 0, &carry, &error) == 0 && error == CALC_DIV_ZERO);
    error = 0;
    CHECK(prog_calc(64, true, PROG_OP_MOD, 5, 0, &carry, &error) == 0 && error == CALC_DIV_ZERO);
    CHECK(prog_mask(8) == 0xFF && prog_mask(16) == 0xFFFF && prog_mask(32) == 0xFFFFFFFFu && prog_mask(64) == ~(uint64_t)0);

    Prog p;
    History h;
    history_init(&h);
    prog_init(&p, &h);
    CHECK(p.bits == 64 && !p.is_signed && p.base == 10);
    prog_press(&p, "42");
    prog_key(&p, (ProgKey)-1);
    prog_key(&p, (ProgKey)1000);
    CHECK_TEXT(p.display, "42");                          /* a value that is not a key does nothing */
    prog_press(&p, "c");
    CHECK_TEXT(p.display, "0");
    prog_press(&p, "255");
    CHECK_TEXT(prog_text(&p, 16), "FF");
    CHECK_TEXT(prog_text(&p, 10), "255");
    CHECK_TEXT(prog_text(&p, 8), "377");
    CHECK_TEXT(prog_text(&p, 2), "1111 1111");
    prog_press(&p, "c77");
    CHECK_TEXT(prog_text(&p, 2), "0100 1101");
    CHECK_TEXT(prog_text(&p, 16), "4D");
    prog_press(&p, "c18446744073709551615");
    CHECK_TEXT(p.display, "18446744073709551615");
    CHECK_TEXT(prog_text(&p, 16), "FFFFFFFFFFFFFFFF");
    prog_press(&p, "c18446744073709551616");              /* the last digit would not fit and is ignored */
    CHECK_TEXT(p.display, "1844674407370955161");
    prog_set_bits(&p, 8);
    CHECK_TEXT(p.display, "153");                         /* 1844674407370955161 truncated to 8 bits */
    prog_press(&p, "c256");
    CHECK_TEXT(p.display, "25");
    prog_press(&p, "c255");
    CHECK_TEXT(p.display, "255");
    prog_set_signed(&p, true);
    CHECK_TEXT(p.display, "-1");
    CHECK_TEXT(prog_text(&p, 16), "FF");
    prog_press(&p, "c127");
    CHECK_TEXT(p.display, "127");
    prog_press(&p, "c128");
    CHECK_TEXT(p.display, "12");                          /* 128 is out of range for a signed byte */
    prog_press(&p, "c127~");
    CHECK_TEXT(p.display, "-128");
    CHECK_TEXT(prog_text(&p, 16), "80");
    prog_press(&p, "c5n");
    CHECK_TEXT(p.display, "-5");
    CHECK_TEXT(prog_text(&p, 2), "1111 1011");
    prog_press(&p, "c128n");
    CHECK_TEXT(p.display, "-12");                         /* the rejected 8 was ignored, then 12 was negated */
    prog_press(&p, "c0n");
    CHECK_TEXT(p.display, "0");
    /* widening a negative signed value keeps its sign; an unsigned one keeps its bits */
    prog_press(&p, "c2n");
    prog_set_bits(&p, 16);
    CHECK_TEXT(p.display, "-2");
    CHECK_TEXT(prog_text(&p, 16), "FFFE");
    prog_set_signed(&p, false);
    CHECK_TEXT(p.display, "65534");
    prog_set_bits(&p, 8);
    CHECK_TEXT(p.display, "254");
    prog_set_bits(&p, 12);                                /* not a word size */
    CHECK(p.bits == 8);
    prog_set_signed(&p, false);
    prog_set_bits(&p, 64);
    prog_press(&p, "c9223372036854775807~");
    prog_set_signed(&p, true);
    CHECK_TEXT(p.display, "-9223372036854775808");
    prog_set_signed(&p, false);

    /* bases */
    prog_press(&p, "c");
    prog_set_base(&p, 16);
    prog_press(&p, "FFa");
    CHECK_TEXT(p.display, "FF");                          /* 'a' is not a key; F and F are */
    prog_press(&p, "c1G");
    prog_set_base(&p, 8);
    prog_press(&p, "c789");
    CHECK_TEXT(p.display, "7");                           /* 8 and 9 are not octal digits */
    prog_set_base(&p, 2);
    prog_press(&p, "c1012");
    CHECK_TEXT(p.display, "0101");
    prog_set_base(&p, 3);                                 /* not a base */
    CHECK(p.base == 2);
    prog_set_base(&p, 10);

    /* operators */
    prog_press(&p, "c15&6=");
    CHECK_TEXT(p.display, "6");
    prog_press(&p, "c15^9=");
    CHECK_TEXT(p.display, "6");
    prog_press(&p, "c1<4=");
    CHECK_TEXT(p.display, "16");
    prog_press(&p, "c200>3=");
    CHECK_TEXT(p.display, "25");
    prog_press(&p, "c6*7=");
    CHECK_TEXT(p.display, "42");
    prog_press(&p, "=");
    CHECK_TEXT(p.display, "294");                         /* repeat equals */
    prog_press(&p, "c10-3-2=");
    CHECK_TEXT(p.display, "5");
    prog_press(&p, "c1+*3=");
    CHECK_TEXT(p.display, "3");
    prog_press(&p, "c5/0=");
    CHECK_TEXT(p.display, "Cannot divide by zero");
    CHECK(p.error == CALC_DIV_ZERO);
    prog_press(&p, "+");
    CHECK_TEXT(p.display, "Cannot divide by zero");
    prog_press(&p, "7");
    CHECK_TEXT(p.display, "7");
    prog_press(&p, "c12%5=");
    CHECK_TEXT(p.display, "2");
    prog_press(&p, "c123bb");
    CHECK_TEXT(p.display, "1");
    prog_press(&p, "c5e");
    CHECK_TEXT(p.display, "0");
    CHECK(history_count(&h) > 0);
    CHECK_TEXT(history_get(&h, 0)->expression, "12 Mod 5");
    CHECK_TEXT(history_get(&h, 0)->result, "2");

    /* bits */
    prog_set_bits(&p, 8);
    prog_press(&p, "c");
    prog_toggle_bit(&p, 3);
    CHECK_TEXT(p.display, "8");
    prog_toggle_bit(&p, 7);
    CHECK_TEXT(p.display, "136");
    prog_toggle_bit(&p, 3);
    CHECK_TEXT(p.display, "128");
    prog_toggle_bit(&p, 8);                               /* out of range */
    prog_toggle_bit(&p, -1);
    CHECK_TEXT(p.display, "128");
    prog_press(&p, "c0n");
    CHECK_TEXT(p.display, "0");
    prog_press(&p, "c1n");
    CHECK_TEXT(p.display, "255");
    prog_set_signed(&p, true);
    prog_press(&p, "c127~/1n=");                           /* -128 / -1 stays -128 */
    CHECK_TEXT(p.display, "-128");
}

static Num value_in(const char *text, int category, int from, int to) {
    Num v = parse(text), r = units_convert(category, from, to, &v);
    num_free(&v);
    return r;
}

static int unit_index(int category, const char *symbol) {
    for (int u = 0; u < units_unit_count(category); u++) {
        if (txt_eq(units_unit_symbol(category, u), symbol)) return u;
    }
    return -1;
}

static int category_index(const char *name) {
    for (int c = 0; c < units_category_count(); c++) {
        if (txt_eq(units_category_name(c), name)) return c;
    }
    return -1;
}

/* One conversion written as: category, from symbol, value, to symbol, expected text. */
static void convert_check(int line, const char *category, const char *from, const char *value, const char *to, const char *want) {
    int c = category_index(category), a = c < 0 ? -1 : unit_index(c, from), b = c < 0 ? -1 : unit_index(c, to);
    checks++;
    if (a < 0 || b < 0) {
        fail_at(line, "unknown unit", from, to);
        return;
    }
    Num r = value_in(value, c, a, b);
    const char *got = num_err(&r) ? "error" : text_of(&r);
    if (!txt_eq(got, want)) fail_at(line, from, got, want);
    num_free(&r);
}

#define CONVERT(category, from, value, to, want) convert_check(__LINE__, category, from, value, to, want)

static void test_units(void) {
    CHECK(units_category_count() == 12);
    static const char *const names[] = {"Length", "Mass", "Temperature", "Area", "Volume", "Speed", "Time", "Data",
                                        "Energy", "Power", "Pressure", "Angle"};
    for (int c = 0; c < 12; c++) CHECK_TEXT(units_category_name(c), names[c]);
    CHECK(units_category_name(12) == NULL && units_category_name(-1) == NULL);
    CHECK(units_unit_name(0, 99) == NULL && units_unit_symbol(99, 0) == NULL && units_unit_count(99) == 0);

    /* every unit to every other and back gives the same number, exactly */
    static const char *const samples[] = {"1", "0", "-40", "123.456", "0.0000001", "98765432.1", "-273.15"};
    int pairs = 0, round_trips_ok = 0;
    for (int c = 0; c < units_category_count(); c++) {
        for (int a = 0; a < units_unit_count(c); a++) {
            CHECK(units_unit_name(c, a) != NULL && units_unit_symbol(c, a) != NULL);
            for (int b = 0; b < units_unit_count(c); b++) {
                for (size_t k = 0; k < sizeof samples / sizeof samples[0]; k++) {
                    Num v = parse(samples[k]), there = units_convert(c, a, b, &v), back = units_convert(c, b, a, &there);
                    pairs++;
                    if (!num_err(&there) && !num_err(&back) && order_num(&v, &back) == 0) round_trips_ok++;
                    num_free(&v);
                    num_free(&there);
                    num_free(&back);
                }
                Num one = parse("1"), three = parse("3"), third = num_div(&one, &three), there = units_convert(c, a, b, &third);
                Num back = units_convert(c, b, a, &there);
                pairs++;
                if (order_num(&third, &back) == 0 && !num_err(&back)) round_trips_ok++;
                num_free(&one);
                num_free(&three);
                num_free(&third);
                num_free(&there);
                num_free(&back);
            }
            Num same_in = parse("12.5"), same = units_convert(c, a, a, &same_in);
            CHECK(order_num(&same_in, &same) == 0);
            num_free(&same_in);
            num_free(&same);
        }
    }
    CHECK(pairs > 1000);
    CHECK(round_trips_ok == pairs);

    CONVERT("Length", "mi", "1", "m", "1609.344");
    CONVERT("Length", "in", "1", "mm", "25.4");
    CONVERT("Length", "ft", "1", "in", "12");
    CONVERT("Length", "yd", "1", "ft", "3");
    CONVERT("Length", "km", "42.195", "mi", "26.21875745645430684800763540921");
    CONVERT("Length", "nmi", "1", "m", "1852");
    CONVERT("Mass", "lb", "1", "oz", "16");
    CONVERT("Mass", "kg", "1", "lb", "2.2046226218487758072297380134503");
    CONVERT("Mass", "st", "1", "lb", "14");
    CONVERT("Temperature", "C", "100", "F", "212");
    CONVERT("Temperature", "F", "-40", "C", "-40");
    CONVERT("Temperature", "K", "0", "C", "-273.15");
    CONVERT("Temperature", "C", "0", "K", "273.15");
    CONVERT("Temperature", "F", "32", "C", "0");
    CONVERT("Temperature", "F", "212", "K", "373.15");
    CONVERT("Temperature", "R", "491.67", "C", "0");
    CONVERT("Temperature", "C", "37", "F", "98.6");
    CONVERT("Area", "ha", "1", "m2", "10000");
    CONVERT("Area", "ac", "1", "ft2", "43560");
    CONVERT("Area", "mi2", "1", "ac", "640");
    CONVERT("Volume", "gal", "1", "L", "3.785411784");
    CONVERT("Volume", "gal", "1", "fl oz", "128");
    CONVERT("Volume", "m3", "1", "L", "1000");
    CONVERT("Volume", "qt", "1", "cup", "4");
    CONVERT("Speed", "mph", "60", "m/s", "26.8224");
    CONVERT("Speed", "km/h", "100", "m/s", "27.777777777777777777777777777778");
    CONVERT("Speed", "kn", "1", "km/h", "1.852");
    CONVERT("Time", "d", "1", "s", "86400");
    CONVERT("Time", "wk", "1", "h", "168");
    CONVERT("Time", "yr", "1", "d", "365");
    CONVERT("Data", "B", "1", "bit", "8");
    CONVERT("Data", "GiB", "1", "B", "1073741824");
    CONVERT("Data", "GB", "1", "MB", "1000");
    CONVERT("Data", "TiB", "1", "GiB", "1024");
    CONVERT("Data", "MB", "1", "MiB", "0.95367431640625");
    CONVERT("Energy", "kWh", "1", "J", "3600000");
    CONVERT("Energy", "kcal", "1", "kJ", "4.184");
    CONVERT("Energy", "BTU", "1", "J", "1055.05585262");
    CONVERT("Energy", "eV", "1", "J", "1.602176634e-19");
    CONVERT("Power", "hp", "1", "W", "745.69987158227022");
    CONVERT("Power", "hp", "1", "kW", "0.74569987158227022");
    CONVERT("Power", "PS", "1", "W", "735.49875");
    CONVERT("Pressure", "atm", "1", "kPa", "101.325");
    CONVERT("Pressure", "atm", "1", "Torr", "760");
    CONVERT("Pressure", "bar", "1", "Pa", "100000");
    CONVERT("Pressure", "psi", "1", "Pa", "6894.7572931683613367226734453469");
    CONVERT("Pressure", "mmHg", "1", "Pa", "133.322387415");
    CONVERT("Angle", "turn", "1", "deg", "360");
    CONVERT("Angle", "grad", "100", "deg", "90");
    CONVERT("Angle", "deg", "1", "arcsec", "3600");
    CONVERT("Angle", "arcmin", "60", "deg", "1");
    CONVERT("Angle", "deg", "180", "rad", "3.1415926535897932384626433832795");
    CONVERT("Angle", "rad", "1", "deg", "57.295779513082320876798154814105");

    Num one = parse("1"), bad1 = units_convert(99, 0, 0, &one), bad2 = units_convert(0, 0, 99, &one), bad3 = units_convert(0, -1, 0, &one);
    CHECK(num_err(&bad1) == CALC_INVALID && num_err(&bad2) == CALC_INVALID && num_err(&bad3) == CALC_INVALID);
    Num huge = parse("1e1233"), too_big = units_convert(0, 1, 5, &huge);     /* km to nm multiplies by 1e12 */
    CHECK(num_err(&too_big) == CALC_OVERFLOW);
    Num *all[] = {&one, &bad1, &bad2, &bad3, &huge, &too_big};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) num_free(all[i]);
}

static void test_limits(void) {
    CHECK_TEXT(eval("9^9^9^9"), "!Overflow");
    CHECK_TEXT(eval("9^9^9^9^9^9^9^9"), "!Overflow");
    CHECK_TEXT(eval("(9^9^9)^2"), "!Overflow");
    CHECK_TEXT(eval("99999999!"), "!Overflow");
    CHECK_TEXT(eval("536!")[0] == '!' ? "error" : "ok", "ok");        /* the largest factorial that fits */
    CHECK_TEXT(eval("537!"), "!Overflow");
    CHECK_TEXT(eval("sin(1e1233)")[0] == '!' ? "error" : "ok", "ok");   /* the largest argument reduces */
    CHECK_TEXT(eval("ln(1e1233)"), "2839.0874196616583283941834636258");
    CHECK_TEXT(eval("tan(1e1233)")[0] == '!' ? "error" : "ok", "ok");
    CHECK_TEXT(eval("atan(1e1233)"), "1.5707963267948966192313216916398");
    CHECK_TEXT(eval("sqrt(1e1233)"), "3.1622776601683793319988935444327e+616");
    CHECK_TEXT(eval("exp(2839)")[0] == '!' ? "error" : "ok", "ok");     /* e^2839 is just under 2^4096 */
    CHECK_TEXT(eval("exp(2840)"), "!Overflow");
    CHECK_TEXT(eval("exp(-2500)")[0] == '!' ? "error" : "ok", "ok");
    CHECK_TEXT(eval("exp(-2800)"), "!Overflow");                       /* too small to hold with 64 digits */
    CHECK_TEXT(eval("1e-1233*1"), "1e-1233");
    CHECK_TEXT(eval("sin(1e-1000)"), "1e-1000");
    CHECK_TEXT(eval("ln(1+1e-1000)")[0] == '!' ? "error" : "ok", "ok");

    /* A long chain of divisions: x -> (x/3 + 7) / 5 multiplies the denominator by 15 each time, 15^300
     * would be 1172 bits, so the value is rounded to 64 digits along the way. It converges on 1.5. */
    Num x = parse("1"), three = parse("3"), seven = parse("7"), five = parse("5");
    for (int i = 0; i < 300; i++) {
        Num a = num_div(&x, &three), b = num_add(&a, &seven), c = num_div(&b, &five);
        num_free(&x);
        num_free(&a);
        num_free(&b);
        x = c;
        CHECK(num_err(&x) == CALC_OK);
        if (num_err(&x)) break;
    }
    CHECK(big_bits(&x.d) <= 1100 && big_bits(&x.n.m) <= 1100);
    CHECK_TEXT(text_of(&x), "1.5");
    num_free(&x);
    num_free(&three);
    num_free(&seven);
    num_free(&five);
}

static void test_state_machines_bounded(void) {
    /* feeding every key many times in every order cannot crash, hang or leak */
    Standard s;
    History h;
    history_init(&h);
    CHECK(std_init(&s, &h));
    uint32_t seed = 99;
    for (int i = 0; i < 30000; i++) {
        seed = seed * 1664525u + 1013904223u;
        std_key(&s, (StdKey)((seed >> 16) % (STD_KEY_MMINUS + 1)));
        if (txt_len(std_display(&s)) >= NUM_TEXT_MAX) {
            CHECK(false);
            break;
        }
    }
    CHECK(history_count(&h) <= HISTORY_CAPACITY);
    std_free(&s);
    Prog p;
    prog_init(&p, &h);
    for (int i = 0; i < 30000; i++) {
        seed = seed * 1664525u + 1013904223u;
        prog_key(&p, (ProgKey)((seed >> 16) % (PROG_KEY_RCR + 1)));
        if (i % 997 == 0) prog_set_bits(&p, 8 << ((seed >> 8) % 4));
        if (i % 1013 == 0) prog_set_signed(&p, (seed >> 9) & 1);
        if (i % 1019 == 0) prog_set_base(&p, ((seed >> 10) & 1) ? 16 : 2);
        CHECK(p.value <= prog_mask(p.bits));
    }
}

/* Regression tests for the review findings that are not about allocation failure. */
static void test_review_regressions(void) {
    /* mod is exact whenever the result fits */
    CHECK_TEXT(eval("7.5 mod 2"), "1.5");
    CHECK_TEXT(eval("-7.5 mod 2"), "-1.5");
    CHECK_TEXT(eval("0.7 mod 0.2"), "0.1");
    CHECK_TEXT(eval("10 mod 0.3"), "0.1");
    CHECK_TEXT(eval("1e1233 mod 0.1"), "0");
    CHECK_TEXT(eval("(2^1025-1) mod (2^1025)"), "3.595386269724631815458610381578e+308");
    CHECK_TEXT(eval("(2^1025-1) mod (2^1024+1)"), "1.797693134862315907729305190789e+308");
    CHECK_TEXT(eval("(2^1025) mod (2^1025-1)"), "1");

    /* a function that returns zero returns a true zero, so it is an integer */
    CHECK_TEXT(eval("atan(0)!"), "1");
    CHECK_TEXT(eval("acos(1)!"), "1");
    CHECK_TEXT(eval("log(1)!"), "1");
    Num zero = parse("0"), at = num_atan(&zero, ANGLE_RAD);
    CHECK(num_is_integer(&at) && num_is_zero(&at));
    num_free(&zero);
    num_free(&at);

    /* a huge value converts when the result fits, and unit to itself never overflows */
    CONVERT("Length", "km", "1e1233", "mi", "6.2137119223733396961743418436332e+1232");
    CONVERT("Length", "km", "1e1233", "km", "1e+1233");
    CONVERT("Temperature", "C", "1e1000", "F", "1.8e+1000");

    /* Unicode minus continues from the last result like the other operators */
    Scientific s;
    History h;
    history_init(&h);
    CHECK(sci_init(&s, &h));
    sci_insert(&s, "5");
    sci_equals(&s);
    sci_insert(&s, "\xE2\x88\x92");
    sci_insert(&s, "2");
    CHECK_TEXT(s.text, "ans\xE2\x88\x92" "2");
    sci_equals(&s);
    CHECK_TEXT(s.display, "3");
    sci_insert(&s, "\xC3\xB7");
    sci_insert(&s, "3");
    sci_equals(&s);
    CHECK_TEXT(s.display, "1");
    sci_insert(&s, "-5");                      /* a whole new number, not a continuation */
    CHECK_TEXT(s.text, "-5");
    sci_free(&s);

    /* programmer: pending operands follow a change of word size, and a bit edit is the operand */
    Prog p;
    prog_init(&p, &h);
    prog_set_bits(&p, 8);
    prog_set_signed(&p, true);
    prog_press(&p, "1n+");
    prog_set_bits(&p, 16);
    prog_press(&p, "1=");
    CHECK_TEXT(p.display, "0");                           /* -1 + 1, not 255 + 1 */
    prog_init(&p, &h);
    prog_press(&p, "2+");
    prog_toggle_bit(&p, 0);
    CHECK_TEXT(p.display, "3");
    prog_press(&p, "*4=");
    CHECK_TEXT(p.display, "20");                          /* (2 + 3) x 4 */
    prog_init(&p, &h);
    prog_press(&p, "18446744073709551615");
    char binary[80];
    size_t length = prog_format(&p, 2, binary, sizeof binary);
    CHECK(length == 79);                                  /* 64 digits and 15 spaces fit exactly */
    CHECK_TEXT(binary, "1111 1111 1111 1111 1111 1111 1111 1111 1111 1111 1111 1111 1111 1111 1111 1111");
    char tight[20];
    length = prog_format(&p, 2, tight, sizeof tight);
    CHECK(length < sizeof tight && txt_len(tight) == length);   /* a short buffer is cut, never overrun */
}

/* ---- allocation failure ----
 * Every engine allocation can fail. For each test the Nth allocation is made to fail, for every N
 * (or every Nth point of the longer ones), once alone and once with every later one failing too.
 * The outcome must be exactly the normal one, or an out-of-memory error. A key or calculation that
 * ran out of memory must leave the calculator as it was, and repeating it must then give the
 * normal result. */

static long sweep_points;

/* Where to fail: every point up to 2500 allocations, else about 250 points spread over the run. */
static long sweep_stride(long total) {
    return total <= 2500 ? 1 : (total / 250) | 1;
}

typedef struct {
    const char *expression;
    Angle angle;
} Probe;

static const char *probe_expression(const void *arg) {
    const Probe *p = arg;
    return eval_with(p->expression, p->angle, NULL);
}

static void sweep_text(const char *label, const char *(*probe)(const void *), const void *arg) {
    char normal[240];
    calc_fail_allocation(0, false);
    txt_set(normal, sizeof normal, probe(arg));
    long total = calc_allocation_count(), stride = sweep_stride(total);
    for (int onwards = 0; onwards < 2; onwards++) {
        for (long k = 1; k <= total + 1; k += onwards ? stride * 3 : stride) {
            calc_fail_allocation(k, onwards);
            const char *got = probe(arg);
            calc_fail_allocation(0, false);
            checks++;
            sweep_points++;
            if (!txt_eq(got, normal) && !txt_eq(got, "!Out of memory")) {
                char what[200];
                txt_set(what, sizeof what, label);
                txt_cat(what, sizeof what, onwards ? " (all later failing) at allocation " : " at allocation ");
                char n[24];
                txt_from_u64(n, sizeof n, (uint64_t)k);
                txt_cat(what, sizeof what, n);
                fail_at(__LINE__, what, got, normal);
            }
        }
    }
}

static const char *probe_gcd(const void *arg) {
    static char out[80];
    const uint64_t *pair = arg;
    Big a = big_from_u64(pair[0]), b = big_from_u64(pair[1]), g = big_gcd(&a, &b);
    size_t length;
    char *digits = g.err ? NULL : big_to_decimal(&g, &length);
    if (digits) txt_set(out, sizeof out, digits);
    else txt_set(out, sizeof out, "!Out of memory");
    calc_free(digits);
    big_free(&a);
    big_free(&b);
    big_free(&g);
    return out;
}

/* floor, trunc, round and compare of a text number; "floor trunc round order-with-1" */
static const char *probe_rounding(const void *arg) {
    static char out[240];
    Num x = parse(arg), one = parse("1"), f = num_floor(&x), t = num_trunc(&x), r = num_round_sig(&x, 3);
    int order = 0, cmp_err = num_cmp(&x, &one, &order);
    int err = num_err(&f) ? num_err(&f) : num_err(&t) ? num_err(&t) : num_err(&r) ? num_err(&r) : cmp_err;
    if (err) {
        txt_set(out, sizeof out, "!");
        txt_cat(out, sizeof out, calc_error_text(err));
    } else {
        txt_set(out, sizeof out, text_of(&f));
        txt_cat(out, sizeof out, " ");
        txt_cat(out, sizeof out, text_of(&t));
        txt_cat(out, sizeof out, " ");
        txt_cat(out, sizeof out, text_of(&r));
        txt_cat(out, sizeof out, order < 0 ? " <1" : order > 0 ? " >1" : " =1");
    }
    Num *all[] = {&x, &one, &f, &t, &r};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) num_free(all[i]);
    for (const char *c = out; *c; c++) {
        if (*c == '!') txt_set(out, sizeof out, "!Out of memory");      /* formatting a part failed */
    }
    return out;
}

static const char *probe_parse(const void *arg) {
    static char out[160];
    Num x = parse(arg);
    if (num_err(&x)) {
        txt_set(out, sizeof out, "!");
        txt_cat(out, sizeof out, calc_error_text(num_err(&x)));
    } else {
        txt_set(out, sizeof out, text_of(&x));
    }
    num_free(&x);
    return out;
}

/* Whether a root or power that is exact comes out exactly equal, not just equal to 32 digits. */
static const char *probe_exactness(const void *arg) {
    static char out[80];
    const char *const *pair = arg;          /* expression text, expected value */
    Num got = expr_eval(pair[0], txt_len(pair[0]), ANGLE_RAD, NULL), want = parse(pair[1]);
    int order = 0, err = num_err(&got) ? num_err(&got) : num_cmp(&got, &want, &order);
    if (err) {
        txt_set(out, sizeof out, "!");
        txt_cat(out, sizeof out, calc_error_text(err));
    } else {
        txt_set(out, sizeof out, order == 0 ? "exact" : "not exact");
    }
    num_free(&got);
    num_free(&want);
    return out;
}

typedef struct {
    const char *category, *from, *value, *to;
} UnitProbe;

static const char *probe_unit(const void *arg) {
    static char out[160];
    const UnitProbe *u = arg;
    int c = category_index(u->category), a = unit_index(c, u->from), b = unit_index(c, u->to);
    Num v = parse(u->value), r = units_convert(c, a, b, &v);
    if (num_err(&r)) {
        txt_set(out, sizeof out, "!");
        txt_cat(out, sizeof out, calc_error_text(num_err(&r)));
    } else {
        txt_set(out, sizeof out, text_of(&r));
    }
    num_free(&v);
    num_free(&r);
    return out;
}

/* Everything that decides the state of a Standard calculator, as text. */
static const char *standard_snapshot(const Standard *s, const History *h) {
    static char out[900];
    txt_set(out, sizeof out, std_display(s));
    txt_cat(out, sizeof out, "|");
    txt_cat(out, sizeof out, std_expression(s));
    txt_cat(out, sizeof out, "|M=");
    txt_cat(out, sizeof out, std_has_memory(s) ? "y" : "n");
    txt_cat(out, sizeof out, text_of(&s->memory));
    txt_cat(out, sizeof out, "|cur=");
    txt_cat(out, sizeof out, text_of(&s->cur));
    txt_cat(out, sizeof out, "|acc=");
    txt_cat(out, sizeof out, text_of(&s->acc));
    txt_cat(out, sizeof out, "|last=");
    txt_cat(out, sizeof out, text_of(&s->last_operand));
    txt_cat(out, sizeof out, "|op=");
    txt_cat_char(out, sizeof out, (char)('0' + s->pending));
    txt_cat_char(out, sizeof out, (char)('0' + s->last_op));
    txt_cat_char(out, sizeof out, s->after_op ? 'a' : '-');
    txt_cat_char(out, sizeof out, s->entering ? 'e' : '-');
    txt_cat_char(out, sizeof out, (char)('0' + s->error));
    txt_cat(out, sizeof out, "|entry=");
    txt_cat(out, sizeof out, s->entry);
    txt_cat(out, sizeof out, "|operand=");
    txt_cat(out, sizeof out, s->operand_text);
    txt_cat(out, sizeof out, "|history=");
    char n[24];
    txt_from_u64(n, sizeof n, history_count(h));
    txt_cat(out, sizeof out, n);
    if (history_count(h)) {
        txt_cat(out, sizeof out, ":");
        txt_cat(out, sizeof out, history_get(h, 0)->expression);
        txt_cat(out, sizeof out, "=");
        txt_cat(out, sizeof out, history_get(h, 0)->result);
    }
    return out;
}

static bool standard_up_to(Standard *s, History *h, const char *keys, size_t count) {
    history_init(h);
    if (!std_init(s, h)) return false;
    for (size_t i = 0; i < count; i++) std_key(s, std_key_of(keys[i]));
    return true;
}

/* Fails each allocation of each key of a script, and checks the key either did exactly what it
 * normally does or did nothing at all and can simply be pressed again. */
static void sweep_standard(const char *keys) {
    size_t length = txt_len(keys);
    for (size_t j = 0; j < length; j++) {
        Standard b;
        History hb;
        char before[900], after[900], final[900];
        CHECK(standard_up_to(&b, &hb, keys, j));
        txt_set(before, sizeof before, standard_snapshot(&b, &hb));
        calc_fail_allocation(0, false);
        int normal_rc = std_key(&b, std_key_of(keys[j]));
        long total = calc_allocation_count(), stride = sweep_stride(total);
        txt_set(after, sizeof after, standard_snapshot(&b, &hb));
        for (size_t i = j + 1; i < length; i++) std_key(&b, std_key_of(keys[i]));
        txt_set(final, sizeof final, standard_snapshot(&b, &hb));
        std_free(&b);
        for (int onwards = 0; onwards < 2; onwards++) {
            for (long k = 1; k <= total + 1; k += stride) {
                Standard a;
                History ha;
                CHECK(standard_up_to(&a, &ha, keys, j));
                calc_fail_allocation(k, onwards);
                int rc = std_key(&a, std_key_of(keys[j]));
                calc_fail_allocation(0, false);
                checks++;
                sweep_points++;
                const char *now = standard_snapshot(&a, &ha);
                if (rc == CALC_MEMORY) {
                    if (!txt_eq(now, before)) fail_at(__LINE__, "a key that ran out of memory changed the calculator", now, before);
                    rc = std_key(&a, std_key_of(keys[j]));       /* pressed again it works */
                    now = standard_snapshot(&a, &ha);
                }
                if (rc != normal_rc || !txt_eq(now, after)) fail_at(__LINE__, "key under allocation failure", now, after);
                for (size_t i = j + 1; i < length; i++) std_key(&a, std_key_of(keys[i]));
                now = standard_snapshot(&a, &ha);
                if (!txt_eq(now, final)) fail_at(__LINE__, "the rest of the script after a failed key", now, final);
                std_free(&a);
            }
        }
    }
}

static const char *scientific_snapshot(const Scientific *s, const History *h) {
    static char out[600];
    txt_set(out, sizeof out, s->text);
    txt_cat(out, sizeof out, "|");
    txt_cat(out, sizeof out, s->display);
    txt_cat(out, sizeof out, "|ans=");
    txt_cat(out, sizeof out, text_of(&s->ans));
    txt_cat_char(out, sizeof out, s->finished ? 'f' : '-');
    txt_cat_char(out, sizeof out, (char)('0' + s->error));
    char n[24];
    txt_from_u64(n, sizeof n, history_count(h));
    txt_cat(out, sizeof out, n);
    if (history_count(h)) txt_cat(out, sizeof out, history_get(h, 0)->result);
    return out;
}

/* A script is a list of inputs; an input that is "=" evaluates. */
static void sci_run(Scientific *s, const char *const *script, size_t from, size_t to) {
    for (size_t i = from; i < to; i++) {
        if (txt_eq(script[i], "=")) sci_equals(s);
        else sci_insert(s, script[i]);
    }
}

static void sweep_scientific(const char *const *script, size_t count) {
    for (size_t j = 0; j < count; j++) {
        if (!txt_eq(script[j], "=")) continue;
        Scientific b;
        History hb;
        char before[600], after[600], final[600];
        history_init(&hb);
        CHECK(sci_init(&b, &hb));
        sci_run(&b, script, 0, j);
        txt_set(before, sizeof before, scientific_snapshot(&b, &hb));
        calc_fail_allocation(0, false);
        int normal_rc = sci_equals(&b);
        long total = calc_allocation_count(), stride = sweep_stride(total);
        txt_set(after, sizeof after, scientific_snapshot(&b, &hb));
        sci_run(&b, script, j + 1, count);
        txt_set(final, sizeof final, scientific_snapshot(&b, &hb));
        sci_free(&b);
        for (int onwards = 0; onwards < 2; onwards++) {
            for (long k = 1; k <= total + 1; k += stride) {
                Scientific a;
                History ha;
                history_init(&ha);
                CHECK(sci_init(&a, &ha));
                sci_run(&a, script, 0, j);
                calc_fail_allocation(k, onwards);
                int rc = sci_equals(&a);
                calc_fail_allocation(0, false);
                checks++;
                sweep_points++;
                const char *now = scientific_snapshot(&a, &ha);
                if (rc == CALC_MEMORY) {
                    if (!txt_eq(now, before)) fail_at(__LINE__, "an evaluation that ran out of memory changed the calculator", now, before);
                    rc = sci_equals(&a);
                    now = scientific_snapshot(&a, &ha);
                }
                if (rc != normal_rc || !txt_eq(now, after)) fail_at(__LINE__, "evaluation under allocation failure", now, after);
                sci_run(&a, script, j + 1, count);
                now = scientific_snapshot(&a, &ha);
                if (!txt_eq(now, final)) fail_at(__LINE__, "the rest of the script after a failed evaluation", now, final);
                sci_free(&a);
            }
        }
    }
}

static void test_allocation_failure(void) {
    static const Probe expressions[] = {
        {"2+3*4", ANGLE_RAD}, {"0.1+0.2", ANGLE_RAD}, {"1/3*3", ANGLE_RAD}, {"12345678901234567890/7", ANGLE_RAD},
        {"7 mod 3", ANGLE_RAD}, {"-7.5 mod 2", ANGLE_RAD}, {"(2^1025-1) mod 2^1025", ANGLE_RAD}, {"10!", ANGLE_RAD}, {"2^100", ANGLE_RAD},
        {"2^-3", ANGLE_RAD}, {"(-1)^7", ANGLE_RAD}, {"1^5", ANGLE_RAD}, {"0^0", ANGLE_RAD}, {"1e300*1e300", ANGLE_RAD},
        {"sqrt(16)", ANGLE_RAD}, {"sqrt(2)", ANGLE_RAD}, {"cbrt(-27)", ANGLE_RAD}, {"root(32,5)", ANGLE_RAD},
        {"8^(1/3)", ANGLE_RAD}, {"2^0.5", ANGLE_RAD}, {"2^2.5", ANGLE_RAD}, {"exp(1)", ANGLE_RAD}, {"exp(-3)", ANGLE_RAD},
        {"ln(1)", ANGLE_RAD}, {"ln(2)", ANGLE_RAD}, {"log(1000)", ANGLE_RAD}, {"log(2)", ANGLE_RAD},
        {"sin(1)", ANGLE_RAD}, {"cos(2)", ANGLE_RAD}, {"tan(1)", ANGLE_RAD}, {"sin(pi)", ANGLE_RAD}, {"tan(pi/2)", ANGLE_RAD},
        {"asin(0.5)", ANGLE_RAD}, {"acos(0.3)", ANGLE_RAD}, {"atan(2)", ANGLE_RAD}, {"atan(0)", ANGLE_RAD}, {"acos(1)", ANGLE_RAD},
        {"sin(30)", ANGLE_DEG}, {"cos(60)", ANGLE_DEG}, {"tan(45)", ANGLE_DEG}, {"tan(90)", ANGLE_DEG}, {"sin(180)", ANGLE_DEG},
        {"asin(0.5)", ANGLE_DEG}, {"atan(1)", ANGLE_GRAD}, {"sin(50)", ANGLE_GRAD}, {"tan(100)", ANGLE_GRAD},
        {"acos(1-1e-100)", ANGLE_RAD}, {"ln(1+1e-100)", ANGLE_RAD}, {"tan(90+1e-70)", ANGLE_DEG}, {"sin(-1e-100)", ANGLE_DEG},
        {"1/0", ANGLE_RAD}, {"sqrt(-1)", ANGLE_RAD}, {"(1+", ANGLE_RAD}, {"2^4097", ANGLE_RAD}, {"2e", ANGLE_RAD}, {"ans+1", ANGLE_RAD},
        {"\xE2\x88\x9A(9)+\xCF\x80", ANGLE_RAD},
    };
    for (size_t i = 0; i < sizeof expressions / sizeof expressions[0]; i++) sweep_text(expressions[i].expression, probe_expression, &expressions[i]);

    static const char *const exact[][2] = {{"8^(1/3)", "2"}, {"sqrt(16)", "4"}, {"27^(2/3)", "9"}, {"0.25^0.5", "0.5"}, {"root(-8,3)", "-2"}, {"4^-0.5", "0.5"}};
    for (size_t i = 0; i < sizeof exact / sizeof exact[0]; i++) {
        sweep_text(exact[i][0], probe_exactness, exact[i]);
        CHECK_TEXT(probe_exactness(exact[i]), "exact");
    }
    static const uint64_t pairs[][2] = {{7, 3}, {12, 18}, {0, 5}, {1ull << 40, 1ull << 33}, {1000000007, 998244353}};
    for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; i++) sweep_text("gcd", probe_gcd, pairs[i]);
    static const char *const roundings[] = {"-1.5", "1.5", "7", "-0.25", "123456.789", "1e30", "0"};
    for (size_t i = 0; i < sizeof roundings / sizeof roundings[0]; i++) sweep_text(roundings[i], probe_rounding, roundings[i]);
    static const char *const literals[] = {"0", "7", "123.456", "1e300", "-0.5e-3", "007", "1e1234", "1.", "abc"};
    for (size_t i = 0; i < sizeof literals / sizeof literals[0]; i++) sweep_text(literals[i], probe_parse, literals[i]);
    static const UnitProbe units[] = {
        {"Temperature", "C", "37", "F"}, {"Length", "km", "42.195", "mi"}, {"Data", "GiB", "1", "B"}, {"Angle", "deg", "180", "rad"},
        {"Length", "km", "1e1233", "mi"},
    };
    for (size_t i = 0; i < sizeof units / sizeof units[0]; i++) sweep_text(units[i].value, probe_unit, &units[i]);

    static const char *const standard_scripts[] = {
        "12.5+3*2==", "1/3*3=", "2+3x=n", "9v+1=", "100m200+300=Rp+R=", "200+10%=", "7n+2=<", "5/0=3", "2*3=E4=", "0.1+0.2-0.3=", "4iiZ",
    };
    for (size_t i = 0; i < sizeof standard_scripts / sizeof standard_scripts[0]; i++) sweep_standard(standard_scripts[i]);
    static const char *const first[] = {"2+3", "=", "*4", "=", "7", "sin(30)", "=", "1/0", "=", "\xE2\x88\x92", "2", "=", "(", "=", "ans+1", "="};
    sweep_scientific(first, sizeof first / sizeof first[0]);

    /* starting a calculator can fail at any allocation, and must then say so and leave nothing behind */
    for (long k = 1; k <= 10; k++) {
        for (int onwards = 0; onwards < 2; onwards++) {
            Standard s;
            Scientific sc;
            History h;
            history_init(&h);
            calc_fail_allocation(k, onwards);
            bool std_ok = std_init(&s, &h);
            bool sci_ok = sci_init(&sc, &h);
            calc_fail_allocation(0, false);
            checks++;
            if (std_ok) std_free(&s);
            if (sci_ok) sci_free(&sc);
            CHECK(!std_ok || num_err(&s.acc) == CALC_OK);
        }
    }
    CHECK(sweep_points > 5000);
}

int im_main(void) {
    CHECK(engine_version() == 0);
    calc_set_memory_limit(256u << 20);     /* nothing here needs more; a runaway fails instead of eating the machine */
    test_big();
    test_numbers();
    test_standard();
    test_history();
    test_reference_values();
    test_expressions();
    test_scientific_state();
    test_shifts();
    test_programmer();
    test_units();
    test_limits();
    test_state_machines_bounded();
    test_review_regressions();
    test_allocation_failure();
    say("engine tests: ");
    say_number((uint64_t)checks);
    say(" checks, ");
    say_number((uint64_t)failures);
    say(" failed\n");
    return failures ? 1 : 0;
}
