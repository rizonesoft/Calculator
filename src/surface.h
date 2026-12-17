#pragma once
#include "colours.h"
#include "layer.h"

/* The window consumes premultiplied pixels whenever the backdrop was accepted. */
bool calculator_surface(im_surface *s, im_layer_ctx *layer, im_allocator alloc, const Colors *c,
                        bool backdrop, bool transparency, bool active);
void calculator_present(im_layer_ctx *layer);
