#include "agenda.h"

#include <string.h>

static const char *const pilot_labels[] = {"Standup", "Bins", "Check-in", "Bus",
                                           "All-day", "Invalid", "Conflict"};

static uint32_t read_u32(const uint8_t *bytes) {
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static bool title_is_utf8(const uint8_t *title, size_t length) {
    for (size_t i = 0; i < length;) {
        uint8_t first = title[i++];
        if (first < 0x20 || first == 0x7f) return false;
        if (first < 0x80) continue;
        if (first < 0xc2 || first > 0xf4) return false;
        size_t tail = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        if (tail > length - i) return false;
        uint8_t second = title[i];
        if ((first == 0xe0 && second < 0xa0) || (first == 0xed && second >= 0xa0) ||
            (first == 0xf0 && second < 0x90) || (first == 0xf4 && second >= 0x90)) return false;
        for (size_t j = 0; j < tail; ++j) {
            if ((title[i++] & 0xc0) != 0x80) return false;
        }
    }
    return true;
}

bool v9_agenda_decode(AgendaSnapshot *destination, const uint8_t *bytes, size_t length) {
    if (length < 6 || length > V9_AGENDA_PACKET_SIZE ||
        (bytes[0] < 1 || bytes[0] > 3) || bytes[1] > V9_AGENDA_CAPACITY) return false;
    bool pilot = bytes[0] == 1;
    AgendaSnapshot staged = {.expires = read_u32(bytes + 2), .count = bytes[1]};
    if (!staged.expires && staged.count) return false;
    size_t cursor = 6;
    if (bytes[0] == 3) {
        if (length < 16 || bytes[15] > 1 || bytes[14] > 50) return false;
        staged.count_date = read_u32(bytes + 6);
        staged.first_omitted_booking = read_u32(bytes + 10);
        staged.omitted_bookings = bytes[14];
        staged.count_available = bytes[15];
        if ((staged.omitted_bookings != 0) != (staged.first_omitted_booking != 0) ||
            staged.first_omitted_booking > INT32_MAX) return false;
        cursor = 16;
    }
    for (size_t i = 0; i < staged.count; ++i) {
        if (length - cursor < 10) return false;
        const uint8_t *record = bytes + cursor;
        cursor += 10;
        Occurrence *item = &staged.items[i];
        item->kind = record[0];
        item->start = read_u32(record + 2);
        item->end = read_u32(record + 6);
        if (item->kind > OCC_DEPARTURE || !item->start || item->end < item->start ||
            item->end > INT32_MAX ||
            (item->kind == OCC_POINT ? item->end != item->start
                                    : item->end == item->start && item->kind != OCC_DEPARTURE)) {
            return false;
        }
        size_t label = record[1];
        if (pilot) {
            if (label >= sizeof pilot_labels / sizeof pilot_labels[0]) return false;
            strcpy(item->title, pilot_labels[label]);
        } else {
            if (!label || label > V9_AGENDA_TITLE_BYTES || label > length - cursor ||
                !title_is_utf8(bytes + cursor, label)) return false;
            memcpy(item->title, bytes + cursor, label);
            cursor += label;
        }
    }
    if (cursor != length) return false;
    *destination = staged;
    return true;
}

typedef enum {
    URGENT_ACTION, IMMINENT_BOOKING, ACTIVE_BOOKING, NEAR_ACTION, UPCOMING_BOOKING,
    OPEN_WINDOW, FUTURE_CUE, NO_CANDIDATE
} HeadRank;

typedef struct {
    Headline headline;
    HeadRank rank;
    uint32_t when;
} Candidate;

static int relative_minute(uint32_t now, uint32_t instant) {
    int64_t seconds = (int64_t)instant - now;
    if (seconds < -86400) return -1440;
    if (seconds > 86400) return 1440;
    return (seconds + (seconds > 0 ? 59 : 0)) / 60;
}

static int clock_minute(const struct tm *local) {
    return local->tm_hour * 60 + local->tm_min;
}

static void consider(Candidate *best, Headline headline, HeadRank rank, uint32_t when) {
    if (rank < best->rank || (rank == best->rank && when < best->when)) {
        *best = (Candidate){headline, rank, when};
    }
}

static unsigned civil_day_key(const struct tm *date) {
    return (date->tm_year + 1900) * 10000 + (date->tm_mon + 1) * 100 + date->tm_mday;
}

void v9_agenda_apply(Frame *frame, const AgendaSnapshot *snapshot, AgendaView *view,
                     uint32_t now, struct tm *(*local_clock)(const time_t *)) {
    frame->agenda_pilot = true;
    if (!snapshot->expires) return;
    frame->agenda_stale = now >= snapshot->expires;
    frame->calendar_available = true;
    time_t instant = now;
    unsigned today_key = civil_day_key(local_clock(&instant));
    uint32_t horizon = now + 60 * V9_HORIZON_MINUTES;
    bool count_known = !frame->agenda_stale && snapshot->count_available &&
                       snapshot->count_date == today_key &&
                       (!snapshot->omitted_bookings || snapshot->first_omitted_booking >= horizon);
    frame->later_bookings = count_known ? snapshot->omitted_bookings : 0;
    Candidate best = {
        .headline = {.title = "No events found", .kind = HEAD_NO_EVENTS},
        .rank = NO_CANDIDATE,
    };
    uint32_t next_start = UINT32_MAX;
    uint32_t earliest = UINT32_MAX;
    frame->bookings = view->bookings;
    frame->cues = view->cues;

    for (size_t i = 0; i < snapshot->count; ++i) {
        const Occurrence *item = &snapshot->items[i];
        int64_t seconds_to_start = (int64_t)item->start - now;
        if (count_known && item->kind == OCC_COMMITMENT && item->start >= horizon) {
            instant = item->start;
            if (civil_day_key(local_clock(&instant)) == today_key) ++frame->later_bookings;
        }
        if (seconds_to_start > 60 * V9_HORIZON_MINUTES) {
            if (item->start < earliest) earliest = item->start;
            continue;
        }
        int start = relative_minute(now, item->start);
        const char *title = item->title;
        bool span = item->kind == OCC_WINDOW || item->kind == OCC_COMMITMENT;
        bool open = seconds_to_start <= 0;
        if (span ? item->end <= now : item->start / 60 < now / 60) continue;
        if (item->start < earliest) earliest = item->start;
        int end = relative_minute(now, item->end);

        if (item->kind == OCC_COMMITMENT) {
            Booking *booking = &view->bookings[frame->booking_count++];
            *booking = (Booking){frame->minute + start, frame->minute + end, title};
            if (!open && item->start < next_start) {
                frame->next = booking;
                next_start = item->start;
            }
            HeadRank rank = open ? ACTIVE_BOOKING
                : seconds_to_start <= 15 * 60 ? IMMINENT_BOOKING : UPCOMING_BOOKING;
            consider(&best, (Headline){title, open ? end : start, open, false, HEAD_MEETING, NULL},
                     rank, open ? item->end : item->start);
            continue;
        }

        Cue *cue = &view->cues[frame->cue_count++];
        bool departure = item->kind == OCC_DEPARTURE;
        time_t start_time = item->start;
        time_t end_time = item->end;
        *cue = (Cue){
            .kind = departure ? CUE_BUS : span ? CUE_CHECK_IN : CUE_POINT,
            .start = frame->minute + start,
            .end = frame->minute + (span ? end : v9_clamp(start, 0, V9_HORIZON_MINUTES)),
            .departure = departure ? clock_minute(local_clock(&end_time)) : 0,
            .clock_minute = clock_minute(local_clock(&start_time)),
        };
        uint32_t when = span && open ? item->end : item->start;
        if (frame->agenda_stale) {
            if (span && open) cue->clock_minute = clock_minute(local_clock(&end_time));
            consider(&best, (Headline){title, 0, span && open, false, HEAD_LATER_CUE, cue},
                     FUTURE_CUE, when);
            continue;
        }
        int64_t seconds = (int64_t)when - now;
        int lead = departure ? 30 : 15;
        bool actionable = span ? open : seconds <= lead * 60;
        bool urgent = actionable && seconds <= 5 * 60;
        HeadRank rank = urgent ? URGENT_ACTION : !actionable ? FUTURE_CUE
            : seconds <= lead * 60 ? NEAR_ACTION : OPEN_WINDOW;
        int minutes = relative_minute(now, when);
        consider(&best, (Headline){title, minutes, span && open, urgent,
                                  actionable ? HEAD_ACTION : HEAD_LATER_CUE, cue}, rank, when);
    }
    if (earliest != UINT32_MAX && earliest > now) {
        time_t now_time = now, next_time = earliest;
        struct tm today = *local_clock(&now_time);
        const struct tm *next = local_clock(&next_time);
        bool tomorrow = next->tm_year == today.tm_year
            ? next->tm_yday == today.tm_yday + 1
            : next->tm_year == today.tm_year + 1 && next->tm_yday == 0 &&
              today.tm_mon == 11 && today.tm_mday == 31;
        if (tomorrow) {
            static const char *const weekdays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
            int minute = clock_minute(next);
            frame->agenda_free_period = minute <= 12 * 60 ? "morning"
                : minute < 18 * 60 ? "afternoon" : "evening";
            frame->agenda_free_weekday = weekdays[next->tm_wday];
        }
    }
    if (earliest != UINT32_MAX && (frame->agenda_free_period || best.rank == NO_CANDIDATE)) {
        frame->headline = (Headline){.title = "Free", .kind = HEAD_FREE};
        frame->agenda_free_seconds = earliest - now;
    } else {
        frame->headline = best.headline;
    }
}
