#include "text.h"

size_t txt_len(const char *s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

bool txt_eq(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

void txt_set(char *dst, size_t cap, const char *src) {
    if (cap == 0) return;
    dst[0] = 0;
    txt_cat(dst, cap, src);
}

void txt_cat(char *dst, size_t cap, const char *src) {
    size_t n = txt_len(dst);
    while (*src && n + 1 < cap) dst[n++] = *src++;
    dst[n] = 0;
}

void txt_cat_char(char *dst, size_t cap, char c) {
    size_t n = txt_len(dst);
    if (n + 1 < cap) {
        dst[n] = c;
        dst[n + 1] = 0;
    }
}

size_t txt_from_u64(char *dst, size_t cap, uint64_t value) {
    char tmp[24];
    size_t n = 0;
    do {
        tmp[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    size_t out = 0;
    while (n && out + 1 < cap) dst[out++] = tmp[--n];
    if (cap) dst[out] = 0;
    return out;
}

size_t txt_utf8_prefix(const char *text, size_t limit) {
    const uint8_t *p = (const uint8_t *)text;
    size_t i = 0;
    while (i < limit && p[i]) {
        unsigned c = p[i];
        if (c < 128) {
            i++;
            continue;
        }
        if (c < 194 || c > 244) break;
        unsigned width = c < 224 ? 2 : c < 240 ? 3 : 4;
        if (width > limit - i) break;
        unsigned next = p[i + 1];
        if ((c == 224 && next < 160) || (c == 237 && next >= 160) ||
            (c == 240 && next < 144) || (c == 244 && next >= 144)) break;
        for (unsigned j = 1; j < width; j++)
            if ((p[i + j] & 192) != 128) return i;
        i += width;
    }
    return i;
}
