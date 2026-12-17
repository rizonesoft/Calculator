#include "history.h"
#include "text.h"
#include <impossible/base.h>

void history_init(History *h) { memset(h, 0, sizeof *h); }

static void release_entry(HistoryEntry *entry) {
    if (!entry) return;
    if (entry->mode != HISTORY_PROGRAMMER) num_free(&entry->exact);
    if (entry->mode == HISTORY_SCIENTIFIC) num_free(&entry->previous);
    calc_free(entry);
}

uint32_t history_count(const History *h) { return h && h->count <= HISTORY_CAPACITY ? h->count : 0; }

static uint32_t slot(const History *h, uint32_t index) {
    return (h->first + h->count - 1 - index) % HISTORY_CAPACITY;
}

const HistoryEntry *history_get(const History *h, uint32_t index) {
    return index < history_count(h) ? h->items[slot(h, index)] : NULL;
}

bool history_remove(History *h, uint32_t index) {
    if (index >= history_count(h)) return false;
    release_entry(h->items[slot(h, index)]);
    for (; index > 0; index--)
        h->items[slot(h, index)] = h->items[slot(h, index - 1)];
    h->items[slot(h, 0)] = NULL;
    h->count--;
    return true;
}

void history_clear(History *h) {
    if (!h) return;
    while (history_remove(h, 0)) {
    }
    h->first = 0;
}

void history_set_enabled(History *h, bool enabled) {
    if (!enabled) history_clear(h);
    h->disabled = !enabled;
}

static bool terminated(const char *s, size_t cap) {
    for (size_t i = 0; i < cap; i++)
        if (!s[i]) return true;
    return false;
}

static int append(History *h, HistoryMode mode, const char *expression, const char *result, const Num *value,
                  HistoryWord word, const Num *previous, Angle angle) {
    if (!h || h->disabled) return CALC_OK;
    if (h->count > HISTORY_CAPACITY || !expression || !result) return CALC_INVALID;
    if (!terminated(expression, HISTORY_EXPR_MAX) || !terminated(result, HISTORY_RESULT_MAX))
        return CALC_OVERFLOW;
    HistoryEntry *next = calc_alloc(sizeof *next);
    if (!next) return CALC_MEMORY;
    next->mode = mode;
    next->word = word;
    if (value) {
        next->exact = num_copy(value);
        int err = num_err(&next->exact);
        if (err) {
            release_entry(next);
            return err;
        }
    }
    if (previous) {
        next->angle = angle;
        next->previous = num_copy(previous);
        int err = num_err(&next->previous);
        if (err) {
            release_entry(next);
            return err;
        }
    }
    txt_set(next->expression, sizeof next->expression, expression);
    txt_set(next->result, sizeof next->result, result);
    uint32_t at = (h->first + h->count) % HISTORY_CAPACITY;
    if (h->count == HISTORY_CAPACITY) {
        release_entry(h->items[at]);
        h->first = (at + 1) % HISTORY_CAPACITY;
    } else {
        h->count++;
    }
    h->items[at] = next;
    return CALC_OK;
}

int history_add(History *h, HistoryMode mode, const char *expression, const char *result, const Num *value) {
    if (!value || mode != HISTORY_STANDARD) return CALC_INVALID;
    return append(h, mode, expression, result, value, (HistoryWord){0}, NULL, ANGLE_DEG);
}

int history_add_scientific(History *h, const char *expression, const char *result, const Num *value,
                           const Num *previous, Angle angle) {
    if (!value || !previous || (unsigned)angle > ANGLE_GRAD) return CALC_INVALID;
    return append(h, HISTORY_SCIENTIFIC, expression, result, value, (HistoryWord){0}, previous, angle);
}

bool history_word_valid(HistoryWord word) {
    if (word.base != 2 && word.base != 8 && word.base != 10 && word.base != 16) return false;
    if (word.bits != 8 && word.bits != 16 && word.bits != 32 && word.bits != 64) return false;
    return word.bits == 64 || !(word.value >> word.bits);
}

int history_add_word(History *h, const char *expression, const char *result, HistoryWord word) {
    if (!history_word_valid(word)) return CALC_INVALID;
    return append(h, HISTORY_PROGRAMMER, expression, result, NULL, word, NULL, ANGLE_DEG);
}
