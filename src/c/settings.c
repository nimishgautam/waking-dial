#include "settings.h"

enum { SETTINGS_VERSION = 3 };

const char *v9_layout_name(Layout layout) {
    static const char *const names[V9_LAYOUT_COUNT] = {
        [V9_LAYOUT_CROSSING] = "Crossing",
        [V9_LAYOUT_WAKING_DIAL] = "Waking Dial",
        [V9_LAYOUT_INVERSE_BEND] = "The Bend (Inverse)",
    };
    return names[layout];
}

bool v9_settings_decode(DisplaySettings *settings, const uint8_t *bytes, size_t length) {
    bool legacy = length == 2 && bytes[0] == 1;
    bool has_layout = length == 3 && bytes[0] == 2;
    bool current = length == V9_SETTINGS_SIZE && bytes[0] == SETTINGS_VERSION;
    if ((!legacy && !has_layout && !current) ||
        (bytes[1] != JOURNAL_KANJI_EVEN && bytes[1] != JOURNAL_KANJI_ODD) ||
        ((has_layout || current) && bytes[2] >= V9_LAYOUT_COUNT) ||
        (current && bytes[3] > 1)) return false;
    settings->journal = bytes[1];
    if (has_layout || current) settings->layout = bytes[2];
    settings->vacation = current && bytes[3];
    return true;
}

void v9_settings_encode(const DisplaySettings *settings, uint8_t bytes[V9_SETTINGS_SIZE]) {
    bytes[0] = SETTINGS_VERSION;
    bytes[1] = settings->journal;
    bytes[2] = settings->layout;
    bytes[3] = settings->vacation;
}
