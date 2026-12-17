#include "standard.h"

/* Exact, unmodified faces for the approved Calculator design. See OFL.txt and Argon-OFL.txt in assets/fonts/. */
static const unsigned char thin[] = {
#embed "../assets/fonts/SeleniumUI-Light.ttf"
};
static const unsigned char regular[] = {
#embed "../assets/fonts/SeleniumUI-Regular.ttf"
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
    return im_font_init_face(&app->thin, thin, sizeof thin, 0) &&
           im_font_init_face(&app->regular, regular, sizeof regular, 0) &&
           im_font_init_face(&app->semibold, semibold, sizeof semibold, 0) &&
           im_font_init_face(&app->bold, bold, sizeof bold, 0) &&
           im_font_init_face(&app->math, math, sizeof math, 0);
}

const im_font *calculator_face(const Calculator *a, int weight, uint32_t cp) {
    /* The four mathematical marks in the approved layouts absent from Selenium UI. */
    if (cp == 8730 || cp == 960 || cp == 739 || cp == 696) return &a->math;
    if (weight == 300) return &a->thin;
    if (weight == 600) return &a->semibold;
    if (weight == 700) return &a->bold;
    return &a->regular;
}
