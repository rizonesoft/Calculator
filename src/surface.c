#include "surface.h"
#include <string.h>

static im_rect whole(const im_surface *s) { return (im_rect){0, 0, s->width * IM_ONE, s->height * IM_ONE}; }
static size_t bytes(int width, int height) { return (size_t)width * height * sizeof(uint32_t); }

static void shade(im_surface *s, const im_gradient_stop stops[3]) {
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
    im_gradient_fill_rect_linear(s, whole(s), (im_radii){0}, &g);
}

void calculator_background_free(Background *kept, im_allocator alloc) {
    if (kept->pixels) alloc.free(alloc.ctx, kept->pixels, bytes(kept->width, kept->height));
    kept->pixels = NULL;
}

static bool same(const Background *kept, const im_surface *s, const im_gradient_stop stops[3]) {
    if (!kept->pixels || kept->width != s->width || kept->height != s->height) return false;
    for (int i = 0; i < 3; i++)
        if (kept->stops[i].argb != stops[i].argb || kept->stops[i].offset != stops[i].offset) return false;
    return true;
}

/* A translucent gradient is kept premultiplied, as a layer holds it. */
static bool keep(Background *kept, const im_surface *s, im_allocator alloc, const im_gradient_stop stops[3],
                 bool through) {
    if (same(kept, s, stops)) return true;
    calculator_background_free(kept, alloc);
    kept->drawn += (int64_t)s->width * s->height;
    size_t size = bytes(s->width, s->height);
    uint32_t *pixels = alloc.alloc(alloc.ctx, size);
    if (!pixels) return false;
    im_surface drawn = *s;
    drawn.pixels = pixels;
    drawn.stride = s->width;
    drawn.layers = NULL;
    im_layer_ctx layer;
    bool ok = true;
    if (through) {
        ok = im_layer_init(&layer, &drawn, alloc, size);
        if (ok && im_layer_push(&layer, whole(s), 255, false, (im_radii){0}) == IM_LAYER_OK) {
            shade(&drawn, stops);
            for (size_t i = 0; i < size / sizeof *pixels; i++)
                pixels[i] = layer.frames[0].pixels[i];
        } else
            ok = false;
        if (drawn.layers) im_layer_destroy(&layer);
    } else
        shade(&drawn, stops);
    if (!ok) {
        alloc.free(alloc.ctx, pixels, size);
        return false;
    }
    kept->pixels = pixels;
    kept->width = s->width;
    kept->height = s->height;
    for (int i = 0; i < 3; i++)
        kept->stops[i] = stops[i];
    return true;
}

bool calculator_surface(im_surface *s, im_layer_ctx *layer, im_allocator alloc, const Colors *c, Background *kept,
                        Area area, bool backdrop, bool transparency, bool active) {
    if (!im_layer_init(layer, s, alloc, bytes(s->width, s->height))) return false;
    if (!im_layer_push_clip_irect(layer, area.left, area.top, area.right, area.bottom)) {
        im_layer_destroy(layer);
        return false;
    }
    kept->drawn += (int64_t)(area.right - area.left) * (area.bottom - area.top);
    bool contrast = s->palette.theme == IM_CONTRAST;
    /* Direct SDK drawing is opaque. Only translucent frames need a premultiplied layer. */
    bool through = backdrop && transparency && active && !contrast;
    if (through) {
        im_layer_result pushed = im_layer_push(layer, whole(s), 255, false, (im_radii){0});
        /* Without memory for the layer the window is drawn opaque. */
        if (pushed == IM_LAYER_FALLBACK) im_layer_pop(layer);
        through = pushed == IM_LAYER_OK;
    }
    kept->mixed = kept->through != through;
    kept->through = through;
    if (!active || contrast) {
        uint32_t fill = contrast ? s->palette.slot[IM_SLOT_COLOR_WINDOW]
                                 : im_brush_over(&s->palette, IM_BRUSH_SolidBackgroundFillColorBase, 0, 0, IM_ONE);
        im_surface direct = *s;
        direct.layers = NULL;
        im_fill_argb(&direct,
                     (im_rect){area.left * IM_ONE, area.top * IM_ONE, area.right * IM_ONE, area.bottom * IM_ONE},
                     (im_radii){0}, fill);
        return true;
    }
    im_gradient_stop stops[3];
    for (int i = 0; i < 3; i++) {
        stops[i] = c->background[i];
        if (through) stops[i].argb = (stops[i].argb & (UINT32_MAX >> 8)) | (204u << 24);
    }
    if (!keep(kept, s, alloc, stops, through)) {
        shade(s, stops);
        return true;
    }
    uint32_t *out = through ? layer->frames[0].pixels : s->pixels + (size_t)area.top * s->stride + area.left;
    size_t stride = through ? (size_t)layer->frames[0].width : (size_t)s->stride;
    for (int y = area.top; y < area.bottom; y++, out += stride)
        memcpy(out, &kept->pixels[(size_t)y * kept->width + area.left],
               (size_t)(area.right - area.left) * sizeof(uint32_t));
    return true;
}

void calculator_present(im_surface *s, Area area, bool backdrop) {
    im_layer_ctx *layer = s->layers;
    const uint32_t *in = layer->frame_count ? layer->frames[0].pixels : NULL;
    int width = area.right - area.left;
    for (int y = area.top; y < area.bottom; y++) {
        uint32_t *out = s->pixels + (size_t)y * s->stride + area.left;
        if (in) {
            memcpy(out, in + (size_t)(y - area.top) * width, (size_t)width * sizeof(uint32_t));
        } else if (backdrop) {
            /* The backdrop compositor needs explicit alpha even for opaque SDK pixels. */
            for (int x = 0; x < width; x++) out[x] |= 255u << 24;
        }
    }
    im_layer_destroy(layer);
}
