#pragma once
#include "num.h"

/* UTF-8 byte spans, excluding the terminator. Input and output buffers are distinct.
 * Every refusal preserves outputs. Raw decimal entry uses a point and no grouping. */
typedef enum { GROUP_NONE, GROUP_COMMA, GROUP_POINT, GROUP_SPACE, GROUP_NARROW } DigitGroup;
typedef struct {
    DigitGroup group;
    char decimal;
} DisplayLocale;
typedef struct {
    int size, width;
} DisplayMeasure;
typedef struct {
    int size;
    bool overflow;
} DisplayFit;

/* Exact signed integer coefficient times 10^power. Retain fractional trailing zeros. */
#define DISPLAY_DIGITS (BIG_MAX_BITS * 3 / 10)
typedef struct {
    char digits[DISPLAY_DIGITS + 1];
    int power;
    bool negative;
} DisplayDecimal;

/* Raw caret to grouped caret. Accept partial entries, including a trailing decimal mark. */
int display_group(DisplayLocale locale, const char *raw, size_t caret, char *out, size_t cap, size_t *shown);
/* Map either edge of a generated separator to the same raw caret before editing raw text. */
int display_caret(DisplayLocale locale, const char *text, size_t shown, size_t *raw);
int display_number(DisplayLocale locale, const Num *value, int min_places, char *out, size_t cap);
int display_decimal(DisplayLocale locale, const char *text, size_t len, DisplayDecimal *out);
/* Replace an initialized Num only on successful exact conversion. */
int display_paste(DisplayLocale locale, const char *text, size_t len, Num *out);
int display_word(DisplayLocale locale, const char *text, size_t len, int base, int bits, bool is_signed,
                 uint64_t *out);
/* Widths measure the full string. On overflow scroll the unchanged text and copy all bytes. */
bool display_fit(const DisplayMeasure *sizes, size_t count, int available, DisplayFit *out);

/* Exact ungrouped exchange. A recurring number uses its reduced integer ratio. */
int display_exchange(const Num *value, char *out, size_t capacity);
int display_read_exchange(const char *text, size_t length, Num *out);
