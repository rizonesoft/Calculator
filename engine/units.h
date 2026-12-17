/* Unit conversion with exact rational factors.
 * Every unit is defined by base = value * factor + offset, so a conversion goes through the
 * category's base unit with no rounding, and converting there and back gives the value again.
 * The one inexact unit is the radian: pi is irrational, so its factor is 180/pi to 50 digits. */
#pragma once
#include "num.h"

int units_category_count(void);
const char *units_category_name(int category);
int units_unit_count(int category);
const char *units_unit_name(int category, int unit);
/* Display sign and stable ASCII conversion identifier respectively. */
const char *units_unit_sign(int category, int unit);
const char *units_unit_symbol(int category, int unit);
/* The value in the other unit; CALC_INVALID when a category or unit number is out of range. */
Num units_convert(int category, int from, int to, const Num *value);
