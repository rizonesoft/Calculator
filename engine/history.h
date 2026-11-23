/* Calculation history: a bounded ring, newest first, the oldest entry dropped when full. */
#pragma once
#include <stdint.h>

#define HISTORY_CAPACITY 50
#define HISTORY_EXPR_MAX 160
#define HISTORY_RESULT_MAX 96

typedef struct {
    char expression[HISTORY_EXPR_MAX];
    char result[HISTORY_RESULT_MAX];
} HistoryEntry;

typedef struct {
    HistoryEntry items[HISTORY_CAPACITY];
    uint32_t first;     /* index of the oldest entry */
    uint32_t count;
} History;

void history_init(History *h);
void history_add(History *h, const char *expression, const char *result);
uint32_t history_count(const History *h);
/* index 0 is the newest; NULL when out of range */
const HistoryEntry *history_get(const History *h, uint32_t index);
void history_clear(History *h);
