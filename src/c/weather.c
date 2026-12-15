#include "weather.h"

enum {
    UNKNOWN, CLEAR, CLOUDY, RAIN, HEAVY_SNOW, MIXED, LIGHT_SNOW,
    HOUR_SECONDS = 3600, DAY_SECONDS = 86400, NO_TEMPERATURE = UINT16_MAX,
};

static uint16_t read_u16(const uint8_t *bytes) {
    return (uint16_t)bytes[0] | (uint16_t)bytes[1] << 8;
}

static uint32_t read_u32(const uint8_t *bytes) {
    return read_u16(bytes) | (uint32_t)read_u16(bytes + 2) << 16;
}

static bool valid_temperature(uint16_t temperature) {
    return temperature <= 2000 || temperature == NO_TEMPERATURE;
}

bool v9_weather_decode(WeatherSnapshot *destination, const uint8_t *bytes, size_t length) {
    bool current = length == V9_WEATHER_PACKET_SIZE && bytes[0] == 3;
    if (!current && !(length == V9_WEATHER_V2_SIZE && bytes[0] == 2)) return false;
    WeatherSnapshot staged = {
        .expires = read_u32(bytes + 1),
        .now_temperature = read_u16(bytes + 5),
        .now_condition = bytes[7],
        .temperature_start = read_u32(bytes + 8),
        .condition_start = read_u32(bytes + 28),
        .solar_day_start = read_u32(bytes + 40),
        .sunrise = {read_u32(bytes + 44), read_u32(bytes + 52)},
        .sunset = {read_u32(bytes + 48), read_u32(bytes + 56)},
    };
    if (current) {
        staged.range_date = read_u32(bytes + 60);
        staged.low = read_u16(bytes + 64);
        staged.high = read_u16(bytes + 66);
        if (staged.range_date > 99991231 || !valid_temperature(staged.low) ||
            !valid_temperature(staged.high)) return false;
    }
    if (!valid_temperature(staged.now_temperature) || staged.now_condition > LIGHT_SNOW ||
        staged.temperature_start > INT32_MAX || staged.condition_start > INT32_MAX) return false;
    for (size_t i = 0; i < V9_WEATHER_HOURS; ++i) {
        staged.temperatures[i] = read_u16(bytes + 12 + i * 2);
        staged.conditions[i] = bytes[32 + i];
        if (!valid_temperature(staged.temperatures[i]) || staged.conditions[i] > LIGHT_SNOW) return false;
    }
    *destination = staged;
    return true;
}

static ArtId precipitation_icon(uint8_t code) {
    static const ArtId icons[] = {ART_COUNT, ART_COUNT, ART_CLOUD, ART_RAIN,
                                  ART_SNOW, ART_MIXED, ART_SNOW};
    return icons[code];
}

static ArtId condition_icon(const WeatherSnapshot *snapshot, uint8_t code, uint32_t when) {
    if (code != CLEAR) return precipitation_icon(code);
    if (!snapshot->solar_day_start || when < snapshot->solar_day_start) return ART_COUNT;
    unsigned day = (when - snapshot->solar_day_start) / DAY_SECONDS;
    if (day > 1 || !snapshot->sunrise[day] || snapshot->sunrise[day] >= snapshot->sunset[day]) {
        return ART_COUNT;
    }
    return when >= snapshot->sunrise[day] && when < snapshot->sunset[day] ? ART_SUN : ART_MOON;
}

static ArtId dated_condition_icon(const WeatherSnapshot *snapshot, uint8_t code, uint32_t when,
                                 uint32_t now, const SolarDay *solar,
                                 struct tm *(*clock)(const time_t *));

static bool temperature_at(const WeatherSnapshot *snapshot, uint32_t when, int *degrees) {
    if (!snapshot->temperature_start || when < snapshot->temperature_start) return false;
    uint32_t elapsed = when - snapshot->temperature_start;
    size_t i = elapsed / HOUR_SECONDS;
    unsigned offset = elapsed % HOUR_SECONDS;
    if (i >= V9_WEATHER_HOURS || snapshot->temperatures[i] == NO_TEMPERATURE) return false;
    unsigned scaled = snapshot->temperatures[i] * (HOUR_SECONDS - offset);
    if (offset) {
        if (i + 1 >= V9_WEATHER_HOURS || snapshot->temperatures[i + 1] == NO_TEMPERATURE) return false;
        scaled += snapshot->temperatures[i + 1] * offset;
    }
    *degrees = (int)((scaled + 5 * HOUR_SECONDS) / (10 * HOUR_SECONDS)) - 100;
    return true;
}

static uint8_t condition_at(const WeatherSnapshot *snapshot, uint32_t when) {
    if (!snapshot->condition_start || when < snapshot->condition_start) return UNKNOWN;
    size_t i = (when - snapshot->condition_start) / HOUR_SECONDS;
    return i < V9_WEATHER_HOURS ? snapshot->conditions[i] : UNKNOWN;
}

static bool has_strip_condition(uint8_t condition) {
    return condition == RAIN || condition == HEAVY_SNOW || condition == MIXED;
}

void v9_weather_apply_dated(Frame *frame, const WeatherSnapshot *snapshot, uint32_t now,
                            const SolarDay *solar, struct tm *(*clock)(const time_t *)) {
    Weather w = {.now_icon = ART_COUNT, .later_icon = ART_COUNT};
    if (!snapshot->expires) {
        frame->weather = w;
        return;
    }
    w.stale = now >= snapshot->expires;
    uint32_t minute_start = now - now % 60;
    uint32_t horizon = minute_start + V9_HORIZON_MINUTES * 60;
    uint8_t later_condition = condition_at(snapshot, horizon);
    uint8_t now_condition = snapshot->now_condition;
    w.now_icon = dated_condition_icon(snapshot, now_condition, now, now, solar, clock);
    w.has_now = snapshot->now_temperature != NO_TEMPERATURE;
    if (w.has_now) w.now = (snapshot->now_temperature + 5) / 10 - 100;

    w.later_icon = dated_condition_icon(snapshot, later_condition, horizon, now, solar, clock);
    w.has_later = temperature_at(snapshot, horizon, &w.later);

    bool complete = snapshot->condition_start && snapshot->condition_start <= minute_start &&
                    (uint64_t)snapshot->condition_start + V9_WEATHER_HOURS * HOUR_SECONDS > horizon;
    if (snapshot->condition_start) {
        for (size_t i = 0; i < V9_WEATHER_HOURS; ++i) {
            uint32_t begin = snapshot->condition_start + i * HOUR_SECONDS;
            uint32_t end = begin + HOUR_SECONDS;
            if (end <= minute_start || begin >= horizon) continue;
            uint8_t code = snapshot->conditions[i];
            if (code == UNKNOWN) complete = false;
            if (!has_strip_condition(code)) continue;

            int left = frame->minute + (begin <= minute_start ? 0 : (begin - minute_start + 59) / 60);
            int right = frame->minute + (end >= horizon ? V9_HORIZON_MINUTES : (end - minute_start + 59) / 60);
            ArtId icon = precipitation_icon(code);
            WetSpan *previous = w.wet_count ? &w.wet[w.wet_count - 1] : NULL;
            if (previous && previous->end == left) {
                previous->end = right;
            } else if (w.wet_count < V9_WET_SPANS) {
                w.wet[w.wet_count++] = (WetSpan){left, right, icon};
            }
        }
    }
    uint8_t first_condition = condition_at(snapshot, minute_start);
    if (w.wet_count && complete && now_condition && first_condition && later_condition &&
        !has_strip_condition(now_condition) && !has_strip_condition(first_condition) &&
        !has_strip_condition(later_condition)) {
        w.underline = true;
        w.later_icon = w.wet[0].icon;
    }
    frame->weather = w;
}

void v9_weather_apply(Frame *frame, const WeatherSnapshot *snapshot, uint32_t now) {
    v9_weather_apply_dated(frame, snapshot, now, NULL, NULL);
}

static int days_in_year(int year) {
    year += 1900;
    return 365 + (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

static int date_delta(struct tm today, struct tm other) {
    int delta = other.tm_yday - today.tm_yday;
    if (today.tm_year == other.tm_year) return delta;
    if (other.tm_year == today.tm_year + 1) return delta + days_in_year(today.tm_year);
    if (other.tm_year == today.tm_year - 1) return delta - days_in_year(other.tm_year);
    return V9_SOLAR_MISSING;
}

static ArtId dated_condition_icon(const WeatherSnapshot *snapshot, uint8_t code, uint32_t when,
                                 uint32_t now, const SolarDay *solar,
                                 struct tm *(*clock)(const time_t *)) {
    if (!solar || code != CLEAR) return condition_icon(snapshot, code, when);
    time_t instant = now;
    struct tm today = *clock(&instant);
    instant = when;
    struct tm local = *clock(&instant);
    int day = date_delta(today, local);
    int slot = day - V9_SOLAR_FIRST;
    if (slot < 0 || slot >= V9_SOLAR_DAYS) return ART_COUNT;
    SolarDay landmarks = solar[slot];
    if (landmarks.rise == V9_SOLAR_MISSING || landmarks.set == V9_SOLAR_MISSING ||
        landmarks.rise >= landmarks.set) return ART_COUNT;
    int minute = day * V9_DAY_MINUTES + local.tm_hour * 60 + local.tm_min;
    return minute >= landmarks.rise && minute < landmarks.set ? ART_SUN : ART_MOON;
}

void v9_weather_solar(const WeatherSnapshot *snapshot, uint32_t now,
                      struct tm *(*clock)(const time_t *), SolarDay days[V9_SOLAR_DAYS]) {
    for (int i = 0; i < V9_SOLAR_DAYS; ++i)
        days[i] = (SolarDay){V9_SOLAR_MISSING, V9_SOLAR_MISSING};
    if (!snapshot->expires) return;
    time_t instant = now;
    struct tm today = *clock(&instant);
    for (int i = 0; i < 2; ++i) {
        if (!snapshot->sunrise[i] || snapshot->sunrise[i] >= snapshot->sunset[i] ||
            snapshot->sunset[i] > INT32_MAX) continue;
        instant = snapshot->sunrise[i];
        struct tm rise = *clock(&instant);
        instant = snapshot->sunset[i];
        struct tm set = *clock(&instant);
        struct tm marks[] = {rise, set};
        for (int j = 0; j < 2; ++j) {
            int delta = date_delta(today, marks[j]);
            int slot = delta - V9_SOLAR_FIRST;
            if (slot < 0 || slot >= V9_SOLAR_DAYS) continue;
            int minute = delta * V9_DAY_MINUTES + marks[j].tm_hour * 60 + marks[j].tm_min;
            if (j) days[slot].set = minute;
            else days[slot].rise = minute;
        }
    }
}

void v9_weather_range(Frame *frame, const WeatherSnapshot *snapshot, uint32_t now,
                      struct tm *(*clock)(const time_t *)) {
    if (!snapshot->expires || !snapshot->range_date || snapshot->high == NO_TEMPERATURE ||
        snapshot->low > snapshot->high) return;
    time_t instant = now;
    struct tm today = *clock(&instant);
    unsigned date = (today.tm_year + 1900) * 10000 + (today.tm_mon + 1) * 100 + today.tm_mday;
    if (snapshot->range_date != date) return;
    frame->weather.has_range = true;
    frame->weather.min = (snapshot->low + 5) / 10 - 100;
    frame->weather.max = (snapshot->high + 5) / 10 - 100;
}
