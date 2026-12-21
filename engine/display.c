#include "display.h"
#include "text.h"
#include <impossible/base.h>

static const char *separator(DisplayLocale locale) {
    static const char *const marks[] = {"", ",", ".", " ", "\xe2\x80\xaf"};
    if ((unsigned)locale.group > GROUP_NARROW || (locale.decimal != '.' && locale.decimal != ',')) return NULL;
    const char *mark = marks[locale.group];
    return *mark == locale.decimal ? NULL : mark;
}

static bool digit(char c) { return c >= '0' && c <= '9'; }
static bool sign(char c) { return c == '+' || c == '-'; }

/* Check optional grouping before consuming any fractional or exponent digits. */
static int whole(const char *s, size_t n, size_t *pos, const char *mark, size_t group, DisplayDecimal *value,
                  size_t *count) {
    size_t width = txt_len(mark), run = 0;
    bool separated = false;
    while (*pos < n) {
        if (digit(s[*pos])) {
            if (*count == DISPLAY_DIGITS) return CALC_OVERFLOW;
            value->digits[(*count)++] = s[(*pos)++];
            run++;
        } else if (width && n - *pos >= width && !memcmp(s + *pos, mark, width)) {
            if (!run || run > group || (separated && run != group)) return CALC_SYNTAX;
            separated = true;
            run = 0;
            *pos += width;
        } else
            break;
    }
    return !separated || run == group ? CALC_OK : CALC_SYNTAX;
}

static int decimal(DisplayLocale locale, const char *s, size_t n, bool entry, DisplayDecimal *value) {
    const char *mark = separator(locale);
    if (!mark || !s) return CALC_INVALID;
    if (n > DISPLAY_DIGITS * 2 + 32) return CALC_OVERFLOW;
    size_t pos = n && sign(*s) ? 1 : 0, count = 0;
    value->negative = n && *s == '-';
    int error = whole(s, n, &pos, mark, 3, value, &count);
    if (error) return error;
    size_t integer = count;
    if (pos < n && s[pos] == locale.decimal) {
        pos++;
        while (pos < n && digit(s[pos])) {
            if (count == DISPLAY_DIGITS) return CALC_OVERFLOW;
            value->digits[count++] = s[pos++];
        }
    }
    if (!count && (!entry || pos < n)) return CALC_SYNTAX;
    int exp = 0;
    if (pos < n && (s[pos] == 'e' || s[pos] == 'E')) {
        pos++;
        bool negative = pos < n && s[pos] == '-';
        if (pos < n && sign(s[pos])) pos++;
        if (pos == n && !entry) return CALC_SYNTAX;
        while (pos < n && digit(s[pos])) {
            exp = exp * 10 + (s[pos++] - '0');
            if (exp > 5000) return CALC_OVERFLOW;
        }
        if (negative) exp = -exp;
    }
    if (pos != n) return CALC_SYNTAX;
    value->digits[count] = 0;
    value->power = exp - (int)(count - integer);
    return CALC_OK;
}

int display_decimal(DisplayLocale locale, const char *text, size_t len, DisplayDecimal *out) {
    if (!out) return CALC_INVALID;
    DisplayDecimal v = {0};
    int error = decimal(locale, text, len, false, &v);
    if (!error) *out = v;
    return error;
}

int display_paste(DisplayLocale locale, const char *text, size_t len, Num *out) {
    if (!out) return CALC_INVALID;
    DisplayDecimal v;
    int error = decimal(locale, text, len, false, &v);
    if (error) return error;
    Num result = num_from_decimal_exact(v.digits, txt_len(v.digits), v.negative, v.power);
    error = num_err(&result);
    if (error)
        num_free(&result);
    else {
        num_free(out);
        *out = result;
    }
    return error;
}

int display_group(DisplayLocale locale, const char *raw, size_t caret, char *out, size_t cap, size_t *shown) {
    const char *mark = separator(locale);
    if (!mark || !raw || !out || !shown) return CALC_INVALID;
    size_t n = txt_len(raw);
    if (caret > n) return CALC_INVALID;
    DisplayDecimal v;
    int error = decimal((DisplayLocale){GROUP_NONE, '.'}, raw, n, true, &v);
    if (error) return error;
    size_t start = sign(*raw) ? 1 : 0, end = start;
    while (digit(raw[end]))
        end++;
    size_t groups = end > start ? (end - start - 1) / 3 : 0;
    size_t width = txt_len(mark);
    if (n + groups * width >= cap) return CALC_OVERFLOW;
    size_t j = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i == caret) *shown = j;
        if (i > start && i < end && (end - i) % 3 == 0) {
            memcpy(out + j, mark, width);
            j += width;
        }
        out[j++] = raw[i] == '.' ? locale.decimal : raw[i];
    }
    return CALC_OK;
}

int display_caret(DisplayLocale locale, const char *text, size_t shown, size_t *raw) {
    if (!text || !raw) return CALC_INVALID;
    size_t n = txt_len(text);
    if (shown > n) return CALC_INVALID;
    DisplayDecimal v;
    int error = decimal(locale, text, n, true, &v);
    if (error) return error;
    const char *mark = separator(locale);
    size_t pos = 0, count = 0;
    while (pos < shown) {
        if (*mark && text[pos] == *mark)
            pos += txt_len(mark);
        else {
            pos++;
            count++;
        }
    }
    if (pos != shown) return CALC_INVALID;
    *raw = count;
    return CALC_OK;
}

int display_number(DisplayLocale locale, const Num *value, int min_places, char *out, size_t cap) {
    if (!value || min_places < 0 || min_places > NUM_SHOWN_DIGITS) return CALC_INVALID;
    char raw[NUM_TEXT_MAX];
    int error = num_to_text(value, raw, sizeof raw);
    if (error) return error;
    size_t n = txt_len(raw), point = raw[0] == '-' ? 1 : 0;
    while (digit(raw[point]))
        point++;
    size_t end = point;
    if (raw[point] == '.') {
        end++;
        while (digit(raw[end]))
            end++;
    }
    int places = end == point ? 0 : (int)(end - point - 1);
    if (places < min_places) {
        size_t add = (size_t)(min_places - places) + (places == 0);
        if (n + add >= sizeof raw) return CALC_OVERFLOW;
        memmove(raw + end + add, raw + end, n - end + 1);
        memset(raw + end, '0', add);
        if (!places) raw[end] = '.';
    }
    size_t ignored;
    return display_group(locale, raw, 0, out, cap, &ignored);
}

bool display_fit(const DisplayMeasure *sizes, size_t count, int available, DisplayFit *out) {
    if (!sizes || !out || !count || available < 0) return false;
    int best = 0, smallest = sizes[0].size;
    for (size_t i = 0; i < count; i++) {
        int size = sizes[i].size, width = sizes[i].width;
        if (size <= 0 || width < 0) return false;
        if (size < smallest) smallest = size;
        if (width <= available && size > best) best = size;
    }
    *out = (DisplayFit){best ? best : smallest, !best};
    return true;
}

int display_word(DisplayLocale locale, const char *text, size_t len, int base, int bits, bool is_signed,
                 uint64_t *out) {
    if (!text || !out || !separator(locale) || (base != 2 && base != 8 && base != 10 && base != 16) ||
        (bits != 8 && bits != 16 && bits != 32 && bits != 64))
        return CALC_INVALID;
    if (!len) return CALC_SYNTAX;
    if (len > DISPLAY_DIGITS * 2 + 32) return CALC_OVERFLOW;
    bool negative = base == 10 && text[0] == '-';
    if (negative && !is_signed) return CALC_SYNTAX;
    uint64_t mask = UINT64_MAX >> (64 - bits);
    uint64_t limit = base == 10 && is_signed ? (mask >> 1) + negative : mask;
    size_t pos = base == 10 && sign(text[0]) ? 1 : 0;
    if (pos == len) return CALC_SYNTAX;
    DisplayDecimal tmp;
    if (base == 2 || base == 10) {
        size_t count = 0;
        if (whole(text, len, &pos, base == 2 ? " " : separator(locale), base == 2 ? 4 : 3, &tmp, &count) ||
            pos != len || (base == 2 && count < len && count % 4))
            return CALC_SYNTAX;
        text = tmp.digits;
        len = count;
        pos = 0;
    }
    uint64_t value = 0;
    for (; pos < len; pos++) {
        char c = text[pos];
        int d = digit(c)               ? c - '0'
                : c >= 'a' && c <= 'f' ? c - 'a' + 10
                : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                       : 16;
        if (d >= base) return CALC_SYNTAX;
        if (value > (limit - (uint64_t)d) / (uint64_t)base) return CALC_OVERFLOW;
        value = value * (uint64_t)base + (uint64_t)d;
    }
    *out = negative ? (0 - value) & mask : value;
    return CALC_OK;
}

/* In a reduced fraction a decimal terminates iff the denominator has only factors 2 and 5.
 * At most NUM_MAX_BITS - 1 places are needed. The scaled coefficient fits BIG_MAX_BITS. */
static int remove_factor(Big *d, uint32_t factor) {
    int count = 0;
    while (!d->err && !big_is_one(d)) {
        uint32_t rem = 0;
        Big next = big_divmod_small(d, factor, &rem);
        if (!next.err && rem) {
            big_free(&next);
            break;
        }
        big_free(d);
        *d = next;
        count++;
    }
    return count;
}

int display_exchange(const Num *value, char *out, size_t capacity) {
    if (!out || !value || big_is_zero(&value->d)) return CALC_INVALID;
    if (num_err(value)) return num_err(value);
    Big rest = big_copy(&value->d);
    int twos = remove_factor(&rest, 2), fives = remove_factor(&rest, 5);
    bool ratio = !big_is_one(&rest);
    int err = rest.err;
    big_free(&rest);
    if (err) return err;
    int places = ratio ? 0 : twos > fives ? twos : fives;
    Big scaled = big_copy(&value->n.m);
    if (places) {
        Big ten = big_pow10((uint32_t)places), factor = big_div(&ten, &value->d);
        big_free(&scaled);
        scaled = big_mul(&value->n.m, &factor);
        big_free(&ten);
        big_free(&factor);
    }
    if (scaled.err) {
        err = scaled.err;
        big_free(&scaled);
        return err;
    }
    size_t n = 0, d = 0;
    char *digits = big_to_decimal(&scaled, &n);
    big_free(&scaled);
    char *den = ratio ? big_to_decimal(&value->d, &d) : NULL;
    size_t point = n > (size_t)places ? n - (size_t)places : 0;
    size_t need = value->n.neg + (point ? point : 1) + (places ? (size_t)places + 1 : 0) + (ratio ? d + 1 : 0);
    if (!digits || (ratio && !den)) err = CALC_MEMORY;
    else if (need >= capacity) err = CALC_OVERFLOW;
    else {
        if (value->n.neg) *out++ = '-';
        if (!point) *out++ = '0';
        for (size_t i = 0; i < point; i++) *out++ = digits[i];
        if (places) {
            *out++ = '.';
            for (size_t i = n; i < (size_t)places; i++) *out++ = '0';
            for (size_t i = point; i < n; i++) *out++ = digits[i];
        }
        if (ratio) {
            *out++ = '/';
            memcpy(out, den, d);
            out += d;
        }
        *out = 0;
    }
    calc_free(digits);
    calc_free(den);
    return err;
}

int display_read_exchange(const char *text, size_t length, Num *out) {
    if (!text || !out) return CALC_INVALID;
    if (length > DISPLAY_DIGITS * 2 + 32) return CALC_OVERFLOW;
    size_t start = length && sign(*text), slash = start;
    while (slash < length && digit(text[slash])) slash++;
    if (slash == length || text[slash] != '/')
        return display_paste((DisplayLocale){GROUP_NONE, '.'}, text, length, out);
    if (start == slash || slash + 1 == length) return CALC_SYNTAX;
    for (size_t i = slash + 1; i < length; i++)
        if (!digit(text[i])) return CALC_SYNTAX;
    Big n = big_from_decimal(text + start, slash - start);
    Big d = big_from_decimal(text + slash + 1, length - slash - 1);
    int err = n.err ? n.err : d.err;
    if (!err && (big_bits(&n) > NUM_MAX_BITS || big_bits(&d) > NUM_MAX_BITS)) err = CALC_OVERFLOW;
    if (err) {
        big_free(&n);
        big_free(&d);
        return err;
    }
    Num value = num_make(int_from_big(n, *text == '-'), d);
    err = num_err(&value);
    if (err) num_free(&value);
    else {
        num_free(out);
        *out = value;
    }
    return err;
}
