#pragma once
#include "colours.h"
#include "layer.h"

/* The drawn gradient at one client size. Only a new size, theme or backdrop draws it again. */
typedef struct {
    uint32_t *pixels;
    int width, height;
    im_gradient_stop stops[3];
    int64_t drawn; /* pixels drawn so far, for the limits in the tests */
    bool through, mixed; /* the last part is translucent, and differs in that from the one before it */
} Background;

typedef struct {
    int left, top, right, bottom;
} Area;

/* Start one part of the window: the background is in it and nothing draws outside it.
 * The window consumes premultiplied pixels whenever the backdrop was accepted. */
bool calculator_surface(im_surface *s, im_layer_ctx *layer, im_allocator alloc, const Colors *c, Background *kept,
                        Area area, bool backdrop, bool transparency, bool active);
void calculator_present(im_surface *s, Area area, bool backdrop);
void calculator_background_free(Background *kept, im_allocator alloc);
