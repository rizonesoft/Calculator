#include "units.h"
#include "text.h"
#include <impossible/base.h>

/* base = value * factor + offset; factor and offset are decimals or "a/b" of decimals. */
typedef struct {
    const char *name;
    const char *symbol;
    const char *factor;
    const char *offset;     /* NULL for none */
} Unit;

typedef struct {
    const char *name;
    const Unit *units;
    int count;
} Category;

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* base: metre */
static const Unit length_units[] = {
    {"Meter", "m", "1", NULL}, {"Kilometer", "km", "1000", NULL}, {"Centimeter", "cm", "0.01", NULL},
    {"Millimeter", "mm", "0.001", NULL}, {"Micrometer", "um", "0.000001", NULL}, {"Nanometer", "nm", "0.000000001", NULL},
    {"Mile", "mi", "1609.344", NULL}, {"Yard", "yd", "0.9144", NULL}, {"Foot", "ft", "0.3048", NULL},
    {"Inch", "in", "0.0254", NULL}, {"Nautical mile", "nmi", "1852", NULL},
};
/* base: kilogram */
static const Unit mass_units[] = {
    {"Kilogram", "kg", "1", NULL}, {"Gram", "g", "0.001", NULL}, {"Milligram", "mg", "0.000001", NULL},
    {"Tonne", "t", "1000", NULL}, {"Pound", "lb", "0.45359237", NULL}, {"Ounce", "oz", "0.028349523125", NULL},
    {"Stone", "st", "6.35029318", NULL}, {"Short ton", "ton", "907.18474", NULL}, {"Long ton", "LT", "1016.0469088", NULL},
};
/* base: kelvin; Fahrenheit is (F + 459.67) * 5/9 */
static const Unit temperature_units[] = {
    {"Kelvin", "K", "1", NULL}, {"Celsius", "C", "1", "273.15"},
    {"Fahrenheit", "F", "5/9", "229835/900"}, {"Rankine", "R", "5/9", NULL},
};
/* base: square metre */
static const Unit area_units[] = {
    {"Square meter", "m2", "1", NULL}, {"Square kilometer", "km2", "1000000", NULL}, {"Square centimeter", "cm2", "0.0001", NULL},
    {"Square millimeter", "mm2", "0.000001", NULL}, {"Hectare", "ha", "10000", NULL}, {"Acre", "ac", "4046.8564224", NULL},
    {"Square foot", "ft2", "0.09290304", NULL}, {"Square inch", "in2", "0.00064516", NULL},
    {"Square yard", "yd2", "0.83612736", NULL}, {"Square mile", "mi2", "2589988.110336", NULL},
};
/* base: litre */
static const Unit volume_units[] = {
    {"Liter", "L", "1", NULL}, {"Milliliter", "mL", "0.001", NULL}, {"Cubic meter", "m3", "1000", NULL},
    {"US gallon", "gal", "3.785411784", NULL}, {"US quart", "qt", "0.946352946", NULL}, {"US pint", "pt", "0.473176473", NULL},
    {"US cup", "cup", "0.2365882365", NULL}, {"US fluid ounce", "fl oz", "0.0295735295625", NULL},
    {"US tablespoon", "tbsp", "0.01478676478125", NULL}, {"US teaspoon", "tsp", "0.00492892159375", NULL},
    {"Imperial gallon", "imp gal", "4.54609", NULL}, {"Cubic foot", "ft3", "28.316846592", NULL},
    {"Cubic inch", "in3", "0.016387064", NULL},
};
/* base: metre per second */
static const Unit speed_units[] = {
    {"Meter per second", "m/s", "1", NULL}, {"Kilometer per hour", "km/h", "5/18", NULL}, {"Mile per hour", "mph", "0.44704", NULL},
    {"Knot", "kn", "463/900", NULL}, {"Foot per second", "ft/s", "0.3048", NULL},
};
/* base: second */
static const Unit time_units[] = {
    {"Second", "s", "1", NULL}, {"Millisecond", "ms", "0.001", NULL}, {"Microsecond", "us", "0.000001", NULL},
    {"Minute", "min", "60", NULL}, {"Hour", "h", "3600", NULL}, {"Day", "d", "86400", NULL},
    {"Week", "wk", "604800", NULL}, {"Year (365 days)", "yr", "31536000", NULL},
};
/* base: bit */
static const Unit data_units[] = {
    {"Bit", "bit", "1", NULL}, {"Byte", "B", "8", NULL}, {"Kilobit", "kbit", "1000", NULL},
    {"Megabit", "Mbit", "1000000", NULL}, {"Gigabit", "Gbit", "1000000000", NULL},
    {"Kilobyte", "kB", "8000", NULL}, {"Megabyte", "MB", "8000000", NULL}, {"Gigabyte", "GB", "8000000000", NULL},
    {"Terabyte", "TB", "8000000000000", NULL}, {"Kibibyte", "KiB", "8192", NULL}, {"Mebibyte", "MiB", "8388608", NULL},
    {"Gibibyte", "GiB", "8589934592", NULL}, {"Tebibyte", "TiB", "8796093022208", NULL},
};
/* base: joule */
static const Unit energy_units[] = {
    {"Joule", "J", "1", NULL}, {"Kilojoule", "kJ", "1000", NULL}, {"Calorie", "cal", "4.184", NULL},
    {"Kilocalorie", "kcal", "4184", NULL}, {"Watt hour", "Wh", "3600", NULL}, {"Kilowatt hour", "kWh", "3600000", NULL},
    {"British thermal unit", "BTU", "1055.05585262", NULL}, {"Foot pound", "ft lbf", "1.3558179483314004", NULL},
    {"Electronvolt", "eV", "1.602176634e-19", NULL},
};
/* base: watt */
static const Unit power_units[] = {
    {"Watt", "W", "1", NULL}, {"Kilowatt", "kW", "1000", NULL}, {"Megawatt", "MW", "1000000", NULL},
    {"Horsepower", "hp", "745.69987158227022", NULL}, {"Metric horsepower", "PS", "735.49875", NULL},
    {"BTU per hour", "BTU/h", "1055.05585262/3600", NULL},
};
/* base: pascal */
static const Unit pressure_units[] = {
    {"Pascal", "Pa", "1", NULL}, {"Kilopascal", "kPa", "1000", NULL}, {"Bar", "bar", "100000", NULL},
    {"Atmosphere", "atm", "101325", NULL}, {"Pound per square inch", "psi", "4.4482216152605/0.00064516", NULL},
    {"Millimeter of mercury", "mmHg", "133.322387415", NULL}, {"Torr", "Torr", "101325/760", NULL},
};
/* base: degree */
static const Unit angle_units[] = {
    {"Degree", "deg", "1", NULL}, {"Gradian", "grad", "0.9", NULL}, {"Turn", "turn", "360", NULL},
    {"Arcminute", "arcmin", "1/60", NULL}, {"Arcsecond", "arcsec", "1/3600", NULL},
    {"Radian", "rad", "57.295779513082320876798154814105170332405472466564", NULL},
};

static const Category categories[] = {
    {"Length", length_units, COUNT(length_units)}, {"Mass", mass_units, COUNT(mass_units)},
    {"Temperature", temperature_units, COUNT(temperature_units)}, {"Area", area_units, COUNT(area_units)},
    {"Volume", volume_units, COUNT(volume_units)}, {"Speed", speed_units, COUNT(speed_units)},
    {"Time", time_units, COUNT(time_units)}, {"Data", data_units, COUNT(data_units)},
    {"Energy", energy_units, COUNT(energy_units)}, {"Power", power_units, COUNT(power_units)},
    {"Pressure", pressure_units, COUNT(pressure_units)}, {"Angle", angle_units, COUNT(angle_units)},
};

int units_category_count(void) {
    return COUNT(categories);
}

static const Unit *find(int category, int unit) {
    if (category < 0 || category >= COUNT(categories)) return NULL;
    if (unit < 0 || unit >= categories[category].count) return NULL;
    return &categories[category].units[unit];
}

const char *units_category_name(int category) {
    return category >= 0 && category < COUNT(categories) ? categories[category].name : NULL;
}

int units_unit_count(int category) {
    return category >= 0 && category < COUNT(categories) ? categories[category].count : 0;
}

const char *units_unit_name(int category, int unit) {
    const Unit *u = find(category, unit);
    return u ? u->name : NULL;
}

const char *units_unit_symbol(int category, int unit) {
    const Unit *u = find(category, unit);
    return u ? u->symbol : NULL;
}

const char *units_unit_sign(int category, int unit) {
    static const char *const signs[][2] = {
        {"um","µm"}, {"us","µs"}, {"deg","°"}, {"C","°C"}, {"F","°F"}, {"R","°R"},
        {"m2","m²"}, {"km2","km²"}, {"cm2","cm²"}, {"mm2","mm²"}, {"ft2","ft²"},
        {"in2","in²"}, {"yd2","yd²"}, {"mi2","mi²"}, {"m3","m³"}, {"ft3","ft³"}, {"in3","in³"}
    };
    const char *symbol = units_unit_symbol(category,unit);
    if (!symbol) return NULL;
    for (int i=0; i<COUNT(signs); i++) if (txt_eq(symbol,signs[i][0])) return signs[i][1];
    return symbol;
}

/* "a" or "a/b", each a decimal. */
static Num read_factor(const char *text) {
    size_t length = txt_len(text), slash = 0;
    while (slash < length && text[slash] != '/') slash++;
    Num top = num_parse(text, slash);
    if (slash == length) return top;
    Num bottom = num_parse(text + slash + 1, length - slash - 1), r = num_div(&top, &bottom);
    num_free(&top);
    num_free(&bottom);
    return r;
}

/* value * (factor_from / factor_to) + (offset_from - offset_to) / factor_to. The combined factor is
 * worked out first, so a huge value is not overflowed by the trip through the base unit. */
Num units_convert(int category, int from, int to, const Num *value) {
    const Unit *a = find(category, from), *b = find(category, to);
    if (!a || !b) return num_error(CALC_INVALID);
    Num fa = read_factor(a->factor), fb = read_factor(b->factor);
    Num oa = a->offset ? read_factor(a->offset) : num_zero(), ob = b->offset ? read_factor(b->offset) : num_zero();
    Num ratio = num_div(&fa, &fb), scaled = num_mul(value, &ratio);
    Num gap = num_sub(&oa, &ob), shift = num_div(&gap, &fb), result = num_add(&scaled, &shift);
    Num *parts[] = {&fa, &fb, &oa, &ob, &ratio, &scaled, &gap, &shift};
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) num_free(parts[i]);
    return result;
}
