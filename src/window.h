#pragma once
#include "icon.h"

typedef enum {
    STANDARD_PAGE,
    SCIENTIFIC_PAGE,
    PROGRAMMER_PAGE,
    DATE_PAGE,
    ADD_DATE_PAGE,
    CONVERTER_PAGE,
    SETTINGS_PAGE,
    SMALL_PAGE,
    PAGE_COUNT
} Page;

typedef struct {
    const char *state, *heading;
    int width, height;
} PageSpec;

typedef struct {
    const char *name, *text;
    im_fixed x, y, width, height;
    int control, size, radius;
    im_icon_id icon;
    int weight;
    uint32_t ink, fill, gradient_end;
} RowItem;

typedef struct {
    RowItem items[12];
    int count, category, extra, width, min_width;
    uint32_t text_scale;
} FirstRow;

extern const PageSpec pages[PAGE_COUNT];
