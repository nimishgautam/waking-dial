#ifndef V9_WEATHER_H
#define V9_WEATHER_H

#include "model.h"
#include "agenda.h" // Local clock type on native and host builds

enum { V9_WEATHER_HOURS = 8, V9_WEATHER_V2_SIZE = 60, V9_WEATHER_PACKET_SIZE = 68 };

typedef struct {
    uint32_t expires;
    uint32_t temperature_start;
    uint32_t condition_start;
    uint32_t solar_day_start;
    uint32_t sunrise[2];
    uint32_t sunset[2];
    uint32_t range_date; // YYYYMMDD for the selected weather location
    uint16_t low, high;
    uint16_t now_temperature;
    uint16_t temperatures[V9_WEATHER_HOURS]; // Tenths of Celsius, offset by 1000
    uint8_t now_condition;
    uint8_t conditions[V9_WEATHER_HOURS];
} WeatherSnapshot;

bool v9_weather_decode(WeatherSnapshot *destination, const uint8_t *bytes, size_t length);
void v9_weather_solar(const WeatherSnapshot *snapshot, uint32_t now,
                      struct tm *(*clock)(const time_t *), SolarDay days[V9_SOLAR_DAYS]);
void v9_weather_range(Frame *frame, const WeatherSnapshot *snapshot, uint32_t now,
                      struct tm *(*clock)(const time_t *));
void v9_weather_apply(Frame *frame, const WeatherSnapshot *snapshot, uint32_t now);
void v9_weather_apply_dated(Frame *frame, const WeatherSnapshot *snapshot, uint32_t now,
                            const SolarDay *solar, struct tm *(*clock)(const time_t *));

#endif
