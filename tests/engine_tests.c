/* Engine tests: a Windows console program. It prints each failed check with its line
 * and exits non-zero when any failed.
 *
 * The reference values for the scientific functions come from mpmath 1.4.1 at 1400
 * digits (the 1e300 arguments need that many to be exact), rounded to 32 significant
 * digits and written the way the engine prints them. The generator is the short
 * Python script reproduced in the comment above reference_table. */
#include <impossible/base.h>
#include <impossible/thread.h>
#include <stdatomic.h>
#include "engine.h"
#include "store.h"
#include "../engine/text.h"
#include "guide_fixture.h"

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
    history_clear(&h);
    return out;
}

/* The examples of docs/guide/standard.md, pressed on the keys that carry these labels. A number is typed digit by digit. */
static void test_guide(void) {
    static const struct {
        const char *keys, *shown;
    } examples[] = {GUIDE_EXAMPLES};
    for (size_t i = 0; i < sizeof examples / sizeof examples[0]; i++) {
        Standard s;
        CHECK(std_init(&s, NULL));
        for (const char *at = examples[i].keys; *at; at += *at == '\n') {
            char label[16] = {0};
            size_t length = 0;
            bool number = *at == '.' || (*at >= '0' && *at <= '9' && at[1] != '/');
            while (*at && *at != '\n' && length + 1 < sizeof label && !(number && length)) label[length++] = *at++;
            int key = -1;
            for (int k = 0; k < pad_count(PAD_STD); k++)
                if (txt_eq(pad_key(PAD_STD, k)->label, label)) key = k;
            if (key < 0 && txt_eq(label, "Backspace")) key = pad_input(PAD_STD, false, 8, 0);
            CHECK_TEXT(key < 0 ? "no such key" : label, label);
            if (key < 0) break;
            /* A pale key does nothing in the window, as calculator_enabled() of src/standard.c has it. */
            int does = pad_key(PAD_STD, key)->action;
            bool pale = does == STD_KEY_MC || does == STD_KEY_MR ? !std_has_memory(&s) : false;
            if (s.error && does != STD_KEY_MC)
                pale = does > STD_KEY_POINT && does != STD_KEY_BACKSPACE && does != STD_KEY_CE && does != STD_KEY_C;
            CHECK_TEXT(pale ? "a pale key" : label, label);
            CHECK(pad_standard(&s, key));
        }
        /* src/standard.c draws a leading minus as U+2212, matching design/SPEC.md. */
        const char *raw = std_display(&s);
        char shown[256];
        if (raw[0] == '-') {
            shown[0] = '\xe2';
            shown[1] = '\x88';
            shown[2] = '\x92';
            txt_set(shown + 3, sizeof shown - 3, raw + 1);
        } else {
            txt_set(shown, sizeof shown, raw);
        }
        CHECK_TEXT(shown, examples[i].shown);
        std_free(&s);
    }
}

/* docs/guide/keys.md names every input that presses a button of Standard, and no input that does not. */
static void test_guide_keys(void) {
    static const struct {
        bool text;
        uint32_t code, mods;
        const char *label;
    } keys[] = {GUIDE_KEYS};
    for (int text = 0; text < 2; text++)
        for (uint32_t code = 0; code < 256; code++)
            for (uint32_t mods = 0; mods < 8; mods++) {
                const PadKey *key = pad_key(PAD_STD, pad_input(PAD_STD, text, code, mods));
                const char *told = "";
                for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
                    if (keys[i].text == (text != 0) && keys[i].code == code && keys[i].mods == mods) told = keys[i].label;
                CHECK_TEXT(key ? key->label : "", told);
            }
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
    history_clear(&h);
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
        {"1/0=", "Cannot divide by zero"}, {"0/0=", "Result is undefined"}, {"0i", "Cannot divide by zero"},
        {"9nv", "Invalid input"}, {"5/0=3", "3"}, {"5/0=C", "0"}, {"5/0=+7=", "7"}, {"5/0=.", "0."},
        {"1/0=+", "Cannot divide by zero"},  /* operators do nothing in the error state */
        {"1/0=<", "0"},
        {"200+10%", "20"}, {"200+10%=", "220"}, {"200-10%=", "180"}, {"50*10%", "0.1"}, {"50*10%=", "5"}, {"5%", "0"},
        {"123<<", "1"}, {"5<", "0"}, {"<", "0"}, {"12.5<", "12."}, {"12.5<<", "12"}, {"7n<", "0"}, {"123<<<<", "0"},
        {"007", "7"}, {".5", "0.5"}, {"1.2.3", "1.23"}, {"0.0", "0.0"}, {"0.1+0.2-0.3=", "0"}, {"-", "0"},
        {"12E", "0"}, {"5+12E3=", "8"}, {"12+3C", "0"}, {"12+3C4=", "4"},
        {"100m200+300=R", "100"}, {"100mZR", "100"}, {"100m40uR", "60"}, {"100m40pR", "140"}, {"2m3*R=", "6"}, {"5mpR", "10"},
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
    CHECK_TEXT(typed_expression("0/0="), "0 ÷ 0 =");
    CHECK_TEXT(typed_expression("7/0+"), "7 ÷ 0 =");
    CHECK_TEXT(typed_expression("0i"), "1/(0)");
    CHECK_TEXT(typed_expression("9nv"), "√(-9)");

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

    /* A disabled recall cannot replace the display after clearing memory. */
    CHECK(std_init(&s,&h));
    press(&s,"7mZ");
    CHECK(!pad_standard(&s,1));
    CHECK_TEXT(s.display,"7");
    std_free(&s);

    /* memory indicator and value */
    CHECK(std_init(&s, &h));
    CHECK(!std_has_memory(&s));
    press(&s, "100m");
    CHECK(std_has_memory(&s));
    CHECK_TEXT(text_of(memory_get(s.memory, 0)), "100");
    press(&s, "200+300=R");
    CHECK_TEXT(std_display(&s), "100");
    press(&s, "p");
    CHECK_TEXT(text_of(memory_get(s.memory, 0)), "200");
    press(&s, "Z");
    CHECK(!std_has_memory(&s));
    std_free(&s);

    /* history */
    history_clear(&h);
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
    history_clear(&h);
}

static void prog_press(Prog *p, const char *keys);

static void test_recording(History *h) {
    Standard s;
    Scientific sc;
    Prog p;
    CHECK(std_init(&s, h) && sci_init(&sc, h, s.memory));
    prog_init(&p, h);
    prog_set_bits(&p, 8);
    prog_set_signed(&p, true);
    prog_set_base(&p, 16);
    prog_press(&p, "FE+1");
    Prog before = p;
    History snapshot = *h;
    calc_fail_allocation(1, true);
    CHECK(prog_key(&p, PROG_KEY_EQUALS) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK(!memcmp(&before, &p, sizeof p) && !memcmp(h, &snapshot, sizeof *h));
    CHECK(prog_key(&p, PROG_KEY_EQUALS) == CALC_OK);
    const HistoryEntry *word = history_get(h, 0);
    CHECK(word && word->mode == HISTORY_PROGRAMMER && word->word.value == 255);
    prog_set_bits(&p, 64);
    prog_set_signed(&p, false);
    prog_set_base(&p, 10);
    HistoryEntry invalid = *word;
    invalid.word.base = 3;
    CHECK(!prog_recall(&p, &invalid));
    CHECK(prog_recall(&p, word));
    CHECK(p.value == 255 && p.bits == 8 && p.base == 16 && p.is_signed);
    CHECK_TEXT(p.display, "FF");
    CHECK_TEXT(word->expression, "FE + 1");

    press(&s, "1/3");
    calc_fail_allocation(0, false);
    CHECK(!std_key(&s, STD_KEY_EQUALS));
    long last = calc_allocation_count();
    press(&s, "C1/3");
    Standard saved = s;
    snapshot = *h;
    calc_fail_allocation(last, true);
    CHECK(std_key(&s, STD_KEY_EQUALS) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK(!memcmp(&s, &saved, sizeof s) && !memcmp(h, &snapshot, sizeof *h));
    CHECK(!std_key(&s, STD_KEY_EQUALS));
    const HistoryEntry *a = history_get(h, 0);
    CHECK(a && a->mode == HISTORY_STANDARD);
    press(&s, "C8+2=");
    CHECK(std_paste(&s, &a->exact) == CALC_OK);
    press(&s, "*3=");
    CHECK_TEXT(s.display, "1");
    CHECK(num_is_integer(&s.cur));

    char expression[SCI_MAX_EXPRESSION + 1];
    memset(expression, ' ', sizeof expression);
    txt_set(expression + SCI_MAX_EXPRESSION - 3, 4, "1/3");
    sci_insert(&sc, expression);
    calc_fail_allocation(0, false);
    CHECK(!sci_equals(&sc));
    last = calc_allocation_count();
    sci_clear(&sc);
    sci_insert(&sc, expression);
    Scientific saved_sc = sc;
    snapshot = *h;
    calc_fail_allocation(last, true);
    CHECK(sci_equals(&sc) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK(!memcmp(&sc, &saved_sc, sizeof sc) && !memcmp(h, &snapshot, sizeof *h));
    CHECK(sci_equals(&sc) == CALC_OK);
    const HistoryEntry *b = history_get(h, 0);
    CHECK(b && b->mode == HISTORY_SCIENTIFIC);
    CHECK_TEXT(b->expression, expression);
    Num again = expr_eval(b->expression, txt_len(b->expression), ANGLE_DEG, NULL);
    CHECK(order_num(&again, &b->exact) == 0);
    num_free(&again);
    sci_clear(&sc);
    sci_insert(&sc, "8+2");
    CHECK(!sci_equals(&sc) && !sci_recall(&sc, &b->exact));
    sci_insert(&sc, "*3");
    CHECK(!sci_equals(&sc) && num_is_integer(&sc.ans));
    CHECK_TEXT(sc.display, "1");

    sci_clear(&sc);
    sci_insert(&sc, "2+3");
    CHECK(!sci_equals(&sc));
    sci_insert(&sc, "*4");
    CHECK(!sci_equals(&sc));
    const HistoryEntry *saved_ans = history_get(h, 0);
    sci_insert(&sc, "sin(30)");
    CHECK(!sci_equals(&sc));
    const HistoryEntry *degrees = history_get(h, 0);
    sci_set_angle(&sc, ANGLE_RAD);
    sci_insert(&sc, "7");
    CHECK(!sci_equals(&sc));
    calc_fail_allocation(1, true);
    CHECK(sci_recall_expression(&sc, saved_ans) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK(sc.angle == ANGLE_RAD);
    CHECK_TEXT(sc.display, "7");
    CHECK(!sci_recall_expression(&sc, saved_ans) && !sci_equals(&sc));
    CHECK_TEXT(sc.display, "20");
    sci_set_angle(&sc, ANGLE_RAD);
    CHECK(!sci_recall_expression(&sc, degrees) && sc.angle == ANGLE_DEG);
    sc.text[4] = '9';
    CHECK(!sci_equals(&sc));
    CHECK_TEXT(sc.display, "1");
    CHECK_TEXT(degrees->expression, "sin(30)");
    press(&s, "C2x+1=");
    CHECK_TEXT(history_get(h,0)->expression, "sqr(2) + 1");
    press(&s, "C2x+-3x=");
    CHECK_TEXT(history_get(h,0)->expression, "sqr(2) - sqr(3)");
    CHECK_TEXT(s.display, "-5");
    press(&s, "C2+1");
    for (int i = 0; i < 20; i++)
        press(&s, "x");
    press(&s, "=");
    CHECK_TEXT(s.display, "3");
    CHECK(txt_len(history_get(h, 0)->expression) == 105);
    press(&s, "C1");
    for (int i = 0; i < 184; i++)
        CHECK(std_key(&s, STD_KEY_SQUARE) == CALC_OK);
    saved = s;
    CHECK(std_key(&s, STD_KEY_SQUARE) == CALC_OVERFLOW && !memcmp(&s, &saved, sizeof s));
    prog_press(&p, "c1/0");
    CHECK(prog_key(&p, PROG_KEY_ADD) == CALC_DIV_ZERO);
    prog_press(&p, "c1/0");
    CHECK(prog_key(&p, PROG_KEY_EQUALS) == CALC_DIV_ZERO);
    CHECK(history_count(h) == 1000);
    history_set_enabled(h, false);
    CHECK(!history_count(h) && !history_get(h, 0));
    for (int enabled = 0; enabled <= 1; enabled++) {
        if (enabled) history_set_enabled(h, true);
        CHECK(history_count(h) == 0);
        press(&s, "C4+5=");
        CHECK_TEXT(s.display, "9");
        sci_clear(&sc);
        sci_insert(&sc, "6*2");
        CHECK(!sci_equals(&sc));
        CHECK_TEXT(sc.display, "12");
        prog_press(&p, "c1+2=");
        CHECK_TEXT(p.display, "3");
        CHECK(history_count(h) == (enabled ? 3u : 0u));
    }
    CHECK(history_get(h, 0)->mode == HISTORY_PROGRAMMER && history_get(h, 1)->mode == HISTORY_SCIENTIFIC &&
          history_get(h, 2)->mode == HISTORY_STANDARD);
    sci_free(&sc);
    std_free(&s);
}

static int model_record(History *h, uint32_t n) {
    char name[24];
    txt_from_u64(name, sizeof name, n);
    if (n % 3 == 2) return history_add_word(h, name, name, (HistoryWord){n, 10, 32, true});
    Num x = num_from_i64(n);
    int err = n % 3 ? history_add_scientific(h, name, name, &x, &x, ANGLE_RAD)
                    : history_add(h, HISTORY_STANDARD, name, name, &x);
    num_free(&x);
    return err;
}

static bool model_matches(const HistoryEntry *entry, uint32_t n) {
    char name[24];
    txt_from_u64(name, sizeof name, n);
    if (!entry || entry->mode != (HistoryMode)(n % 3) || !txt_eq(entry->expression, name) ||
        !txt_eq(entry->result, name))
        return false;
    if (n % 3 == 2)
        return entry->word.value == n && entry->word.base == 10 && entry->word.bits == 32 &&
               entry->word.is_signed;
    int64_t v;
    if (n % 3 == 1 && (entry->angle != ANGLE_RAD || !num_to_i64(&entry->previous, &v) || v != n))
        return false;
    return num_to_i64(&entry->exact, &v) && v == n;
}

static void test_history(void) {
    CHECK(HISTORY_CAPACITY == 1000);
    if (HISTORY_CAPACITY != 1000) return; /* Later checks inspect slot 999. */
    History h;
    history_init(&h);
    CHECK(!history_count(&h) && !history_get(&h, 0) && !history_remove(&h, 0));
    uint32_t model[1000], seed = 47;
    char name[24];
    for (uint32_t i = 1; i <= 3 * HISTORY_CAPACITY + 11; i++) {
        History previous = h;
        CHECK(!model_record(&h, i));
        uint32_t changed = 0;
        for (int j = 0; j < HISTORY_CAPACITY; j++)
            if (previous.items[j] != h.items[j]) changed++;
        CHECK(changed == 1);
        CHECK(history_count(&h) == (i < 1000 ? i : 1000));
        if (i == 1001) CHECK_TEXT(history_get(&h, 999)->expression, "2");
    }
    for (uint32_t j = 0; j < 1000; j++) {
        model[j] = 3011 - j;
        txt_from_u64(name, sizeof name, model[j]);
        CHECK_TEXT(history_get(&h, j)->expression, name);
        CHECK_TEXT(history_get(&h, j)->result, name);
    }
    for (uint32_t step = 0; step < 1003; step++) {
        seed = seed * 1664525u + 1013904223u;
        uint32_t drop = step == 0 ? 0 : step == 1 ? 500 : step == 2 ? 999 : seed % 1000;
        CHECK(!history_remove(&h, 1000) && !history_remove(&h, UINT32_MAX));
        CHECK(history_remove(&h, drop) && history_count(&h) == 999);
        for (uint32_t j = drop; j < 999; j++)
            model[j] = model[j + 1];
        for (uint32_t j = 0; j < 999; j++) {
            const HistoryEntry *entry = history_get(&h, j);
            if (!model_matches(entry, model[j])) {
                CHECK(false);
                break;
            }
        }
        CHECK(!history_get(&h, 999));
        for (int j = 999; j > 0; j--)
            model[j] = model[j - 1];
        model[0] = 4000 + step;
        CHECK(!model_record(&h, model[0]));
    }
    History previous = h;
    Num v = num_from_i64(7);
    char too_long[HISTORY_EXPR_MAX + 1];
    memset(too_long, '7', HISTORY_EXPR_MAX);
    too_long[HISTORY_EXPR_MAX] = 0;
    CHECK(history_add(&h, HISTORY_STANDARD, too_long, "7", &v) == CALC_OVERFLOW);
    CHECK(history_add(&h, HISTORY_STANDARD, "7", too_long, &v) == CALC_OVERFLOW);
    CHECK(!memcmp(&previous, &h, sizeof h));
    for (long fail = 1; fail <= 3; fail++) {
        calc_fail_allocation(fail, true);
        int err = history_add(&h, HISTORY_STANDARD, "7", "7", &v);
        calc_fail_allocation(0, false);
        CHECK(err == CALC_MEMORY && !memcmp(&previous, &h, sizeof h));
    }
    CHECK(!history_add(&h, HISTORY_STANDARD, "7", "7", &v));
    num_free(&v);
    test_recording(&h);
    history_clear(&h);
    CHECK(!history_count(&h) && !history_get(&h, 0));
}

typedef struct {
    const char *expression;
    char angle; /* R radians, D degrees, G gradians */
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

/* Random and adversarial arguments around every axis: degrees and gradians as an axis plus or minus
 * a small offset (1e-2 down to 1e-600, either sign, axes from -4003 to 1001 quarter turns), radians as
 * decimal literals within 1e-8 to 1e-85 of a multiple of pi/2 (up to 1e15 quarter turns, with 2000000001
 * and 4000000001 written with the constant pi), and powers that only fit after rounding. Generated
 * with mpmath at 3000 digits (script genref3.py: the same rounding as above), pi being the constant's
 * 100 digits where an expression uses it. */
static const Reference axis_table[] = {
    {"tan(90090-3.7e-179)", 'D', "1.5485345814346573209945447247055e+180"},
    {"sin(-2.5e-192)", 'D', "-4.3633231299858239423092269212215e-194"},
    {"tan(1170+1e-436)", 'D', "-5.7295779513082320876798154814105e+437"},
    {"cos(180+1.0000001e-56)", 'D', "-1"},
    {"sin(-180-1.0000001e-336)", 'D', "1.7453294265272547763566484608577e-338"},
    {"tan(-1e-484)", 'D', "-1.7453292519943295769236907684886e-486"},
    {"tan(-90+6.4321e-490)", 'D', "-8.9077874276025436291099570613183e+490"},
    {"cos(-6.4321e-421)", 'D', "1"},
    {"cos(-450-7e-431)", 'D', "-1.221730476396030703846583537942e-432"},
    {"tan(-1890+7e-526)", 'D', "-8.1851113590117601252568792591579e+526"},
    {"sin(-450-9.99e-308)", 'D', "-1"},
    {"cos(-1.0000001e-406)", 'D', "1"},
    {"cos(1170+9.99e-17)", 'D', "-1.7435839227423352473467670777201e-18"},
    {"tan(-360270-1.0000001e-516)", 'D', "5.7295773783504942526303902183715e+517"},
    {"sin(1170-1.0000001e-193)", 'D', "1"},
    {"tan(1170-2.5e-574)", 'D', "2.2918311805232928350719261925642e+575"},
    {"tan(1170+6.4321e-418)", 'D', "-8.9077874276025436291099570613183e+418"},
    {"tan(6.4321e-267)", 'D', "1.1226132281752727271730871391996e-268"},
    {"cos(-7e-245)", 'D', "1"},
    {"cos(90-9.99e-532)", 'D', "1.7435839227423352473467670777201e-533"},
    {"cos(270+7e-448)", 'D', "1.221730476396030703846583537942e-449"},
    {"cos(1170+1.0000001e-20)", 'D', "-1.7453294265272547763566484608577e-22"},
    {"sin(-90+6.4321e-510)", 'D', "-1"},
    {"sin(-90+1e-342)", 'D', "-1"},
    {"cos(270-3.7e-208)", 'D', "-6.4577182323790194346176558434079e-210"},
    {"cos(-90+2.5e-344)", 'D', "4.3633231299858239423092269212215e-346"},
    {"cos(90090-9.99e-25)", 'D', "1.7435839227423352473467670777201e-26"},
    {"cos(-180-3.7e-333)", 'D', "-1"},
    {"cos(630+7e-371)", 'D', "1.221730476396030703846583537942e-372"},
    {"tan(90090+1e-420)", 'D', "-5.7295779513082320876798154814105e+421"},
    {"sin(-450+9.99e-132)", 'D', "-1"},
    {"tan(-180+9.99e-520)", 'D', "1.7435839227423352473467670777201e-521"},
    {"sin(-450-9.99e-97)", 'D', "-1"},
    {"tan(-1890+3.7e-296)", 'D', "-1.5485345814346573209945447247055e+297"},
    {"cos(9.99e-222)", 'D', "1"},
    {"cos(630+1.0000001e-124)", 'D', "1.7453294265272547763566484608577e-126"},
    {"tan(-360270-1.0000001e-216)", 'D', "5.7295773783504942526303902183715e+217"},
    {"cos(180+6.4321e-299)", 'D', "-1"},
    {"cos(-450+3.7e-589)", 'D', "6.4577182323790194346176558434079e-591"},
    {"tan(90-7e-151)", 'D', "8.1851113590117601252568792591579e+151"},
    {"tan(180-7e-230)", 'D', "-1.221730476396030703846583537942e-231"},
    {"sin(360-9.99e-312)", 'D', "-1.7435839227423352473467670777201e-313"},
    {"tan(-180-7e-414)", 'D', "-1.221730476396030703846583537942e-415"},
    {"sin(180+1e-273)", 'D', "-1.7453292519943295769236907684886e-275"},
    {"sin(270+1.0000001e-185)", 'D', "-1"},
    {"tan(3.7e-431)", 'D', "6.4577182323790194346176558434079e-433"},
    {"tan(-1e-205)", 'D', "-1.7453292519943295769236907684886e-207"},
    {"sin(-90-1.0000001e-372)", 'D', "-1"},
    {"cos(6.4321e-30)", 'D', "1"},
    {"tan(360+2.5e-339)", 'D', "4.3633231299858239423092269212215e-341"},
    {"cos(180+1e-240)", 'D', "-1"},
    {"tan(90+6.4321e-397)", 'D', "-8.9077874276025436291099570613183e+397"},
    {"sin(270+2.5e-269)", 'D', "-1"},
    {"cos(270-6.4321e-58)", 'D', "-1.1226132281752727271730871391996e-59"},
    {"tan(6.4321e-364)", 'D', "1.1226132281752727271730871391996e-365"},
    {"tan(-450+2.5e-158)", 'D', "-2.2918311805232928350719261925642e+159"},
    {"tan(270-3.7e-589)", 'D', "1.5485345814346573209945447247055e+590"},
    {"tan(-180-2.5e-298)", 'D', "-4.3633231299858239423092269212215e-300"},
    {"sin(360-6.4321e-452)", 'D', "-1.1226132281752727271730871391996e-453"},
    {"sin(90090+1e-54)", 'D', "1"},
    {"tan(360-6.4321e-294)", 'D', "-1.1226132281752727271730871391996e-295"},
    {"cos(1.0000001e-67)", 'D', "1"},
    {"sin(630-1e-60)", 'D', "-1"},
    {"sin(180+1.0000001e-437)", 'D', "-1.7453294265272547763566484608577e-439"},
    {"tan(90090-7e-296)", 'D', "8.1851113590117601252568792591579e+296"},
    {"cos(180-7e-485)", 'D', "-1"},
    {"sin(-360270+6.4321e-327)", 'D', "1"},
    {"tan(-360270-3.7e-587)", 'D', "1.5485345814346573209945447247055e+588"},
    {"tan(1170+6.4321e-126)", 'D', "-8.9077874276025436291099570613183e+126"},
    {"sin(-90-7e-165)", 'D', "-1"},
    {"tan(180+7e-307)", 'D', "1.221730476396030703846583537942e-308"},
    {"sin(-180+1e-49)", 'D', "-1.7453292519943295769236907684886e-51"},
    {"sin(180-2.5e-481)", 'D', "4.3633231299858239423092269212215e-483"},
    {"sin(630+1e-210)", 'D', "-1"},
    {"sin(360-1e-400)", 'D', "-1.7453292519943295769236907684886e-402"},
    {"cos(90-1e-407)", 'D', "1.7453292519943295769236907684886e-409"},
    {"tan(-180-3.7e-376)", 'D', "-6.4577182323790194346176558434079e-378"},
    {"cos(1e-364)", 'D', "1"},
    {"tan(-450+6.4321e-173)", 'D', "-8.9077874276025436291099570613183e+173"},
    {"tan(-90-1.0000001e-398)", 'D', "5.7295773783504942526303902183715e+399"},
    {"sin(180+1e-202)", 'D', "-1.7453292519943295769236907684886e-204"},
    {"tan(-1890+1e-457)", 'D', "-5.7295779513082320876798154814105e+458"},
    {"cos(630-1.0000001e-170)", 'D', "-1.7453294265272547763566484608577e-172"},
    {"tan(-90+6.4321e-405)", 'D', "-8.9077874276025436291099570613183e+405"},
    {"sin(-90+6.4321e-481)", 'D', "-1"},
    {"cos(630-3.7e-196)", 'D', "-6.4577182323790194346176558434079e-198"},
    {"cos(-360270-7e-39)", 'D', "1.221730476396030703846583537942e-40"},
    {"sin(360-3.7e-387)", 'D', "-6.4577182323790194346176558434079e-389"},
    {"cos(630+9.99e-345)", 'D', "1.7435839227423352473467670777201e-346"},
    {"sin(90090+1e-144)", 'D', "1"},
    {"sin(-1.0000001e-286)", 'D', "-1.7453294265272547763566484608577e-288"},
    {"cos(270+1e-132)", 'D', "1.7453292519943295769236907684886e-134"},
    {"tan(-1890+6.4321e-214)", 'D', "-8.9077874276025436291099570613183e+214"},
    {"sin(630+3.7e-191)", 'D', "-1"},
    {"tan(270+9.99e-42)", 'D', "-5.7353132645728048925723878692798e+42"},
    {"tan(270+3.7e-493)", 'D', "-1.5485345814346573209945447247055e+494"},
    {"sin(-1890+3.7e-475)", 'D', "-1"},
    {"cos(-9.99e-140)", 'D', "1"},
    {"sin(-180-9.99e-386)", 'D', "1.7435839227423352473467670777201e-387"},
    {"tan(-450+7e-431)", 'D', "-8.1851113590117601252568792591579e+431"},
    {"tan(-450+1e-549)", 'D', "-5.7295779513082320876798154814105e+550"},
    {"tan(1170-6.4321e-456)", 'D', "8.9077874276025436291099570613183e+456"},
    {"tan(180-1.0000001e-420)", 'D', "-1.7453294265272547763566484608577e-422"},
    {"cos(-3.7e-581)", 'D', "1"},
    {"tan(1170-3.7e-598)", 'D', "1.5485345814346573209945447247055e+599"},
    {"tan(360+1e-287)", 'D', "1.7453292519943295769236907684886e-289"},
    {"tan(-1e-350)", 'D', "-1.7453292519943295769236907684886e-352"},
    {"sin(90+1.0000001e-218)", 'D', "1"},
    {"cos(-90+1.0000001e-555)", 'D', "1.7453294265272547763566484608577e-557"},
    {"tan(-450+1.0000001e-160)", 'D', "-5.7295773783504942526303902183715e+161"},
    {"sin(1300+6.4321e-269)", 'G', "1"},
    {"sin(-400300-1e-266)", 'G', "1"},
    {"tan(300+2.5e-82)", 'G', "-2.5464790894703253723021402139602e+83"},
    {"tan(-2100+9.99e-90)", 'G', "-6.3725702939697832139693198547553e+90"},
    {"cos(-9.99e-421)", 'G', "1"},
    {"cos(-500-2.5e-82)", 'G', "-3.9269908169872415480783042290994e-84"},
    {"tan(400-1.0000001e-137)", 'G', "-1.5707964838745292987209836147719e-139"},
    {"cos(-1.0000001e-121)", 'G', "1"},
    {"tan(100100-3.7e-177)", 'G', "1.7205939793718414677717163607839e+178"},
    {"cos(-400300+3.7e-291)", 'G', "-5.8119464091411174911558902590671e-293"},
    {"tan(1300-9.99e-98)", 'G', "6.3725702939697832139693198547553e+98"},
    {"tan(-2100-1.0000001e-377)", 'G', "6.3661970870561047251448780204128e+378"},
    {"cos(-200-1e-37)", 'G', "-1"},
    {"sin(-1.0000001e-599)", 'G', "-1.5707964838745292987209836147719e-601"},
    {"cos(200+1e-95)", 'G', "-1"},
    {"tan(1300+1.0000001e-47)", 'G', "-6.3661970870561047251448780204128e+48"},
    {"sin(100-6.4321e-55)", 'G', "1"},
    {"sin(-2.5e-489)", 'G', "-3.9269908169872415480783042290994e-491"},
    {"tan(400+1e-280)", 'G', "1.5707963267948966192313216916398e-282"},
    {"sin(-500+9.99e-177)", 'G', "-1"},
    {"sin(-2100-3.7e-28)", 'G', "-1"},
    {"tan(3.7e-110)", 'G', "5.8119464091411174911558902590671e-112"},
    {"cos(1e-193)", 'G', "1"},
    {"tan(1300+1.0000001e-219)", 'G', "-6.3661970870561047251448780204128e+220"},
    {"cos(100+6.4321e-263)", 'G', "-1.0103519053577454544557784252796e-264"},
    {"cos(400+1.0000001e-73)", 'G', "1"},
    {"tan(-400300+3.7e-518)", 'G', "-1.7205939793718414677717163607839e+519"},
    {"tan(100100-1e-415)", 'G', "6.3661977236758134307553505349006e+416"},
    {"tan(-500-9.99e-479)", 'G', "6.3725702939697832139693198547553e+479"},
    {"tan(3.7e-277)", 'G', "5.8119464091411174911558902590671e-279"},
    {"cos(100+7e-306)", 'G', "-1.0995574287564276334619251841478e-307"},
    {"sin(-400300+7e-225)", 'G', "1"},
    {"tan(300+9.99e-453)", 'G', "-6.3725702939697832139693198547553e+453"},
    {"tan(200+1e-427)", 'G', "1.5707963267948966192313216916398e-429"},
    {"cos(100100+3.7e-50)", 'G', "-5.8119464091411174911558902590671e-52"},
    {"tan(-500-3.7e-271)", 'G', "1.7205939793718414677717163607839e+272"},
    {"sin(2.5e-314)", 'G', "3.9269908169872415480783042290994e-316"},
    {"sin(-6.4321e-240)", 'G', "-1.0103519053577454544557784252796e-241"},
    {"tan(-400300+1e-166)", 'G', "-6.3661977236758134307553505349006e+167"},
    {"sin(400-2.5e-262)", 'G', "-3.9269908169872415480783042290994e-264"},
    {"cos(1.0000001e-114)", 'G', "1"},
    {"sin(-400300-9.99e-495)", 'G', "1"},
    {"sin(-2100-3.7e-388)", 'G', "-1"},
    {"cos(200-9.99e-129)", 'G', "-1"},
    {"tan(700+2.5e-520)", 'G', "-2.5464790894703253723021402139602e+521"},
    {"sin(300-1e-209)", 'G', "-1"},
    {"cos(400+2.5e-343)", 'G', "1"},
    {"cos(-500-2.5e-175)", 'G', "-3.9269908169872415480783042290994e-177"},
    {"cos(-400300+1.0000001e-44)", 'G', "-1.5707964838745292987209836147719e-46"},
    {"sin(-100+1e-34)", 'G', "-1"},
    {"cos(100+1e-200)", 'G', "-1.5707963267948966192313216916398e-202"},
    {"sin(-100-6.4321e-216)", 'G', "-1"},
    {"cos(300+9.99e-459)", 'G', "1.5692255304681017226120903699481e-460"},
    {"cos(100-9.99e-475)", 'G', "1.5692255304681017226120903699481e-476"},
    {"sin(-2100+9.99e-475)", 'G', "-1"},
    {"tan(1300-1.0000001e-326)", 'G', "6.3661970870561047251448780204128e+327"},
    {"tan(2.5e-419)", 'G', "3.9269908169872415480783042290994e-421"},
    {"sin(2.5e-429)", 'G', "3.9269908169872415480783042290994e-431"},
    {"tan(-200+6.4321e-466)", 'G', "1.0103519053577454544557784252796e-467"},
    {"tan(-200+2.5e-541)", 'G', "3.9269908169872415480783042290994e-543"},
    {"tan(-100+2.5e-579)", 'G', "-2.5464790894703253723021402139602e+580"},
    {"cos(-200-1.0000001e-150)", 'G', "-1"},
    {"cos(-100+2.5e-488)", 'G', "3.9269908169872415480783042290994e-490"},
    {"cos(-2100+2.5e-126)", 'G', "3.9269908169872415480783042290994e-128"},
    {"tan(1300-3.7e-269)", 'G', "1.7205939793718414677717163607839e+270"},
    {"cos(-500-9.99e-57)", 'G', "-1.5692255304681017226120903699481e-58"},
    {"sin(100100+7e-49)", 'G', "1"},
    {"tan(100100+6.4321e-363)", 'G', "-9.8975415862250484767888411792425e+363"},
    {"tan(-2100-7e-474)", 'G', "9.0945681766797334725076436212865e+474"},
    {"sin(300-7e-581)", 'G', "-1"},
    {"tan(6.4321e-78)", 'G', "1.0103519053577454544557784252796e-79"},
    {"tan(6.4321e-389)", 'G', "1.0103519053577454544557784252796e-390"},
    {"sin(1300-6.4321e-42)", 'G', "1"},
    {"sin(200+1e-589)", 'G', "-1.5707963267948966192313216916398e-591"},
    {"cos(-200-3.7e-548)", 'G', "-1"},
    {"sin(-200+9.99e-266)", 'G', "-1.5692255304681017226120903699481e-267"},
    {"sin(-400300-1.0000001e-491)", 'G', "1"},
    {"sin(100100+6.4321e-284)", 'G', "1"},
    {"sin(200-3.7e-351)", 'G', "5.8119464091411174911558902590671e-353"},
    {"tan(-2.5e-600)", 'G', "-3.9269908169872415480783042290994e-602"},
    {"tan(193924.231320790757023822050763077154035722872684626532117141379793976891127235)", 'R', "-1.0906731133369871820237240203708e-73"},
    {"tan(3.1415926535897932384626433832795028841971693993751)", 'R', "-5.8209749445923078164062862089986e-51"},
    {"sin(-1570.7963267948966192313216916397514420985847)", 'R', "-3.124470895125277038460917968569e-43"},
    {"tan(-1570.79632679489661923132169163975144209858469968755291048747229615390820314310449931)", 'R', "4.0174126710585339910740432566412e-81"},
    {"cos(-1.570796326795)", 'R', "-1.0338076867830836024855790123115e-13"},
    {"sin(155.50883635269476530390084747233539276775988526906773813825975731923691211)", 'R', "-1"},
    {"sin(-1570.796326794896619231322)", 'R', "-3.0836024855790141530031244708951e-22"},
    {"cos(1570796337.790470906795598026259003283576844794377645808300342669566214276220461921316)", 'R', "2.5109213081957731151621880584054e-76"},
    {"cos(10.995574287564276334619251841)", 'R', "-4.7826009469009289781287037341231e-28"},
    {"sin(4.712388980384689858)", 'R', "-1"},
    {"tan(-3141592655.16058956525754000251082457583692084147369052066249750279528870)", 'R', "-4.0981638065342029158946949285187e+62"},
    {"sin(1570796337.790470906795598026259003283576844794377645808300342669566214276220461921316)", 'R', "-1"},
    {"tan(157079632.67948966192313216916397514420985846996875529104874722961539)", 'R', "-8.203143104499314017412671058534e-61"},
    {"tan(-15.7079632679489661923132169163975144209858469968755291049)", 'R', "-2.5277038460917968568955006859826e-56"},
    {"cos(193924.231320790757023822050763077154035722872684627)", 'R', "1"},
    {"tan(4.71238898038468985769396507491925432629575409906265873146241688846172)", 'R', "2.1694659620262912287788700892938e+68"},
    {"tan(-3.141592653589793238462643383279502884197169399)", 'R', "3.7510582097494459230781640628621e-46"},
    {"tan(-15.7079632679489661923132169)", 'R', "1.6397514420985846996875529104875e-26"},
    {"sin(3141592655.1605895652575400025108245758369208)", 'R', "1"},
    {"sin(-4.712388980384689857693965075)", 'R', "1"},
    {"tan(-155.5088363526947653039008474723353928)", 'R', "3.1017259347423041631796682208792e+34"},
    {"sin(7.8539816339744830961566084581987572104929234984377645524373614807695410157155224966)", 'R', "1"},
    {"cos(6.2831853071795865)", 'R', "1"},
    {"cos(-3141592655.1605895652575400025108245758369208)", 'R', "4.147369052066249750279528870244e-35"},
    {"sin(1570796337.790470906795598026259003283576844794377645808300342670)", 'R', "-1"},
    {"sin(193924.23132079075702382205076307715403572287268462653211714137979397689112724)", 'R', "4.8909326886663012817976275979629e-72"},
    {"cos(1570796326794898.190027648486536370673420276339438995009072171983706818690615)", 'R', "4.0065322222055577555784800848671e-61"},
    {"cos(-4.71238898038468985769396507491925432629575409906265873146)", 'R', "-2.4168884617246094293134979420522e-57"},
    {"tan(10.99557428756)", 'R', "233845124162.65339460493605632008"},
    {"sin(155.50883635)", 'R', "-0.99999999999999999636911997844609"},
    {"sin(-1570.79632679489661923132169163975144209858469968755291048747229615390820314310)", 'R', "4.4993140174126710585339910740433e-75"},
    {"cos(-4.712388980384689857693965)", 'R', "-7.4919254326295754099062658731462e-26"},
    {"tan(-1570796337.7904709067955980262590032835768447943776458083003426695662142762)", 'R', "-4.8871266024776027944433301057489e+64"},
    {"cos(-7.853981633974483096156608458198757210492923498437764552437361480769541016)", 'R', "-2.8447750342991293664470733004463e-73"},
    {"sin(10.995574287564276334619251841478260094690092897812870373412306073077357422001731)", 'R', "-1"},
    {"cos(-10.9955742875642763346)", 'R', "-1.925184147826009469009289781287e-20"},
    {"cos(-15.70796326794896619231321691639751442098584699688)", 'R', "-1"},
    {"sin(-3141592655.160589565257540002510824575836920841473690520662497502795288702440117201771139325)", 'R', "-1"},
    {"cos(10.995574287564276334619251841478)", 'R', "-2.6009469009289781287037341230607e-31"},
    {"sin(-1570796326794898.190027648486536370673420276339438995009072171983706818690615400653)", 'R', "-1"},
    {"sin(155.50883635269476530390084747233539276776)", 'R', "-1"},
    {"tan(10.995574287564276334619252)", 'R', "-6308283019082000393779238.4648368"},
    {"tan(3.14159265358979)", 'R', "-3.2384626433832795028841971694107e-15"},
    {"cos(-157079632.679489661923132169163975144209858469968755291049)", 'R', "1"},
    {"sin(-15.707963268)", 'R', "5.1033807686783083602463426518104e-11"},
    {"sin(15.7079632679489661923132169163975144209858469968755291048747229615391)", 'R', "-1.796856895500685982587328941466e-68"},
    {"tan(-3.141592653589793238462643383279502884197)", 'R', "1.6939937510582097494459230781641e-40"},
    {"sin(157079632.6794896619231321691639751442098584699687552910487472)", 'R', "-2.9615390820314310449931401741267e-53"},
    {"tan(-193924.231320790757023822050763077154036)", 'R', "-2.7712731537346788285862020602311e-34"},
    {"cos(193924.23132079075702382205076307715403572287268462653)", 'R', "1"},
    {"tan(10.99557428756427633461925184147826009469009289781287037341230607307735742200173149520)", 'R', "-5.3244980668654486321664181034296e+83"},
    {"sin(1570.7963267948966192313216916397514420985846996875529104874722961539082031431045)", 'R', "6.8598258732894146600892595674336e-79"},
    {"cos(-1570.79632679489661923132169163975144209858469968755291048747229615391)", 'R', "1"},
    {"tan(6.283185307180)", 'R', "4.135230747132334409942316292322e-13"},
    {"tan(157079632.679489661923132169163975144209858469968755291048747229615390820314310449931)", 'R', "-4.0174126710585339910740432566412e-76"},
    {"cos(-3.141592653589793238462643383279502884197)", 'R', "-1"},
    {"tan(-7.85398163397448309615660845819875721049292349843776455243736148076954101571552250)", 'R', "2.9155258995531363778101246714615e+80"},
    {"sin(-10.9955742875642763346192518414783)", 'R', "1"},
    {"cos(-3141592655.1605895652575400)", 'R', "2.5108245758369208414736905206625e-18"},
    {"sin(-1570796326794898.1900276484865363706734202763394389950090721719837068186906154006532222206)", 'R', "-1"},
    {"sin(-1570796326799.6090082117063814974454071735039540138487)", 'R', "1"},
    {"cos(155.5088363526947653039008474723353927677598852691)", 'R', "3.2261861740242680763087888832655e-47"},
    {"sin(1570796326799.6090082117063814974454071735039540138486645865349548853706200315662)", 'R', "-1"},
    {"cos(6.28318530717958647692528676655900577)", 'R', "1"},
    {"cos(-155.508836352694765303900847472335392767759885269067738138259757319236912111167345432)", 'R', "-8.7723854434794865116330282407474e-83"},
    {"tan(157079632.6794896619231321691639751442098584699687552910487472296153908203143104499314)", 'R', "-1.7412671058533991074043256641153e-78"},
    {"cos(-1570.79632679489661923)", 'R', "1"},
    {"sin(-10.995574287564276334619251841478260094690092897812870373412306073077357422002)", 'R', "1"},
    {"cos(157079632.67948966192313216916397514420985846996875529104874722961539082031431)", 'R', "1"},
    {"tan(4.71238898038468985769396507491925432629575409906265873146)", 'R', "4.1375513013390531110576509023643e+56"},
    {"tan(-6.28318530717958647692528676655900576839433879875021)", 'R', "1.6419498891846156328125724179973e-51"},
    {"sin(157079632.6794896619231321691639751442098584699687552910487472296153908203)", 'R', "-1.4310449931401741267105853399107e-65"},
    {"cos(-4.712388980384689857694)", 'R', "3.4925080745673704245900937341269e-23"},
    {"tan(15.7079632679489661923132169163975144)", 'R', "-2.0985846996875529104874722961539e-35"},
    {"cos(-10.995574287564276334619251841)", 'R', "-4.7826009469009289781287037341231e-28"},
    {"cos(-10.99557428756427633461925184)", 'R', "-1.4782600946900928978128703734123e-27"},
    {"cos(-10.99557428756427633462)", 'R', "7.4815852173990530990710218712963e-22"},
    {"tan(-193924.231320790757023822050763077154035722872684626532117141379793976891127)", 'R', "2.3510906731133369871820237240204e-70"},
    {"sin(-3141592655.1605895652575400025108245758369208414736905206624975027952887024)", 'R', "-1"},
    {"sin(-15.70796326794896619231321692)", 'R', "3.6024855790141530031244708951253e-27"},
    {"sin(157079632.679489661923132169163975144209858469968755291048747229615390820314310449931)", 'R', "-4.0174126710585339910740432566412e-76"},
    {"sin(3141592655.160589565257540002510825)", 'R', "1"},
    {"cos(-155.50883635269476530390084747233539276775988526906773813825975731923691211116735)", 'R', "4.5679122761455652051348836697176e-78"},
    {"cos(-7.8539816339744830961566084581987572104929234984377645524373614807695410157155224966)", 'R', "-2.9912936644707330044629783716794e-83"},
    {"cos(1570.79632679489661923132169163975144209858469968755291048747229615)", 'R', "1"},
    {"sin(-1570796326799.6090082117063814974454071735039540138486645865349548853706200315662239234)", 'R', "1"},
    {"cos(1570.79632679489661923132169163975)", 'R', "1"},
    {"cos(1.570796326794896619231321691639751442098584699687552910)", 'R', "4.8747229615390820314310449931402e-55"},
    {"cos(10.9955742875642763346192518414782600946900928978129)", 'R', "2.9626587693926922642577998268505e-50"},
    {"sin(155.508836352694765304)", 'R', "-1"},
    {"sin(3141592655.1605895652575400025108245758369208414736905206625)", 'R', "1"},
    {"cos(157079632.679489661923132169163975144210)", 'R', "1"},
    {"cos(15.7079632679489661923132169163975144209858469968755291048747229615390820314310449931)", 'R', "-1"},
    {"cos(1570796326799.609008211706381497445407173503954013848665)", 'R', "4.1346504511462937996843377607655e-43"},
    {"cos(1570796326794898.19002764848653637)", 'R', "6.7342027633943899500907217198371e-19"},
    {"tan(3141592655.1605895652575400025108245758369208414736905206624975027952887024401172018)", 'R', "-3.4649223834346447241416476333634e+73"},
    {"cos(1570796337.79047090679559802625900328357684479437764580830034266956621427622046192131574890787)", 'R', "8.19577311516218805840543879965e-85"},
    {"tan(155.50883635269476530390084747233539276775988526906773813825975731923691211117)", 'R', "-3.7670914176859583810428045928102e+74"},
    {"tan(4.71238898038468985769396507491925432629575409906265873146241688846172460942931349794)", 'R', "4.8727291550974400284573075577431e+83"},
    {"sin(-3141592655.160589565257540002510824575836920841473690520662497502795288702440117202)", 'R', "-1"},
    {"cos(-10.99557428756427633461925184147826009469009289781287037341230607307735742)", 'R', "-2.0017314951981218886974097379375e-72"},
    {"tan(-193924.23132079075702)", 'R', "3.8220507630771540357228726846451e-15"},
    {"sin(7.85398163397448309615660845819875721049292349843776455243736148077)", 'R', "1"},
    {"cos(-1570796326794898.1900276484865363706734202763394389950090721719837068186906)", 'R', "1.5400653222220555775557848008487e-59"},
    {"sin(7.85398163397448309615660845819875721)", 'R', "1"},
    {"sin(-10.995574287564276334619251841478260094690093)", 'R', "1"},
    {"tan(-1570.796326794896619231321691639751442098584699687552910487)", 'R', "4.7229615390820314310449931401741e-55"},
    {"tan(7.8539816339744830961566084581987572104929234984377645524373614807695410157155224966)", 'R', "-3.3430351953656673805130085430117e+82"},
    {"tan(2000000001*pi/2+1e-54)", 'R', "-1e+54"},
    {"sin(2000000001*pi/2+1e-54)", 'R', "1"},
    {"tan(2000000001*pi/2-1e-54)", 'R', "1e+54"},
    {"sin(2000000001*pi/2-1e-54)", 'R', "1"},
    {"tan(1*pi/2+1e-60)", 'R', "-1e+60"},
    {"sin(1*pi/2+1e-60)", 'R', "1"},
    {"tan(7*pi/2+3e-70)", 'R', "-3.3333333333333333333333333333326e+69"},
    {"sin(7*pi/2+3e-70)", 'R', "-1"},
    {"tan(4000000001*pi/2+1e-80)", 'R', "-9.9999999999642961730177661328769e+79"},
    {"sin(4000000001*pi/2+1e-80)", 'R', "1"},
    {"1.0001^8192", 'R', "2.2685912468226448269256098593436"},
    {"1.0001^-8192", 'R', "0.44080219448989990284280030164073"},
    {"0.9999^100000", 'R', "0.000045377233958961173094377338332962"},
    {"1.00000001^1000000000", 'R', "22026.464693483461651858702182745"},
    {"1.0000000000001^10000000000000", 'R', "2.7182818284589093212688645315497"},
    {"1.5^1000", 'R', "1.2338405969061734792274390994868e+176"},
    {"(-1.0001)^8193", 'R', "-2.2688181059473270914083024203295"},
    {"10-4e-31", 'R', "9.9999999999999999999999999999996"},
    {"100-4e-30", 'R', "99.999999999999999999999999999996"},
    {"1000-4e-29", 'R', "999.99999999999999999999999999996"},
    {"1-1e-35", 'R', "1"},
    {"1-4e-32", 'R', "0.99999999999999999999999999999996"},
    {"0.1-4e-33", 'R', "0.099999999999999999999999999999996"},
    {"99999999999999999999999999999999.4", 'R', "99999999999999999999999999999999"},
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
    check_references(axis_table, sizeof axis_table / sizeof axis_table[0]);
}

static void test_expressions(void) {
    static const char *const cases[][2] = {
        {"2+3*4", "14"}, {"(2+3)*4", "20"}, {"2^3^2", "512"}, {"-2^2", "-4"}, {"2^-2", "0.25"}, {"2*-3", "-6"}, {"--3", "3"}, {"+4", "4"},
        {"10-4-3", "3"}, {"100/10/5", "2"}, {"2^2^3", "256"}, {"10 mod 3", "1"}, {"-10 mod 3", "-1"}, {"10 MOD -3", "1"},
        {"5.5 mod 2", "1.5"}, {"10 mod 4", "2"}, {"50%", "0.5"}, {"200×50%", "100"}, {"(1+1)%", "0.02"},
        {"1e3", "1000"}, {"2e-3", "0.002"}, {"2.5E2", "250"}, {".5+.5", "1"},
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
    CHECK_TEXT(eval_with("sin(pi)", ANGLE_RAD, NULL), "0");           /* pi has 100 digits, so these are taken as exact */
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
    CHECK(sci_init(&s, &h, NULL));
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
    history_clear(&h);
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
    CHECK_TEXT(p.display, "-12");                         /* 8 overflowed (CALC_OVERFLOW), then 12 was negated */
    prog_press(&p, "c12n8");
    CHECK_TEXT(p.display, "-128");                        /* direct signed-minimum entry via negate during entry */
    prog_press(&p, "b");
    CHECK_TEXT(p.display, "-12");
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

    /* D01 T02 s17: base switch clears entering, overflow returns CALC_OVERFLOW, clear resets carry, prog_paste */
    {
        static const int bases[4] = {2, 8, 10, 16};
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) {
                if (i == j) continue;
                prog_init(&p, &h);
                prog_set_base(&p, bases[i]);
                prog_key(&p, PROG_KEY_1);
                prog_key(&p, PROG_KEY_0);
                prog_key(&p, PROG_KEY_ADD);
                bool saved_carry = true;
                p.carry = saved_carry;
                prog_key(&p, PROG_KEY_1);
                CHECK(p.entering);
                prog_set_base(&p, bases[j]);
                CHECK(!p.entering && p.base == bases[j] && p.pending == PROG_OP_ADD && p.carry == saved_carry);
                prog_key(&p, bases[j] == 16 ? PROG_KEY_A : PROG_KEY_1);
                CHECK(p.value == (uint64_t)(bases[j] == 16 ? 10 : 1));
            }
        }
        prog_init(&p, &h);
        prog_set_bits(&p, 8);
        prog_set_signed(&p, false);
        CHECK(prog_key(&p, PROG_KEY_2) == CALC_OK && prog_key(&p, PROG_KEY_5) == CALC_OK);
        CHECK(prog_key(&p, PROG_KEY_6) == CALC_OVERFLOW && p.value == 25 && !p.error);
        prog_set_signed(&p, true);
        prog_key(&p, PROG_KEY_CLEAR);
        CHECK(prog_key(&p, PROG_KEY_1) == CALC_OK && prog_key(&p, PROG_KEY_2) == CALC_OK);
        CHECK(prog_key(&p, PROG_KEY_8) == CALC_OVERFLOW && p.value == 12);
        CHECK(prog_key(&p, PROG_KEY_NEGATE) == CALC_OK && p.entering && p.value == 244);
        CHECK(prog_key(&p, PROG_KEY_8) == CALC_OK && p.value == 128);
        CHECK(prog_key(&p, PROG_KEY_9) == CALC_OVERFLOW && p.value == 128);
        CHECK(prog_key(&p, PROG_KEY_BACKSPACE) == CALC_OK && p.value == 244);

        /* Clear resets carry; CE preserves carry. */
        prog_init(&p, &h);
        prog_set_bits(&p, 8);
        prog_press(&p, "255+1=");
        CHECK(p.carry && p.value == 0);
        prog_key(&p, PROG_KEY_CE);
        CHECK(p.carry);
        prog_key(&p, PROG_KEY_RCL);
        prog_key(&p, PROG_KEY_1);
        prog_key(&p, PROG_KEY_EQUALS);
        CHECK(p.value == 1);
        prog_press(&p, "c255+1=");
        CHECK(p.carry);
        prog_key(&p, PROG_KEY_CLEAR);
        CHECK(!p.carry);
        prog_key(&p, PROG_KEY_RCL);
        prog_key(&p, PROG_KEY_1);
        prog_key(&p, PROG_KEY_EQUALS);
        CHECK(p.value == 0);

        /* prog_paste clears error, masks to width, and continues pending op / repeat equals. */
        prog_press(&p, "c5/0=");
        CHECK(p.error == CALC_DIV_ZERO);
        prog_paste(&p, 0x1234u);
        CHECK(!p.error && p.value == 0x34u && !p.entering && !p.after_op);
        prog_key(&p, PROG_KEY_ADD);
        prog_paste(&p, 0x0Cu);
        prog_key(&p, PROG_KEY_EQUALS);
        CHECK(p.value == 0x40u);
        prog_key(&p, PROG_KEY_EQUALS);
        CHECK(p.value == 0x4Cu);

        /* Word-size conversion updates value, acc, and last_operand. */
        prog_init(&p, &h);
        prog_set_bits(&p, 8);
        prog_set_signed(&p, true);
        prog_press(&p, "127~+127~"); /* acc = -128 (0x80), value = -128 */
        prog_set_bits(&p, 16);
        CHECK(p.acc == 0xFF80u && p.value == 0xFF80u);
        prog_key(&p, PROG_KEY_EQUALS);
        CHECK(p.value == 0xFF00u && p.last_operand == 0xFF80u);
        prog_set_bits(&p, 8);
        CHECK(p.value == 0x00u && p.last_operand == 0x80u);
        prog_set_signed(&p, false);
        prog_set_bits(&p, 16);
        CHECK(p.last_operand == 0x80u);

        /* Zero and oversized shift/rotate counts + INT_MIN / -1 across widths. */
        int widths[4] = {8, 16, 32, 64};
        for (int wi = 0; wi < 4; wi++) {
            int w = widths[wi];
            bool c = true;
            int e = 0;
            uint64_t msb = (uint64_t)1 << (w - 1);
            CHECK(prog_calc(w, true, PROG_OP_DIVIDE, msb, prog_mask(w), &c, &e) == msb && !e);
            CHECK(prog_calc(w, true, PROG_OP_MOD, msb, prog_mask(w), &c, &e) == 0 && !e);
            c = false;
            CHECK(prog_calc(w, false, PROG_OP_SHL, 5, 0, &c, &e) == 5 && !c);
            CHECK(prog_calc(w, false, PROG_OP_SHL, 5, (uint64_t)w, &c, &e) == 0);
            CHECK(prog_calc(w, false, PROG_OP_SHL, 5, (uint64_t)w + 5, &c, &e) == 0);
            CHECK(prog_calc(w, false, PROG_OP_SHR_LOGICAL, msb, (uint64_t)w, &c, &e) == 0);
            CHECK(prog_calc(w, true, PROG_OP_SHR_ARITHMETIC, msb, (uint64_t)w, &c, &e) == prog_mask(w));
            CHECK(prog_calc(w, false, PROG_OP_ROL, 0x15u, (uint64_t)w, &c, &e) == 0x15u);
            CHECK(prog_calc(w, false, PROG_OP_ROR, 0x15u, (uint64_t)w + 1, &c, &e) ==
                  prog_calc(w, false, PROG_OP_ROR, 0x15u, 1, &c, &e));
            c = true;
            uint64_t r = prog_calc(w, false, PROG_OP_RCL, 0, 1, &c, &e);
            CHECK(r == 1 && !c);
            c = false;
            r = prog_calc(w, false, PROG_OP_RCR, 1, 1, &c, &e);
            CHECK(r == 0 && c);
        }
    }
    history_clear(&h);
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

    /* A long chain of divisions: x -> (x/3 + 7) / 5 multiplies the denominator by 15 each time; past
     * 1050 steps it no longer fits exactly and is rounded to 64 digits. It converges on 1.5. */
    Num x = parse("1"), three = parse("3"), seven = parse("7"), five = parse("5");
    for (int i = 0; i < 1100; i++) {
        Num a = num_div(&x, &three), b = num_add(&a, &seven), c = num_div(&b, &five);
        num_free(&x);
        num_free(&a);
        num_free(&b);
        x = c;
        CHECK(num_err(&x) == CALC_OK);
        if (num_err(&x)) break;
    }
    CHECK(big_bits(&x.d) <= NUM_MAX_BITS && big_bits(&x.n.m) <= NUM_MAX_BITS);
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
    history_clear(&h);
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

    /* second review: allocation contract, repeated equals, mod continuation, snapping range */
    calc_set_memory_limit(0);                          /* without the test limit, the size check itself must refuse */
    void *wrapped = calc_alloc(SIZE_MAX - 14);         /* plus the 16 byte header this would wrap to one byte */
    CHECK(wrapped == NULL);
    calc_free(wrapped);
    CHECK(calc_alloc(SIZE_MAX) == NULL);
    calc_set_memory_limit(256u << 20);
    CHECK(calc_alloc((size_t)1 << 62) == NULL);        /* more than the test limit allows */
    Big seven = big_from_u64(7);
    size_t digit_length = 0;
    char *seven_text = big_to_decimal(&seven, &digit_length);
    CHECK(seven_text != NULL && digit_length == 1 && seven_text[0] == '7');
    calc_free(seven_text);                             /* the one way to release it */
    big_free(&seven);
    {
        Standard std;
        History hist;
        history_init(&hist);
        CHECK(std_init(&std, &hist));
        press(&std, "2+3=x=");
        CHECK_TEXT(std_display(&std), "28");
        CHECK_TEXT(std_expression(&std), "sqr(5) + 3 =");   /* the square was of the left side */
        CHECK_TEXT(history_get(&hist, 0)->expression, "sqr(5) + 3");
        CHECK_TEXT(history_get(&hist, 0)->result, "28");
        std_free(&std);
        Scientific sci;
        CHECK(sci_init(&sci, &hist, NULL));
        sci_insert(&sci, "5");
        sci_equals(&sci);
        sci_insert(&sci, " mod 2");
        sci_equals(&sci);
        CHECK_TEXT(sci.display, "1");
        sci_insert(&sci, "MOD 3");
        sci_equals(&sci);
        CHECK_TEXT(sci.display, "1");
        sci_insert(&sci, "model");                     /* a word that only starts with mod is not the operator */
        CHECK_TEXT(sci.text, "model");
        sci_free(&sci);
        history_clear(&hist);
    }
    CHECK_TEXT(eval("10-4e-31"), "9.9999999999999999999999999999996");
    CHECK_TEXT(eval("1.0001^8192"), eval("(1.0001^4096)^2"));
    CHECK_TEXT(eval("tan(1000000001*pi/2)"), "!Cannot divide by zero");   /* the constant's own multiples snap, up to 2^30 quarters */
    CHECK_TEXT(eval("tan(2000000001*pi/2)")[0] == '!' ? "error" : "finite", "finite");   /* and past that they do not */
    CHECK_TEXT(eval_with("sin(-1e-400)", ANGLE_DEG, NULL), "-1.7453292519943295769236907684886e-402");
    CHECK_TEXT(eval_with("sin(1e-400)", ANGLE_DEG, NULL), "1.7453292519943295769236907684886e-402");

    /* a huge value converts when the result fits, and unit to itself never overflows */
    CONVERT("Length", "km", "1e1233", "mi", "6.2137119223733396961743418436332e+1232");
    CONVERT("Length", "km", "1e1233", "km", "1e+1233");
    CONVERT("Temperature", "C", "1e1000", "F", "1.8e+1000");

    /* Unicode minus continues from the last result like the other operators */
    Scientific s;
    History h;
    history_init(&h);
    CHECK(sci_init(&s, &h, NULL));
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
    history_clear(&h);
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
    for(int i=0;i<s->memory->count;i++){
        txt_cat_char(out,sizeof out,':');
        txt_cat(out,sizeof out,text_of(memory_get(s->memory,i)));
    }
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
        history_clear(&hb);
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
                history_clear(&ha);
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
        CHECK(sci_init(&b, &hb, NULL));
        sci_run(&b, script, 0, j);
        txt_set(before, sizeof before, scientific_snapshot(&b, &hb));
        calc_fail_allocation(0, false);
        int normal_rc = sci_equals(&b);
        long total = calc_allocation_count(), stride = sweep_stride(total);
        txt_set(after, sizeof after, scientific_snapshot(&b, &hb));
        sci_run(&b, script, j + 1, count);
        txt_set(final, sizeof final, scientific_snapshot(&b, &hb));
        sci_free(&b);
        history_clear(&hb);
        for (int onwards = 0; onwards < 2; onwards++) {
            for (long k = 1; k <= total + 1; k += stride) {
                Scientific a;
                History ha;
                history_init(&ha);
                CHECK(sci_init(&a, &ha, NULL));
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
                history_clear(&ha);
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
        "12.5+3*2==", "1/3*3=", "2+3x=n", "9v+1=", "100m200+300=Rp+R=", "9m8m7m6p5uRZ", "3+4mpu=", "200+10%=", "7n+2=<", "5/0=3", "2*3=E4=", "0.1+0.2-0.3=", "4iiZ",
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
            bool sci_ok = sci_init(&sc, &h, NULL);
            calc_fail_allocation(0, false);
            checks++;
            if (std_ok) std_free(&s);
            if (sci_ok) sci_free(&sc);
            CHECK(!std_ok || num_err(&s.acc) == CALC_OK);
        }
    }
    CHECK(sweep_points > 5000);
}

static void check_list(const Memory *m, const int *model, int count) {
    CHECK(m->count == count);
    CHECK(memory_enabled(m, MEM_CLEAR) == (count != 0));
    CHECK(memory_enabled(m, MEM_RECALL) == (count != 0));
    CHECK(!memory_get(m, -1) && !memory_get(m, count));
    for (int i = 0; i < count; i++) {
        const Num *v = memory_get(m, i);
        int64_t n;
        CHECK(v && num_to_i64(v, &n) && n == model[i]);
    }
}

static void test_memory_model(void) {
    Standard s;
    CHECK(std_init(&s, NULL));
    Memory *m = s.memory;
    Memory invalid = {.count = 101};
    CHECK(!memory_get(&invalid, 100) && !memory_enabled(&invalid, MEM_STORE));
    invalid.count = -1;
    CHECK(!memory_enabled(&invalid, MEM_CLEAR));
    memory_clear(&invalid);
    int model[100] = {0}, count = 0;
    uint32_t seed = 17;
    for (int step = 0; step < 1500; step++) {
        seed = seed * 1664525u + 1013904223u;
        int op = step < 101 ? 0 : (int)((seed >> 16) % 12);
        int amount = step < 101 ? step : (int)(seed % 41) - 20;
        Num x = num_from_i64(amount);
        int index = count ? (int)(seed % (uint32_t)count) : 0;
        if (step == 101) {
            op = 5;
            index = 99;
        }
        if (step == 102) {
            op = 6;
            index = 50;
        }
        if (step == 104) {
            op = 7;
            index = 50;
        }
        if (step == 103) {
            op = 7;
            index = 99;
        }
        if (op < 4) {
            CHECK(memory_write(m, MEM_STORE, 0, &x) == CALC_OK);
            if (count < 100) count++;
            for (int i = count - 1; i > 0; i--)
                model[i] = model[i - 1];
            model[0] = amount;
        } else if (op <= 6) {
            CHECK(memory_write(m, op == 6 ? MEM_SUBTRACT : MEM_ADD, index, &x) == CALC_OK);
            if (!count) model[count++] = 0;
            model[index] += op == 6 ? -amount : amount;
        } else if (op <= 8) {
            CHECK(memory_remove(m, index) == (count != 0));
            if (count) {
                count--;
                for (int i = index; i < count; i++)
                    model[i] = model[i + 1];
            }
        } else if (op == 9 && count) {
            int64_t got;
            CHECK(std_recall(&s, index) == CALC_OK && num_to_i64(&s.cur, &got) && got == model[index]);
        } else if (op == 10 && (seed & 3) == 0) {
            memory_clear(m);
            count = 0;
        } else {
            CHECK(!memory_remove(m, count) && !memory_remove(m, -1));
            CHECK(memory_write(m, MEM_ADD, count + 1, &x) == CALC_INVALID);
            CHECK(std_recall(&s, -1) == CALC_INVALID && std_recall(&s, count) == CALC_INVALID);
        }
        num_free(&x);
        check_list(m, model, count);
    }
    memory_clear(m);
    press(&s, "C7u");
    check_list(m, (int[]){-7}, 1);
    CHECK(memory_remove(m, 0));
    check_list(m, NULL, 0);
    press(&s, "C7pm");
    check_list(m, (int[]){7, 7}, 2);
    std_free(&s);
}

static void test_shared_memory(void) {
    Standard s;
    Scientific sc;
    CHECK(std_init(&s, NULL) && sci_init(&sc, NULL, s.memory));
    CHECK(!pad_scientific(&sc, 0) && !pad_scientific(&sc, 1));
    press(&s, "3+4");
    CHECK(pad_standard(&s, 4));
    check_list(s.memory, (int[]){7}, 1);
    CHECK(pad_standard(&s, 2));
    check_list(s.memory, (int[]){14}, 1);
    CHECK(pad_standard(&s, 3));
    check_list(s.memory, (int[]){7}, 1);
    CHECK(s.pending == STD_OP_ADD);
    CHECK_TEXT(s.display, "4");
    press(&s, "=");
    CHECK_TEXT(s.display, "7");
    press(&s, "C3/0");
    CHECK(std_key(&s, STD_KEY_MS) == CALC_DIV_ZERO);
    check_list(s.memory, (int[]){7}, 1);
    press(&s, "ZC1/3m");
    CHECK(pad_scientific(&sc, 1));
    sci_insert(&sc, "*3");
    CHECK(!sci_equals(&sc) && num_is_integer(&sc.ans));
    CHECK_TEXT(sc.display, "1");
    press(&s, "ZC1/3=");
    CHECK(pad_standard(&s, 4) && pad_scientific(&sc, 1));
    sci_insert(&sc, "*3");
    CHECK(sci_equals(&sc) == CALC_OK && num_is_integer(&sc.ans));
    CHECK_TEXT(sc.display, "1");
    Num third = expr_eval("1/3", 3, ANGLE_DEG, NULL), four = expr_eval("4/3", 3, ANGLE_DEG, NULL);
    CHECK(pad_scientific(&sc, 2));
    CHECK(order_num(memory_get(s.memory, 0), &four) == 0);
    CHECK(pad_scientific(&sc, 3));
    CHECK(order_num(memory_get(s.memory, 0), &third) == 0);
    num_free(&third);
    num_free(&four);
    CHECK(pad_standard(&s, 1));
    press(&s, "*3=");
    CHECK_TEXT(s.display, "1");
    sci_clear(&sc);
    sci_insert(&sc, "12");
    CHECK(!sci_equals(&sc));
    sci_clear(&sc);
    CHECK(pad_scientific(&sc, 4));
    sci_insert(&sc, "7");
    CHECK(pad_scientific(&sc, 4));
    CHECK(pad_standard(&s, 2));
    CHECK_TEXT(text_of(memory_get(s.memory, 0)), "8");
    CHECK(pad_standard(&s, 3));
    CHECK_TEXT(text_of(memory_get(s.memory, 0)), "7");
    CHECK_TEXT(text_of(memory_get(s.memory, 1)), "0");
    sci_clear(&sc);
    sci_insert(&sc, "3+");
    CHECK(pad_scientific(&sc, 1) && pad_scientific(&sc, 40));
    CHECK_TEXT(sc.display, "10");
    sci_clear(&sc);
    sci_insert(&sc, "ans*(3*");
    calc_fail_allocation(1, true);
    CHECK(sci_memory(&sc, MEM_RECALL, 2) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK_TEXT(sc.text, "ans*(3*");
    CHECK(sci_memory(&sc, MEM_RECALL, 2) == CALC_OK && pad_scientific(&sc, 40));
    CHECK_TEXT(sc.display, "10");
    CHECK(sci_memory(&sc, MEM_RECALL, 2) == CALC_OK);
    sci_insert(&sc, "*3");
    CHECK(!sci_equals(&sc));
    CHECK_TEXT(sc.display, "1");
    CHECK(pad_scientific(&sc, 0) && !std_has_memory(&s));
    press(&s, "C9mC8mC3+");
    for (int i = 2; i < 5; i++)
        CHECK(!pad_standard(&s, i));
    check_list(s.memory, (int[]){8, 9}, 2);
    press(&s, "C1/0=");
    sci_clear(&sc);
    sci_insert(&sc, "3+");
    for (int i = 2; i < 5; i++) {
        CHECK(!pad_standard(&s, i));
        CHECK(!pad_scientific(&sc, i));
    }
    CHECK(sci_memory(&sc, MEM_STORE, 0) == CALC_SYNTAX);
    sci_clear(&sc);
    sci_insert(&sc, "1/0");
    CHECK(sci_equals(&sc) == CALC_DIV_ZERO);
    for (int i = 2; i < 5; i++)
        CHECK(!pad_scientific(&sc, i));
    check_list(s.memory, (int[]){8, 9}, 2);
    CHECK(pad_standard(&s, 0));
    Num huge = num_from_decimal_exact("1", 1, false, 1233),
        tiny = num_from_decimal_exact("1", 1, false, -1233);
    CHECK(!memory_write(s.memory, MEM_STORE, 0, &huge));
    sci_clear(&sc);
    sci_insert(&sc,"3+");
    CHECK(sci_memory(&sc,MEM_RECALL,0)==CALC_OVERFLOW);
    CHECK_TEXT(sc.text,"3+");
    CHECK(memory_write(s.memory, MEM_ADD, 0, &tiny) == CALC_OVERFLOW);
    CHECK(order_num(memory_get(s.memory, 0), &huge) == 0);
    num_free(&huge);
    num_free(&tiny);
    sci_free(&sc);
    std_free(&s);
}

static void test_memory_rollback(void) {
    for (int key = MEM_RECALL; key <= MEM_STORE; key++) {
        long total = 1;
        for (long fail = 0; fail <= total; fail++) {
            Standard s;
            Scientific sc;
            CHECK(std_init(&s, NULL) && sci_init(&sc, NULL, s.memory));
            press(&s, "9m8m");
            sci_insert(&sc, "7");
            calc_fail_allocation(fail, true);
            int err = sci_memory(&sc, (MemoryKey)key, 0);
            if (!fail) total = calc_allocation_count();
            calc_fail_allocation(0, false);
            if (err) {
                CHECK(err == CALC_MEMORY && !sc.finished && sc.length == 1 && num_is_zero(&sc.ans));
                CHECK_TEXT(sc.text, "7");
                CHECK_TEXT(sc.display, "0");
                check_list(s.memory, (int[]){8, 9}, 2);
                err = sci_memory(&sc, (MemoryKey)key, 0);
            }
            CHECK(err == CALC_OK);
            if (key == MEM_RECALL) CHECK_TEXT(sc.display, "8");
            if (key == MEM_STORE)
                check_list(s.memory, (int[]){7, 8, 9}, 3);
            else
                check_list(s.memory, (int[]){key == MEM_ADD ? 15 : key == MEM_SUBTRACT ? 1 : 8, 9}, 2);
            sci_free(&sc);
            std_free(&s);
        }
    }
    calc_set_memory_limit(1);
    void *probe = calc_alloc(1);
    CHECK(probe != NULL);
    calc_free(probe);
    calc_set_memory_limit(256u << 20);
}

static void test_disabled_digit(void) {
    Prog p;
    prog_init(&p, NULL);
    prog_key(&p, PROG_KEY_1);
    prog_key(&p, PROG_KEY_DIVIDE);
    prog_key(&p, PROG_KEY_0);
    prog_key(&p, PROG_KEY_EQUALS);
    CHECK(p.error == CALC_DIV_ZERO);
    prog_key(&p, PROG_KEY_F);
    CHECK(p.error == CALC_DIV_ZERO);
    prog_key(&p, PROG_KEY_3);
    CHECK(!p.error && p.value == 3);
}

static void test_standard_surface(void) {
    Standard s;
    CHECK(std_init(&s, NULL));
    press(&s, "5m1/0=");
    CHECK(std_has_memory(&s) && s.error == CALC_DIV_ZERO);
    press(&s, "Z");
    CHECK(!std_has_memory(&s) && s.error == CALC_DIV_ZERO);
    std_free(&s);
    CHECK(std_init(&s, NULL));
    press(&s, "10+");
    Num operand = parse("1234.5");
    calc_fail_allocation(1, true);
    CHECK(std_paste(&s, &operand) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK(s.pending == STD_OP_ADD && s.after_op);
    CHECK_TEXT(s.display, "10");
    CHECK(!std_paste(&s, &operand));
    press(&s, "=");
    CHECK_TEXT(s.display, "1244.5");
    press(&s, "=");
    CHECK_TEXT(s.display, "2479");
    CHECK(!std_paste(&s, &operand));
    press(&s, "=");
    CHECK_TEXT(s.display, "1234.5");
    num_free(&operand);
    std_free(&s);
}

static const struct {
    const char *label;
    PadBox box;
} fixture[PAD_MODES][47] = {
#include "keypad_fixture.h"
};

static int scaled(int dip, int dpi) { return (dip * dpi + 48) / 96; }

static bool close_edge(int64_t actual, int64_t expected) {
    expected *= PAD_UNIT / 60;
    return actual >= expected - PAD_UNIT / 2 && actual <= expected + PAD_UNIT / 2;
}

static void test_geometry(PadMode mode) {
    static const int widths[] = {320, 474, 400, 360, 248}, heights[] = {481, 528, 589, 499, 305};
    static const int tops[] = {156, 156, 302, 306, 104}, rows[] = {7, 8, 6, 4, 5}, cols[] = {4, 6, 6, 4, 4};
    uint32_t seed = 37;
    PadRect r = {1, 2, 3, 4};
    CHECK(pad_rows(mode) == rows[mode]);
    CHECK(!pad_rect(PAD_MODES, 0, 1000, 1000, 96, &r));
    CHECK(!pad_rect(mode, 0, 1000, -1, 96, &r));
    CHECK(!pad_rect(mode, 0, 1000, 1000, -1, &r));
    CHECK(!pad_rect(mode, -1, 1000, 1000, 96, &r));
    CHECK(!pad_rect(mode, pad_count(mode), 1000, 1000, 96, &r));
    CHECK(!pad_rect(mode, 0, -1, 1000, 96, &r));
    CHECK(!pad_rect(mode, 0, INT32_MAX, INT32_MAX, INT32_MAX, &r));
    CHECK(!pad_rect(mode, 0, 1000, 1000, 0, &r));
    CHECK(r.x == 1 && r.y == 2 && r.w == 3 && r.h == 4);
    for (int i = 0; i < pad_count(mode); i++) {
        PadBox got, want = fixture[mode][i].box;
        CHECK_TEXT(pad_key(mode, i)->label, fixture[mode][i].label);
        if (!pad_box(mode, i, widths[mode], heights[mode], 96, &got)) {
            CHECK(false);
            return;
        }
        CHECK(close_edge(got.x, want.x) && close_edge(got.y, want.y) && close_edge(got.w, want.w) &&
              close_edge(got.h, want.h));
    }
    for (int trial = 0; trial < 1000; trial++) {
        seed = seed * 1664525u + 1013904223u;
        int dpi = 96 + trial % 193, gap = mode == PAD_SMALL ? 3 : 4, inset = scaled(9, dpi);
        int right = scaled(widths[mode] - 9, dpi), bottom = scaled(heights[mode] - 9, dpi);
        int w = scaled(widths[mode], dpi), h = scaled(heights[mode], dpi);
        r = (PadRect){1, 2, 3, 4};
        CHECK(!pad_rect(mode, 0, w - 1, h, dpi, &r) && !pad_rect(mode, 0, w, h - 1, dpi, &r));
        CHECK(r.x == 1 && r.y == 2 && r.w == 3 && r.h == 4);
        CHECK(pad_rect(mode, 0, w, h, dpi, &r));
        if (trial < 193) {
            for (int i = 0; i < pad_count(mode); i++) {
                int j = i - (mode <= PAD_SCI ? 5 : 0);
                int key_h = j < 0 ? 34 : mode == PAD_SMALL ? 36 : 43;
                int y = tops[mode];
                if (j >= 0)
                    y += (mode <= PAD_SCI ? 38 : 0) + j / cols[mode] * (key_h + (mode == PAD_SMALL ? 3 : 4));
                CHECK(pad_rect(mode, i, w, h, dpi, &r));
                CHECK(r.y == scaled(y, dpi) && r.y + r.h == scaled(y + key_h, dpi));
            }
        }
        if (mode == PAD_SMALL) {
            int max = scaled(400, dpi);
            CHECK(!pad_rect(mode, 0, max + 1, h, dpi, &r) && !pad_rect(mode, 0, w, h + 1, dpi, &r));
            w += trial ? (int)(seed % (uint32_t)(max - w + 1)) : max - w;
        } else {
            w += (int)(seed >> 20);
            h += (int)((seed >> 8) & 4095);
            if (!trial) w = h = INT32_MAX;
        }
        right += w - scaled(widths[mode], dpi);
        bottom += h - scaled(heights[mode], dpi);
        int i = 0, top = scaled(tops[mode], dpi), min_h = INT32_MAX, max_h = 0;
        for (int row = 0; row < rows[mode]; row++) {
            bool strip = mode <= PAD_SCI && !row;
            int n = strip ? 5 : cols[mode], spacing = strip ? 0 : gap;
            int count = n - (mode == PAD_CONVERTER && row == 3);
            CHECK(pad_columns(mode, row) == count);
            int left = inset, row_y = 0, height = 0, min_w = INT32_MAX, max_w = 0;
            for (int col = 0; col < count; col++, i++) {
                if (!pad_rect(mode, i, w, h, dpi, &r)) {
                    CHECK(false);
                    return;
                }
                if (!col) {
                    height = r.h;
                    row_y = r.y;
                }
                int xgap = col ? spacing * dpi : 0, ygap = row ? gap * dpi : 0;
                CHECK(r.x - left >= xgap / 96 && r.x - left <= (xgap + 95) / 96);
                CHECK(r.y - top >= ygap / 96 && r.y - top <= (ygap + 95) / 96);
                CHECK(r.y == row_y && height == r.h);
                int least = strip ? 34 : mode == PAD_SMALL ? 36 : 43;
                CHECK(r.w >= scaled(50, dpi) && r.h >= least * dpi / 96);
                if (strip) CHECK(r.y + r.h == scaled(190, dpi));
                CHECK(r.x <= w - r.w && r.y <= h - r.h);
                if (r.w < min_w) min_w = r.w;
                if (r.w > max_w) max_w = r.w;
                left = r.x + r.w;
            }
            CHECK(max_w - min_w <= 1);
            if (n == count)
                CHECK(left == right);
            else
                CHECK(right - left >= min_w - 1 + gap * dpi / 96 &&
                      right - left <= max_w + 1 + (gap * dpi + 95) / 96);
            if (!strip) {
                if (height < min_h) min_h = height;
                if (height > max_h) max_h = height;
            }
            top = row_y + height;
        }
        CHECK(max_h - min_h <= 1 && i == pad_count(mode) && top == bottom);
    }
}

static void test_keyboard(PadMode mode) {
    static const char *expected[] = {"0", "1", "2", "3", "4", "5", "6", "7",
                                     "8", "9", "+", "−", "×", "÷", "=", "."};
    const char *printable = "0123456789+-*/=.";
    for (int i = 0; printable[i]; i++) {
        int key = pad_input(mode, true, (uint32_t)printable[i], i == 10 || i == 12 ? PAD_SHIFT_MOD : 0);
        CHECK(pad_input(mode, false, (uint32_t)(i < 10 ? 96 + i : 107), 0) < 0);
        if (mode == PAD_PROG && i == 15)
            CHECK(key < 0);
        else if (pad_key(mode, key))
            CHECK_TEXT(pad_key(mode, key)->label, expected[i]);
        else
            CHECK(false);
    }
    CHECK(pad_input(mode, false, 13, 0) == pad_lookup(mode, '='));
    CHECK(pad_input(mode, false, 46, 0) == pad_lookup(mode, 127));
    CHECK(pad_input(mode, true, 13, 0) < 0 && pad_input(mode, true, UINT32_MAX, 0) < 0);
    CHECK(pad_input(mode, true, '7', PAD_ALT_MOD) < 0 && pad_input(mode, false, 13, PAD_CTRL_MOD) < 0);
    CHECK(pad_input(mode, false, 8, 0) == pad_lookup(mode, 8));
    CHECK(pad_input(mode, false, 27, 0) == pad_lookup(mode, 27));
    for (int i = 0; i < pad_count(mode); i++) {
        int code = pad_key(mode, i)->shortcut;
        if (code & PAD_CTRL) {
            int c = code ^ PAD_CTRL;
            uint32_t vk = c == '+' ? 0x6b : c == '-' ? 0x6d : (uint32_t)c;
            CHECK(pad_input(mode, false, vk, PAD_CTRL_MOD) == i);
            CHECK(pad_input(mode, true, vk, PAD_CTRL_MOD) < 0);
        }
    }
    static const int main_keys[] = {'1', '2', '+', '3', '4', 13};
    static const int numpad[] = {KP_0 + 1, KP_0 + 2, KP_ADD, KP_0 + 3, KP_0 + 4, KP_ENTER};
    static const int operators[] = {KP_ADD, KP_SUB, KP_MUL, KP_DIV, KP_ENTER};
    for (int i = 0; i < pad_count(mode); i++) {
        const PadKey *key = pad_key(mode, i);
        CHECK(key && key->shortcut && pad_lookup(mode, key->shortcut) == i);
    }
    for (int i = 0; i < 10; i++)
        CHECK(pad_lookup(mode, KP_0 + i) == pad_lookup(mode, '0' + i) && pad_lookup(mode, '0' + i) >= 0);
    for (int i = 0; i < 5; i++)
        CHECK(pad_lookup(mode, operators[i]) == pad_lookup(mode, "+-*/="[i]) &&
              pad_lookup(mode, operators[i]) >= 0);
    CHECK(pad_lookup(mode, 13) == pad_lookup(mode, '='));
    CHECK(pad_lookup(mode, KP_POINT) == pad_lookup(mode, '.'));
    CHECK(pad_lookup(mode, '1' | PAD_CTRL) < 0 && pad_lookup(mode, '1' | PAD_ALT) < 0);
    CHECK(pad_lookup(mode, -1) < 0 && pad_lookup(mode, 0) < 0);
    for (int path = 0; path < 3; path++) {
        Standard s;
        Scientific sc;
        Prog p;
        CHECK(std_init(&s, NULL));
        CHECK(sci_init(&sc, NULL, NULL));
        prog_init(&p, NULL);
        for (int j = 0; j < 6; j++) {
            int i = 0;
            if (path)
                i = pad_lookup(mode, path == 1 ? main_keys[j] : numpad[j]);
            else
                while (i < pad_count(mode) &&
                       !txt_eq(pad_key(mode, i)->label, (const char *[]){"1", "2", "+", "3", "4", "="}[j]))
                    i++;
            if (mode == PAD_STD) CHECK(pad_standard(&s, i));
            if (mode == PAD_SCI) CHECK(pad_scientific(&sc, i));
            if (mode == PAD_PROG) CHECK(pad_programmer(&p, i));
        }
        CHECK_TEXT(mode == PAD_STD ? s.display : mode == PAD_SCI ? sc.display : p.display, "46");
        std_free(&s);
        sci_free(&sc);
    }
}

static void test_layout(void) {
    static const int std_index[] = {26, 21, 22, 23, 17, 18, 19, 13, 14, 15, 27, 25, 24, 20, 16,
                                    12, 5,  9,  10, 11, 28, 6,  7,  8,  0,  1,  4,  2,  3};
    static const int prog_index[] = {33, 26, 27, 28, 20, 21, 22, 14, 15, 16, 6,  7,  12,
                                     13, 18, 19, 3,  32, 35, 4,  10, 5,  29, 23, 17, 11,
                                     34, 0,  1,  2,  24, 25, 8,  9,  9,  30, 31, 30, 31};
    static const char *tokens[] = {
        "",      "",      "",  "",      "",  "sin(", "asin(", "%", "",  "",     "",  "cos(",
        "acos(", "(1)/(", "²", "√(", "÷", "tan(", "atan(", "7",      "8", "9",    "×", "log(",
        "(10)^", "4",     "5", "6",     "−", "ln(",  "(e)^",  "1",      "2", "3",    "+", "π",
        "(e)",   "-",     "0", ".",     "",  "(",    ")",     "^",      "!", "abs(", " mod "};
    static const int counts[] = {29, 47, 36, 15, 20}, sign[] = {25, 37, 32, 12, 16};
    CHECK(!pad_key((PadMode)-1, 0) && !pad_key(PAD_MODES, 0));
    for (int m = 0; m < PAD_MODES; m++) {
        PadMode mode = (PadMode)m;
        CHECK(pad_count(mode) == counts[m]);
        if (pad_count(mode) != counts[m]) return;
        CHECK(pad_input(mode, false, 0x78, 0) == sign[m]);
        CHECK(pad_input(mode, false, 0x78, PAD_ALT_MOD) < 0);
        for (int i = 0; i < counts[m]; i++) {
            const PadKey *k = pad_key(mode, i);
            CHECK(k && k->shortcut && pad_lookup(mode, k->shortcut) == i);
        }
        if (mode <= PAD_SCI)
            for (int i = 0; i < 5; i++)
                CHECK(pad_input(mode, false, (uint32_t)"LRPQM"[i], PAD_CTRL_MOD) == i);
        if (mode <= PAD_PROG) test_keyboard(mode);
        test_geometry(mode);
    }
    for (int i = 0; i < 2; i++) {
        PadMode m = i ? PAD_SMALL : PAD_CONVERTER;
        const char *keys = i ? " /789*456-123+ 0.=" : "789 456 123  0.";
        int start = i ? 2 : 0;
        for (int j = 0; keys[j]; j++)
            if (keys[j] != ' ') CHECK(pad_input(m, true, (uint32_t)keys[j], 0) == start + j);
        for (int digit = 0; digit <= 9; digit++)
            CHECK(pad_lookup(m, KP_0 + digit) == pad_input(m, true, (uint32_t)('0' + digit), 0));
        CHECK(pad_input(m, false, 8, 0) == (i ? 2 : 3));
        CHECK(pad_input(m, false, 46, 0) == (i ? 0 : 7));
        CHECK(pad_input(m, true, '7', PAD_CTRL_MOD) < 0);
        CHECK(pad_input(m, true, ',', 0) == (i ? 18 : 14));
    }
    CHECK(pad_input(PAD_CONVERTER, false, 'S', PAD_CTRL_MOD) == 11);
    CHECK(pad_input(PAD_SMALL, false, 27, 0) == 1 && pad_input(PAD_SMALL, false, 13, 0) == 19);
    CHECK(pad_input(PAD_STD, true, ',', 0) == 27);
    static const int converter[] = {7, 8, 9, CONV_ERASE, 4,           5, 6,         CONV_CE,
                                    1, 2, 3, CONV_SWAP,  CONV_NEGATE, 0, CONV_POINT};
    for (int i = 0; i < 15; i++)
        CHECK(pad_key(PAD_CONVERTER, i)->action == converter[i]);
    for (int i = 0; i < 20; i++)
        CHECK(pad_key(PAD_SMALL, i) == pad_key(PAD_STD, i < 3 ? 6 + i : 9 + i));
    for (int i = 0; i < 4; i++) {
        Standard small;
        CHECK(std_init(&small, NULL));
        if (!i)
            for (const char *c = "200+"; *c; c++)
                CHECK(pad_small_input(&small, true, (uint32_t)*c, 0));
        CHECK(pad_small_input(&small, true, '4', 0));
        CHECK(pad_small_input(&small, true, (uint32_t)"%RQ@"[i], 0));
        CHECK_TEXT(small.display, ((const char *[]){"8", "0.25", "16", "2"})[i]);
        std_free(&small);
    }
    for (int i = 0; i <= STD_KEY_MMINUS; i++) {
        Standard a, b;
        CHECK(std_init(&a, NULL) && std_init(&b, NULL));
        std_key(&a, STD_KEY_4);
        std_key(&b, STD_KEY_4);
        CHECK(pad_key(PAD_STD, std_index[i])->action == i);
        CHECK(pad_standard(&a, std_index[i]) == (i != STD_KEY_MC && i != STD_KEY_MR));
        std_key(&b, (StdKey)i);
        CHECK_TEXT(a.display, b.display);
        CHECK(a.pending == b.pending && a.error == b.error && std_has_memory(&a) == std_has_memory(&b));
        std_free(&a);
        std_free(&b);
    }
    for (int i = 0; i <= PROG_KEY_RCR; i++) {
        Prog a, b;
        prog_init(&a, NULL);
        prog_set_base(&a, 16);
        prog_key(&a, PROG_KEY_3);
        b = a;
        if (i == PROG_KEY_SHR_ARITHMETIC || i == PROG_KEY_RCL || i == PROG_KEY_RCR)
            CHECK(pad_programmer_alternate(&a, prog_index[i]));
        else {
            CHECK(pad_key(PAD_PROG, prog_index[i])->action == i);
            CHECK(pad_programmer(&a, prog_index[i]));
        }
        prog_key(&b, (ProgKey)i);
        CHECK_TEXT(a.display, b.display);
        CHECK(a.pending == b.pending && a.value == b.value && a.error == b.error);
    }
    Scientific sc;
    CHECK(sci_init(&sc, NULL, NULL));
    for (int i = 5; i < 47; i++) {
        sci_clear(&sc);
        sci_insert(&sc, "12");
        CHECK(pad_scientific(&sc, i));
        if (i == 40) {
            CHECK(sc.finished);
            CHECK_TEXT(sc.display, "12");
        } else if (i == 8 || i == 9)
            CHECK_TEXT(sc.text, "");
        else if (i == 10)
            CHECK_TEXT(sc.text, "1");
        else {
            CHECK(sc.length == 2 + txt_len(tokens[i]));
            CHECK_TEXT(sc.text + 2, tokens[i]);
        }
    }
    static const struct {
        const char *before;
        int key;
        const char *after, *result;
    } actions[] = {
        {"", 24, "2+3", "103"}, {"", 30, "0+3", "4"},  {"50", 7, "", "0.5"},     {"17", 46, "5", "2"},
        {"", 13, "4", "0.25"},  {"12", 14, "", "144"}, {"", 37, "3", "-3"},      {"3+42.7", 8, "5", "8"},
        {"3+4", 9, "5", "5"},   {"3+42", 10, "", "7"}, {"3+sin(", 10, "4", "7"}, {"", 45, "-3", "3"},
        {"3", 44, "", "6"},     {"2", 43, "3", "8"},   {"", 41, "2+3", "5"},     {"(2+3", 42, "*4", "20"}};
    for (size_t i = 0; i < sizeof actions / sizeof *actions; i++) {
        sci_clear(&sc);
        sci_insert(&sc, actions[i].before);
        CHECK(pad_scientific(&sc, actions[i].key));
        sci_insert(&sc, actions[i].after);
        CHECK(pad_scientific(&sc, 40));
        CHECK_TEXT(sc.display, actions[i].result);
    }
    static const char *typed[] = {"sin(30)", "root(3, 8)", "cbrt(8)", "ans"};
    for (int i = 0; i < 4; i++) {
        sci_clear(&sc);
        CHECK(!pad_scientific_text(&sc, 's', PAD_CTRL_MOD));
        for (const char *c = typed[i]; *c; c++)
            CHECK(pad_scientific_text(&sc, (uint32_t)*c, 0));
        CHECK_TEXT(sc.text, typed[i]);
        CHECK(pad_scientific_text(&sc, '=', 0));
        CHECK_TEXT(sc.display, i == 0 ? "0.5" : i == 1 ? "1.1472026904398770894730586135366" : "2");
    }
    CHECK(pad_scientific(&sc, 14) && pad_scientific(&sc, 40));
    CHECK_TEXT(sc.display, "4");
    static const int scripts[][6] = {{32, 36, 34, 33, 40, -1}, {32, 24, 33, 40, -1}};
    for (int j = 0; j < 2; j++) {
        sci_clear(&sc);
        for (int i = 0; scripts[j][i] >= 0; i++)
            CHECK(pad_scientific(&sc, scripts[j][i]));
        CHECK_TEXT(sc.display, j ? "2000" : "8.4365636569180904707205749427053");
    }
    Standard st;
    CHECK(std_init(&st, NULL));
    CHECK(pad_standard(&st, 17));
    calc_fail_allocation(1, true);
    CHECK(!pad_standard(&st, 10));
    calc_fail_allocation(0, false);
    CHECK_TEXT(st.display, "4");
    CHECK(pad_standard(&st, 10));
    CHECK_TEXT(st.display, "16");
    std_free(&st);
    sci_clear(&sc);
    sci_insert(&sc, "2+3");
    calc_fail_allocation(1, true);
    CHECK(!pad_scientific(&sc, 40));
    calc_fail_allocation(0, false);
    CHECK_TEXT(sc.text, "2+3");
    CHECK(pad_scientific(&sc, 40));
    CHECK_TEXT(sc.display, "5");
    sci_clear(&sc);
    for (int i = 0; i < SCI_MAX_EXPRESSION - 3; i++)
        sci_insert(&sc, "1");
    CHECK(!pad_scientific(&sc, 5) && sc.length == SCI_MAX_EXPRESSION - 3 && !sc.text[sc.length]);
    CHECK(pad_scientific(&sc, 10) && pad_scientific(&sc, 5) && sc.length == SCI_MAX_EXPRESSION);
    sci_free(&sc);
    CHECK(pad_lookup(PAD_STD, 127) == 6 && pad_lookup(PAD_STD, 27) == 7 && pad_lookup(PAD_STD, 8) == 8);
    CHECK(pad_lookup(PAD_PROG, 127) == 4 && pad_lookup(PAD_PROG, 27) == 10 && pad_lookup(PAD_PROG, 8) == 5);
    CHECK(pad_lookup(PAD_SCI, 27) == 9 && pad_lookup(PAD_SCI, 8) == 10);
    static const int symbols[] = {0, 1, 2, 3, 8, 9, 34};
    for (int i = 0; i < 7; i++)
        CHECK(pad_input(PAD_PROG, true, (uint32_t)"&|^~<>%"[i], PAD_SHIFT_MOD) == symbols[i]);
    Prog p;
    for (int base = 2; base <= 16; base = base == 2 ? 8 : base == 8 ? 10 : base == 10 ? 16 : 17) {
        prog_init(&p, NULL);
        prog_set_base(&p, base);
        for (int i = 0; i < 16; i++) {
            int index = pad_lookup(PAD_PROG, "0123456789abcdef"[i]);
            CHECK(index == prog_index[i] && pad_enabled(&p, index) == (i < base));
            if (i >= base) {
                p.error = CALC_DIV_ZERO;
                CHECK(!pad_programmer(&p, index) && p.error == CALC_DIV_ZERO);
                CHECK(!pad_programmer(&p, prog_index[i]) && p.error == CALC_DIV_ZERO);
            }
        }
    }
    for (int arithmetic = 0; arithmetic < 2; arithmetic++) {
        prog_init(&p, NULL);
        prog_set_bits(&p, 8);
        prog_set_base(&p, 16);
        for (const char *c = arithmetic ? "80S1=" : "80>1="; *c; c++)
            CHECK(*c == 'S' ? pad_programmer_alternate(&p, 9) : pad_programmer(&p, pad_lookup(PAD_PROG, *c)));
        CHECK(p.value == (arithmetic ? 192u : 64u));
    }
}

static void test_strict_decimal(void) {
    Num n = num_from_decimal_exact("125", 3, false, -1234);
    CHECK(num_err(&n) == CALC_OK && big_bits(&n.d) == 4093);
    CHECK_TEXT(text_of(&n), "1.25e-1232");
    num_free(&n);
}

static const DisplayLocale us = {GROUP_COMMA, '.'};

static void test_exchange(void) {
    char text[DISPLAY_DIGITS + 5];
    const char *samples[] = {"0", "-0.125", "1/3", "-22/7", "1234567890123456789012345678901234567890.125"};
    Num value = num_zero(), again = num_zero();
    for (size_t i = 0; i < sizeof samples / sizeof *samples; i++) {
        CHECK(!display_read_exchange(samples[i], txt_len(samples[i]), &value));
        CHECK(!display_exchange(&value, text, sizeof text));
        CHECK_TEXT(text, samples[i]);
        CHECK(display_exchange(&value, text, txt_len(text)) == CALC_OVERFLOW);
    }
    Num limit = num_make(int_from_i64(1), big_shl(&value.d, NUM_MAX_BITS - 4));
    CHECK(!display_exchange(&limit, text, sizeof text));
    CHECK(txt_len(text) == NUM_MAX_BITS + 1 && !memcmp(text, "0.000", 5));
    CHECK(!display_read_exchange(text, txt_len(text), &again));
    int order = 1;
    CHECK(!num_cmp(&limit, &again, &order) && !order);
    const char *bad[] = {"1/0", "1/2/3", "1/-2", "/2", "1/", "1.5/2", "1+x", "1e", "1e5001"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        CHECK(display_read_exchange(bad[i], txt_len(bad[i]), &again));
        CHECK(!num_cmp(&limit, &again, &order) && !order);
    }
    num_free(&limit);
    num_free(&value);
    num_free(&again);
}

static void test_grouping(void) {
    static const DisplayLocale locales[] = {
        {GROUP_COMMA, '.'}, {GROUP_POINT, ','}, {GROUP_SPACE, ','}, {GROUP_NARROW, ','}, {GROUP_NONE, '.'}};
    static const char *want[] = {"-1,234,567.80e-2", "-1.234.567,80e-2", "-1 234 567,80e-2", "-1 234 567,80e-2",
                                 "-1234567.80e-2"};
    const char *raw = "-1234567.80e-2";
    char buf[256];
    size_t shown = 0, back = 0;
    Num value = num_zero();
    for (int j = 0; j < 5; j++) {
        for (size_t i = 0; i <= txt_len(raw); i++) {
            size_t extra = j == 4 ? 0 : j == 3 ? 3 : 1;
            CHECK(!display_group(locales[j], raw, i, buf, sizeof buf, &shown));
            CHECK_TEXT(buf, want[j]);
            CHECK(shown == i + (size_t)((i > 2) + (i > 5)) * extra);
            CHECK(!display_caret(locales[j], buf, shown, &back) && back == i);
        }
        CHECK(!display_paste(locales[j], want[j], txt_len(want[j]), &value));
        CHECK_TEXT(text_of(&value), "-12345.678");
    }
    CHECK(!display_group(locales[3], "1234.", 1, buf, sizeof buf, &shown) && shown == 1);
    CHECK_TEXT(buf, "1 234,");
    CHECK(!display_caret(locales[3], buf, 4, &back) && back == 1);
    CHECK(display_caret(locales[3], buf, 3, &back) && back == 1);
    CHECK(!display_group(locales[3], "19234.", 2, buf, sizeof buf, &shown) && shown == 2);
    CHECK_TEXT(buf, "19 234,");
    CHECK(!display_group(locales[3], "234.", 0, buf, sizeof buf, &shown) && !shown);
    CHECK_TEXT(buf, "234,");
    CHECK(display_group(us, "1234", 4, buf, 5, &shown) && !shown);
    CHECK(display_group(us, "1234", 5, buf, sizeof buf, &shown) && !shown);
    CHECK_TEXT(buf, "234,");
    static const char *bad[] = {"",    "1,2",     ",123", "1,,234", "12,3456", "1234,567", "1.2,000",
                                "1e+", "1e2,000", "1..2", "1x",     "-.",      "1\xff"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++)
        CHECK(display_paste(us, bad[i], txt_len(bad[i]), &value));
    CHECK(display_paste(us, "1\0x", 3, &value));
    CHECK(display_paste((DisplayLocale){GROUP_POINT, '.'}, "12", 2, &value));
    CHECK_TEXT(text_of(&value), "-12345.678");
    CHECK(!display_paste(us, "+1,200.50", 9, &value));
    CHECK_TEXT(text_of(&value), "1200.5");
    Standard s;
    CHECK(std_init(&s, NULL));
    press(&s, "8*120=");
    CHECK_TEXT(s.display, "960");
    press(&s, "24*12=");
    CHECK_TEXT(s.display, "288");
    press(&s, "960+288=");
    CHECK(!display_number(us, &s.cur, 0, buf, sizeof buf));
    CHECK_TEXT(buf, "1,248");
    press(&s, "*1.15=");
    CHECK(!display_number(us, &s.cur, 2, buf, sizeof buf));
    CHECK_TEXT(buf, "1,435.20");
    DisplayDecimal dec;
    CHECK(!display_decimal(us, buf, txt_len(buf), &dec) && dec.power == -2);
    CHECK_TEXT(dec.digits, "143520");
    CHECK(!display_paste(us, buf, txt_len(buf), &value));
    int cmp = 1;
    CHECK(num_cmp(&value, &s.cur, &cmp) == CALC_OK && !cmp);
    std_free(&s);
    calc_fail_allocation(1, true);
    CHECK(display_paste(us, "3", 1, &value) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK_TEXT(text_of(&value), "1435.2");
    calc_fail_allocation(1, true);
    CHECK(display_number(us, &value, 0, buf, sizeof buf) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK_TEXT(buf, "1,435.20");
    CHECK(!display_number(us, &value, 0, buf, sizeof buf));
    CHECK_TEXT(buf, "1,435.2");
    char offset[1236] = {'1', '.'};
    memset(offset + 2, '0', 1233);
    offset[1235] = '1';
    CHECK(display_paste(us, offset, sizeof offset, &value) == CALC_OVERFLOW);
    CHECK_TEXT(text_of(&value), "1435.2");
    CHECK(!display_paste(us, "1.25e-1232", 10, &value));
    CHECK_TEXT(text_of(&value), "1.25e-1232");
    num_free(&value);
    const char *expr = "1/(3*10^1210)";
    value = expr_eval(expr, txt_len(expr), ANGLE_DEG, NULL);
    CHECK(!display_number(us, &value, 0, buf, sizeof buf));
    CHECK(!display_decimal(us, buf, txt_len(buf), &dec) && dec.power == -1242);
    CHECK_TEXT(dec.digits, "33333333333333333333333333333333");
    CHECK(display_paste(us, buf, txt_len(buf), &value) == CALC_OVERFLOW);
    num_free(&value);
    for (int neg = 0; neg < 2; neg++) {
        value = parse(neg ? "-1e1233" : "1e1233");
        CHECK(!display_number(us, &value, 0, buf, sizeof buf));
        CHECK(!display_decimal(us, buf, txt_len(buf), &dec) && dec.power == 1233 && dec.negative == neg);
        CHECK_TEXT(dec.digits, "1");
        CHECK(!display_paste(us, buf, txt_len(buf), &value));
        num_free(&value);
    }
}

static void test_words_and_fit(void) {
    static const char *limits[][6] = {
        {"-32768", "32767", "65535", "-32769", "32768", "65536"},
        {"-2147483648", "2147483647", "4294967295", "-2147483649", "2147483648", "4294967296"},
        {"-9223372036854775808", "9223372036854775807", "18446744073709551615", "-9223372036854775809",
         "9223372036854775808", "18446744073709551616"}};
    for (int i = 0; i < 3; i++) {
        int bits = 16 << i;
        uint64_t high = (uint64_t)1 << (bits - 1);
        for (int j = 0; j < 3; j++) {
            uint64_t got = 77;
            const char *bad = limits[i][j + 3], *good = limits[i][j];
            CHECK(display_word(us, bad, txt_len(bad), 10, bits, j != 2, &got) == CALC_OVERFLOW && got == 77);
            CHECK(!display_word(us, good, txt_len(good), 10, bits, j != 2, &got));
            CHECK(got == (j == 0 ? high : j == 1 ? high - 1 : high + (high - 1)));
        }
    }
    static const struct {
        int base;
        const char *maximum, *malformed, *overflow;
    } patterns[] = {
        {2, "1111 1111", "1111 11 11", "0001 0000 0000"},
        {8, "377", "378", "400"},
        {10, "255", "2,55", "256"},
        {16, "FF", "FG", "100"}
    };
    for (int i = 0; i < 4; i++) {
        uint64_t unchanged = 42;
        const char *input = patterns[i].malformed;
        CHECK(display_word(us, input, txt_len(input), patterns[i].base, 8, false, &unchanged) == CALC_SYNTAX);
        CHECK(unchanged == 42);
        input = patterns[i].overflow;
        CHECK(display_word(us, input, txt_len(input), patterns[i].base, 8, false, &unchanged) == CALC_OVERFLOW);
        CHECK(unchanged == 42);
        input = patterns[i].maximum;
        CHECK(!display_word(us, input, txt_len(input), patterns[i].base, 8, false, &unchanged));
        CHECK(unchanged == 255);
    }
    uint64_t word = 77;
    static const char *bad[] = {"256", "-1", "1,00", "1.0", "1e2", ""};
    for (int i = 0; i < 6; i++)
        CHECK(display_word(us, bad[i], txt_len(bad[i]), 10, 8, false, &word) && word == 77);
    CHECK(display_word(us, "-129", 4, 10, 8, true, &word) && word == 77);
    CHECK(display_word(us, "128", 3, 10, 8, true, &word) && word == 77);
    CHECK(display_word(us, "100", 3, 16, 8, true, &word) && word == 77);
    CHECK(display_word(us, "10 0000", 7, 2, 8, false, &word) && word == 77);
    CHECK(!display_word(us, "-128", 4, 10, 8, true, &word) && word == 128);
    CHECK(!display_word(us, "127", 3, 10, 8, true, &word) && word == 127);
    CHECK(!display_word(us, "255", 3, 10, 8, false, &word) && word == 255);
    CHECK(!display_word(us, "1111 0000", 9, 2, 8, false, &word) && word == 240);
    CHECK(!display_word(us, "ff", 2, 16, 8, true, &word) && word == 255);
    CHECK(!display_word(us, "18,446,744,073,709,551,615", 26, 10, 64, false, &word) && word == UINT64_MAX);
    Prog p;
    prog_init(&p, NULL);
    prog_set_bits(&p, 64);
    p.is_signed = false;
    p.value = UINT64_MAX;
    char buf[96];
    for (int i = 0; i < 4; i++) {
        int base = (int[]){2, 8, 10, 16}[i];
        size_t n = prog_format(&p, base, buf, sizeof buf);
        word = 0;
        CHECK(!display_word(us, buf, n, base, 64, false, &word) && word == UINT64_MAX);
    }
    DisplayFit fit = {0};
    DisplayMeasure m[] = {{24, 120}, {43, 200}, {18, 80}, {30, 146}};
    CHECK(display_fit(m, 4, 200, &fit) && fit.size == 43 && !fit.overflow);
    CHECK(display_fit(m, 4, 199, &fit) && fit.size == 30 && !fit.overflow);
    CHECK(display_fit(m, 4, 79, &fit) && fit.size == 18 && fit.overflow);
    CHECK(display_fit(m, 4, 120, &fit) && fit.size == 24 && !fit.overflow);
    CHECK(!display_fit(m, 0, 120, &fit));
    m[0].width = -1;
    CHECK(!display_fit(m, 4, 120, &fit) && fit.size == 24);
    m[0] = (DisplayMeasure){0, 100};
    CHECK(!display_fit(m, 4, 120, &fit));
    prog_format(&p, 2, buf, sizeof buf);
    Standard st;
    Scientific sc;
    CHECK(std_init(&st, NULL) && sci_init(&sc, NULL, NULL));
    press(&st, "9999999999999999999999999999999.9n");
    sci_insert(&sc, "-1.2345678901234567890123456789012e-1200");
    CHECK(!sci_equals(&sc));
    Num km = parse("-1.2345678901234567890123456789012e+1200");
    Num nm = units_convert(0, 1, 5, &km);
    char converted[NUM_TEXT_MAX];
    CHECK(!num_to_text(&nm, converted, sizeof converted));
    CHECK_TEXT(st.display, "-9999999999999999999999999999999.9");
    CHECK_TEXT(sc.display, "-1.2345678901234567890123456789012e-1200");
    CHECK_TEXT(converted, "-1.2345678901234567890123456789012e+1212");
    CHECK(txt_len(buf) == 79);
    const char *longest[] = {st.display, sc.display, buf, converted};
    for (int j = 0; j < 4; j++) {
        int n = (int)txt_len(longest[j]);
        DisplayMeasure widths[] = {{43, 43 * n}, {16, 16 * n}};
        int available = (int[]){544, 640, 1264, 640}[j];
        CHECK(display_fit(widths, 2, available, &fit) && fit.size == 16 && !fit.overflow);
        CHECK(display_fit(widths, 2, available - 1, &fit) && fit.size == 16 && fit.overflow);
    }
    std_free(&st);
    sci_free(&sc);
    num_free(&nm);
    num_free(&km);
}

static atomic_int waiting;
static atomic_bool start_workers;
static void budget_worker(void *context) {
    void **block = context;
    atomic_fetch_add(&waiting, 1);
    while (!atomic_load(&start_workers))
        im_thread_yield();
    *block = calc_alloc(64);
}

static void display_worker(void *context) {
    bool *ok = context;
    Num v = num_zero();
    char buf[64];
    *ok = !num_err(&v);
    for (int i = 0; i < 100 && *ok; i++) {
        *ok = !display_paste(us, "1,234.50", 8, &v) && !display_number(us, &v, 2, buf, sizeof buf) &&
              txt_eq(buf, "1,234.50");
    }
    num_free(&v);
}

static void test_display_threads(void) {
    im_thread *workers[4] = {0};
    bool ok[4] = {false};
    for (int i = 0; i < 4; i++)
        CHECK(im_thread_start(&workers[i], display_worker, &ok[i]) == IM_STATUS_OK);
    for (int i = 0; i < 4; i++) {
        if (workers[i]) CHECK(im_thread_join(&workers[i]) == IM_STATUS_OK);
        CHECK(ok[i]);
    }
    calc_set_memory_limit(64);
    void *blocks[4] = {0};
    calc_fail_allocation(1, false);
    CHECK(calc_alloc(64) == NULL);
    calc_fail_allocation(0, false);
    for (int i = 0; i < 4; i++)
        CHECK(im_thread_start(&workers[i], budget_worker, &blocks[i]) == IM_STATUS_OK);
    int started = 0;
    for (int i = 0; i < 4; i++)
        if (workers[i]) started++;
    while (atomic_load(&waiting) < started)
        im_thread_yield();
    atomic_store(&start_workers, true);
    int accepted = 0;
    for (int i = 0; i < 4; i++) {
        if (workers[i]) CHECK(im_thread_join(&workers[i]) == IM_STATUS_OK);
        if (blocks[i]) accepted++;
    }
    CHECK(accepted == 1 && calc_allocation_count() == 4);
    for (int i = 0; i < 4; i++)
        calc_free(blocks[i]);
    void *retry = calc_alloc(64);
    CHECK(retry != NULL);
    calc_free(retry);
    calc_set_memory_limit(256u << 20);
}

static void test_display_failures(void) {
    char buf[100], many[DISPLAY_DIGITS + 40];
    Num n = num_from_i64(42);
    DisplayDecimal v;
    memset(many, '0', sizeof many);
    many[0] = '1';
    many[1] = 'e';
    CHECK(display_decimal(us, many, sizeof many, &v) == CALC_OK);
    CHECK(display_paste(us, many, sizeof many, &n) == CALC_OK);
    many[1] = '0';
    CHECK(display_decimal(us, many, sizeof many, &v) == CALC_OVERFLOW);
    many[0] = '.';
    CHECK(display_decimal(us, many, sizeof many, &v) == CALC_OVERFLOW);
    num_free(&n);
    for (int format = 0; format < 2; format++) {
        n = parse("42.75");
        calc_fail_allocation(0, false);
        int rc = format ? display_number(us, &n, 2, buf, sizeof buf) : display_paste(us, "1.25", 4, &n);
        long count = calc_allocation_count();
        CHECK(!rc && count > 0);
        num_free(&n);
        for (long j = 1; j <= count; j++) {
            n = parse("42.75");
            txt_set(buf, sizeof buf, "preserved");
            calc_fail_allocation(j, false);
            rc = format ? display_number(us, &n, 2, buf, sizeof buf) : display_paste(us, "1.25", 4, &n);
            calc_fail_allocation(0, false);
            CHECK(rc == CALC_MEMORY);
            CHECK_TEXT(text_of(&n), "42.75");
            CHECK_TEXT(buf, "preserved");
            if (format)
                CHECK(!display_number(us, &n, 2, buf, sizeof buf));
            else
                CHECK(!display_paste(us, "1.25", 4, &n));
            num_free(&n);
            calc_set_memory_limit(64);
            void *all = calc_alloc(64);
            CHECK(all != NULL);
            calc_free(all);
            calc_set_memory_limit(256u << 20);
        }
    }
}

/* Build a day-by-day calendar independent of the production ordinal formula. */
static int month_start[10001][13];

static int calendar_length(int year, int month) {
    if (month == 2) return 28 + (year % 400 == 0 || (year % 4 == 0 && year % 100 != 0));
    return month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
}

static int day_index(CalcDate a) { return month_start[a.year][a.month] + a.day - 1; }

static CalcDate calendar_move(CalcDate a, int years, int months) {
    a.year += years;
    for (int i = 0; i < months; i++) {
        if (++a.month == 13) {
            a.month = 1;
            a.year++;
        }
    }
    int limit = calendar_length(a.year, a.month);
    if (a.day > limit) a.day = limit;
    return a;
}

static bool same_date(CalcDate a, CalcDate b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

static CalcDate sample_date(uint32_t *seed) {
    *seed = *seed * 1664525u + 1013904223u;
    int year = 1601 + (int)(*seed % 8399);
    int month = 1 + (int)((*seed >> 16) % 12);
    int day = 1 + (int)((*seed >> 8) % (uint32_t)calendar_length(year, month));
    return (CalcDate){year, month, day};
}

static bool expected_difference(CalcDate a, CalcDate b, DateDifference expected) {
    DateDifference got;
    return date_difference(a, b, &got) == CALC_OK && got.years == expected.years &&
           got.months == expected.months && got.weeks == expected.weeks && got.days == expected.days &&
           got.total_days == expected.total_days;
}

static void test_dates(void) {
    CalcDate start = {1601, 1, 1}, end = {9999, 12, 31}, last = start;
    int count = 0;
    for (int y = 1601; y <= 9999; y++) {
        for (int m = 1; m <= 12; m++) {
            month_start[y][m] = count;
            for (int day = 1; day <= calendar_length(y, m); day++) {
                CalcDate now = {y, m, day}, next;
                int got;
                if (date_days(start, now, &got) != CALC_OK || got != count) {
                    CHECK(false);
                    return;
                }
                if (count && (date_shift(last, false, 0, 0, 1, &next) != CALC_OK || !same_date(now, next))) {
                    CHECK(false);
                    return;
                }
                last = now;
                count++;
            }
        }
    }
    CHECK(count == 3067671);
    int days;
    CHECK(date_days(end, start, &days) == CALC_OK && days == 3067670);
    CHECK(expected_difference(start, end, (DateDifference){8398, 11, 4, 2, 3067670}));
    CHECK(expected_difference(end, end, (DateDifference){0}));
    CHECK(expected_difference((CalcDate){2025, 1, 31}, (CalcDate){2025, 3, 1},
                              (DateDifference){0, 1, 0, 1, 29}));
    CHECK(expected_difference((CalcDate){2028, 8, 8}, (CalcDate){2026, 12, 17},
                              (DateDifference){1, 7, 3, 1, 600}));
    CHECK(expected_difference((CalcDate){2024, 2, 29}, (CalcDate){2028, 2, 28},
                              (DateDifference){3, 11, 4, 3, 1460}));
    CHECK(expected_difference((CalcDate){1900, 2, 28}, (CalcDate){2000, 3, 1},
                              (DateDifference){100, 0, 0, 2, 36526}));
    uint32_t seed = 11;
    for (int trial = 0; trial < 100000; trial++) {
        CalcDate a = sample_date(&seed), b = sample_date(&seed);
        if (day_index(a) > day_index(b)) {
            CalcDate tmp = a;
            a = b;
            b = tmp;
        }
        int years = b.year - a.year;
        CalcDate anniversary = calendar_move(a, years, 0);
        if (day_index(anniversary) > day_index(b)) anniversary = calendar_move(a, --years, 0);
        int months = 0;
        while (months < 11) {
            CalcDate next = calendar_move(anniversary, 0, months + 1);
            if (next.year > 9999 || day_index(next) > day_index(b)) break;
            months++;
        }
        int remaining = day_index(b) - day_index(calendar_move(anniversary, 0, months));
        DateDifference want = {years, months, remaining / 7, remaining % 7, day_index(b) - day_index(a)};
        if (!expected_difference(a, b, want) || !expected_difference(b, a, want)) {
            CHECK(false);
            return;
        }
        /* Whole Gregorian cycles preserve 29 February and fit the entry boxes. */
        CalcDate reconstructed = a;
        DateDifference got;
        CHECK(!date_difference(a, b, &got));
        while (got.years > 999) {
            CHECK(!date_shift(reconstructed, false, 800, 0, 0, &reconstructed));
            got.years -= 800;
        }
        if (date_shift(reconstructed, false, got.years, got.months, 7 * got.weeks + got.days,
                       &reconstructed) ||
            !same_date(reconstructed, b)) {
            CHECK(false);
            return;
        }
    }
    static const struct {
        CalcDate from;
        bool subtract;
        int years, months, days;
        CalcDate want;
    } cases[] = {{{2025, 1, 31}, false, 0, 1, 0, {2025, 2, 28}},
                 {{2024, 2, 29}, false, 1, 1, 0, {2025, 3, 28}},
                 {{2024, 2, 29}, true, 1, 1, 1, {2023, 1, 27}},
                 {{2024, 3, 31}, true, 0, 1, 0, {2024, 2, 29}},
                 {{2024, 1, 1}, true, 0, 0, 1, {2023, 12, 31}},
                 {{1999, 12, 31}, false, 0, 0, 1, {2000, 1, 1}},
                 {{2024, 2, 29}, true, 1, 0, 0, {2023, 2, 28}},
                 {{2024, 2, 29}, false, 4, 0, 0, {2028, 2, 29}},
                 {{2000, 1, 31}, false, 999, 999, 999, {3085, 1, 23}},
                 {{3000, 1, 31}, true, 999, 999, 999, {1915, 2, 5}},
                 {{1601, 1, 1}, true, 0, 0, 0, {1601, 1, 1}},
                 {{9999, 12, 31}, false, 0, 0, 0, {9999, 12, 31}}};
    CalcDate result = start;
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        CHECK(!date_shift(cases[i].from, cases[i].subtract, cases[i].years, cases[i].months, cases[i].days,
                          &result));
        CHECK(same_date(result, cases[i].want));
    }
    static const CalcDate invalid[] = {{1600, 12, 31},       {10000, 1, 1},       {2025, 4, 31},
                                       {2025, 2, 29},        {1900, 2, 29},       {2020, 0, 1},
                                       {2020, 13, 1},        {2020, 1, 0},        {INT32_MAX, 1, 1},
                                       {2020, INT32_MIN, 1}, {2020, 1, INT32_MAX}};
    CalcDate sentinel = {2024, 2, 29};
    result = sentinel;
    DateDifference prior = {1, 2, 3, 4, 5}, diff = prior;
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; i++) {
        CHECK(date_days(invalid[i], start, &days) == CALC_INVALID && days == 3067670);
        CHECK(date_difference(end, invalid[i], &diff) == CALC_INVALID && !memcmp(&diff, &prior, sizeof diff));
        CHECK(date_days(start, invalid[i], &days) == CALC_INVALID && days == 3067670);
        CHECK(date_difference(invalid[i], end, &diff) == CALC_INVALID && !memcmp(&diff, &prior, sizeof diff));
        CHECK(date_shift(invalid[i], false, 0, 0, 0, &result) == CALC_INVALID && same_date(result, sentinel));
    }
    int bad[] = {-1, 1000, INT32_MIN, INT32_MAX};
    for (int i = 0; i < 4; i++) {
        CHECK(date_shift(start, false, bad[i], 0, 0, &result) == CALC_INVALID && same_date(result, sentinel));
        CHECK(date_shift(start, false, 0, bad[i], 0, &result) == CALC_INVALID && same_date(result, sentinel));
        CHECK(date_shift(end, true, 0, 0, bad[i], &result) == CALC_INVALID && same_date(result, sentinel));
    }
    result = sentinel;
    CHECK(date_shift(start, true, 0, 0, 1, &result) == CALC_OVERFLOW && same_date(result, sentinel));
    result = sentinel;
    CHECK(date_shift(end, false, 0, 0, 1, &result) == CALC_OVERFLOW && same_date(result, sentinel));
    result = sentinel;
    CHECK(date_shift(start, true, 999, 999, 999, &result) == CALC_OVERFLOW && same_date(result, sentinel));
    result = sentinel;
    CHECK(date_shift(end, false, 999, 999, 999, &result) == CALC_OVERFLOW && same_date(result, sentinel));
    CHECK(date_days(start, end, NULL) == CALC_INVALID && date_difference(start, end, NULL) == CALC_INVALID);
    CHECK(date_shift(start, false, 0, 0, 1, NULL) == CALC_INVALID);
    CHECK(!date_shift(start, false, 0, 0, 0, &result) && same_date(result, start));
}

/* Names and signs transcribed from the approved UNITS table in design/calculator.html. */
static void test_unit_labels(void) {
    static const char *const labels[][2] = {
        {"Meter", "m"},
        {"Kilometer", "km"},
        {"Centimeter", "cm"},
        {"Millimeter", "mm"},
        {"Micrometer", "µm"},
        {"Nanometer", "nm"},
        {"Mile", "mi"},
        {"Yard", "yd"},
        {"Foot", "ft"},
        {"Inch", "in"},
        {"Nautical mile", "nmi"},
        {"Kilogram", "kg"},
        {"Gram", "g"},
        {"Milligram", "mg"},
        {"Tonne", "t"},
        {"Pound", "lb"},
        {"Ounce", "oz"},
        {"Stone", "st"},
        {"Short ton", "ton"},
        {"Long ton", "LT"},
        {"Kelvin", "K"},
        {"Celsius", "°C"},
        {"Fahrenheit", "°F"},
        {"Rankine", "°R"},
        {"Square meter", "m²"},
        {"Square kilometer", "km²"},
        {"Square centimeter", "cm²"},
        {"Square millimeter", "mm²"},
        {"Hectare", "ha"},
        {"Acre", "ac"},
        {"Square foot", "ft²"},
        {"Square inch", "in²"},
        {"Square yard", "yd²"},
        {"Square mile", "mi²"},
        {"Liter", "L"},
        {"Milliliter", "mL"},
        {"Cubic meter", "m³"},
        {"US gallon", "gal"},
        {"US quart", "qt"},
        {"US pint", "pt"},
        {"US cup", "cup"},
        {"US fluid ounce", "fl oz"},
        {"US tablespoon", "tbsp"},
        {"US teaspoon", "tsp"},
        {"Imperial gallon", "imp gal"},
        {"Cubic foot", "ft³"},
        {"Cubic inch", "in³"},
        {"Meter per second", "m/s"},
        {"Kilometer per hour", "km/h"},
        {"Mile per hour", "mph"},
        {"Knot", "kn"},
        {"Foot per second", "ft/s"},
        {"Second", "s"},
        {"Millisecond", "ms"},
        {"Microsecond", "µs"},
        {"Minute", "min"},
        {"Hour", "h"},
        {"Day", "d"},
        {"Week", "wk"},
        {"Year (365 days)", "yr"},
        {"Bit", "bit"},
        {"Byte", "B"},
        {"Kilobit", "kbit"},
        {"Megabit", "Mbit"},
        {"Gigabit", "Gbit"},
        {"Kilobyte", "kB"},
        {"Megabyte", "MB"},
        {"Gigabyte", "GB"},
        {"Terabyte", "TB"},
        {"Kibibyte", "KiB"},
        {"Mebibyte", "MiB"},
        {"Gibibyte", "GiB"},
        {"Tebibyte", "TiB"},
        {"Joule", "J"},
        {"Kilojoule", "kJ"},
        {"Calorie", "cal"},
        {"Kilocalorie", "kcal"},
        {"Watt hour", "Wh"},
        {"Kilowatt hour", "kWh"},
        {"British thermal unit", "BTU"},
        {"Foot pound", "ft lbf"},
        {"Electronvolt", "eV"},
        {"Watt", "W"},
        {"Kilowatt", "kW"},
        {"Megawatt", "MW"},
        {"Horsepower", "hp"},
        {"Metric horsepower", "PS"},
        {"BTU per hour", "BTU/h"},
        {"Pascal", "Pa"},
        {"Kilopascal", "kPa"},
        {"Bar", "bar"},
        {"Atmosphere", "atm"},
        {"Pound per square inch", "psi"},
        {"Millimeter of mercury", "mmHg"},
        {"Torr", "Torr"},
        {"Degree", "°"},
        {"Gradian", "grad"},
        {"Turn", "turn"},
        {"Arcminute", "arcmin"},
        {"Arcsecond", "arcsec"},
        {"Radian", "rad"},
    };
    int i = 0;
    CHECK(units_category_count() == CONVERT_CATEGORIES);
    for (int k = 0; k < CONVERT_CATEGORIES; k++) {
        for (int j = 0; j < units_unit_count(k); j++, i++) {
            if (i >= 101) {
                CHECK(false);
                return;
            }
            CHECK_TEXT(units_unit_name(k, j), labels[i][0]);
            CHECK_TEXT(units_unit_sign(k, j), labels[i][1]);
        }
    }
    CHECK(i == 101 && !units_unit_sign(-1, 0) && !units_unit_sign(0, 11));
}
static int edit_conversion(Converter *c, int side, const char *value) {
    Num n = parse(value);
    int err = converter_edit(c, side, &n);
    num_free(&n);
    return err;
}

static void test_converter(void) {
    test_unit_labels();
    Converter c;
    CHECK(converter_init(&c) == CALC_OK);
    CHECK(!converter_select(&c, 0, 6) && !edit_conversion(&c, 0, "26.2"));
    CHECK_TEXT(c.text[1], "42.1648128");
    CHECK(c.count == 3 && c.more[0].unit == 0 && c.more[1].unit == 7 && c.more[2].unit == 8);
    CHECK_TEXT(c.more[0].text, "42165");
    CHECK_TEXT(c.more[1].text, "46112");
    CHECK_TEXT(c.more[2].text, "138336");
    CHECK(!converter_select(&c, 0, 1) && !converter_select(&c, 1, 6) && !edit_conversion(&c, 0, "1"));
    Num mile = expr_eval("15625/25146", 11, ANGLE_DEG, NULL);
    CHECK_TEXT(c.text[1], "0.6213711922");
    CHECK(order_num(converter_value(&c, 1), &mile) == 0);
    CHECK(!converter_swap(&c));
    CHECK(c.input == 1 && c.pairs[0].unit[0] == 6 && c.pairs[0].unit[1] == 1);
    CHECK_TEXT(c.text[1], "1");
    CHECK_TEXT(c.text[0], "0.6213711922");
    CHECK(order_num(converter_value(&c, 0), &mile) == 0);
    CHECK(!converter_swap(&c));
    CHECK(c.input == 0 && c.pairs[0].unit[0] == 1 && c.pairs[0].unit[1] == 6);
    CHECK(order_num(converter_value(&c, 1), &mile) == 0);
    num_free(&mile);
    CHECK(!edit_conversion(&c, 1, "2"));
    CHECK_TEXT(c.text[0], "3.218688");
    CHECK(!converter_swap(&c) && !converter_select(&c, 1, 0));
    CHECK_TEXT(c.text[1], "3218.688");
    CHECK(!converter_category(&c, 2) && !converter_select(&c, 0, 1) && !converter_select(&c, 1, 2));
    CHECK(!edit_conversion(&c, 0, "0"));
    CHECK_TEXT(c.text[1], "32");
    CHECK(c.count == 2 && c.more[0].unit == 0 && c.more[1].unit == 3);
    CHECK_TEXT(c.more[0].text, "273");
    CHECK_TEXT(c.more[1].text, "492");
    CHECK(!converter_swap(&c) && c.input == 1 && c.pairs[2].unit[0] == 2);
    CHECK_TEXT(c.text[0], "32");
    CHECK(!edit_conversion(&c, 0, "212"));
    CHECK_TEXT(c.text[1], "100");
    CHECK(!converter_category(&c, 0) && c.pairs[0].unit[0] == 6 && c.pairs[0].unit[1] == 0);
    CHECK(!converter_select(&c, 0, 0));
    static const char *rounding[][2] = {{"-1.2345678905", "-1.234567891"},
                                        {"1.2345678904", "1.23456789"},
                                        {"9.9999999995", "10"},
                                        {"0.000123455", "0.00012346"},
                                        {"0.0012345678945", "0.001234567895"},
                                        {"1e-1233", "1e-1233"},
                                        {"1e+1233", "1e+1233"},
                                        {"-1.23456e-16", "-1.2346e-16"}};
    for (size_t i = 0; i < sizeof rounding / sizeof *rounding; i++) {
        CHECK(!edit_conversion(&c, 0, rounding[i][0]));
        CHECK_TEXT(c.text[1], rounding[i][1]);
    }
    CHECK(!converter_select(&c, 1, 1));
    CHECK(!edit_conversion(&c, 0, "-0.0001"));
    CHECK(c.count == 3 && c.more[0].unit == 2 && c.more[1].unit == 3 && c.more[2].unit == 4);
    CHECK_TEXT(c.more[0].text, "-0.01");
    CHECK_TEXT(c.more[2].text, "-100");
    CHECK(!edit_conversion(&c, 0, "0.012345"));
    CHECK_TEXT(c.more[0].text, "1.235");
    CHECK(!edit_conversion(&c, 0, "10000") && c.more[0].unit == 6);
    CHECK(!edit_conversion(&c, 0, "1e-11") && c.count == 1 && c.more[0].unit == 5);
    CHECK(!edit_conversion(&c, 0, "0") && !c.count && !c.more[0].text[0]);
    CHECK(!converter_select(&c, 0, 1) && !converter_select(&c, 1, 5));
    CHECK(edit_conversion(&c, 0, "1e1233") == CALC_OVERFLOW);
    CHECK(c.error == CALC_OVERFLOW && !c.count && !converter_value(&c, 1) && !c.text[1][0]);
    CHECK(!edit_conversion(&c, 0, "1") && !c.error);
    CHECK_TEXT(c.text[1], "1000000000000");
    Converter previous = c;
    CHECK(converter_category(&c, -1) == CALC_INVALID && converter_select(&c, 2, 1) == CALC_INVALID);
    CHECK(converter_select(&c, 0, INT32_MAX) == CALC_INVALID &&
          converter_edit(&c, 2, &c.value[0]) == CALC_INVALID);
    CHECK(!memcmp(&c, &previous, sizeof c));
    Num sample = parse("26.2");
    char short_text[3] = "xx";
    CHECK(num_format_sig(&sample, 10, 15, short_text, sizeof short_text) == CALC_OVERFLOW && !short_text[0]);
    Num zero = num_zero();
    CHECK(num_to_text(&zero, short_text, 1) == CALC_OVERFLOW && !short_text[0]);
    num_free(&zero);
    calc_fail_allocation(0, false);
    CHECK(!converter_edit(&c, 1, &sample));
    long total = calc_allocation_count();
    CHECK(total > 0);
    CHECK(!converter_edit(&c, 0, &sample));
    for (long i = 1; i <= total; i += total / 50 + 1) {
        previous = c;
        calc_fail_allocation(i, true);
        int err = converter_edit(&c, 1, &sample);
        calc_fail_allocation(0, false);
        CHECK(err == CALC_MEMORY && !memcmp(&previous, &c, sizeof c));
        CHECK(!converter_edit(&c, 1, &sample) && c.input == 1);
        CHECK(!converter_edit(&c, 0, &sample));
    }
    num_free(&sample);
    converter_free(&c);
}

static void test_converter_pairs(void) {
    Converter c, copy;
    CHECK(!converter_init(&c) && !converter_init(&copy));
    for (int k = 0; k < 12; k++) {
        CHECK(!converter_category(&c, k));
        CHECK(c.pairs[k].unit[0] == 0 && c.pairs[k].unit[1] == 1);
        CHECK(!converter_select(&c, 0, units_unit_count(k) - 1));
        CHECK(!converter_select(&c, 1, 2));
        CHECK(!converter_swap(&c));
    }
    CHECK(!converter_restore(&copy, c.pairs, c.category, c.input, converter_value(&c, c.input)));
    converter_free(&c);
    for (int k = 0; k < 12; k++) {
        CHECK(!converter_category(&copy, k));
        CHECK(copy.pairs[k].unit[0] == 2 && copy.pairs[k].unit[1] == units_unit_count(k) - 1);
    }
    Converter old = copy;
    UnitPair damaged[12];
    memcpy(damaged, copy.pairs, sizeof damaged);
    damaged[3].unit[1] = -1;
    CHECK(converter_restore(&copy, damaged, 0, 0, &copy.value[0]) == CALC_INVALID);
    CHECK(!memcmp(&old, &copy, sizeof old));
    converter_free(&copy);
}

static void put_u32_le(uint8_t *buf, uint32_t value) {
    for (int i = 0; i < 4; i++)
        buf[i] = (uint8_t)(value >> (8 * i));
}

static void seal_store(uint8_t *buf, size_t n) {
    uint32_t crc = UINT32_MAX;
    put_u32_le(buf + 8, (uint32_t)n);
    for (size_t i = 16; i < n; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xedb88320u * (crc & 1));
    }
    put_u32_le(buf + 12, ~crc);
}

static void test_s15_foundation(void) {
    /* std_recall_value preserves repeated equals, pending op, recovers from error, and rolls back on OOM. */
    Standard s;
    History h;
    history_init(&h);
    CHECK(std_init(&s, &h));
    press(&s, "5+2=");
    CHECK_TEXT(s.display, "7");
    Num ten = num_from_i64(10);
    CHECK(std_recall_value(&s, &ten) == CALC_OK);
    CHECK_TEXT(s.display, "10");
    CHECK_TEXT(s.expression, "");
    CHECK(!s.entering && !s.after_op && !s.error);
    press(&s, "=");
    CHECK_TEXT(s.display, "12");
    CHECK_TEXT(s.expression, "10 + 2 =");

    /* Pending binary operation preserved. */
    press(&s, "C5+");
    CHECK(std_recall_value(&s, &ten) == CALC_OK);
    CHECK_TEXT(s.display, "10");
    CHECK_TEXT(s.expression, "5 +");
    press(&s, "=");
    CHECK_TEXT(s.display, "15");

    /* Error recovery via std_recall_value while std_recall still rejects error. */
    CHECK(memory_write(s.memory, MEM_STORE, 0, &ten) == CALC_OK);
    press(&s, "C1/0=");
    CHECK(s.error == CALC_DIV_ZERO);
    CHECK(std_recall(&s, 0) == CALC_INVALID && s.error == CALC_DIV_ZERO);
    CHECK(std_recall_value(&s, &ten) == CALC_OK);
    CHECK(!s.error && !s.entering);
    CHECK_TEXT(s.display, "10");
    CHECK_TEXT(s.expression, "");
    press(&s, "3");
    CHECK_TEXT(s.display, "3");

    /* Allocation failure rollback on std_recall_value. */
    Num big = num_parse("123456789012345678901234567890", 30);
    Standard before = s;
    calc_fail_allocation(1, true);
    CHECK(std_recall_value(&s, &big) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK(!memcmp(&s, &before, sizeof s));
    CHECK(std_recall_value(&s, NULL) == CALC_INVALID);
    CHECK(std_recall_value(NULL, &ten) == CALC_INVALID);
    num_free(&big);
    num_free(&ten);
    std_free(&s);
    history_clear(&h);

    /* history_word_to_num covers unsigned 64-bit max, signed two's complement widths, invalid words, and OOM. */
    Num sentinel = num_from_i64(42), got = num_copy(&sentinel);
    char text[NUM_TEXT_MAX];
    const struct {
        HistoryWord word;
        const char *want;
    } word_cases[] = {
        {{UINT64_MAX, 10, 64, false}, "18446744073709551615"},
        {{0x8000000000000000ULL, 16, 64, true}, "-9223372036854775808"},
        {{0xFFULL, 16, 8, true}, "-1"},
        {{0x8000ULL, 16, 16, true}, "-32768"},
        {{0x7FFFFFFFULL, 16, 32, true}, "2147483647"},
        {{0xFFULL, 16, 8, false}, "255"},
        {{0ULL, 2, 8, true}, "0"},
    };
    for (size_t i = 0; i < sizeof word_cases / sizeof *word_cases; i++) {
        Num out = num_zero();
        num_free(&out);
        CHECK(history_word_to_num(word_cases[i].word, &out) == CALC_OK);
        CHECK(num_to_text(&out, text, sizeof text) == CALC_OK);
        CHECK_TEXT(text, word_cases[i].want);
        num_free(&out);
    }
    const HistoryWord bad_words[] = {
        {1, 3, 8, false},
        {1, 10, 12, false},
        {0x100, 16, 8, false},
    };
    for (size_t i = 0; i < sizeof bad_words / sizeof *bad_words; i++) {
        CHECK(history_word_to_num(bad_words[i], &got) == CALC_INVALID);
        CHECK(order_num(&got, &sentinel) == 0);
    }
    CHECK(history_word_to_num(word_cases[0].word, NULL) == CALC_INVALID);
    calc_fail_allocation(1, true);
    CHECK(history_word_to_num(word_cases[0].word, &got) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK(order_num(&got, &sentinel) == 0);
    num_free(&got);
    num_free(&sentinel);

    /* Per-entry places in Memory and History across equal values, M+/M-, removal, eviction, and clear. */
    Memory mem = {0};
    Num eq = num_parse("1435.2", 6);
    CHECK(memory_write_places(&mem, MEM_STORE, 0, &eq, 0) == CALC_OK);
    CHECK(memory_write_places(&mem, MEM_STORE, 0, &eq, 2) == CALC_OK);
    CHECK(memory_write_places(&mem, MEM_STORE, 0, &eq, 5) == CALC_OK);
    CHECK(memory_places(&mem, 0) == 5 && memory_places(&mem, 1) == 2 && memory_places(&mem, 2) == 0);
    CHECK(!memory_set_places(&mem, 0, NUM_SHOWN_DIGITS + 1));
    CHECK(memory_write_places(&mem, MEM_STORE, 0, &eq, NUM_SHOWN_DIGITS + 1) == CALC_INVALID);
    CHECK(memory_write_places(&mem, MEM_ADD, 1, &eq, 1) == CALC_OK && memory_places(&mem, 1) == 2);
    CHECK(memory_write_places(&mem, MEM_SUBTRACT, 1, &eq, 4) == CALC_OK && memory_places(&mem, 1) == 4);
    CHECK(memory_remove(&mem, 1));
    CHECK(memory_places(&mem, 0) == 5 && memory_places(&mem, 1) == 0 && memory_places(&mem, 2) == 0);
    for (int i = 0; i < MEMORY_LIMIT; i++)
        CHECK(memory_write_places(&mem, MEM_STORE, 0, &eq, (uint8_t)(i % (NUM_SHOWN_DIGITS + 1))) == CALC_OK);
    CHECK(mem.count == MEMORY_LIMIT);
    CHECK(memory_places(&mem, 0) == (uint8_t)((MEMORY_LIMIT - 1) % (NUM_SHOWN_DIGITS + 1)));
    CHECK(memory_places(&mem, MEMORY_LIMIT - 1) == 0);
    memory_clear(&mem);
    CHECK(mem.count == 0 && memory_places(&mem, 0) == 0);

    history_init(&h);
    for (int i = 0; i < HISTORY_CAPACITY + 2; i++) {
        CHECK(history_add(&h, HISTORY_STANDARD, "1435.2", "1435.2", &eq) == CALC_OK);
        CHECK(history_set_places(&h, 0, (uint8_t)(i % (NUM_SHOWN_DIGITS + 1))));
    }
    CHECK(history_count(&h) == HISTORY_CAPACITY);
    CHECK(history_get(&h, 0)->places == (uint8_t)((HISTORY_CAPACITY + 1) % (NUM_SHOWN_DIGITS + 1)));
    CHECK(history_get(&h, HISTORY_CAPACITY - 1)->places == 2);
    CHECK(!history_set_places(&h, 0, NUM_SHOWN_DIGITS + 1));
    CHECK(!history_set_places(&h, HISTORY_CAPACITY, 1));
    history_clear(&h);

    /* Store round-trip of EXT_PLACES alongside unknown extensions, v1 byte identity when zero, and corruption checks. */
    Store *st = store_new();
    CHECK(st);
    uint8_t *b0 = NULL, *b1 = NULL;
    size_t n0 = 0, n1 = 0;
    CHECK(store_encode(st, &b0, &n0) == STORE_OK);
    CHECK(memory_write_places(st->standard.memory, MEM_STORE, 0, &eq, 0) == CALC_OK);
    CHECK(history_add(&st->history, HISTORY_STANDARD, "1435.2", "1435.2", &eq) == CALC_OK);
    CHECK(store_encode(st, &b1, &n1) == STORE_OK);
    Store *dec0 = NULL;
    CHECK(store_decode(b1, n1, &dec0) == STORE_OK && dec0->extension_size == 0);
    CHECK(memory_places(dec0->standard.memory, 0) == 0 && history_get(&dec0->history, 0)->places == 0);
    store_free(dec0);
    calc_free(b0);
    calc_free(b1);

    /* Add equal-value duplicate with distinct places plus unknown extensions 42 and 77. */
    CHECK(memory_write_places(st->standard.memory, MEM_STORE, 0, &eq, 2) == CALC_OK);
    CHECK(history_add(&st->history, HISTORY_STANDARD, "1435.20", "1435.2", &eq) == CALC_OK);
    CHECK(history_set_places(&st->history, 0, 2));
    static const uint8_t unknown_ext[] = {42, 0, 0, 0, 2, 0, 0, 0, 17, 18, 77, 0, 0, 0, 1, 0, 0, 0, 255};
    st->extensions = calc_alloc(sizeof unknown_ext);
    CHECK(st->extensions);
    memcpy(st->extensions, unknown_ext, sizeof unknown_ext);
    st->extension_size = sizeof unknown_ext;
    uint8_t *bytes = NULL;
    size_t len = 0;
    CHECK(store_encode(st, &bytes, &len) == STORE_OK);
    Store *rt = NULL;
    CHECK(store_decode(bytes, len, &rt) == STORE_OK);
    CHECK(memory_places(rt->standard.memory, 0) == 2 && memory_places(rt->standard.memory, 1) == 0);
    CHECK(history_get(&rt->history, 0)->places == 2 && history_get(&rt->history, 1)->places == 0);
    CHECK(rt->extension_size == sizeof unknown_ext && !memcmp(rt->extensions, unknown_ext, sizeof unknown_ext));
    store_free(rt);

    /* Reject wrong length, out-of-range places, and duplicate EXT_PLACES. */
    Store *bad = NULL;
    bytes[len - 8] = 3;
    seal_store(bytes, len);
    CHECK(store_decode(bytes, len, &bad) == STORE_DAMAGED && !bad);
    bytes[len - 8] = 4;
    bytes[len - 1] = NUM_SHOWN_DIGITS + 1;
    seal_store(bytes, len);
    CHECK(store_decode(bytes, len, &bad) == STORE_DAMAGED && !bad);
    bytes[len - 1] = 0;
    seal_store(bytes, len);
    uint8_t *dup = calc_alloc(len + 12);
    CHECK(dup);
    memcpy(dup, bytes, len);
    memcpy(dup + len, bytes + len - 12, 12);
    seal_store(dup, len + 12);
    CHECK(store_decode(dup, len + 12, &bad) == STORE_DAMAGED && !bad);
    calc_free(dup);

    /* OOM during store_decode with both unknown extensions and EXT_PLACES leaves zero leaks. */
    calc_fail_allocation(0, false);
    CHECK(store_decode(bytes, len, &rt) == STORE_OK);
    long allocs = calc_allocation_count();
    store_free(rt);
    CHECK(allocs > 0);
    for (long i = 1; i <= allocs; i += allocs / 25 + 1) {
        calc_fail_allocation(i, true);
        StoreResult res = store_decode(bytes, len, &bad);
        calc_fail_allocation(0, false);
        CHECK(res == STORE_MEMORY && !bad);
    }
    calc_free(bytes);
    store_free(st);
    num_free(&eq);
}

static void test_s16_scientific_engine(void) {
    History h;
    history_init(&h);
    Memory m = {0};
    Scientific s;
    CHECK(sci_init(&s, &h, &m));

    /* 20 auto-closable unfinished expressions with exact expected results. */
    static const struct { const char *in, *closed, *want; } closable[20] = {
        {"(2+3", "(2+3)", "5"},
        {"((1+2", "((1+2))", "3"},
        {"sin(30", "sin(30)", "0.5"},
        {"cos(60", "cos(60)", "0.5"},
        {"tan(45", "tan(45)", "1"},
        {"asin(0.5", "asin(0.5)", "30"},
        {"acos(0.5", "acos(0.5)", "60"},
        {"atan(1", "atan(1)", "45"},
        {"sqrt(16", "sqrt(16)", "4"},
        {"cbrt(27", "cbrt(27)", "3"},
        {"root(32,5", "root(32,5)", "2"},
        {"abs(-9", "abs(-9)", "9"},
        {"log(1000", "log(1000)", "3"},
        {"ln(exp(2", "ln(exp(2))", "2"},
        {"2*(3+4", "2*(3+4)", "14"},
        {"(2+3)*(4+5", "(2+3)*(4+5)", "45"},
        {"sin(30)+sqrt(16", "sin(30)+sqrt(16)", "4.5"},
        {"(1+(2+(3", "(1+(2+(3)))", "6"},
        {"root(27,3)+abs(-1", "root(27,3)+abs(-1)", "4"},
        {"(5 mod 3)+(5 mod 3", "(5 mod 3)+(5 mod 3)", "4"},
    };
    for (int i = 0; i < 20; i++) {
        sci_clear(&s);
        sci_set_angle(&s, ANGLE_DEG);
        sci_insert(&s, closable[i].in);
        CHECK(sci_equals(&s) == CALC_OK);
        CHECK(s.finished && !s.has_error_pos && s.caret == s.length);
        CHECK_TEXT(s.text, closable[i].closed);
        CHECK_TEXT(s.display, closable[i].want);
    }

    /* 20 genuinely unfinished or malformed expressions with intact text and exact error_pos/caret. */
    static const struct { const char *in; int err; size_t pos; } bad[20] = {
        {"2+", CALC_UNFINISHED, 2},
        {"2-", CALC_UNFINISHED, 2},
        {"2*", CALC_UNFINISHED, 2},
        {"2/", CALC_UNFINISHED, 2},
        {"2^", CALC_UNFINISHED, 2},
        {"5 mod ", CALC_UNFINISHED, 6},
        {"5 mod", CALC_UNFINISHED, 5},
        {"-", CALC_UNFINISHED, 1},
        {"+", CALC_UNFINISHED, 1},
        {"√", CALC_UNFINISHED, 3},
        {"sin", CALC_UNFINISHED, 3},
        {"cos", CALC_UNFINISHED, 3},
        {"log", CALC_UNFINISHED, 3},
        {"sin(30+", CALC_UNFINISHED, 7},
        {"2+(3*", CALC_UNFINISHED, 5},
        {"root(8,", CALC_UNFINISHED, 7},
        {"(", CALC_SYNTAX, 1},
        {"()", CALC_SYNTAX, 1},
        {"(2+3))", CALC_SYNTAX, 5},
        {"2+@3", CALC_SYNTAX, 2},
    };
    for (int i = 0; i < 20; i++) {
        sci_clear(&s);
        sci_insert(&s, bad[i].in);
        size_t hist_before = history_count(&h);
        CHECK(sci_equals(&s) == bad[i].err);
        CHECK(!s.finished && s.has_error_pos);
        CHECK_TEXT(s.text, bad[i].in);
        CHECK(s.error_pos == bad[i].pos && s.caret == bad[i].pos);
        CHECK(history_count(&h) == hist_before);
    }

    /* Caret movement across multi-byte UTF-8 symbols, mid-insert, erase, and CE termination at 0. */
    sci_clear(&s);
    sci_insert(&s, "π×√9");
    CHECK(s.caret == s.length);
    sci_move_caret(&s, -1); /* before 9 */
    sci_move_caret(&s, -1); /* before √ */
    CHECK(s.caret == 4);
    sci_insert_at(&s, "2");
    CHECK_TEXT(s.text, "π×2√9");
    sci_move_caret(&s, -2); /* Home */
    CHECK(s.caret == 0);
    sci_ce_at(&s); /* must terminate cleanly without modifying text */
    CHECK(s.caret == 0);
    CHECK_TEXT(s.text, "π×2√9");
    sci_move_caret(&s, 2); /* End */
    CHECK(s.caret == s.length);
    sci_insert_at(&s, "+sin(");
    sci_erase_at(&s); /* removes whole sin( */
    CHECK_TEXT(s.text, "π×2√9+");
    sci_backspace_at(&s);
    sci_insert_at(&s, "+123+45");
    sci_set_caret(&s, s.length - 3); /* after 123, before +45 */
    sci_ce_at(&s); /* removes 123 only, preserves prefix and +45 */
    CHECK_TEXT(s.text, "π×2√9++45");
    /* Snapping inside UTF-8 continuation bytes moves back to lead byte. */
    sci_set_caret(&s, 1);
    CHECK(s.caret == 0);

    /* Mid-expression sci_recall_at preserves both halves, negative and fractional wrapping, and overflow refusal. */
    sci_clear(&s);
    sci_insert(&s, "2+3");
    sci_set_caret(&s, 2); /* between + and 3 */
    Num neg_third = num_error(CALC_OK);
    Num one = num_from_i64(1), neg_three = num_from_i64(-3);
    neg_third = num_div(&one, &neg_three);
    num_free(&one); num_free(&neg_three);
    CHECK(sci_recall_at(&s, &neg_third) == CALC_OK);
    CHECK_TEXT(s.text, "2+(-1/3)3");
    num_free(&neg_third);
    Num huge = num_from_decimal_exact("1", 1, false, 1233);
    CHECK(sci_recall_at(&s, &huge) == CALC_OVERFLOW);
    CHECK_TEXT(s.text, "2+(-1/3)3");
    num_free(&huge);

    /* History recall, mid-expression edit, re-evaluation, and angle restoration. */
    sci_clear(&s);
    sci_set_angle(&s, ANGLE_DEG);
    sci_insert(&s, "sin(30)+1");
    CHECK(sci_equals(&s) == CALC_OK);
    CHECK_TEXT(s.display, "1.5");
    const HistoryEntry *deg_entry = history_get(&h, 0);
    sci_set_angle(&s, ANGLE_RAD);
    CHECK(sci_recall_expression(&s, deg_entry) == CALC_OK && s.angle == ANGLE_DEG);
    sci_set_caret(&s, 6); /* between 0 and ) */
    sci_backspace_at(&s);
    sci_backspace_at(&s);
    sci_insert_at(&s, "90");
    CHECK_TEXT(s.text, "sin(90)+1");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "2"));

    /* Ctrl+K inserts π; post-equals operator continues from exact ans, digit starts fresh. */
    sci_clear(&s);
    int pi_idx = pad_input(PAD_SCI, false, 'K', PAD_CTRL_MOD);
    CHECK(pi_idx >= 0 && pad_scientific(&s, pi_idx));
    CHECK_TEXT(s.text, "π");
    sci_clear(&s);
    sci_insert(&s, "1/3");
    CHECK(sci_equals(&s) == CALC_OK);
    sci_insert_at(&s, "*");
    sci_insert_at(&s, "3");
    CHECK_TEXT(s.text, "ans*3");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "1"));
    sci_insert_at(&s, "7");
    CHECK_TEXT(s.text, "7");

    /* CALC_MEMORY rollback across eval, num_to_text, and history_add_scientific, then clean retry. */
    sci_clear(&s);
    sci_insert(&s, "7");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "7"));
    sci_clear(&s);
    sci_insert(&s, "(2+3");
    sci_set_caret(&s, 2);
    s.history = NULL;
    calc_fail_allocation(0, false);
    CHECK(sci_equals(&s) == CALC_OK);
    long eval_fmt_allocs = calc_allocation_count();
    CHECK(eval_fmt_allocs > 0);
    s.history = &h;
    sci_clear(&s);
    sci_insert(&s, "7");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "7"));
    sci_clear(&s);
    sci_insert(&s, "(2+3");
    sci_set_caret(&s, 2);
    size_t hb_total = history_count(&h);
    calc_fail_allocation(0, false);
    CHECK(sci_equals(&s) == CALC_OK);
    long total_allocs = calc_allocation_count();
    CHECK(total_allocs > eval_fmt_allocs);
    (void)hb_total;

    long failed_eval_fmt = 0, failed_history = 0;
    for (long fstep = 1; fstep <= total_allocs; fstep++) {
        sci_clear(&s);
        sci_insert(&s, "7");
        CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "7"));
        sci_clear(&s);
        sci_insert(&s, "(2+3");
        sci_set_caret(&s, 2);
        Num ans_before = num_copy(&s.ans);
        size_t hb = history_count(&h);
        calc_fail_allocation(fstep, true);
        int er = sci_equals(&s);
        calc_fail_allocation(0, false);
        if (er == CALC_MEMORY) {
            if (fstep <= eval_fmt_allocs) failed_eval_fmt++;
            else failed_history++;
            CHECK_TEXT(s.text, "(2+3");
            CHECK(s.length == 4 && s.caret == 2);
            CHECK(order_num(&s.ans, &ans_before) == 0 && !s.has_prev_ans);
            CHECK_TEXT(s.display, "0");
            CHECK(!s.finished && !s.has_error_pos && s.error == CALC_OK && history_count(&h) == hb);
            CHECK(sci_equals(&s) == CALC_OK);
            CHECK(s.finished && txt_eq(s.display, "5") && s.has_prev_ans &&
                  order_num(&s.prev_ans, &ans_before) == 0 && history_count(&h) == hb + 1);
        } else {
            CHECK(er == CALC_OK && s.finished && txt_eq(s.display, "5") && history_count(&h) == hb + 1);
        }
        num_free(&ans_before);
    }
    CHECK(failed_eval_fmt > 0 && failed_history > 0);

    /* Plan review #1: grammar-only expr_validate rejects bad or over-nested suffixes after arithmetic errors. */
    size_t vpos = 0;
    CHECK(expr_validate("1/0", 3, &vpos) == CALC_OK);
    CHECK(expr_validate("1/0+garbage", 11, &vpos) == CALC_SYNTAX && vpos == 4);
    CHECK(expr_validate("1/0+", 4, &vpos) == CALC_UNFINISHED && vpos == 4);
    char deep_err[224];
    memcpy(deep_err, "1/0+", 4);
    for (int i = 0; i < 105; i++) deep_err[4 + i] = '(';
    deep_err[109] = '1';
    for (int i = 0; i < 105; i++) deep_err[110 + i] = ')';
    deep_err[215] = 0;
    CHECK(expr_validate(deep_err, 215, &vpos) == CALC_SYNTAX);
    sci_clear(&s);
    sci_insert(&s, "2+");
    CHECK(sci_paste_expression(&s, "1/0+garbage", 11) == CALC_SYNTAX);
    CHECK(sci_paste_expression(&s, "1/0+", 4) == CALC_UNFINISHED);
    CHECK(sci_paste_expression(&s, deep_err, 215) == CALC_SYNTAX);
    CHECK_TEXT(s.text, "2+");

    /* Plan review #2: operand vs whole-expression paste wrapping and identifier boundaries. */
    sci_clear(&s);
    sci_insert(&s, "2×");
    CHECK(sci_paste_expression(&s, "3+4", 3) == CALC_OK);
    CHECK_TEXT(s.text, "2×(3+4)");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "14"));
    /* Whole-expression paste when finished replaces without outer parens. */
    CHECK(sci_paste_expression(&s, "3+4", 3) == CALC_OK);
    CHECK_TEXT(s.text, "3+4");
    sci_clear(&s);
    sci_insert(&s, "2×");
    CHECK(sci_paste_expression(&s, "-3+4", 4) == CALC_OK);
    CHECK_TEXT(s.text, "2×(-3+4)");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "2"));
    sci_clear(&s);
    sci_insert(&s, "2");
    CHECK(sci_paste_expression(&s, "3+4", 3) == CALC_OK);
    CHECK_TEXT(s.text, "2(3+4)");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "14"));
    sci_clear(&s);
    sci_insert(&s, "×2");
    sci_set_caret(&s, 0);
    CHECK(sci_paste_expression(&s, "3+4", 3) == CALC_OK);
    CHECK_TEXT(s.text, "(3+4)×2");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "14"));
    sci_clear(&s);
    sci_insert(&s, "2×");
    CHECK(sci_paste_expression(&s, "(3+4)", 5) == CALC_OK);
    CHECK_TEXT(s.text, "2×(3+4)");
    sci_clear(&s);
    sci_insert(&s, "ans");
    CHECK(sci_paste_expression(&s, "cbrt(8)", 7) == CALC_OK);
    CHECK_TEXT(s.text, "ans(cbrt(8))");
    /* Wrapping parens capacity check is atomic. */
    sci_clear(&s);
    char almost[SCI_MAX_EXPRESSION + 1];
    memset(almost, '1', SCI_MAX_EXPRESSION - 4);
    almost[SCI_MAX_EXPRESSION - 4] = 0;
    sci_insert(&s, almost);
    CHECK(sci_paste_expression(&s, "3+4", 3) == CALC_OVERFLOW); /* needs 5 bytes with parens */
    CHECK(s.length == SCI_MAX_EXPRESSION - 4);

    /* Plan review #4: atomic token insertion refuses multibyte tokens and finished continuation on overflow. */
    sci_clear(&s);
    memset(almost, '1', SCI_MAX_EXPRESSION - 1);
    almost[SCI_MAX_EXPRESSION - 1] = 0;
    sci_insert(&s, almost);
    CHECK(sci_try_insert_at(&s, "√(") == CALC_OVERFLOW);
    CHECK(sci_try_insert_at(&s, "π") == CALC_OVERFLOW);
    CHECK(sci_try_insert_at(&s, "sin(") == CALC_OVERFLOW);
    CHECK(s.length == SCI_MAX_EXPRESSION - 1);
    sci_backspace_at(&s);
    sci_backspace_at(&s);
    sci_backspace_at(&s);
    CHECK(sci_try_insert_at(&s, "√(") == CALC_OK);
    CHECK(s.length == SCI_MAX_EXPRESSION);

    /* Round 1 #1, #2, #4, #5, #6 regressions. */
    /* #1: 101 nested √ signs exceed SCI_MAX_DEPTH in expr_validate, expr_eval, and sci_paste_expression. */
    char deep_rad[320];
    size_t dr = 0;
    for (int i = 0; i < 101; i++) {
        memcpy(deep_rad + dr, "\xE2\x88\x9A", 3);
        dr += 3;
    }
    deep_rad[dr++] = '1';
    deep_rad[dr] = 0;
    CHECK(expr_validate(deep_rad, dr, &vpos) == CALC_SYNTAX);
    CHECK_TEXT(eval(deep_rad), "!Syntax error");
    char deep_rad_err[328];
    memcpy(deep_rad_err, "1/0+", 4);
    memcpy(deep_rad_err + 4, deep_rad, dr + 1);
    CHECK(expr_validate(deep_rad_err, dr + 4, &vpos) == CALC_SYNTAX);
    sci_clear(&s);
    sci_insert(&s, "2+");
    CHECK(sci_paste_expression(&s, deep_rad, dr) == CALC_SYNTAX);
    CHECK_TEXT(s.text, "2+");

    /* #2: whole-expression paste with leading operator after Equals replaces instead of continuing ans. */
    sci_clear(&s);
    sci_insert(&s, "5");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "5"));
    CHECK(sci_paste_expression(&s, "+3+4", 4) == CALC_OK);
    CHECK_TEXT(s.text, "+3+4");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "7"));
    CHECK(sci_paste_expression(&s, "-3+4", 4) == CALC_OK);
    CHECK_TEXT(s.text, "-3+4");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "1"));
    CHECK(sci_paste_expression(&s, "−3+4", txt_len("−3+4")) == CALC_OK);
    CHECK_TEXT(s.text, "−3+4");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "1"));

    /* #4: Unicode minus in scientific-notation exponent (emitted by keyboard '-'). */
    CHECK_TEXT(eval("2e−3"), "0.002");
    CHECK_TEXT(eval("2E−3"), "0.002");
    CHECK_TEXT(eval("2e−3+1"), "1.002");
    size_t uep = 0;
    Num ue = expr_eval_at("2e−", txt_len("2e−"), ANGLE_DEG, NULL, &uep);
    CHECK(num_err(&ue) == CALC_UNFINISHED && uep == txt_len("2e−"));
    num_free(&ue);

    /* #5: radical binds to its primary operand before outer postfix %, !, and ². */
    CHECK_TEXT(eval("√(9)%"), "0.03");
    CHECK_TEXT(eval("√(9)!"), "6");
    CHECK_TEXT(eval("√(9)²"), "9");
    CHECK_TEXT(eval("√(16)%"), "0.04");
    CHECK_TEXT(eval("√9%"), "0.03");
    CHECK_TEXT(eval("√9!"), "6");
    CHECK_TEXT(eval("√√16"), "2");

    /* #6: sci_reopen keeps s.display consistent with restored prev_ans. */
    sci_clear(&s);
    sci_insert(&s, "5");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "5"));
    sci_insert(&s, "ans+2");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "7"));
    sci_reopen(&s);
    CHECK(!s.finished && txt_eq(s.display, "5") && txt_eq(s.text, "ans+2"));

    /* Plan review #5: reopen after Equals restores original ans (including repeated Equals & MS before reopen). */
    sci_clear(&s);
    sci_insert(&s, "5");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "5"));
    sci_insert(&s, "ans+2");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "7"));
    CHECK(sci_memory(&s, MEM_STORE, 0) == CALC_OK);
    Num mv = num_zero();
    CHECK(num_cmp(memory_get(&m, 0), &s.ans, &(int){0}) == 0);
    num_free(&mv);
    sci_backspace_at(&s);
    sci_insert_at(&s, "3");
    CHECK_TEXT(s.text, "ans+3");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "8"));
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "11"));
    sci_reopen(&s);
    CHECK(!s.finished && txt_eq(s.text, "ans+3"));
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "11"));

    /* sci_paste_expression validates atomically and rejects bad UTF-8, NUL, control, oversized, nested, prose. */
    sci_clear(&s);
    sci_insert(&s, "1+");
    CHECK(sci_paste_expression(&s, "root(32,5)", 10) == CALC_OK);
    CHECK_TEXT(s.text, "1+root(32,5)");
    CHECK(sci_paste_expression(&s, "1\0+2", 4) == CALC_SYNTAX);
    CHECK(sci_paste_expression(&s, "\xFF\xFE", 2) == CALC_SYNTAX);
    CHECK(sci_paste_expression(&s, "1\n2", 3) == CALC_SYNTAX);
    CHECK(sci_paste_expression(&s, "hello", 5) == CALC_SYNTAX);
    CHECK(sci_paste_expression(&s, "12 apples", 9) == CALC_SYNTAX);
    CHECK(sci_paste_expression(&s, "2+", 2) == CALC_UNFINISHED);
    char big[SCI_MAX_EXPRESSION + 2];
    memset(big, '1', sizeof big);
    CHECK(sci_paste_expression(&s, big, SCI_MAX_EXPRESSION + 1) == CALC_OVERFLOW);
    char deep[220];
    for (int i = 0; i < 105; i++) deep[i] = '(';
    deep[105] = '1';
    for (int i = 0; i < 105; i++) deep[106 + i] = ')';
    CHECK(sci_paste_expression(&s, deep, 211) == CALC_SYNTAX);
    CHECK_TEXT(s.text, "1+root(32,5)");

    /* Deep auto-close overflow on sci_equals keeps original text. */
    sci_clear(&s);
    memset(big, '(', SCI_MAX_EXPRESSION);
    big[SCI_MAX_EXPRESSION] = 0;
    sci_insert(&s, big);
    CHECK(sci_equals(&s) == CALC_OVERFLOW);
    CHECK(s.length == SCI_MAX_EXPRESSION && !s.finished && s.has_error_pos);

    /* RAD vs DEG inverse trig. */
    sci_clear(&s);
    sci_set_angle(&s, ANGLE_RAD);
    sci_insert(&s, "asin(1)*2");
    CHECK(sci_equals(&s) == CALC_OK);
    CHECK_TEXT(s.display, "3.1415926535897932384626433832795");

    sci_free(&s);
    memory_clear(&m);
    history_clear(&h);
}

static void test_per_entry_memory_arith(void) {
    Memory m = {0};
    Num one = num_from_i64(1), five = num_from_i64(5), ten = num_from_i64(10), dup = num_from_i64(10);
    /* V4: empty list, negative index, index == count, invalid key, invalid places all return CALC_INVALID. */
    CHECK(memory_update_at(&m, MEM_ADD, 0, &one, 0) == CALC_INVALID && m.count == 0 && m.gen == 0);
    CHECK(memory_update_at(&m, MEM_SUBTRACT, 0, &one, 0) == CALC_INVALID && m.count == 0 && m.gen == 0);
    CHECK(memory_replace_at(&m, 0, &one, 0) == CALC_INVALID && m.count == 0 && m.gen == 0);
    CHECK(memory_write_places(&m, MEM_STORE, 0, &ten, 1) == CALC_OK);
    CHECK(memory_write_places(&m, MEM_STORE, 0, &dup, 0) == CALC_OK);
    CHECK(memory_write_places(&m, MEM_STORE, 0, &five, 2) == CALC_OK);
    uint64_t g0 = m.gen, eg0 = memory_entry_gen(&m, 0), eg1 = memory_entry_gen(&m, 1);
    CHECK(memory_update_at(&m, MEM_ADD, -1, &one, 0) == CALC_INVALID && m.gen == g0);
    CHECK(memory_update_at(&m, MEM_ADD, m.count, &one, 0) == CALC_INVALID && m.gen == g0);
    CHECK(memory_update_at(&m, MEM_STORE, 0, &one, 0) == CALC_INVALID && m.gen == g0);
    CHECK(memory_update_at(&m, MEM_ADD, 0, &one, NUM_SHOWN_DIGITS + 1) == CALC_INVALID && m.gen == g0);
    CHECK(memory_replace_at(&m, -1, &one, 0) == CALC_INVALID && m.gen == g0);
    CHECK(memory_replace_at(&m, m.count, &one, 0) == CALC_INVALID && m.gen == g0);
    CHECK(memory_replace_at(&m, 0, &one, NUM_SHOWN_DIGITS + 1) == CALC_INVALID && m.gen == g0);

    /* Update middle duplicate entry; other entries and places stay untouched; entry_gen bumps only on target. */
    uint64_t id_mid = memory_id(&m, 1), id_last = memory_id(&m, 2);
    CHECK(id_mid != id_last && memory_find_id(&m, id_mid) == 1);
    CHECK(memory_update_at(&m, MEM_ADD, 1, &five, 3) == CALC_OK);
    CHECK(memory_entry_gen(&m, 0) == eg0 && memory_entry_gen(&m, 1) == eg1 + 1);
    CHECK(memory_places(&m, 0) == 2 && memory_places(&m, 1) == 3 && memory_places(&m, 2) == 1);
    check_list(&m, (int[]){5, 15, 10}, 3);
    CHECK(memory_update_at(&m, MEM_SUBTRACT, 2, &one, 0) == CALC_OK);
    CHECK(memory_places(&m, 2) == 1);
    check_list(&m, (int[]){5, 15, 9}, 3);

    /* Replace atomicity under allocation failure. */
    uint64_t pre_g = m.gen, pre_eg = memory_entry_gen(&m, 1);
    calc_fail_allocation(1, true);
    CHECK(memory_replace_at(&m, 1, &ten, 4) == CALC_MEMORY);
    calc_fail_allocation(0, false);
    CHECK(m.gen == pre_g && memory_entry_gen(&m, 1) == pre_eg && memory_places(&m, 1) == 3);
    check_list(&m, (int[]){5, 15, 9}, 3);
    CHECK(memory_replace_at(&m, 1, &ten, 0) == CALC_OK && memory_places(&m, 1) == 0);
    check_list(&m, (int[]){5, 10, 9}, 3);

    /* Overflow refusal leaves entire list intact. */
    Num edge = num_parse("1e1233", 6);
    CHECK(!num_err(&edge));
    CHECK(memory_replace_at(&m, 0, &edge, 0) == CALC_OK);
    uint64_t ov_g = m.gen, ov_eg = memory_entry_gen(&m, 0);
    CHECK(memory_update_at(&m, MEM_ADD, 0, &edge, 0) == CALC_OVERFLOW);
    CHECK(m.gen == ov_g && memory_entry_gen(&m, 0) == ov_eg);
    num_free(&edge);

    /* Full 100-entry capacity eviction preserves target identity for shifted entries and drops evicted ID. */
    memory_clear(&m);
    for (int i = 0; i < MEMORY_LIMIT; i++) {
        Num v = num_from_i64(i);
        CHECK(memory_write(&m, MEM_STORE, 0, &v) == CALC_OK);
        num_free(&v);
    }
    uint64_t id_oldest = memory_id(&m, MEMORY_LIMIT - 1), id_mid100 = memory_id(&m, 50);
    CHECK(memory_update_at(&m, MEM_ADD, 50, &ten, 0) == CALC_OK);
    CHECK(memory_write(&m, MEM_STORE, 0, &one) == CALC_OK);
    CHECK(m.count == MEMORY_LIMIT);
    CHECK(memory_find_id(&m, id_oldest) == -1);
    CHECK(memory_find_id(&m, id_mid100) == 51);
    int64_t got51 = 0;
    CHECK(num_to_i64(memory_get(&m, 51), &got51) && got51 == 59);
    memory_clear(&m);

    /* Standard std_memory_at: after_op -> CALC_UNFINISHED, places handoff, pending op, OOM atomicity. */
    Standard s;
    CHECK(std_init(&s, NULL));
    CHECK(memory_write_places(s.memory, MEM_STORE, 0, &ten, 0) == CALC_OK);
    press(&s, "12+");
    CHECK(std_memory_at(&s, MEM_ADD, 0, 0) == CALC_UNFINISHED);
    CHECK(std_memory_at(&s, MEM_SUBTRACT, 0, 0) == CALC_UNFINISHED);
    check_list(s.memory, (int[]){10}, 1);
    press(&s, "C1.200");
    CHECK(std_memory_at(&s, MEM_ADD, 0, 3) == CALC_OK && memory_places(s.memory, 0) == 3);
    char txt[64];
    CHECK(num_to_text(memory_get(s.memory, 0), txt, sizeof txt) == CALC_OK && txt_eq(txt, "11.2"));
    /* Pending binary op after typing second operand evaluates operand without consuming pending op. */
    press(&s, "C12+3");
    CHECK(std_memory_at(&s, MEM_ADD, 0, 0) == CALC_OK && s.pending == STD_OP_ADD);
    CHECK(num_to_text(memory_get(s.memory, 0), txt, sizeof txt) == CALC_OK && txt_eq(txt, "26.2"));
    /* Sweep allocation failures across std_memory_at while entering. */
    for (int k = 1; k <= 12; k++) {
        press(&s, "C2.5");
        uint64_t mg = s.memory->gen, meg = memory_entry_gen(s.memory, 0);
        char before_disp[NUM_TEXT_MAX];
        txt_set(before_disp, sizeof before_disp, s.display);
        calc_fail_allocation(k, true);
        int err = std_memory_at(&s, MEM_ADD, 0, 1);
        calc_fail_allocation(0, false);
        if (err == CALC_MEMORY) {
            CHECK(s.memory->gen == mg && memory_entry_gen(s.memory, 0) == meg);
            CHECK(txt_eq(s.display, before_disp) && s.entering);
        } else {
            CHECK(err == CALC_OK);
            break;
        }
    }
    /* Scientific sci_memory_at: finished, unfinished valid, incomplete refusal, error state. */
    Scientific sc;
    CHECK(sci_init(&sc, NULL, s.memory));
    CHECK(memory_replace_at(s.memory, 0, &ten, 0) == CALC_OK);
    sci_insert_at(&sc, "2+3");
    CHECK(sci_equals(&sc) == CALC_OK);
    uint64_t sg = s.memory->gen;
    CHECK(sci_memory_at(&sc, MEM_ADD, 0) == CALC_OK && s.memory->gen == sg + 1);
    CHECK(num_to_text(memory_get(s.memory, 0), txt, sizeof txt) == CALC_OK && txt_eq(txt, "15"));
    sci_clear(&sc);
    sci_insert_at(&sc, "2+3*4");
    sg = s.memory->gen;
    CHECK(sci_memory_at(&sc, MEM_ADD, 0) == CALC_OK && s.memory->gen == sg + 1);
    CHECK(!sc.finished && txt_eq(sc.text, "2+3*4"));
    CHECK(num_to_text(memory_get(s.memory, 0), txt, sizeof txt) == CALC_OK && txt_eq(txt, "29"));
    sci_clear(&sc);
    sci_insert_at(&sc, "4*");
    sg = s.memory->gen;
    CHECK(sci_memory_at(&sc, MEM_SUBTRACT, 0) == CALC_SYNTAX && s.memory->gen == sg && !sc.error);
    sci_clear(&sc);
    sci_insert_at(&sc, "1/0");
    CHECK(sci_equals(&sc) == CALC_DIV_ZERO && sc.error == CALC_DIV_ZERO);
    CHECK(sci_memory_at(&sc, MEM_ADD, 0) == CALC_DIV_ZERO && s.memory->gen == sg);
    sci_free(&sc);
    std_free(&s);

    /* store_encode / store_decode round-trip after update and replace + subsequent arithmetic. */
    Store *st = store_new();
    CHECK(st);
    Num p12 = num_parse("1.2", 3);
    CHECK(memory_write_places(st->standard.memory, MEM_STORE, 0, &ten, 0) == CALC_OK);
    CHECK(memory_write_places(st->standard.memory, MEM_STORE, 0, &five, 1) == CALC_OK);
    CHECK(memory_update_at(st->standard.memory, MEM_ADD, 1, &p12, 3) == CALC_OK);
    uint8_t *bytes = NULL;
    size_t len = 0;
    CHECK(store_encode(st, &bytes, &len) == STORE_OK);
    Store *dec = NULL;
    CHECK(store_decode(bytes, len, &dec) == STORE_OK);
    CHECK(dec->standard.memory->count == 2);
    CHECK(memory_places(dec->standard.memory, 0) == 1 && memory_places(dec->standard.memory, 1) == 3);
    CHECK(num_to_text(memory_get(dec->standard.memory, 1), txt, sizeof txt) == CALC_OK && txt_eq(txt, "11.2"));
    CHECK(memory_update_at(dec->standard.memory, MEM_ADD, 1, &one, 0) == CALC_OK);
    CHECK(num_to_text(memory_get(dec->standard.memory, 1), txt, sizeof txt) == CALC_OK && txt_eq(txt, "12.2"));
    CHECK(memory_replace_at(dec->standard.memory, 1, &ten, 2) == CALC_OK);
    calc_free(bytes);
    store_free(dec);
    bytes = NULL; len = 0;
    CHECK(store_encode(st, &bytes, &len) == STORE_OK);
    CHECK(store_decode(bytes, len, &dec) == STORE_OK);
    CHECK(memory_places(dec->standard.memory, 1) == 3);
    calc_free(bytes);
    store_free(dec);
    store_free(st);
    num_free(&p12); num_free(&one); num_free(&five); num_free(&ten); num_free(&dup);
}

static bool abort_after_calls(void *ctx) {
    int *left = ctx;
    if (*left <= 0) return true;
    (*left)--;
    return false;
}

static bool sci_diag_eq_test(const SciDiagDetail *a, const SciDiagDetail *b) {
    return a->kind == b->kind && a->sub == b->sub && a->expected_argc == b->expected_argc &&
           a->has_span == b->has_span &&
           (!a->has_span || (a->span_start == b->span_start && a->span_end == b->span_end &&
                             a->caret_pos == b->caret_pos)) &&
           txt_eq(a->subject, b->subject);
}

static bool sci_snapshot_equal(const Scientific *a, const Scientific *b) {
    if (a->length != b->length || a->caret != b->caret || a->error_pos != b->error_pos ||
        a->has_error_pos != b->has_error_pos || !sci_diag_eq_test(&a->error_diag, &b->error_diag) ||
        a->angle != b->angle || a->has_prev_ans != b->has_prev_ans ||
        a->prev_angle != b->prev_angle || a->error != b->error || a->finished != b->finished)
        return false;
    if (!txt_eq(a->text, b->text) || !txt_eq(a->display, b->display)) return false;
    int ord = 1;
    if (num_cmp(&a->ans, &b->ans, &ord) != CALC_OK || ord != 0) return false;
    if (a->has_prev_ans && (num_cmp(&a->prev_ans, &b->prev_ans, &ord) != CALC_OK || ord != 0)) return false;
    return a->history == b->history && a->memory == b->memory;
}

static bool s33_history_entry_equal(const HistoryEntry *a, const HistoryEntry *b) {
    if (!a || !b) return false;
    if (a->mode != b->mode || a->angle != b->angle || a->places != b->places) return false;
    if (!txt_eq(a->expression, b->expression) || !txt_eq(a->result, b->result)) return false;
    if (a->word.value != b->word.value || a->word.base != b->word.base ||
        a->word.bits != b->word.bits || a->word.is_signed != b->word.is_signed)
        return false;
    int ord = 1;
    if (num_cmp(&a->exact, &b->exact, &ord) != CALC_OK || ord != 0) return false;
    ord = 1;
    if (num_cmp(&a->previous, &b->previous, &ord) != CALC_OK || ord != 0) return false;
    return true;
}

static void test_s33_scientific_live_preview(void) {
    History h;
    history_init(&h);
    Memory mem = {0};
    Scientific sc;
    CHECK(sci_init(&sc, &h, &mem));
    Num seed = parse("10");
    CHECK(memory_write_places(&mem, MEM_STORE, 0, &seed, 0) == CALC_OK);
    num_free(&seed);

    /* Table-driven Equals compatibility with independent expected values and statuses. */
    static const struct {
        const char *expr;
        Angle angle;
        SciPreviewStatus want_st;
        const char *want_text;
    } cases[] = {
        {"", ANGLE_DEG, PREVIEW_EMPTY, ""},
        {"   \t  ", ANGLE_DEG, PREVIEW_EMPTY, ""},
        {"0", ANGLE_DEG, PREVIEW_SUPPRESSED, ""},
        {"42", ANGLE_DEG, PREVIEW_SUPPRESSED, ""},
        {"-42", ANGLE_DEG, PREVIEW_SUPPRESSED, ""},
        {"\xE2\x88\x92""3.14", ANGLE_DEG, PREVIEW_SUPPRESSED, ""},
        {".5", ANGLE_DEG, PREVIEW_SUPPRESSED, ""},
        {"42.", ANGLE_DEG, PREVIEW_SUPPRESSED, ""},
        {"2+3", ANGLE_DEG, PREVIEW_OK, "5"},
        {"sin(30)+√(16)×2^3", ANGLE_DEG, PREVIEW_OK, "32.5"},
        {"sin(30", ANGLE_DEG, PREVIEW_OK, "0.5"},
        {"2*(3+4", ANGLE_DEG, PREVIEW_OK, "14"},
        {"root(8,3", ANGLE_DEG, PREVIEW_OK, "2"},
        {"-2^2", ANGLE_DEG, PREVIEW_OK, "-4"},
        {"2^3^2", ANGLE_DEG, PREVIEW_OK, "512"},
        {"2(3+4)", ANGLE_DEG, PREVIEW_OK, "14"},
        {"50%", ANGLE_DEG, PREVIEW_OK, "0.5"},
        {"5!", ANGLE_DEG, PREVIEW_OK, "120"},
        {"3²", ANGLE_DEG, PREVIEW_OK, "9"},
        {"2+", ANGLE_DEG, PREVIEW_INCOMPLETE, ""},
        {"sin(30+", ANGLE_DEG, PREVIEW_INCOMPLETE, ""},
        {"sin(", ANGLE_DEG, PREVIEW_INCOMPLETE, ""},
        {"1/0", ANGLE_DEG, PREVIEW_ERROR, ""},
        {"√(-1)", ANGLE_DEG, PREVIEW_ERROR, ""},
        {"ln(0)", ANGLE_DEG, PREVIEW_ERROR, ""},
        {"tan(90)", ANGLE_DEG, PREVIEW_ERROR, ""},
        {"asin(2)", ANGLE_DEG, PREVIEW_ERROR, ""},
        {"10^10000", ANGLE_DEG, PREVIEW_ERROR, ""},
        {"2))", ANGLE_DEG, PREVIEW_ERROR, ""},
        {"2**3", ANGLE_DEG, PREVIEW_ERROR, ""},
    };
    char out[NUM_TEXT_MAX];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        sci_clear(&sc);
        sci_set_angle(&sc, cases[i].angle);
        if (cases[i].expr[0]) sci_insert_at(&sc, cases[i].expr);
        Scientific before = sc;
        before.ans = num_copy(&sc.ans);
        before.prev_ans = sc.has_prev_ans ? num_copy(&sc.prev_ans) : (Num){0};
        size_t hist_before = history_count(&h);
        uint64_t mem_gen = mem.gen;
        size_t live_before = calc_live_bytes();

        Num val = {0};
        SciPreviewStatus st = sci_preview(&sc, NULL, out, sizeof out, &val);
        CHECK(st == cases[i].want_st);
        CHECK_TEXT(out, cases[i].want_text);
        if (st == PREVIEW_OK) {
            /* Verify exact match with sci_equals on an independent copy. */
            Scientific eqc;
            CHECK(sci_init(&eqc, NULL, NULL));
            sci_set_angle(&eqc, cases[i].angle);
            sci_insert_at(&eqc, cases[i].expr);
            CHECK(sci_equals(&eqc) == CALC_OK);
            CHECK_TEXT(out, eqc.display);
            int ord = 1;
            CHECK(num_cmp(&val, &eqc.ans, &ord) == CALC_OK && ord == 0);
            sci_free(&eqc);
            num_free(&val);
        } else {
            CHECK(num_err(&val) == CALC_OK && val.n.m.n == 0 && val.d.n == 0);
        }
        CHECK(sci_snapshot_equal(&sc, &before));
        CHECK(history_count(&h) == hist_before && mem.gen == mem_gen);
        CHECK(calc_live_bytes() == live_before);
        num_free(&before.ans);
        num_free(&before.prev_ans);
    }

    /* ans sensitivity and angle flip. */
    sci_clear(&sc);
    sci_insert_at(&sc, "40+2");
    CHECK(sci_equals(&sc) == CALC_OK);
    sci_clear(&sc);
    sci_set_angle(&sc, ANGLE_DEG);
    sci_insert_at(&sc, "ans+8");
    CHECK(sci_preview(&sc, NULL, out, sizeof out, NULL) == PREVIEW_OK);
    CHECK_TEXT(out, "50");
    sci_insert_at(&sc, "+sin(30)");
    CHECK(sci_preview(&sc, NULL, out, sizeof out, NULL) == PREVIEW_OK);
    CHECK_TEXT(out, "50.5");
    sci_set_angle(&sc, ANGLE_RAD);
    CHECK(sci_preview(&sc, NULL, out, sizeof out, NULL) == PREVIEW_OK);
    CHECK(!txt_eq(out, "50.5"));

    /* Insufficient closing space at SCI_MAX_EXPRESSION -> PREVIEW_INCOMPLETE. */
    sci_clear(&sc);
    for (int i = 0; i < SCI_MAX_EXPRESSION; i++) CHECK(sci_try_insert_at(&sc, "(") == CALC_OK);
    CHECK(sci_preview(&sc, NULL, out, sizeof out, NULL) == PREVIEW_INCOMPLETE && !out[0]);

    /* Depth boundary past SCI_MAX_DEPTH -> PREVIEW_ERROR. */
    sci_clear(&sc);
    for (int i = 0; i < 60; i++) CHECK(sci_try_insert_at(&sc, "(") == CALC_OK);
    CHECK(sci_try_insert_at(&sc, "1") == CALC_OK);
    CHECK(sci_preview(&sc, NULL, out, sizeof out, NULL) == PREVIEW_ERROR && !out[0]);

    /* Deterministic budget aborts (Parser.max_ops, max_allocs, max_steps, should_abort) + nested restore. */
    sci_clear(&sc);
    sci_insert_at(&sc, "1+2+3+4+5");
    SciPreviewBudget b_ops = {.max_ops = 2};
    CalcAbort outer = {.max_allocs = 99999};
    CalcAbort *saved = calc_set_abort(&outer);
    CHECK(sci_preview(&sc, &b_ops, out, sizeof out, NULL) == PREVIEW_BUDGET && !out[0]);
    CHECK(calc_set_abort(saved) == &outer && !outer.aborted);

    sci_clear(&sc);
    sci_insert_at(&sc, "9^9999");
    SciPreviewBudget b_allocs = {.max_allocs = 50};
    CHECK(sci_preview(&sc, &b_allocs, out, sizeof out, NULL) == PREVIEW_BUDGET && !out[0]);

    sci_clear(&sc);
    sci_insert_at(&sc, "9^9999");
    SciPreviewBudget b_steps = {.max_steps = 5};
    CHECK(sci_preview(&sc, &b_steps, out, sizeof out, NULL) == PREVIEW_BUDGET && !out[0]);

    int calls_left = 0;
    SciPreviewBudget b_cb = {.should_abort = abort_after_calls, .ctx = &calls_left};
    sci_clear(&sc);
    sci_insert_at(&sc, "sin(12345.6789)+cos(98765.4321)");
    CHECK(sci_preview(&sc, &b_cb, out, sizeof out, NULL) == PREVIEW_BUDGET && !out[0]);

    /* Finding 3: always-true should_abort aborts short expression immediately. */
    calls_left = 0;
    Num v_short = {0};
    sci_clear(&sc);
    sci_insert_at(&sc, "2+3");
    CHECK(sci_preview(&sc, &b_cb, out, sizeof out, &v_short) == PREVIEW_BUDGET && !out[0] &&
          num_err(&v_short) == CALC_OK && v_short.n.m.n == 0 && v_short.d.n == 0);

    /* Finding 3: should_abort returning true only on the final post-formatting check aborts cleanly. */
    int eval_checks = 0;
    SciPreviewBudget b_probe = {.should_abort = abort_after_calls, .ctx = &eval_checks};
    eval_checks = 100000;
    CHECK(sci_preview(&sc, &b_probe, out, sizeof out, NULL) == PREVIEW_OK);
    int total_cb_calls = 100000 - eval_checks;
    CHECK(total_cb_calls >= 2);
    calls_left = total_cb_calls - 1;
    Num v_final = {0};
    CHECK(sci_preview(&sc, &b_cb, out, sizeof out, &v_final) == PREVIEW_BUDGET && !out[0] &&
          num_err(&v_final) == CALC_OK && v_final.n.m.n == 0 && v_final.d.n == 0);

    /* OOM sweep across evaluation and formatting against pre-preview baseline with active state. */
    history_clear(&h);
    memory_clear(&mem);
    {
        Num zero = num_from_i64(0), h1_val = num_from_i64(30), h2_val = num_from_i64(21);
        Num m1_val = num_from_i64(99), m2_val = num_from_i64(42);
        CHECK(history_add_scientific(&h, "10+20", "30", &h1_val, &zero, ANGLE_DEG) == CALC_OK);
        CHECK(history_add_scientific(&h, "3×7", "21", &h2_val, &h1_val, ANGLE_DEG) == CALC_OK);
        CHECK(memory_write_places(&mem, MEM_STORE, 0, &m1_val, 0) == CALC_OK);
        CHECK(memory_write_places(&mem, MEM_STORE, 0, &m2_val, 2) == CALC_OK);
        num_free(&zero);
        num_free(&h1_val);
        num_free(&h2_val);
        num_free(&m1_val);
        num_free(&m2_val);
    }
    uint32_t oom_hist = history_count(&h);
    uint64_t oom_hist_gen = h.gen;
    bool oom_hist_disabled = h.disabled;
    int oom_mem = mem.count;
    uint64_t oom_mem_gen = mem.gen;
    uint64_t oom_mem_next_id = mem.next_id;
    CHECK(oom_hist == 2 && oom_mem == 2);
    HistoryEntry he_snap[2];
    for (uint32_t hi = 0; hi < oom_hist; hi++) {
        const HistoryEntry *src = history_get(&h, hi);
        CHECK(src);
        he_snap[hi] = *src;
        he_snap[hi].exact = num_copy(&src->exact);
        he_snap[hi].previous = num_copy(&src->previous);
    }
    uint64_t mem_id_snap[2], mem_egen_snap[2];
    uint8_t mem_pl_snap[2];
    Num mem_val_snap[2];
    for (int mi = 0; mi < oom_mem; mi++) {
        mem_id_snap[mi] = memory_id(&mem, mi);
        mem_pl_snap[mi] = memory_places(&mem, mi);
        mem_egen_snap[mi] = memory_entry_gen(&mem, mi);
        mem_val_snap[mi] = num_copy(memory_get(&mem, mi));
    }

    sci_clear(&sc);
    sci_set_angle(&sc, ANGLE_DEG);
    sci_insert_at(&sc, "sin(30)+√(16)×2^3");
    Scientific oom_before = sc;
    oom_before.ans = num_copy(&sc.ans);
    oom_before.prev_ans = sc.has_prev_ans ? num_copy(&sc.prev_ans) : (Num){0};
    size_t baseline = calc_live_bytes();
    CHECK(baseline > 0);
    calc_fail_allocation(0, false);
    Num probe = {0};
    CHECK(sci_preview(&sc, NULL, out, sizeof out, &probe) == PREVIEW_OK);
    long total_allocs = calc_allocation_count();
    num_free(&probe);
    CHECK(calc_live_bytes() == baseline && total_allocs > 0);
    CalcAbort oom_outer = {.max_allocs = 99999};
    CalcAbort *oom_saved = calc_set_abort(&oom_outer);
    for (long k = 1; k <= total_allocs; k++) {
        Num v = {0};
        out[0] = 'X';
        out[1] = 0;
        calc_fail_allocation(k, true);
        SciPreviewStatus st = sci_preview(&sc, NULL, out, sizeof out, &v);
        calc_fail_allocation(0, false);
        CHECK(st == PREVIEW_MEMORY && !out[0]);
        CHECK(num_err(&v) == CALC_OK && v.n.m.n == 0 && v.d.n == 0);
        CHECK(calc_live_bytes() == baseline);
        CHECK(sci_snapshot_equal(&sc, &oom_before));
        CHECK(history_count(&h) == oom_hist && h.gen == oom_hist_gen && h.disabled == oom_hist_disabled);
        for (uint32_t hi = 0; hi < oom_hist; hi++) {
            CHECK(s33_history_entry_equal(history_get(&h, hi), &he_snap[hi]));
        }
        CHECK(mem.count == oom_mem && mem.gen == oom_mem_gen && mem.next_id == oom_mem_next_id);
        for (int mi = 0; mi < oom_mem; mi++) {
            int mord = 1;
            CHECK(memory_id(&mem, mi) == mem_id_snap[mi] && memory_places(&mem, mi) == mem_pl_snap[mi] &&
                  memory_entry_gen(&mem, mi) == mem_egen_snap[mi] &&
                  num_cmp(memory_get(&mem, mi), &mem_val_snap[mi], &mord) == CALC_OK && mord == 0);
        }
        CHECK(calc_set_abort(&oom_outer) == &oom_outer && !oom_outer.aborted);
    }
    CHECK(calc_set_abort(oom_saved) == &oom_outer && !oom_outer.aborted);
    for (uint32_t hi = 0; hi < oom_hist; hi++) {
        num_free(&he_snap[hi].exact);
        num_free(&he_snap[hi].previous);
    }
    for (int mi = 0; mi < oom_mem; mi++) num_free(&mem_val_snap[mi]);
    num_free(&oom_before.ans);
    num_free(&oom_before.prev_ans);

    sci_free(&sc);
    memory_clear(&mem);
    history_clear(&h);
    CHECK(calc_live_bytes() == 0);

    /* EXT_LIVE_PREVIEW store compatibility, canonicalization, corruption, and unknown-extension preservation. */
    Store *st0 = store_new();
    CHECK(st0 && st0->live_preview);
    uint8_t *b_def = NULL, *b_off = NULL;
    size_t n_def = 0, n_off = 0;
    CHECK(store_encode(st0, &b_def, &n_def) == STORE_OK);
    st0->live_preview = false;
    CHECK(store_encode(st0, &b_off, &n_off) == STORE_OK && n_off == n_def + 9);
    Store *dec_def = NULL, *dec_off = NULL;
    CHECK(store_decode(b_def, n_def, &dec_def) == STORE_OK && dec_def->live_preview && !dec_def->extension_size);
    CHECK(store_decode(b_off, n_off, &dec_off) == STORE_OK && !dec_off->live_preview && !dec_off->extension_size);

    /* Explicit encoded true ({1}) canonicalizes back to absent-tag default on re-encode. */
    uint8_t *b_true = calc_alloc(n_off);
    CHECK(b_true);
    memcpy(b_true, b_off, n_off);
    b_true[n_off - 1] = 1;
    seal_store(b_true, n_off);
    Store *dec_true = NULL;
    CHECK(store_decode(b_true, n_off, &dec_true) == STORE_OK && dec_true->live_preview);
    uint8_t *b_canon = NULL;
    size_t n_canon = 0;
    CHECK(store_encode(dec_true, &b_canon, &n_canon) == STORE_OK && n_canon == n_def && !memcmp(b_canon, b_def, n_def));
    calc_free(b_true);
    calc_free(b_canon);
    store_free(dec_true);

    /* Resealed malformed length (0 with EOF payload removed, and 2), out-of-range Boolean (2, 255), duplicate tag, and truncated record. */
    Store *bad = NULL;
    size_t n_zero = n_off - 1;
    uint8_t *b_zero = calc_alloc(n_zero);
    CHECK(b_zero);
    memcpy(b_zero, b_off, n_zero);
    b_zero[n_zero - 4] = 0;
    seal_store(b_zero, n_zero);
    CHECK(store_decode(b_zero, n_zero, &bad) == STORE_DAMAGED && !bad);
    calc_free(b_zero);
    b_off[n_off - 5] = 2;
    seal_store(b_off, n_off);
    CHECK(store_decode(b_off, n_off, &bad) == STORE_DAMAGED && !bad);
    b_off[n_off - 5] = 1;
    b_off[n_off - 1] = 2;
    seal_store(b_off, n_off);
    CHECK(store_decode(b_off, n_off, &bad) == STORE_DAMAGED && !bad);
    b_off[n_off - 1] = 255;
    seal_store(b_off, n_off);
    CHECK(store_decode(b_off, n_off, &bad) == STORE_DAMAGED && !bad);
    b_off[n_off - 1] = 0;
    seal_store(b_off, n_off);
    /* Truncated file. */
    CHECK(store_decode(b_off, n_off - 2, &bad) == STORE_DAMAGED && !bad);
    /* Duplicate tag. */
    uint8_t *b_dup = calc_alloc(n_off + 9);
    CHECK(b_dup);
    memcpy(b_dup, b_off, n_off);
    memcpy(b_dup + n_off, b_off + n_off - 9, 9);
    seal_store(b_dup, n_off + 9);
    CHECK(store_decode(b_dup, n_off + 9, &bad) == STORE_DAMAGED && !bad);
    calc_free(b_dup);

    /* Encode-side rejection when EXT_LIVE_PREVIEW is placed in s->extensions. */
    Store *bad_enc = store_new();
    CHECK(bad_enc);
    bad_enc->extensions = calc_alloc(9);
    CHECK(bad_enc->extensions);
    memcpy(bad_enc->extensions, b_off + n_off - 9, 9);
    bad_enc->extension_size = 9;
    uint8_t *dummy = NULL;
    size_t dlen = 0;
    CHECK(store_encode(bad_enc, &dummy, &dlen) == STORE_DAMAGED && !dummy);
    store_free(bad_enc);

    /* Repeated round-trip preserving unrelated unknown extension bytes byte-for-byte. */
    static const uint8_t unk[] = {91, 0, 0, 0, 3, 0, 0, 0, 7, 8, 9};
    dec_off->extensions = calc_alloc(sizeof unk);
    CHECK(dec_off->extensions);
    memcpy(dec_off->extensions, unk, sizeof unk);
    dec_off->extension_size = sizeof unk;
    for (int cycle = 0; cycle < 3; cycle++) {
        uint8_t *bx = NULL;
        size_t nx = 0;
        CHECK(store_encode(dec_off, &bx, &nx) == STORE_OK);
        Store *dx = NULL;
        CHECK(store_decode(bx, nx, &dx) == STORE_OK && !dx->live_preview);
        CHECK(dx->extension_size == sizeof unk && !memcmp(dx->extensions, unk, sizeof unk));
        calc_free(bx);
        store_free(dec_off);
        dec_off = dx;
    }

    calc_free(b_def);
    calc_free(b_off);
    store_free(dec_def);
    store_free(dec_off);
    store_free(st0);
    CHECK(calc_live_bytes() == 0);
}

static void test_scientific_diagnostics(void) {
    History h = {0};
    Memory m = {0};
    Scientific s;
    CHECK(sci_init(&s, &h, &m));
    char msg[128];

    /* 1. Missing operand contextual messages, normalization, and empty parens/funcs. */
    static const struct { const char *in; int err; size_t ep; const char *want; } miss[] = {
        {"2+", CALC_UNFINISHED, 2, "Enter a number after +"},
        {"2-", CALC_UNFINISHED, 2, "Enter a number after \xE2\x88\x92"},
        {"2*", CALC_UNFINISHED, 2, "Enter a number after \xC3\x97"},
        {"2/", CALC_UNFINISHED, 2, "Enter a number after \xC3\xB7"},
        {"2^", CALC_UNFINISHED, 2, "Enter a number after ^"},
        {"5 mod", CALC_UNFINISHED, 5, "Enter a number after mod"},
        {"\xE2\x88\x9A", CALC_UNFINISHED, 3, "Enter a number after \xE2\x88\x9A"},
        {"sin(30+)+2^3", CALC_SYNTAX, 7, "Enter a number after +"},
        {"sin(30+", CALC_UNFINISHED, 7, "Enter a number after +"},
        {"root(8,)", CALC_SYNTAX, 7, "Enter a number after ,"},
        {"root(8,", CALC_UNFINISHED, 7, "Enter a number after ,"},
        {"()", CALC_SYNTAX, 1, "Enter a value inside ()"},
        {"(", CALC_SYNTAX, 1, "Enter a value inside ()"},
        {"sin(", CALC_SYNTAX, 4, "Enter a value for sin()"},
        {"sin", CALC_UNFINISHED, 3, "Enter a value for sin()"},
    };
    for (size_t i = 0; i < sizeof miss / sizeof miss[0]; i++) {
        sci_clear(&s);
        sci_insert(&s, miss[i].in);
        CHECK(sci_equals(&s) == miss[i].err);
        CHECK(s.error_pos == miss[i].ep && s.error_diag.kind == SCI_DIAG_MISSING_OPERAND);
        sci_diag_format(&s.error_diag, s.error, msg, sizeof msg);
        CHECK_TEXT(msg, miss[i].want);
        CHECK_TEXT(s.display, calc_error_text(miss[i].err));
        /* Auto-close restart parity: sci_diagnose_error_detail must agree identically. */
        size_t dep = 0;
        SciDiagDetail ddiag = {0};
        CHECK(sci_diagnose_error_detail(&s, &dep, &ddiag));
        CHECK(dep == s.error_pos && sci_diag_eq_test(&ddiag, &s.error_diag));
    }

    /* 2. Unknown function (normal and clamped > 12 letters with ellipsis), plus caret==correction edit check. */
    sci_clear(&s);
    sci_insert(&s, "foo(1)");
    CHECK(sci_equals(&s) == CALC_SYNTAX && s.error_pos == 0);
    CHECK(s.error_diag.kind == SCI_DIAG_UNKNOWN_FUNCTION);
    sci_diag_format(&s.error_diag, s.error, msg, sizeof msg);
    CHECK_TEXT(msg, "Unknown function: foo");
    CHECK(s.error_diag.has_span && s.error_diag.span_start == 0 && s.error_diag.span_end == 3);
    CHECK(s.caret == 3);
    sci_backspace_at(&s);
    CHECK_TEXT(s.text, "fo(1)");

    sci_clear(&s);
    sci_insert(&s, "abcdefghijklmno(1)");
    CHECK(sci_equals(&s) == CALC_SYNTAX && s.error_pos == 0);
    sci_diag_format(&s.error_diag, s.error, msg, sizeof msg);
    CHECK_TEXT(msg, "Unknown function: abcdefghijkl\xE2\x80\xA6");
    CHECK(s.caret == 15);

    /* 3. Wrong argument count WITHOUT evaluating surplus arguments (finding 3), plus exact caret edit checks. */
    static const struct { const char *in; size_t ep, caret; const char *want; } argc_cases[] = {
        {"sin()", 4, 4, "sin expects 1 argument"},
        {"root()", 5, 5, "root expects 2 arguments"},
        {"root(8)", 0, 6, "root expects 2 arguments"},
        {"sin(1,2)", 0, 6, "sin expects 1 argument"},
        {"sin(1,1/0)", 0, 6, "sin expects 1 argument"},
        {"root(8,3,2)", 8, 9, "root expects 2 arguments"},
        {"root(8,3,1/0)", 8, 9, "root expects 2 arguments"},
        {"sin(root(8,3,1/0))", 12, 13, "root expects 2 arguments"},
        {"1+root(sin(1,1/0),2)", 7, 13, "sin expects 1 argument"},
    };
    for (size_t i = 0; i < sizeof argc_cases / sizeof argc_cases[0]; i++) {
        sci_clear(&s);
        sci_insert(&s, argc_cases[i].in);
        CHECK(sci_equals(&s) == CALC_SYNTAX);
        CHECK(s.error_pos == argc_cases[i].ep && s.caret == argc_cases[i].caret &&
              s.error_diag.kind == SCI_DIAG_WRONG_ARGC);
        sci_diag_format(&s.error_diag, s.error, msg, sizeof msg);
        CHECK_TEXT(msg, argc_cases[i].want);
    }
    sci_clear(&s);
    sci_insert(&s, "sin()");
    CHECK(sci_equals(&s) == CALC_SYNTAX && s.caret == 4);
    sci_insert_at(&s, "30");
    CHECK_TEXT(s.text, "sin(30)");
    CHECK(sci_equals(&s) == CALC_OK);
    sci_clear(&s);
    sci_insert(&s, "root(8)");
    CHECK(sci_equals(&s) == CALC_SYNTAX && s.caret == 6);
    sci_insert_at(&s, ",3");
    CHECK_TEXT(s.text, "root(8,3)");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "2"));
    sci_clear(&s);
    sci_insert(&s, "sin(1,2)");
    CHECK(sci_equals(&s) == CALC_SYNTAX && s.caret == 6);
    sci_backspace_at(&s);
    CHECK_TEXT(s.text, "sin(12)");
    sci_clear(&s);
    sci_insert(&s, "root(8,3,2)");
    CHECK(sci_equals(&s) == CALC_SYNTAX && s.caret == 9);
    sci_backspace_at(&s);
    CHECK_TEXT(s.text, "root(8,32)");

    /* 4. All 9 invalid domain cases + fractional root degree + valid odd root + separate offending spans. */
    static const struct {
        const char *in;
        const char *want;
        size_t span_s, span_e;
    } dom[] = {
        {"sqrt(-1)", "sqrt requires value \xE2\x89\xA5 0", 5, 7},
        {"\xE2\x88\x9A(\xE2\x88\x92""4)", "sqrt requires value \xE2\x89\xA5 0", 3, 9},
        {"ln(0)", "ln requires value > 0", 3, 4},
        {"log(-2)", "log requires value > 0", 4, 6},
        {"asin(2)", "asin requires \xE2\x88\x92""1 to 1", 5, 6},
        {"acos(-2)", "acos requires \xE2\x88\x92""1 to 1", 5, 7},
        {"(-1)!", "Factorial requires whole number \xE2\x89\xA5 0", 0, 5},
        {"0.5!", "Factorial requires whole number \xE2\x89\xA5 0", 0, 4},
        {"root(8,0)", "root degree cannot be 0", 7, 8},
        {"root(-8,2)", "Even root requires value \xE2\x89\xA5 0", 5, 7},
        {"root(-8,1.5)", "Invalid input", 8, 11},
        {"(-2)^0.5", "Negative base needs integer power", 0, 8},
        {"sin(sqrt(-1))+2", "sqrt requires value \xE2\x89\xA5 0", 9, 11},
        {"1+\xE2\x88\x9A(\xE2\x88\x92""4)\xC3\x97""2", "sqrt requires value \xE2\x89\xA5 0", 5, 11},
    };
    for (size_t i = 0; i < sizeof dom / sizeof dom[0]; i++) {
        sci_clear(&s);
        sci_insert(&s, dom[i].in);
        CHECK(sci_equals(&s) == CALC_INVALID);
        CHECK(s.error_pos == s.length); /* existing error_pos contract preserved */
        CHECK(s.error_diag.kind == SCI_DIAG_INVALID_DOMAIN && s.error_diag.has_span);
        CHECK(s.error_diag.span_start == dom[i].span_s && s.error_diag.span_end == dom[i].span_e);
        CHECK(s.caret == dom[i].span_e);
        sci_diag_format(&s.error_diag, s.error, msg, sizeof msg);
        CHECK_TEXT(msg, dom[i].want);
    }
    sci_clear(&s);
    sci_insert(&s, "root(-8,3)");
    CHECK(sci_equals(&s) == CALC_OK && txt_eq(s.display, "-2"));

    /* Restart reconstruction must refuse diagnostic details when re-evaluated error differs from persisted error. */
    sci_clear(&s);
    sci_insert(&s, "sin(1,1/0)");
    s.finished = false;
    s.error = CALC_DIV_ZERO;
    s.caret = 7;
    s.has_error_pos = false;
    txt_set(s.display, sizeof s.display, calc_error_text(CALC_DIV_ZERO));
    {
        size_t dep = 0;
        SciDiagDetail ddiag = {0};
        ddiag.kind = SCI_DIAG_WRONG_ARGC;
        CHECK(!sci_diagnose_error_detail(&s, &dep, &ddiag));
        CHECK(ddiag.kind == SCI_DIAG_NONE);
    }

    /* Fallback diagnostics for div0, overflow, and unexplained syntax error. */
    sci_diag_format(NULL, CALC_SYNTAX, msg, sizeof msg);
    CHECK_TEXT(msg, "Invalid input");
    sci_diag_format(NULL, CALC_DIV_ZERO, msg, sizeof msg);
    CHECK_TEXT(msg, "Cannot divide by zero");
    sci_diag_format(NULL, CALC_OVERFLOW, msg, sizeof msg);
    CHECK_TEXT(msg, "Overflow");

    /* 5. sci_set_angle clears stale error state when angle changes. */
    sci_clear(&s);
    sci_set_angle(&s, ANGLE_DEG);
    sci_insert(&s, "sqrt(-1)");
    CHECK(sci_equals(&s) == CALC_INVALID && s.error_diag.kind == SCI_DIAG_INVALID_DOMAIN);
    sci_set_angle(&s, ANGLE_DEG); /* no-op */
    CHECK(s.error == CALC_INVALID && s.error_diag.kind == SCI_DIAG_INVALID_DOMAIN);
    sci_set_angle(&s, ANGLE_RAD);
    CHECK(s.error == CALC_OK && !s.has_error_pos && s.error_diag.kind == SCI_DIAG_NONE);

    /* 6. expr_validate_diag & sci_paste_expression_diag refuse without mutating Scientific. */
    sci_clear(&s);
    sci_insert(&s, "2+3");
    Scientific before = {0};
    before = s;
    before.ans = num_copy(&s.ans);
    SciDiagDetail pdiag = {0};
    CHECK(sci_paste_expression_diag(&s, "foo(1)", 6, &pdiag) == CALC_SYNTAX);
    CHECK(pdiag.kind == SCI_DIAG_UNKNOWN_FUNCTION);
    sci_diag_format(&pdiag, CALC_SYNTAX, msg, sizeof msg);
    CHECK_TEXT(msg, "Unknown function: foo");
    CHECK(sci_snapshot_equal(&s, &before));
    CHECK(sci_paste_expression_diag(&s, "sin(1,2)", 8, &pdiag) == CALC_SYNTAX);
    CHECK(pdiag.kind == SCI_DIAG_WRONG_ARGC);
    sci_diag_format(&pdiag, CALC_SYNTAX, msg, sizeof msg);
    CHECK_TEXT(msg, "sin expects 1 argument");
    CHECK(sci_snapshot_equal(&s, &before));
    /* Unfinished function paste agrees with Equals contextual diagnostic. */
    CHECK(sci_paste_expression_diag(&s, "sin(", 4, &pdiag) == CALC_UNFINISHED);
    CHECK(pdiag.kind == SCI_DIAG_MISSING_OPERAND && pdiag.sub == SCI_SUB_EMPTY_FUNC);
    sci_diag_format(&pdiag, CALC_UNFINISHED, msg, sizeof msg);
    CHECK_TEXT(msg, "Enter a value for sin()");
    CHECK(sci_snapshot_equal(&s, &before));
    CHECK(sci_paste_expression_diag(&s, "root(", 5, &pdiag) == CALC_UNFINISHED);
    CHECK(pdiag.kind == SCI_DIAG_MISSING_OPERAND && pdiag.sub == SCI_SUB_EMPTY_FUNC);
    sci_diag_format(&pdiag, CALC_UNFINISHED, msg, sizeof msg);
    CHECK_TEXT(msg, "Enter a value for root()");
    CHECK(sci_snapshot_equal(&s, &before));
    /* Exact-length non-NUL heap buffer must not read past length in snap_utf8_raw. */
    {
        char *exact = (char *)calc_alloc(2);
        CHECK(exact != NULL);
        if (exact) {
            exact[0] = '1';
            exact[1] = '+';
            size_t ep = 0;
            SciDiagDetail ed = {0};
            CHECK(expr_validate_diag(exact, 2, &ep, &ed) == CALC_UNFINISHED);
            CHECK(ed.kind == SCI_DIAG_MISSING_OPERAND && ed.sub == SCI_SUB_AFTER_OP);
            CHECK(ed.span_start == 1 && ed.span_end == 2 && ed.caret_pos == 2);
            Num er = expr_eval_diag(exact, 2, ANGLE_DEG, NULL, &ep, &ed);
            CHECK(num_err(&er) == CALC_UNFINISHED);
            num_free(&er);
            calc_free(exact);
        }
    }
    /* Missing operand before leading comma uses SCI_SUB_HERE. */
    {
        static const struct { const char *in; size_t pos; } here_cases[] = {
            {",1", 0},
            {"sin(,1)", 4},
        };
        for (size_t i = 0; i < sizeof here_cases / sizeof here_cases[0]; i++) {
            sci_clear(&s);
            sci_insert(&s, here_cases[i].in);
            CHECK(sci_equals(&s) == CALC_SYNTAX);
            CHECK(s.error_diag.kind == SCI_DIAG_MISSING_OPERAND && s.error_diag.sub == SCI_SUB_HERE);
            CHECK(s.error_diag.has_span && s.error_diag.span_start == here_cases[i].pos &&
                  s.error_diag.span_end == here_cases[i].pos && s.caret == here_cases[i].pos);
            sci_diag_format(&s.error_diag, s.error, msg, sizeof msg);
            CHECK_TEXT(msg, "Enter a number here");
        }
    }
    num_free(&before.ans);

    /* 7. CALC_MEMORY rollback during sci_equals preserves existing error_diag byte-identically. */
    sci_clear(&s);
    sci_insert(&s, "sin(30+)+2^3");
    CHECK(sci_equals(&s) == CALC_SYNTAX && s.error_diag.kind == SCI_DIAG_MISSING_OPERAND);
    Scientific snap = s;
    snap.ans = num_copy(&s.ans);
    for (int fail = 1; fail <= 6; fail++) {
        calc_fail_allocation(fail, true);
        int err = sci_equals(&s);
        calc_fail_allocation(0, false);
        if (err == CALC_MEMORY) CHECK(sci_snapshot_equal(&s, &snap));
    }
    num_free(&snap.ans);

    sci_free(&s);
    memory_clear(&m);
    history_clear(&h);
    CHECK(calc_live_bytes() == 0);
}

int im_main(void) {
    test_s15_foundation();
    test_s16_scientific_engine();
    test_s33_scientific_live_preview();
    test_scientific_diagnostics();
    test_converter();
    test_converter_pairs();
    test_dates();
    test_standard_surface();
    test_display_failures();
    test_display_threads();
    test_exchange();
    test_grouping();
    test_words_and_fit();
    test_strict_decimal();
    test_layout();
    test_memory_model();
    test_per_entry_memory_arith();
    test_shared_memory();
    test_memory_rollback();
    test_disabled_digit();
    CHECK(engine_version() == 0);
    calc_set_memory_limit(256u << 20);     /* nothing here needs more; a runaway fails instead of eating the machine */
    test_big();
    test_numbers();
    test_standard();
    test_guide();
    test_guide_keys();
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
