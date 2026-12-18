#include "standard.h"
#include "ui/fontset.h"

/* Exact, unmodified faces for the approved Calculator design. See OFL.txt and Argon-OFL.txt in assets/fonts/. */
static const unsigned char thin[] = {
#embed "../assets/fonts/SeleniumUI-Light.ttf"
};
static const unsigned char regular[] = {
#embed "../assets/fonts/SeleniumUI-Regular.ttf"
};
/* The approved page uses 1.101 for fixed Regular labels. Its Greek coverage differs from 1.103. */
static const unsigned char label_regular[] = {
#embed "../assets/fonts/SeleniumUI-Regular-1.101.ttf"
};
static const unsigned char semibold[] = {
#embed "../assets/fonts/SeleniumUI-Semibold.ttf"
};
static const unsigned char bold[] = {
#embed "../assets/fonts/SeleniumUI-Bold.ttf"
};
static const unsigned char math[] = {
#embed "../assets/fonts/Argon-Regular.ttf"
};

bool calculator_faces(Calculator *app) {
    if (!im_font_init_face(&app->thin, thin, sizeof thin, 0) ||
        !im_font_init_face(&app->regular, regular, sizeof regular, 0) ||
        !im_font_init_face(&app->label_regular, label_regular, sizeof label_regular, 0) ||
        !im_font_init_face(&app->semibold, semibold, sizeof semibold, 0) ||
        !im_font_init_face(&app->bold, bold, sizeof bold, 0))
        return false;

    im_allocator alloc = im_host_allocator(&app->host);
    im_fontset fonts;
    im_fallback_list order;
    im_fontset_init(&fonts, alloc);
    im_fallback_list_init(&order, alloc);
    bool ready = im_fontset_add_memory(&fonts, math, sizeof math, 0) == 1 &&
                 im_fallback_list_add_rule(&order, 0, "Argon") &&
                 im_font_fallback_build_from_fontset(&app->fallback, alloc, &order, &fonts, 400,
                                                     IM_FONT_STRETCH_NORMAL, IM_FONT_SLOPE_NORMAL) &&
                 app->fallback.count == 1;
    im_fallback_list_destroy(&order);
    im_fontset_destroy(&fonts);
    return ready;
}

im_text_style calculator_style(const Calculator *a, int weight, bool readout) {
    const im_font *face = readout ? &a->regular : &a->label_regular;
    if (weight == 300) face = &a->thin;
    if (weight == 600) face = &a->semibold;
    if (weight == 700) face = &a->bold;
    return (im_text_style){.font = face, .fallback = &a->fallback, .kerning = true};
}
