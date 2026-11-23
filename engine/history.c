#include "history.h"
#include "text.h"
#include <impossible/base.h>

void history_init(History *h) {
    memset(h, 0, sizeof *h);
}

void history_clear(History *h) {
    h->first = 0;
    h->count = 0;
}

void history_add(History *h, const char *expression, const char *result) {
    uint32_t slot = (h->first + h->count) % HISTORY_CAPACITY;
    if (h->count == HISTORY_CAPACITY) {
        slot = h->first;
        h->first = (h->first + 1) % HISTORY_CAPACITY;
    } else {
        h->count++;
    }
    txt_set(h->items[slot].expression, sizeof h->items[slot].expression, expression);
    txt_set(h->items[slot].result, sizeof h->items[slot].result, result);
}

uint32_t history_count(const History *h) {
    return h->count;
}

const HistoryEntry *history_get(const History *h, uint32_t index) {
    if (index >= h->count) return NULL;
    return &h->items[(h->first + h->count - 1 - index) % HISTORY_CAPACITY];
}
