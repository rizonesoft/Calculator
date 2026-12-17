#include "surface.h"

void calculator_surface(im_surface *s, im_layer_ctx *layer, im_allocator alloc, const Colors *c,
                        bool backdrop, bool transparency, bool active) {
    im_rect bounds = {0, 0, s->width * IM_ONE, s->height * IM_ONE};
    /* Direct SDK drawing is opaque. Only translucent frames need a premultiplied layer. */
    if (backdrop && transparency && active && s->palette.theme != IM_CONTRAST &&
        im_layer_init(layer, s, alloc, (size_t)s->width * s->height * sizeof(uint32_t))) {
        if (im_layer_push(layer, bounds, 255, false, (im_radii){0}) != IM_LAYER_OK)
            im_layer_destroy(layer);
    }
    if (!active || s->palette.theme == IM_CONTRAST) {
        uint32_t fill = s->palette.theme == IM_CONTRAST
                            ? s->palette.slot[IM_SLOT_COLOR_WINDOW]
                            : im_brush_over(&s->palette, IM_BRUSH_SolidBackgroundFillColorBase, 0, 0, IM_ONE);
        im_fill_argb(s, bounds, (im_radii){0}, fill);
        return;
    }
    im_gradient_stop stops[3];
    for (int i = 0; i < 3; i++) {
        stops[i] = c->background[i];
        if (s->layers) stops[i].argb = (stops[i].argb & (UINT32_MAX >> 8)) | (204u << 24);
    }
    /* Project the rectangle onto the CSS 160 degree axis, then centre the line. */
    int64_t length = 342020LL * s->width + 939693LL * s->height;
    im_fixed dx = (im_fixed)((length * 342020 / 1000000) * IM_ONE / (1000000LL * s->width));
    im_fixed dy = (im_fixed)((length * 939693 / 1000000) * IM_ONE / (1000000LL * s->height));
    im_linear_gradient g = {.start_x = (IM_ONE - dx) / 2,
                            .start_y = (IM_ONE - dy) / 2,
                            .end_x = (IM_ONE + dx) / 2,
                            .end_y = (IM_ONE + dy) / 2,
                            .stops = stops,
                            .stop_count = 3};
    im_gradient_fill_rect_linear(s, bounds, (im_radii){0}, &g);
}

void calculator_present(im_surface *s) {
    im_layer_ctx *layer = s->layers;
    if (!layer) {
        /* The backdrop compositor needs explicit alpha even for opaque SDK pixels. */
        for (int y = 0; y < s->height; y++)
            for (int x = 0; x < s->width; x++)
                s->pixels[(size_t)y * s->stride + x] |= 255u << 24;
        return;
    }
    const uint32_t *src = layer->frames[0].pixels;
    for (int y = 0; y < s->height; y++)
        for (int x = 0; x < s->width; x++)
            s->pixels[(size_t)y * s->stride + x] = src[(size_t)y * s->width + x];
    im_layer_destroy(layer);
}
