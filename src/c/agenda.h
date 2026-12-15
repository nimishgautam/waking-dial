#ifndef V9_AGENDA_H
#define V9_AGENDA_H

#include "model.h"
#ifdef PBL_SDK_3
#include <pebble.h>
#else
#include <time.h>
#endif

enum {
    V9_AGENDA_CAPACITY = 12, V9_AGENDA_TITLE_BYTES = 32,
    V9_AGENDA_PACKET_SIZE = 16 + (10 + V9_AGENDA_TITLE_BYTES) * V9_AGENDA_CAPACITY
};

typedef enum { OCC_COMMITMENT, OCC_POINT, OCC_WINDOW, OCC_DEPARTURE } OccurrenceKind;

typedef struct {
    OccurrenceKind kind;
    uint32_t start;
    uint32_t end;
    char title[V9_AGENDA_TITLE_BYTES + 1];
} Occurrence;

typedef struct {
    uint32_t expires;
    size_t count;
    uint32_t count_date, first_omitted_booking;
    uint8_t omitted_bookings;
    bool count_available;
    Occurrence items[V9_AGENDA_CAPACITY];
} AgendaSnapshot;

typedef struct {
    Booking bookings[V9_AGENDA_CAPACITY];
    Cue cues[V9_AGENDA_CAPACITY];
} AgendaView;

bool v9_agenda_decode(AgendaSnapshot *destination, const uint8_t *bytes, size_t length);
void v9_agenda_apply(Frame *frame, const AgendaSnapshot *snapshot, AgendaView *view,
                     uint32_t now, struct tm *(*local_clock)(const time_t *));

#endif
