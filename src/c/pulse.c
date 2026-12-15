#include "pulse.h"

#include <string.h>

size_t v9_pulse_prepare(PulseHistory *history, uint32_t end_minute) {
    // On regular ticks, rescan the last bin as the watch seals recent minute records.
    uint32_t elapsed = end_minute - history->end_minute;
    if (!history->end_minute || elapsed > V9_PULSE_BIN_MINUTES) {
        *history = (PulseHistory){.end_minute = end_minute};
        return 0;
    }

    size_t kept = V9_PULSE_HISTORY_MINUTES - elapsed;
    memmove(history->bpm, history->bpm + elapsed, kept);
    memset(history->bpm + kept, 0, elapsed);
    history->end_minute = end_minute;
    return kept - V9_PULSE_BIN_MINUTES;
}

void v9_pulse_apply(Frame *frame, const PulseHistory *history, uint32_t now) {
    enum { FRESH_SECONDS = 15 * 60 };
    frame->pulse_bpm = 0;
    memset(frame->pulse, 0, sizeof frame->pulse);
    if (history->end_minute < V9_PULSE_HISTORY_MINUTES || history->end_minute > now / 60) return;

    // Align bins to the displayed minute, including when a redraw follows a skipped tick.
    uint32_t elapsed = now / 60 - history->end_minute;
    if (elapsed >= V9_PULSE_HISTORY_MINUTES) return;
    for (size_t bin = 0; bin < V9_PULSE_SAMPLES - 1; ++bin) {
        unsigned total = 0;
        unsigned count = 0;
        size_t start = bin * V9_PULSE_BIN_MINUTES + elapsed;
        for (size_t i = start; i < start + V9_PULSE_BIN_MINUTES && i < V9_PULSE_HISTORY_MINUTES; ++i) {
            if (history->bpm[i]) {
                total += history->bpm[i];
                ++count;
            }
        }
        if (count) frame->pulse[bin] = (total + count / 2) / count;
    }

    uint32_t age = now - history->end_minute * 60 + 60;
    for (size_t i = V9_PULSE_HISTORY_MINUTES; i > 0 && age <= FRESH_SECONDS; age += 60) {
        uint8_t reading = history->bpm[--i];
        if (reading) {
            frame->pulse_bpm = reading;
            break;
        }
    }
    if (!elapsed) frame->pulse[V9_PULSE_SAMPLES - 1] = history->bpm[V9_PULSE_HISTORY_MINUTES - 1];
}
