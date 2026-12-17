#include "convert.h"
#include <impossible/base.h>

static bool valid_pair(int category, UnitPair pair) {
    return units_unit_name(category, pair.unit[0]) && units_unit_name(category, pair.unit[1]);
}

/* Compare the absolute value without converting the rational to display text. */
static int compare(const Num *value, const char *limit, int *order) {
    Num magnitude = *value;
    magnitude.n.neg = false;
    size_t n = 0;
    while (limit[n])
        n++;
    Num bound = num_parse(limit, n);
    int err = num_cmp(&magnitude, &bound, order);
    num_free(&bound);
    return err;
}

static int result_text(const Num *value, char *out) {
    int order;
    int err = compare(value, "0.001", &order);
    if (err) return err;
    return num_format_sig(value, order < 0 ? 5 : 10, 15, out, NUM_TEXT_MAX);
}

static int related(Converter *c, int unit, const Num *value) {
    int order;
    int err = compare(value, "0.01", &order);
    if (err || order < 0) return err;
    static const char *const bounds[] = {"100", "1000", "10000", "100000", "1000000"};
    static const int digits[] = {4, 3, 4, 5, 6};
    for (int i = 0; i < 5; i++) {
        err = compare(value, bounds[i], &order);
        if (err) return err;
        if (order < 0) {
            RelatedUnit *item = &c->more[c->count];
            err = num_format_sig(value, digits[i], 15, item->text, sizeof item->text);
            if (!err) {
                item->unit = unit;
                c->count++;
            }
            return err;
        }
    }
    return CALC_OK;
}

static int calculate(Converter *c, const Num *source) {
    int a = c->input, b = 1 - a, k = c->category;
    UnitPair pair = c->pairs[k];
    c->value[a] = num_copy(source);
    int err = num_to_text(&c->value[a], c->text[a], NUM_TEXT_MAX);
    if (err) return err;
    c->value[b] = units_convert(k, pair.unit[a], pair.unit[b], source);
    err = num_err(&c->value[b]);
    if (!err) err = result_text(&c->value[b], c->text[b]);
    if (err) {
        c->error = err;
        return err;
    }
    for (int i = 0; i < units_unit_count(k) && c->count < CONVERT_MORE; i++) {
        if (i == pair.unit[0] || i == pair.unit[1]) continue;
        Num other = units_convert(k, pair.unit[a], i, source);
        err = num_err(&other);
        if (!err) err = related(c, i, &other);
        num_free(&other);
        if (err && err != CALC_OVERFLOW) return err;
    }
    return CALC_OK;
}

void converter_free(Converter *c) {
    num_free(&c->value[0]);
    num_free(&c->value[1]);
}

int converter_restore(Converter *c, const UnitPair *pairs, int category, int side, const Num *input) {
    if (!c || !pairs || !input || (unsigned)category >= CONVERT_CATEGORIES || (unsigned)side > 1)
        return CALC_INVALID;
    if (num_err(input)) return num_err(input);
    Converter next = {.category = category, .input = side};
    for (int i = 0; i < CONVERT_CATEGORIES; i++) {
        if (!valid_pair(i, pairs[i])) return CALC_INVALID;
        next.pairs[i] = pairs[i];
    }
    int err = calculate(&next, input);
    if (err && next.error != CALC_OVERFLOW) {
        converter_free(&next);
        return err;
    }
    converter_free(c);
    *c = next;
    return err;
}

int converter_init(Converter *c) {
    if (!c) return CALC_INVALID;
    *c = (Converter){0};
    for (int i = 0; i < CONVERT_CATEGORIES; i++)
        c->pairs[i].unit[1] = 1;
    Num one = num_from_i64(1);
    int err = converter_restore(c, c->pairs, 0, 0, &one);
    num_free(&one);
    return err;
}

int converter_edit(Converter *c, int side, const Num *value) {
    if (!c) return CALC_INVALID;
    return converter_restore(c, c->pairs, c->category, side, value);
}

int converter_select(Converter *c, int side, int unit) {
    if (!c || (unsigned)side > 1 || (unsigned)c->input > 1 || !units_unit_name(c->category, unit))
        return CALC_INVALID;
    UnitPair pairs[CONVERT_CATEGORIES];
    memcpy(pairs, c->pairs, sizeof pairs);
    pairs[c->category].unit[side] = unit;
    return converter_restore(c, pairs, c->category, c->input, &c->value[c->input]);
}

int converter_category(Converter *c, int category) {
    if (!c || (unsigned)category >= CONVERT_CATEGORIES) return CALC_INVALID;
    if (category == c->category) return c->error;
    Num one = num_from_i64(1);
    int err = converter_restore(c, c->pairs, category, 0, &one);
    num_free(&one);
    return err;
}

const Num *converter_value(const Converter *c, int side) {
    if (!c || (unsigned)side > 1 || (c->error && side != c->input)) return NULL;
    return &c->value[side];
}

int converter_swap(Converter *c) {
    if (!c || (unsigned)c->category >= CONVERT_CATEGORIES || (unsigned)c->input > 1 || c->error)
        return CALC_INVALID;
    UnitPair *pair = &c->pairs[c->category];
    int unit = pair->unit[0];
    pair->unit[0] = pair->unit[1];
    pair->unit[1] = unit;
    Num value = c->value[0];
    c->value[0] = c->value[1];
    c->value[1] = value;
    char text[NUM_TEXT_MAX];
    memcpy(text, c->text[0], sizeof text);
    memcpy(c->text[0], c->text[1], sizeof text);
    memcpy(c->text[1], text, sizeof text);
    c->input = 1 - c->input;
    return CALC_OK;
}
