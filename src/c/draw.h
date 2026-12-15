#ifndef V9_DRAW_H
#define V9_DRAW_H

#include <pebble.h>
#include "settings.h"

typedef struct {
    Layout layout;
    bool high_contrast_badge;
    bool exact;
    bool extrema;
    bool solar_ridge;
    bool solar_hidden;
} RenderOptions;

void v9_draw_frame(GContext *ctx, GRect visible, const Frame *frame, RenderOptions options);

#endif
