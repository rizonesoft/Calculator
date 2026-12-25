/* One owner per ring. Initialize once and clear before destruction. */
#pragma once
#include "func.h"

#define HISTORY_CAPACITY 1000
#define HISTORY_EXPR_MAX 1025
#define HISTORY_RESULT_MAX NUM_TEXT_MAX

typedef enum { HISTORY_STANDARD, HISTORY_SCIENTIFIC, HISTORY_PROGRAMMER } HistoryMode;
typedef struct {
    uint64_t value;
    int base, bits;
    bool is_signed;
} HistoryWord;

typedef struct {
    char expression[HISTORY_EXPR_MAX];
    char result[HISTORY_RESULT_MAX];
    HistoryMode mode;
    Num exact;   /* Standard and Scientific */
    HistoryWord word;
    Num previous; /* Scientific ans before evaluation */
    Angle angle;
    uint8_t places;
} HistoryEntry;

typedef struct {
    HistoryEntry *items[HISTORY_CAPACITY];
    uint32_t first, count;
    uint64_t gen;
    bool disabled;
} History;

void history_init(History *h);
void history_clear(History *h);
void history_set_enabled(History *h, bool enabled);
/* No entry is evicted until its replacement is complete. */
int history_add(History *h, HistoryMode mode, const char *expression, const char *result, const Num *value);
int history_add_scientific(History *h, const char *expression, const char *result,
                           const Num *value, const Num *previous, Angle angle);
bool history_set_places(History *h, uint32_t index, uint8_t places);
bool history_word_valid(HistoryWord word);
int history_word_to_num(HistoryWord word, Num *out);
int history_add_word(History *h, const char *expression, const char *result, HistoryWord word);
uint32_t history_count(const History *h);
/* Newest first. Entries remain valid until removed, evicted or cleared. */
const HistoryEntry *history_get(const History *h, uint32_t index);
bool history_remove(History *h, uint32_t index);
int history_insert_at(History *h, uint32_t index, const HistoryEntry *src);
