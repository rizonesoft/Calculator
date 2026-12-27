#pragma once
#include "convert.h"
#include "dates.h"
#include "expr.h"
#include "prog.h"
#include "standard.h"

enum { STORE_MAX = 4 * 1024 * 1024, STORE_EXTENSIONS = 512 * 1024 };
typedef enum { PAGE_STANDARD, PAGE_SCIENTIFIC, PAGE_PROGRAMMER, PAGE_DATES, PAGE_CONVERTER } StorePage;
typedef enum { STORE_OK, STORE_DAMAGED, STORE_NEWER, STORE_MEMORY, STORE_LIMIT } StoreResult;

/* Owned, address-stable state. The calculators borrow this history and Standard owns shared memory. */
typedef struct {
    History history;
    Standard standard;
    Scientific scientific;
    Prog programmer;
    Converter converter;
    StorePage page;
    int theme; /* system, light, dark */
    bool grouping, bits_view, shift_date, subtract, live_preview, prog_shift_arith, prog_rotate_carry;
    CalcDate dates[2];
    int years, months, days;
    size_t caret;               /* UTF-8 byte boundary */
    char decimal[NUM_TEXT_MAX]; /* empty unless editing the authoritative Converter input */
    uint8_t *extensions;
    size_t extension_size;
} Store;

Store *store_new(void);
void store_free(Store *state);
/* Publish a fresh owner only on success. Free encoded bytes with calc_free. */
StoreResult store_encode(const Store *state, uint8_t **bytes, size_t *length);
StoreResult store_decode(const uint8_t *bytes, size_t length, Store **out);
