#include "standard.h"

/* Exact, unmodified faces for the approved Calculator design. See assets/fonts/OFL.txt. */
static const unsigned char regular[] = {
#embed "../assets/fonts/Lato-Regular.ttf"
};
static const unsigned char semibold[] = {
#embed "../assets/fonts/Lato-Semibold.ttf"
};
static const unsigned char bold[] = {
#embed "../assets/fonts/Lato-Bold.ttf"
};
static const unsigned char equals[] = {
#embed "../assets/fonts/LiberationSans-Bold.ttf"
};

bool calculator_faces(Calculator *app) {
    return im_font_init_face(&app->regular, regular, sizeof regular, 0) &&
           im_font_init_face(&app->semibold, semibold, sizeof semibold, 0) &&
           im_font_init_face(&app->bold, bold, sizeof bold, 0) &&
           im_font_init_face(&app->equals, equals, sizeof equals, 0);
}
