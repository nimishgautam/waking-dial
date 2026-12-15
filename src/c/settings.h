#ifndef V9_SETTINGS_H
#define V9_SETTINGS_H

#include "model.h"

typedef enum {
    V9_LAYOUT_CROSSING, V9_LAYOUT_WAKING_DIAL, V9_LAYOUT_INVERSE_BEND, V9_LAYOUT_COUNT
} Layout;

typedef struct {
    JournalMode journal;
    Layout layout;
    bool vacation;
} DisplaySettings;

enum { V9_SETTINGS_SIZE = 4 };

const char *v9_layout_name(Layout layout);
bool v9_settings_decode(DisplaySettings *settings, const uint8_t *bytes, size_t length);
void v9_settings_encode(const DisplaySettings *settings, uint8_t bytes[V9_SETTINGS_SIZE]);

#endif
