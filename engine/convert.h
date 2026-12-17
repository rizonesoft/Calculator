#pragma once
#include "units.h"

enum { CONVERT_CATEGORIES = 12, CONVERT_MORE = 3 };
typedef struct {
    int unit[2];
} UnitPair;
typedef struct {
    int unit;
    char text[NUM_TEXT_MAX];
} RelatedUnit;
typedef struct {
    UnitPair pairs[CONVERT_CATEGORIES];
    int category, input;
    Num value[2];
    char text[2][NUM_TEXT_MAX];
    int error, count;
    RelatedUnit more[CONVERT_MORE];
} Converter;

/* Initialize once, free before destruction. Indices and input errors are rejected
 * without change. For an out-of-range conversion only the input remains valid. */
int converter_init(Converter *c);
void converter_free(Converter *c);
int converter_edit(Converter *c, int side, const Num *value);
int converter_select(Converter *c, int side, int unit);
int converter_category(Converter *c, int category);
int converter_restore(Converter *c, const UnitPair *pairs, int category, int side, const Num *input);
int converter_swap(Converter *c);
const Num *converter_value(const Converter *c, int side);
