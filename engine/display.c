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
static bool whole(const char *s, size_t n, size_t *pos, const char *mark, size_t group, DisplayDecimal *value,
                  size_t *count) {
    size_t width = txt_len(mark), run = 0;
    bool separated = false;
    while (*pos < n) {
        if (digit(s[*pos])) {
            if (*count == DISPLAY_DIGITS) return false;
            value->digits[(*count)++] = s[(*pos)++];
            run++;
        } else if (width && n - *pos >= width && !memcmp(s + *pos, mark, width)) {
            if (!run || run > group || (separated && run != group)) return false;
            separated = true;
            run = 0;
            *pos += width;
        } else
            break;
    }
    return !separated || run == group;
}

static int decimal(DisplayLocale locale, const char *s, size_t n, bool entry, DisplayDecimal *value) {
    const char *mark = separator(locale);
    if (!mark || !s) return CALC_INVALID;
    if (n > DISPLAY_DIGITS * 2 + 32) return CALC_OVERFLOW;
    size_t pos = n && sign(*s) ? 1 : 0, count = 0;
    value->negative = n && *s == '-';
    if (!whole(s, n, &pos, mark, 3, value, &count)) return CALC_SYNTAX;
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
    char raw[DISPLAY_DIGITS + 16];
    size_t i = 0;
    const char *mark = separator(locale);
    for (size_t j = 0; j < len;) {
        if (*mark && text[j] == *mark)
            j += txt_len(mark);
        else {
            if (i == sizeof raw) return CALC_OVERFLOW;
            raw[i++] = text[j] == locale.decimal ? '.' : text[j];
            j++;
        }
    }
    Num result = num_parse_exact(raw, i);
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
        if (!whole(text, len, &pos, base == 2 ? " " : separator(locale), base == 2 ? 4 : 3, &tmp, &count) ||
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
