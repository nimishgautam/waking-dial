#ifndef V9_PULSE_H
#define V9_PULSE_H

#include "model.h"

enum { V9_PULSE_BIN_MINUTES = 5, V9_PULSE_HISTORY_MINUTES = (V9_PULSE_SAMPLES - 1) * V9_PULSE_BIN_MINUTES };

typedef struct {
    uint32_t end_minute; // UTC minute immediately after the cached interval
    uint8_t bpm[V9_PULSE_HISTORY_MINUTES]; // Zero represents missing data
} PulseHistory;

size_t v9_pulse_prepare(PulseHistory *history, uint32_t end_minute);
void v9_pulse_apply(Frame *frame, const PulseHistory *history, uint32_t now);

#endif
