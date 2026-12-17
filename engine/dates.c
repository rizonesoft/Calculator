#include "dates.h"

static bool leap(int year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }

static int month_days(int year, int month) {
    static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return lengths[month - 1] + (month == 2 && leap(year));
}

bool date_valid(CalcDate date) {
    return date.year >= 1601 && date.year <= 9999 && date.month >= 1 && date.month <= 12 && date.day >= 1 &&
           date.day <= month_days(date.year, date.month);
}

static int jan1(int year) {
    int y = year - 1;
    return y * 365 + y / 4 - y / 100 + y / 400;
}

static int ordinal(CalcDate date) {
    static const int before[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    return jan1(date.year) + before[date.month - 1] + (date.month > 2 && leap(date.year)) + date.day - 1;
}

int date_days(CalcDate a, CalcDate b, int *out) {
    if (!out || !date_valid(a) || !date_valid(b)) return CALC_INVALID;
    int delta = ordinal(b) - ordinal(a);
    *out = delta < 0 ? -delta : delta;
    return CALC_OK;
}

static CalcDate from_ordinal(int day) {
    int lo = 1601, hi = 10000;
    while (hi - lo > 1) {
        int mid = (lo + hi) / 2;
        if (jan1(mid) > day)
            hi = mid;
        else
            lo = mid;
    }
    day -= jan1(lo);
    int m = 1;
    while (m < 12 && day >= month_days(lo, m)) {
        day -= month_days(lo, m);
        m++;
    }
    return (CalcDate){lo, m, day + 1};
}

/* Called only with validated dates and bounded, same-direction offsets. */
static CalcDate move_months(CalcDate date, int months) {
    int serial = date.year * 12 + date.month - 1 + months;
    date.year = serial / 12;
    date.month = serial % 12 + 1;
    int last = month_days(date.year, date.month);
    if (date.day > last) date.day = last;
    return date;
}

int date_shift(CalcDate from, bool subtract, int years, int months, int days, CalcDate *out) {
    if (!out || !date_valid(from) || (unsigned)years > 999 || (unsigned)months > 999 || (unsigned)days > 999)
        return CALC_INVALID;
    int sign = subtract ? -1 : 1;
    CalcDate d = move_months(from, sign * years * 12);
    d = move_months(d, sign * months);
    int day = ordinal(d) + sign * days;
    if (day < jan1(1601) || day >= jan1(10000)) return CALC_OVERFLOW;
    *out = from_ordinal(day);
    return CALC_OK;
}

int date_difference(CalcDate a, CalcDate b, DateDifference *out) {
    if (!out || !date_valid(a) || !date_valid(b)) return CALC_INVALID;
    if (ordinal(a) > ordinal(b)) {
        CalcDate swap = a;
        a = b;
        b = swap;
    }
    int end = ordinal(b);
    int years = b.year - a.year;
    if (ordinal(move_months(a, years * 12)) > end) years--;
    CalcDate anniversary = move_months(a, years * 12);
    int months = (b.year - anniversary.year) * 12 + b.month - anniversary.month;
    if (months > 11) months = 11;
    if (ordinal(move_months(anniversary, months)) > end) months--;
    int rest = end - ordinal(move_months(anniversary, months));
    *out = (DateDifference){years, months, rest / 7, rest % 7, end - ordinal(a)};
    return CALC_OK;
}
