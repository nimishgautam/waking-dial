#include "model.h"

#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#include "day_zones.h"

static const DayTemplate templates[] = {
    {weekday, COUNT(weekday)}, {weekend, COUNT(weekend)},
};

const Profile v9_default_profile = {
    .version = V9_PROFILE_VERSION, .start_minute = PROFILE_START,
    .templates = templates, .template_count = COUNT(templates),
    .weekdays = {1, 0, 0, 0, 0, 0, 1},
    .journal_anchor = {2026, 11, 29},
};

enum { WEEK_MINUTES = V9_WEEK_DAYS * V9_DAY_MINUTES };

typedef struct {
    const DayTemplate *day;
    size_t index;
    int weekday;
    int offset;
    int end;
    int start, day_end;
} Position;

static int positive_mod(int value, int modulus) {
    int rest = value % modulus;
    return rest < 0 ? rest + modulus : rest;
}

static bool leap_year(int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

static bool valid_date(CivilDate date) {
    static const int length[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return date.year >= 1 && date.year <= 9999 && date.month >= 1 && date.month <= 12 &&
           date.day >= 1 &&
           date.day <= length[date.month - 1] + (date.month == 2 && leap_year(date.year));
}

// 1 January 1 is day zero and was a Monday in the proleptic Gregorian calendar.
static int ordinal(CivilDate date) {
    static const int month_start[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    int years = date.year - 1;
    return 365 * years + years / 4 - years / 100 + years / 400 +
           month_start[date.month - 1] + (date.month > 2 && leap_year(date.year)) + date.day - 1;
}

// Week 1 begins on the Sunday immediately before ISO week 1's Monday.
static int first_sunday(int year) {
    int jan3 = ordinal((CivilDate){year, 1, 3});
    return jan3 - (jan3 + 1) % V9_WEEK_DAYS;
}

static int week_number(int today, int year) {
    int first = first_sunday(year);
    int next = first_sunday(year + 1);
    if (today >= next) return 1;
    if (today < first) first = first_sunday(year - 1);
    return 1 + (today - first) / V9_WEEK_DAYS;
}

bool v9_profile_valid(const Profile *profile) {
    if (!profile || profile->version != V9_PROFILE_VERSION ||
        profile->start_minute < 0 || profile->start_minute >= V9_DAY_MINUTES ||
        !profile->templates || profile->template_count < 1 ||
        profile->template_count > V9_WEEK_DAYS ||
        (unsigned)profile->journal_mode > JOURNAL_KANJI_ODD ||
        (profile->journal_mode == JOURNAL_ANCHORED &&
         (!valid_date(profile->journal_anchor) || (ordinal(profile->journal_anchor) + 1) % 7 != 0))) {
        return false;
    }

    for (size_t i = 0; i < V9_WEEK_DAYS; ++i) {
        if (profile->weekdays[i] >= profile->template_count) return false;
    }
    size_t part_count = 0;
    for (size_t i = 0; i < profile->template_count; ++i) {
        const DayTemplate *day = &profile->templates[i];
        if (!day->parts || day->count < 1 || day->count > V9_MAX_PROFILE_PARTS - part_count ||
            day->parts[0].offset != 0) return false;
        part_count += day->count;
        for (size_t j = 0; j < day->count; ++j) {
            const Part *part = &day->parts[j];
            int following = j + 1 < day->count ? part[1].offset : V9_DAY_MINUTES;
            if (part->end && (part->end < following || part->end > part->offset + V9_DAY_MINUTES))
                return false;
            if (part->offset >= V9_DAY_MINUTES || (j > 0 && part->offset <= part[-1].offset) ||
                (unsigned)part->icon >= ART_CLOUD || (unsigned)part->color >= COLOR_COUNT ||
                part->id == 0) return false;
            for (size_t k = 0; k < j; ++k) {
                if (day->parts[k].id == part->id) return false;
            }
        }
    }
    return true;
}

static const DayTemplate *template_at(const Profile *profile, int weekday_index) {
    return &profile->templates[profile->weekdays[positive_mod(weekday_index, V9_WEEK_DAYS)]];
}

static void build_vacation(VacationDays *days, const SolarDay *solar) {
    for (int i = 0; i < V9_SOLAR_DAYS; ++i) {
        int base = (i + V9_SOLAR_FIRST) * V9_DAY_MINUTES;
        int rise = solar ? solar[i].rise - base : -1;
        int set = solar ? solar[i].set - base : -1;
        if (rise < 0 || set >= V9_DAY_MINUTES || set <= rise || rise >= vacation[3].offset) {
            rise = vacation[0].offset;
            set = vacation[2].offset;
        }
        int day = vacation[1].offset;
        int night = vacation[3].offset;
        size_t count = 0;
        Part *parts = days->parts[i];
        if (rise < day) {
            parts[count] = vacation[0];
            parts[count++].end = v9_clamp(vacation[0].end, rise, set);
        }
        if (set > day) {
            parts[count] = vacation[1];
            parts[count].end = set < night ? set : night;
            parts[count++].offset = rise > day ? rise : day;
        }
        if (set < night) {
            parts[count] = vacation[2];
            parts[count++].offset = set;
        }
        parts[0].offset = rise;
        parts[count++] = vacation[3];
        // Night runs to the next dated sunrise, resolved from the following day.
        parts[count - 1].end = 0;
        for (size_t j = 0; j < count; ++j) {
            parts[j].offset -= rise;
            if (parts[j].end) parts[j].end -= rise;
        }
        days->starts[i] = base + rise;
        days->templates[i] = (DayTemplate){parts, count};
    }
}

static Position position_at(const Profile *profile, int minute, int today,
                            const VacationDays *vacation_days) {
    int elapsed = minute - profile->start_minute;
    int offset = positive_mod(elapsed, V9_DAY_MINUTES);
    int weekday_index = (elapsed - offset) / V9_DAY_MINUTES;
    int start = minute - offset;
    int day_end = start + V9_DAY_MINUTES;
    const DayTemplate *day = template_at(profile, weekday_index);

    if (vacation_days) {
        int relative = minute - today * V9_DAY_MINUTES;
        int slot = V9_SOLAR_DAYS - 1;
        while (slot > 0 && relative < vacation_days->starts[slot]) --slot;
        int first = vacation_days->starts[slot];
        int next = slot + 1 < V9_SOLAR_DAYS ? vacation_days->starts[slot + 1] : first + V9_DAY_MINUTES;
        day = &vacation_days->templates[slot];
        start = today * V9_DAY_MINUTES + first;
        day_end = today * V9_DAY_MINUTES + next;
        offset = v9_clamp(minute - start, 0, day_end - start - 1);
    }
    size_t index = 0;
    while (index + 1 < day->count && day->parts[index + 1].offset <= offset) ++index;
    int end = index + 1 < day->count ? day->parts[index + 1].offset : day_end - start;
    return (Position){day, index, weekday_index, offset, end, start, day_end};
}

static void resolve_districts(Frame *frame, const Profile *profile, int local_week_minute,
                              HorizonZone zone, int today, const VacationDays *days) {
    if (!zone.known) return;
    // Each side of the offset change covers less than one nominal day. Even a
    // repeated template can touch at most one part twice across its day boundary.
    int ahead = 0;
    while (ahead < V9_HORIZON_MINUTES) {
        bool after_change = zone.change_minute > 0 && ahead >= zone.change_minute;
        int shift = after_change ? zone.shift_minutes : 0;
        Position pos = position_at(profile, local_week_minute + ahead + shift, today, days);
        int limit = zone.change_minute > ahead ? zone.change_minute : V9_HORIZON_MINUTES;
        int end = ahead + pos.end - pos.offset;
        if (end > limit) end = limit;
        if (end <= ahead || frame->district_count == V9_MAX_DISTRICTS_IN_HORIZON) break;
        frame->districts[frame->district_count++] = (DistrictSpan){
            &pos.day->parts[pos.index], frame->minute + ahead, frame->minute + end,
        };
        ahead = end;
    }
}

// Each chunk contributes exactly one nominal width over its own interval.
// Adding the fractional travel gives a continuous strip even when several
// chunks are advancing together. Keep subpixels until the final projection.
enum { CHUNK_WIDTH = 163, SUBPIXELS = 256, POINTER_X = 100 };

static int chunk_end(const Position *pos, size_t i) {
    const Part *parts = pos->day->parts;
    if (parts[i].end) return pos->start + parts[i].end;
    if (i + 1 < pos->day->count) return pos->start + parts[i+1].offset;
    return pos->day_end;
}

static int strip_position(const Position *days, size_t count, int minute) {
    int travel = 0;
    for (size_t d = 0; d < count; ++d) {
        const Position *pos = &days[d];
        for (size_t i = 0; i < pos->day->count; ++i) {
            int start = pos->start + pos->day->parts[i].offset;
            if (minute <= start) break;
            int end = chunk_end(pos, i);
            if (minute >= end) travel += CHUNK_WIDTH * SUBPIXELS;
            else travel += (minute - start) * CHUNK_WIDTH * SUBPIXELS / (end - start);
        }
    }
    return (travel + (SUBPIXELS - 1) / 2) / SUBPIXELS;
}

static void resolve_crossing(Frame *frame, const Profile *profile, Position pos,
                             int now, int dow, const SolarDay *solar, const VacationDays *vac) {
    Position days[3];
    size_t count = 0;
    Position previous = position_at(profile, pos.start - 1, dow, vac);
    if (previous.start < pos.start) days[count++] = previous;
    days[count++] = pos;
    days[count++] = position_at(profile, pos.day_end, dow, vac);
    int origin = POINTER_X - strip_position(days, count, now);
    frame->seam = origin + strip_position(days, count, pos.start + pos.end);
    frame->crossing_count = 0;
    for (size_t d = 0; d < count; ++d) {
        const Position *day = &days[d];
        for (size_t i = 0; i < day->day->count; ++i) {
            const Part *part = &day->day->parts[i];
            int x = origin + strip_position(days, count, day->start + part->offset);
            if (x >= V9_WIDTH + 12) break;
            int end = origin + strip_position(days, count, chunk_end(day, i));
            // Include the curved edges just outside the screen.
            if (end > -12 && frame->crossing_count < COUNT(frame->crossing))
                frame->crossing[frame->crossing_count++] = (CrossingSpan){part, x, end};
        }
    }

    frame->solar_count[0] = frame->solar_count[1] = 0;
    for (int i = 0; solar && i < V9_SOLAR_DAYS; ++i) {
        int base = (i + V9_SOLAR_FIRST) * V9_DAY_MINUTES;
        int marks[] = {solar[i].rise, solar[i].set};
        for (int kind = 0; kind < 2; ++kind) {
            if (marks[kind] < base || marks[kind] >= base + V9_DAY_MINUTES) continue;
            int mark = marks[kind] + dow * V9_DAY_MINUTES;
            int x = origin + strip_position(days, count, mark);
            if (x >= 0 && x < V9_WIDTH) frame->solar_x[kind][frame->solar_count[kind]++] = x;
        }
    }
}

void v9_resolve_dated_day(Frame *frame, const Profile *profile, CivilDate date, HorizonZone zone,
                          const SolarDay *solar, VacationDays *vacation_days) {
    static const char *const days[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char *const months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                         "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    static const char *const latin[] = {"Su", "M", "T", "W", "R", "F", "Š"};
    static const ArtId japanese[] = {
        ART_JOURNAL_SUN, ART_JOURNAL_MON, ART_JOURNAL_TUE, ART_JOURNAL_WED,
        ART_JOURNAL_THU, ART_JOURNAL_FRI, ART_JOURNAL_SAT,
    };

    if (!v9_profile_valid(profile)) profile = &v9_default_profile;
    if (!valid_date(date)) {
        date = (CivilDate){1970, 1, 1};
        zone.known = false;
    }
    if (zone.change_minute < 0 || zone.change_minute > V9_HORIZON_MINUTES ||
        zone.shift_minutes < -V9_DAY_MINUTES || zone.shift_minutes > V9_DAY_MINUTES ||
        (!zone.change_minute && zone.shift_minutes)) zone.known = false;
    int today = ordinal(date);
    int dow = (today + 1) % V9_WEEK_DAYS;
    frame->minute_of_day = positive_mod(frame->minute, V9_DAY_MINUTES);
    frame->weekday = days[dow];
    frame->date[0] = '0' + date.day / 10;
    frame->date[1] = '0' + date.day % 10;
    frame->date[2] = ' ';
    memcpy(frame->date + 3, months[date.month - 1], 4);
    frame->journal_text = latin[dow];
    frame->week = week_number(today, date.year);
    bool japanese_week = profile->journal_mode == JOURNAL_ANCHORED
        ? positive_mod(today - ordinal(profile->journal_anchor), 14) >= 7
        : frame->week % 2 == (profile->journal_mode == JOURNAL_KANJI_ODD);
    frame->journal = japanese_week ? japanese[dow] : ART_COUNT;
    frame->schedule_uncertain = !zone.known;

    int local_week_minute = dow * V9_DAY_MINUTES + frame->minute_of_day;
    if (vacation_days) build_vacation(vacation_days, solar);
    Position pos = position_at(profile, local_week_minute, dow, vacation_days);
    const Part *current = &pos.day->parts[pos.index];
    int begin = pos.start + current->offset;
    int finish = pos.start + pos.end;
    Position prev = position_at(profile, begin - 1, dow, vacation_days);
    Position next = position_at(profile, finish, dow, vacation_days);
    frame->parts[0] = &prev.day->parts[prev.index];
    frame->parts[1] = current;
    frame->parts[2] = &next.day->parts[next.index];
    frame->progress = (DayProgress){
        pos.day, pos.offset, pos.end, next.start + next.end - pos.start, pos.day_end - pos.start,
    };
    resolve_crossing(frame, profile, pos, local_week_minute, dow, solar, vacation_days);
    frame->district_count = 0;
    resolve_districts(frame, profile, local_week_minute, zone, dow, vacation_days);
}

void v9_resolve_day(Frame *frame, const Profile *profile, CivilDate date, HorizonZone zone) {
    v9_resolve_dated_day(frame, profile, date, zone, NULL, NULL);
}

void v9_resolve_live(Frame *frame, const Profile *profile, CivilDate date, int minute,
                      HorizonZone zone, int battery) {
    memset(frame, 0, sizeof *frame);
    frame->weather.now_icon = frame->weather.later_icon = ART_COUNT;
    frame->minute = minute;
    frame->battery = battery;
    frame->live_clock = true;
    frame->feeds_missing = true;
    frame->headline = (Headline){.title = "Calendar", .kind = HEAD_UNAVAILABLE};
    v9_resolve_day(frame, profile, date, zone);
}
