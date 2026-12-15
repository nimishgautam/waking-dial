#include "model.h"

#include <stdio.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const Booking friday_bookings[] = {
    {575, 590, "Daily sync"}, {730, 760, "Call Alex"}, {810, 825, "Standup"},
    {840, 885, "Design review"}, {950, 995, "Planning"},
};

static const Booking saturday_bookings[] = {
    {660, 705, "Meet Sam"}, {860, 900, "Pick up bike"}, {1140, 1200, "Dinner"},
};

static const Booking dense_bookings[] = {
    {810, 825, "Överlämning för eftermiddagens designgenomgång"},
    {810, 835, "Lokalbokning"},
    {810, 845, "Projektgenomgång"},
    {858, 880, "Veckoplanering"},
};

static const Booking edge_bookings[] = {
    {770, 795, "First booking"}, {795, 812, "Second booking"}, {813, 836, "After one minute"},
    {1035, 1070, "Dinner"}, {1215, 1230, "Call"},
};

static const Cue friday_cues[] = {
    {1005, 1035, CUE_BUS, 1038, 1035}, {1200, 1305, CUE_CHECK_IN, 0, 1200},
};

static const Cue saturday_cues[] = {{590, 624, CUE_CHECK_IN, 0, 590}};

typedef struct {
    const Booking *bookings;
    size_t booking_count;
    const Cue *cues;
    size_t cue_count;
    int wet_start;
    int wet_end;
    ArtId precipitation;
    int8_t temperature[29];
} Day;

static const Day days[] = {
    {friday_bookings, COUNT(friday_bookings),
     friday_cues, COUNT(friday_cues), 858, 982, ART_RAIN,
     {-1, 0, 1, 2, 3, 5, 6, 7, 6, 4, 3, 2, 1, 0, -1, -1, -2, -2, -3,
      -3, -3, -3, -2, -2, -2, -1, 0, 1, 2}},
    {saturday_bookings, COUNT(saturday_bookings),
     saturday_cues, COUNT(saturday_cues), 685, 795, ART_SNOW,
     {-2, -1, 0, 1, 2, 1, -1, -2, -3, -3, -4, -4, -5, -5, -6, -6, -7, -7,
      -8, -8, -9, -9, -10, -10, -9, -8, -7, -6, -5}},
};

const StudyCase v9_cases[] = {
    {"L1", "12:30  Mid-lunch", 0, 750, FIXTURE_V9},
    {"L2", "13:28  Standup approaching", 0, 808, FIXTURE_V9},
    {"L3", "13:29  One minute to go", 0, 809, FIXTURE_V9},
    {"L4", "13:30  Standup starts", 0, 810, FIXTURE_V9},
    {"L5", "13:45  Next booking", 0, 825, FIXTURE_V9},
    {"L6", "14:45  Mid-work", 0, 885, FIXTURE_V9},
    {"Q1", "07:20  Two and a quarter hours", 0, 440, FIXTURE_V9},
    {"Q2", "07:35  Two hours", 0, 455, FIXTURE_V9},
    {"Q3", "07:50  One and three quarters", 0, 470, FIXTURE_V9},
    {"Q4", "07:00  Four-hour horizon", 1, 420, FIXTURE_V9},
    {"T1", "13:00  Half circle", 0, 780, FIXTURE_V9},
    {"T2", "13:01  Exact minutes", 0, 781, FIXTURE_V9},
    {"T3", "13:14  Beyond tick", 0, 794, FIXTURE_V9},
    {"T4", "13:15  On tick", 0, 795, FIXTURE_V9},
    {"T5", "14:15  Half circle left", 0, 855, FIXTURE_V9},
    {"T6", "14:16  Exact minutes left", 0, 856, FIXTURE_V9},
    {"D1", "06:59  Before colour boundary", 0, 419, FIXTURE_V9},
    {"D2", "07:00  Colour boundary", 0, 420, FIXTURE_V9},
    {"D3", "07:01  After colour boundary", 0, 421, FIXTURE_V9},
    {"D4", "10:10  Saturday midday", 1, 610, FIXTURE_V9},
    {"D5", "22:40  Saturday night", 1, 1360, FIXTURE_V9},
    {"W1", "10:44  Future dot right", 0, 644, FIXTURE_V9},
    {"W2", "10:45  Equal temperatures", 0, 645, FIXTURE_V9},
    {"W3", "10:46  Future dot left", 0, 646, FIXTURE_V9},
    {"W4", "14:35  Rain now", 0, 875, FIXTURE_V9},
    {"W5", "11:30  Saturday snow", 1, 690, FIXTURE_V9},
    {"A1", "17:09  Bus in six", 0, 1029, FIXTURE_V9},
    {"A2", "17:10  Bus in five", 0, 1030, FIXTURE_V9},
    {"A3", "17:13  Leave in two", 0, 1033, FIXTURE_V9},
    {"A4", "17:15  Leave now", 0, 1035, FIXTURE_V9},
    {"A5", "17:16  Bus cue expired", 0, 1036, FIXTURE_V9},
    {"C1", "10:19  Check-in closes in five", 1, 619, FIXTURE_V9},
    {"C2", "10:24  Check-in closes now", 1, 624, FIXTURE_V9},
    {"C3", "10:25  Next booking", 1, 625, FIXTURE_V9},
    {"N1", "21:59  Before sleep", 0, 1319, FIXTURE_V9},
    {"N2", "22:00  Sleep starts", 0, 1320, FIXTURE_V9},
    {"N3", "02:30  Friday sleep", 0, 1590, FIXTURE_V9},
    {"N4", "05:59  Personal day ends", 0, 1799, FIXTURE_V9},
    {"N5", "06:00  Saturday begins", 1, 360, FIXTURE_V9},
    {"N6", "00:00  Sunday journal", 1, 1440, FIXTURE_V9},
    {"F1", "13:28  Inputs unavailable", 0, 808, FIXTURE_NO_FEEDS},
    {"F2", "13:28  Empty calendar", 0, 808, FIXTURE_EMPTY},
    {"F3", "13:28  Partial calendar", 0, 808, FIXTURE_PARTIAL},
    {"F4", "13:28  Missing forecast", 0, 808, FIXTURE_MISSING_FORECAST},
    {"F5", "13:28  Extreme temperatures", 0, 808, FIXTURE_EXTREME_TEMPERATURES},
    {"X1", "13:28  Long title and overlap", 0, 808, FIXTURE_DENSE_AGENDA},
    {"X2", "13:30  Overlap in progress", 0, 810, FIXTURE_DENSE_AGENDA},
    {"T7", "12:59  Adjacent and later bookings", 0, 779, FIXTURE_BOOKING_EDGES},
    {"S1", "07:29  Sunrise", 1, 449, FIXTURE_V9},
    {"S2", "17:59  Sunset", 1, 1079, FIXTURE_V9},
    {"S3", "22:59  Late summer sun", 0, 1379, FIXTURE_V9},
    {"S4", "10:19  Late sunrise", 0, 619, FIXTURE_V9},
};
const size_t v9_case_count = COUNT(v9_cases);

int v9_clamp(int n, int lo, int hi) {
    if (n < lo) return lo;
    if (n > hi) return hi;
    return n;
}

int v9_horizon_x(int ahead) {
    return 8 + 4 * v9_clamp(ahead, 0, 15) + (124 * v9_clamp(ahead - 15, 0, 225) + 112) / 225;
}

int v9_inverse_x(int ahead) {
    int near = v9_clamp(ahead, 0, 15);
    int far = v9_clamp(ahead - 15, 0, 225);
    return (3000 * near + 400 * far + 337) / 675;
}

int v9_bend_y(int x, int depth) {
    // Evaluate the prototype's curve with a depth from 0 to 100 and round once.
    return 58 + (67 * x * x + 2 * (94 * V9_WIDTH - 64 * x) * depth + 20000) / 40000;
}

int v9_round_quarters(int minutes) {
    return (v9_clamp(minutes, 0, 240) + 7) / 15;
}

TemperatureScale v9_temperature_scale(const Weather *weather) {
    // Include the reference ticks and every temperature drawn on the track.
    int min = -5;
    int max = 5;
    if (weather->has_range) {
        if (weather->min < min) min = weather->min;
        if (weather->max > max) max = weather->max;
    }
    if (weather->has_now) {
        if (weather->now < min) min = weather->now;
        if (weather->now > max) max = weather->now;
    }
    if (weather->has_later) {
        if (weather->later < min) min = weather->later;
        if (weather->later > max) max = weather->later;
    }
    int padding = (max - min + 9) / 10;
    return (TemperatureScale){min - padding, max + padding};
}

int v9_track_temp_x(int degrees, TemperatureScale scale, int left, int right) {
    int span = scale.max - scale.min;
    int offset = v9_clamp(degrees, scale.min, scale.max) - scale.min;
    return left + ((right - left) * offset + span / 2) / span;
}

int v9_ridge_y(int x) {
    return 83 - (68 * x * (200 - x) + 20000) / 40000;
}

void v9_format_clock(char *text, size_t size, int minute) {
    minute %= 1440;
    snprintf(text, size, "%02d:%02d", minute / 60, minute % 60);
}

void v9_format_duration(char *text, size_t size, int minute) {
    int hr = minute / 60;
    int min = minute % 60;
    if (hr && min) {
        snprintf(text, size, "%dh %dm", hr, min);
    } else if (hr) {
        snprintf(text, size, "%dh", hr);
    } else {
        snprintf(text, size, "%dm", min);
    }
}

void v9_format_free_headline(char *text, size_t size, const Frame *frame, bool short_day) {
    enum { HOUR_SECONDS = 3600, DAY_SECONDS = 24 * HOUR_SECONDS };
    const char *mark = frame->agenda_stale ? "*" : "";
    if (frame->agenda_free_period) {
        const char *day = short_day ? frame->agenda_free_weekday : "tomorrow";
        snprintf(text, size, "Free until %s %s%s", day, frame->agenda_free_period, mark);
        return;
    }
    uint32_t seconds = frame->agenda_free_seconds;
    bool days = seconds > 2 * DAY_SECONDS;
    unsigned unit = days ? DAY_SECONDS : HOUR_SECONDS;
    unsigned amount = seconds / unit + (seconds % unit >= unit / 2);
    snprintf(text, size, "Free for %u%c%s", amount, days ? 'd' : 'h', mark);
}

static int temperature(const Day *day, int minute) {
    int offset = minute - DAY_START;
    int hour = offset / 60;
    int fraction = offset % 60;
    // Shift into a positive range to match Math.round at negative half degrees.
    return (60 * (day->temperature[hour] + 64) +
            fraction * (day->temperature[hour + 1] - day->temperature[hour]) + 30) / 60 - 64;
}

static ArtId condition(const Day *day, int minute) {
    if (minute >= day->wet_start && minute < day->wet_end) return day->precipitation;
    if (minute >= 1200 && minute < DAY_END) return ART_MOON;
    if (minute >= day->wet_end && minute < 1120) return ART_SUN;
    return ART_CLOUD;
}

static Weather resolve_weather(const Day *day, int minute) {
    Weather w = {
        .min = day->temperature[0], .max = day->temperature[0],
        .now = temperature(day, minute), .later = temperature(day, minute + 240),
        .now_icon = condition(day, minute), .later_icon = condition(day, minute + 240),
        .has_now = true, .has_later = true, .has_range = true,
        .wet = {{day->wet_start, day->wet_end, day->precipitation}}, .wet_count = 1,
    };
    for (size_t i = 1; i < 25; ++i) {
        if (day->temperature[i] < w.min) w.min = day->temperature[i];
        if (day->temperature[i] > w.max) w.max = day->temperature[i];
    }
    w.underline = minute < day->wet_start && day->wet_end <= minute + 240;
    if (w.underline) w.later_icon = day->precipitation;
    return w;
}

static Headline resolve_headline(Frame *frame) {
    const Booking *active = NULL;
    const Cue *pending = NULL;
    const Cue *action = NULL;
    int minute = frame->minute;
    for (size_t i = 0; i < frame->booking_count; ++i) {
        const Booking *b = &frame->bookings[i];
        if (!active && b->start <= minute && minute < b->end) active = b;
        if (!frame->next && b->start > minute) frame->next = b;
    }
    for (size_t i = 0; i < frame->cue_count; ++i) {
        const Cue *cue = &frame->cues[i];
        if (cue->end < minute || cue == frame->cleared_cue) continue;
        if (!pending) pending = cue;
        if (!action && cue->start <= minute) action = cue;
    }
    if (action) {
        int left = action->end - minute;
        return (Headline){action->kind == CUE_BUS ? "Bus 9" : "Check-in",
                          left, true, left <= 5, HEAD_ACTION, action};
    }
    if (active) {
        return (Headline){active->title, active->end - minute, true, false, HEAD_MEETING, NULL};
    }
    if (frame->next && frame->next->start - minute <= 240) {
        return (Headline){frame->next->title, frame->next->start - minute, false, false, HEAD_MEETING, NULL};
    }
    if (pending && pending->start < minute + 240) {
        return (Headline){pending->kind == CUE_BUS ? "Bus 9" : "Check-in",
                          0, false, false, HEAD_LATER_CUE, pending};
    }
    return (Headline){.title = "Free", .kind = HEAD_FREE};
}

void v9_resolve(Frame *frame, Input input) {
    static const int pulse_trace[] = {71, 76, 74, 68, 68, 69, 70, 68, 75, 78, 71, 78, 76};
    const Day *day = &days[input.day];
    int date = 11 + input.day + (input.minute >= V9_DAY_MINUTES);
    memset(frame, 0, sizeof *frame);
    frame->weather.now_icon = frame->weather.later_icon = ART_COUNT;
    frame->minute = input.minute;
    frame->week = date == 13 ? 51 : 50;
    frame->battery = 72;
    frame->feeds_missing = input.variant == FIXTURE_NO_FEEDS;
    frame->cleared_cue = input.cleared_cue;
    v9_resolve_day(frame, &v9_default_profile, (CivilDate){2026, 12, date},
                   (HorizonZone){.known = true});
    if (frame->feeds_missing) {
        frame->headline = (Headline){.title = "Calendar", .kind = HEAD_UNAVAILABLE};
        return;
    }
    frame->bookings = day->bookings;
    frame->booking_count = day->booking_count;
    frame->cues = day->cues;
    frame->cue_count = day->cue_count;
    frame->weather = resolve_weather(day, input.minute);
    switch (input.variant) {
        case FIXTURE_EMPTY:
        case FIXTURE_PARTIAL:
            frame->booking_count = 0;
            frame->cue_count = 0;
            break;
        case FIXTURE_MISSING_FORECAST:
            frame->weather.has_later = false;
            frame->weather.later_icon = ART_COUNT;
            frame->weather.underline = false;
            frame->weather.wet_count = 0;
            break;
        case FIXTURE_EXTREME_TEMPERATURES:
            frame->weather.now = frame->weather.min = -24;
            frame->weather.later = frame->weather.max = 38;
            frame->weather.later_icon = ART_SUN;
            frame->weather.underline = false;
            frame->weather.wet_count = 0;
            break;
        case FIXTURE_BOOKING_EDGES:
            frame->bookings = edge_bookings;
            frame->booking_count = COUNT(edge_bookings);
            break;
        case FIXTURE_DENSE_AGENDA:
            frame->bookings = dense_bookings;
            frame->booking_count = COUNT(dense_bookings);
            break;
        default:
            break;
    }
    frame->calendar_available = input.variant != FIXTURE_PARTIAL;
    for (size_t i = 0; i < frame->booking_count; ++i) {
        int start = frame->bookings[i].start;
        if (start >= input.minute + V9_HORIZON_MINUTES && start < V9_DAY_MINUTES)
            ++frame->later_bookings;
    }
    frame->headline = input.variant == FIXTURE_PARTIAL
        ? (Headline){.title = "Calendar", .kind = HEAD_PARTIAL}
        : resolve_headline(frame);
    if (input.variant != FIXTURE_MISSING_FORECAST) {
        for (size_t i = 0; i < COUNT(pulse_trace); ++i) {
            frame->pulse[i] = pulse_trace[i];
        }
        if (input.day == 0 && input.minute >= 420 && input.minute < 570) {
            frame->pulse[V9_PULSE_SAMPLES - 1] = 128;
        }
        frame->pulse_bpm = frame->pulse[V9_PULSE_SAMPLES - 1];
    }
}
