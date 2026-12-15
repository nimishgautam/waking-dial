#ifndef V9_MODEL_H
#define V9_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { V9_WIDTH = 200, V9_HEIGHT = 228, V9_DEFAULT_CASE = 1, V9_PULSE_SAMPLES = 13 };
enum {
    V9_DAY_MINUTES = 1440, V9_WEEK_DAYS = 7, V9_HORIZON_MINUTES = 240,
    V9_MAX_PROFILE_PARTS = 32, V9_PROFILE_VERSION = 1,
    V9_MAX_DISTRICTS_IN_HORIZON = 2 * (V9_MAX_PROFILE_PARTS + 1)
};

typedef enum {
    ART_SUNRISE, ART_BIKE, ART_PLAN, ART_BOWL, ART_LAPTOP, ART_HOME,
    ART_LAMP, ART_MOON, ART_COFFEE, ART_SUN, ART_PACK, ART_CHAIR, ART_STARS,
    ART_CLOUD, ART_RAIN, ART_SNOW, ART_HEART, ART_JOURNAL_FRI, ART_JOURNAL_SAT,
    ART_JOURNAL_SUN, ART_JOURNAL_MON, ART_JOURNAL_TUE, ART_JOURNAL_WED, ART_JOURNAL_THU, ART_MIXED, ART_LATIN_SAT,
    ART_COUNT
} ArtId;

typedef enum {
    COLOR_SUNRISE, COLOR_BIKE, COLOR_PLAN, COLOR_BOWL, COLOR_LAPTOP, COLOR_HOME,
    COLOR_LAMP, COLOR_MOON, COLOR_COFFEE, COLOR_SUN, COLOR_PACK, COLOR_CHAIR,
    COLOR_STARS, COLOR_COUNT
} ColorId;

typedef struct {
    uint16_t offset;
    uint8_t id;
    bool rest;
    ArtId icon;
    ColorId color;
    uint16_t end; // Exclusive offset from day start. Zero inherits the next start in fixtures.
} Part;

typedef struct {
    const Part *parts;
    size_t count;
} DayTemplate;

// Minute offsets from the selected template's day start, including the preview
// of the next part even when it belongs to tomorrow's template.
typedef struct {
    const DayTemplate *day;
    int offset;
    int part_end;
    int next_end;
    int day_end;
} DayProgress;

typedef struct {
    int year;
    int month;
    int day;
} CivilDate;

enum { V9_SOLAR_DAYS = 4, V9_SOLAR_FIRST = -1 };
typedef struct {
    int rise, set; // Minutes relative to the watch's civil midnight, or V9_SOLAR_MISSING
} SolarDay;
enum { V9_SOLAR_MISSING = -32768 };

typedef struct {
    Part parts[V9_SOLAR_DAYS][4];
    DayTemplate templates[V9_SOLAR_DAYS];
    int starts[V9_SOLAR_DAYS];
} VacationDays;

typedef enum {
    JOURNAL_ANCHORED, JOURNAL_KANJI_EVEN, JOURNAL_KANJI_ODD,
} JournalMode;

typedef struct {
    unsigned version;
    int start_minute;
    const DayTemplate *templates;
    size_t template_count;
    uint8_t weekdays[V9_WEEK_DAYS]; // Sunday first
    CivilDate journal_anchor; // Sunday starting the Latin week in anchored mode
    JournalMode journal_mode;
} Profile;

typedef struct {
    bool known;
    int change_minute; // First elapsed minute with the new offset, zero for no change
    int shift_minutes;
} HorizonZone;

typedef struct {
    const Part *part;
    int16_t start;
    int16_t end;
} DistrictSpan;

typedef struct {
    int start;
    int end;
    const char *title;
} Booking;

typedef enum { CUE_BUS, CUE_CHECK_IN, CUE_POINT } CueKind;

typedef struct {
    int start;
    int end;
    CueKind kind;
    int departure;
    int clock_minute; // Wall time of the upcoming action in the live agenda
} Cue;

typedef enum {
    FIXTURE_V9, FIXTURE_NO_FEEDS, FIXTURE_EMPTY, FIXTURE_PARTIAL,
    FIXTURE_MISSING_FORECAST, FIXTURE_EXTREME_TEMPERATURES, FIXTURE_DENSE_AGENDA,
    FIXTURE_BOOKING_EDGES,
} FixtureVariant;

typedef struct {
    const char *id;
    const char *label;
    int day;
    int minute;
    FixtureVariant variant;
} StudyCase;

typedef struct {
    int day;
    int minute;
    FixtureVariant variant;
    const Cue *cleared_cue;
} Input;

typedef struct {
    int start;
    int end;
    ArtId icon;
} WetSpan;

enum { V9_WET_SPANS = 4 };

typedef struct {
    int min;
    int max;
    int now;
    int later;
    ArtId now_icon;
    ArtId later_icon;
    bool underline;
    bool has_now;
    bool has_later;
    bool has_range;
    bool stale;
    WetSpan wet[V9_WET_SPANS];
    size_t wet_count;
} Weather;

typedef struct {
    int min;
    int max;
} TemperatureScale;

typedef enum {
    HEAD_MEETING, HEAD_ACTION, HEAD_LATER_CUE, HEAD_FREE, HEAD_UNAVAILABLE, HEAD_PARTIAL, HEAD_NO_EVENTS
} HeadKind;

typedef struct {
    const char *title;
    int minutes;
    bool remaining;
    bool urgent;
    HeadKind kind;
    const Cue *cue;
} Headline;

typedef struct {
    const Part *part;
    int16_t start, end; // Projected x coordinates, before the ridge curve
} CrossingSpan;

typedef struct {
    int minute_of_day;
    const char *weekday;
    char date[8];
    ArtId journal;
    const char *journal_text;
    int week;
    int battery;
    int pulse_bpm;
    int pulse[V9_PULSE_SAMPLES];
    const Part *parts[3];
    DayProgress progress;
    int seam;
    CrossingSpan crossing[V9_MAX_PROFILE_PARTS + 2];
    size_t crossing_count;
    int solar_x[2][V9_SOLAR_DAYS]; // Crossing position of dated rise/set marks
    size_t solar_count[2];
    unsigned later_bookings;
    bool calendar_available;
    DistrictSpan districts[V9_MAX_DISTRICTS_IN_HORIZON];
    size_t district_count;
    const Booking *bookings;
    size_t booking_count;
    const Booking *next;
    const Cue *cues;
    size_t cue_count;
    Headline headline;
    Weather weather;
    bool feeds_missing;
    const Cue *cleared_cue;
    bool live_clock;
    bool agenda_pilot;
    bool agenda_stale;
    uint32_t agenda_free_seconds;
    const char *agenda_free_period;
    const char *agenda_free_weekday;
    bool schedule_uncertain;
    int minute;
} Frame;

enum { DAY_START = 360, DAY_END = 1800 };

extern const StudyCase v9_cases[];
extern const size_t v9_case_count;
extern const Profile v9_default_profile;

bool v9_profile_valid(const Profile *profile);
void v9_resolve_dated_day(Frame *frame, const Profile *profile, CivilDate date,
                          HorizonZone zone, const SolarDay *solar, VacationDays *vacation_days);
void v9_resolve_day(Frame *frame, const Profile *profile, CivilDate date, HorizonZone zone);
void v9_resolve_live(Frame *frame, const Profile *profile, CivilDate date, int minute,
                      HorizonZone zone, int battery);
void v9_resolve(Frame *frame, Input input);
int v9_horizon_x(int ahead);
int v9_inverse_x(int ahead);
int v9_bend_y(int x, int depth);
int v9_round_quarters(int minutes);
TemperatureScale v9_temperature_scale(const Weather *weather);
int v9_track_temp_x(int degrees, TemperatureScale scale, int left, int right);
int v9_ridge_y(int x);
int v9_clamp(int n, int lo, int hi);
void v9_format_clock(char *text, size_t size, int minute);
void v9_format_duration(char *text, size_t size, int minute);
void v9_format_free_headline(char *text, size_t size, const Frame *frame, bool short_day);

#endif
