#pragma once
#include "big.h"

typedef struct {
    int year, month, day;
} CalcDate;

typedef struct {
    int years, months, weeks, days, total_days;
} DateDifference;

/* Gregorian calendar, inclusive years 1601 to 9999. Failures leave output unchanged. */
bool date_valid(CalcDate date);
int date_days(CalcDate a, CalcDate b, int *out);
/* Absolute difference, reconstructed by starting at the earlier date. */
int date_difference(CalcDate a, CalcDate b, DateDifference *out);
/* Each input field is in [0,999]. Clamp after years, then after months. */
int date_shift(CalcDate from, bool subtract, int years, int months, int days, CalcDate *out);
