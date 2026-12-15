#include <pebble.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "draw.h"
#include "agenda.h"
#include "pulse.h"
#include "weather.h"

static Window *window;
static Layer *surface;
static GRect last_visible;
static bool log_draw = true;
// Pebble dispatches draw and button callbacks serially. Keep the large frame
// off the callback stack and reset it in the resolver on every use.
static Frame frame;
static const RenderOptions render = {
    .high_contrast_badge = true,
    .extrema = true,
};

static void redraw(void) {
    log_draw = true;
    layer_mark_dirty(surface);
}

enum {
    SETTINGS_PERSIST_KEY = 1, WEATHER_PERSIST_KEY = 2,
};
static DisplaySettings display = {.journal = JOURNAL_KANJI_EVEN, .layout = V9_LAYOUT_WAKING_DIAL};
static VacationDays live_vacation;
static AgendaSnapshot calendar_snapshot;
static AgendaView calendar_view;
static WeatherSnapshot forecast_snapshot;
static bool phone_ready;
static uint32_t last_refresh_request;
static unsigned weather_refresh_date;

static void request_feeds(void) {
    enum { REFRESH_LEAD_SECONDS = 90, REQUEST_INTERVAL_SECONDS = 55 };
    if (!phone_ready || !connection_service_peek_pebble_app_connection()) return;
    uint32_t now = time(NULL);
    if (now >= last_refresh_request && now - last_refresh_request < REQUEST_INTERVAL_SECONDS) return;

    uint8_t requested = 0;
    time_t instant = now;
    struct tm *date = localtime(&instant);
    unsigned today = (date->tm_year + 1900) * 10000 + (date->tm_mon + 1) * 100 + date->tm_mday;
    if (calendar_snapshot.expires <= now + REFRESH_LEAD_SECONDS ||
        (calendar_snapshot.count_date && calendar_snapshot.count_date != today) ||
        (calendar_snapshot.first_omitted_booking &&
         calendar_snapshot.first_omitted_booking <= now + V9_HORIZON_MINUTES * 60))
        requested |= 1;
    if (forecast_snapshot.expires <= now + REFRESH_LEAD_SECONDS ||
        (weather_refresh_date && weather_refresh_date != today)) requested |= 2;
    if (!weather_refresh_date) weather_refresh_date = today;
    if (!requested) return;

    DictionaryIterator *outbox;
    if (app_message_outbox_begin(&outbox) == APP_MSG_OK &&
        dict_write_uint8(outbox, MESSAGE_KEY_RefreshFeeds, requested) == DICT_OK &&
        app_message_outbox_send() == APP_MSG_OK) {
        last_refresh_request = now;
        if (requested & 2) weather_refresh_date = today;
    }
}

static void on_phone_connection(bool connected) {
    if (!connected) return;
    last_refresh_request = 0;
    request_feeds();
}

static PulseHistory pulse_history;
static bool pulse_visible = true;
static uint32_t pulse_checked_minute;
static uint8_t pulse_filtered_bpm;

static void refresh_pulse(time_t now) {
    enum { MINUTE_SECONDS = 60, BATCH_COUNT = 12 };
    time_t end = now - now % MINUTE_SECONDS;
    time_t begin = end - V9_PULSE_HISTORY_MINUTES * MINUTE_SECONDS;
    HealthMetric metric = HealthMetricHeartRateBPM;
    pulse_checked_minute = end / MINUTE_SECONDS;
    pulse_filtered_bpm = 0;
    if (health_service_metric_accessible(metric, now, now) & HealthServiceAccessibilityMaskAvailable) {
        HealthValue filtered = health_service_peek_current_value(metric);
        if (filtered > 0 && filtered <= UINT8_MAX) pulse_filtered_bpm = filtered;
    }

    if (!(health_service_metric_accessible(metric, begin, end) & HealthServiceAccessibilityMaskAvailable)) {
        pulse_history = (PulseHistory){0};
        return;
    }
    size_t index = v9_pulse_prepare(&pulse_history, pulse_checked_minute);
    HealthMinuteData records[BATCH_COUNT];
    time_t cursor = begin + index * MINUTE_SECONDS;
    while (cursor < end) {
        time_t first = cursor;
        time_t after = end;
        uint32_t count = health_service_get_minute_history(records, BATCH_COUNT, &first, &after);
        if (!count || count > BATCH_COUNT || first < cursor || after > end ||
            first % MINUTE_SECONDS || after != first + (time_t)count * MINUTE_SECONDS) break;
        size_t offset = (first - begin) / MINUTE_SECONDS;
        for (size_t i = 0; i < count; ++i) {
            pulse_history.bpm[offset + i] = records[i].is_invalid ? 0 : records[i].heart_rate_bpm;
        }
        cursor = after;
    }
}

static void load_settings(void) {
    uint8_t bytes[V9_SETTINGS_SIZE];
    int size = persist_get_size(SETTINGS_PERSIST_KEY);
    if (size > 0 && size <= V9_SETTINGS_SIZE &&
        persist_read_data(SETTINGS_PERSIST_KEY, bytes, size) == size) {
        v9_settings_decode(&display, bytes, size);
    }
}

static int read_weather_cache(uint8_t *bytes) {
    int size = persist_get_size(WEATHER_PERSIST_KEY);
    if (size != V9_WEATHER_PACKET_SIZE && size != V9_WEATHER_V2_SIZE) return 0;
    return persist_read_data(WEATHER_PERSIST_KEY, bytes, size) == size ? size : 0;
}

static void load_weather_cache(void) {
    uint8_t bytes[V9_WEATHER_PACKET_SIZE];
    int size = read_weather_cache(bytes);
    if (!size || !v9_weather_decode(&forecast_snapshot, bytes, size)) return;
    uint32_t now = time(NULL);
    if (forecast_snapshot.expires > now) forecast_snapshot.expires = now;
}

static void save_weather_cache(const uint8_t *bytes, size_t length) {
    if (!forecast_snapshot.expires) {
        if (persist_exists(WEATHER_PERSIST_KEY) && persist_delete(WEATHER_PERSIST_KEY) != S_SUCCESS) {
            APP_LOG(APP_LOG_LEVEL_WARNING, "V9 weather cache clear failed");
        }
        return;
    }
    uint8_t previous[V9_WEATHER_PACKET_SIZE];
    WeatherSnapshot cached;
    // Keep repeated provider updates from writing to flash just to move the expiry.
    if (read_weather_cache(previous) == (int)length &&
        v9_weather_decode(&cached, previous, length) &&
        memcmp(bytes + 5, previous + 5, length - 5) == 0 &&
        forecast_snapshot.expires <= cached.expires + 30 * 60) return;
    if (persist_write_data(WEATHER_PERSIST_KEY, bytes, length) != (int)length) {
        APP_LOG(APP_LOG_LEVEL_WARNING, "V9 weather cache write failed");
    }
}

static void on_phone_message(DictionaryIterator *inbox, void *context) {
    (void)context;
    Tuple *ready = dict_find(inbox, MESSAGE_KEY_RefreshFeeds);
    if (ready && ready->type == TUPLE_BYTE_ARRAY && ready->length == 1) {
        phone_ready = true;
        last_refresh_request = time(NULL);
    }
    Tuple *settings = dict_find(inbox, MESSAGE_KEY_DisplaySettings);
    bool changed = false;
    if (settings && settings->type == TUPLE_BYTE_ARRAY) {
        DisplaySettings updated = display;
        if (v9_settings_decode(&updated, settings->value->data, settings->length) &&
            (updated.journal != display.journal || updated.layout != display.layout ||
             updated.vacation != display.vacation)) {
            display = updated;
            uint8_t bytes[V9_SETTINGS_SIZE];
            v9_settings_encode(&display, bytes);
            if (persist_write_data(SETTINGS_PERSIST_KEY, bytes, sizeof bytes) != V9_SETTINGS_SIZE) {
                APP_LOG(APP_LOG_LEVEL_WARNING, "V9 settings storage write failed");
            }
            changed = true;
        }
    }
    Tuple *packet = dict_find(inbox, MESSAGE_KEY_AgendaSnapshot);
    if (packet && packet->type == TUPLE_BYTE_ARRAY &&
        v9_agenda_decode(&calendar_snapshot, packet->value->data, packet->length)) changed = true;
    Tuple *forecast = dict_find(inbox, MESSAGE_KEY_WeatherSnapshot);
    if (forecast && forecast->type == TUPLE_BYTE_ARRAY &&
        v9_weather_decode(&forecast_snapshot, forecast->value->data, forecast->length)) {
        save_weather_cache(forecast->value->data, forecast->length);
        changed = true;
    }
    if (changed) redraw();
}

static HorizonZone horizon_zone(time_t start, long offset) {
    if (!clock_is_timezone_set()) return (HorizonZone){0};
    time_t end = start + V9_HORIZON_MINUTES * 60;
    long end_offset = localtime(&end)->tm_gmtoff;
    if (end_offset == offset) return (HorizonZone){.known = true};
    if ((end_offset - offset) % 60 != 0) return (HorizonZone){0};

    // Locate the single offset change in the four-hour preview at minute resolution.
    int lo = 1;
    int hi = V9_HORIZON_MINUTES;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        time_t instant = start + mid * 60;
        if (localtime(&instant)->tm_gmtoff == offset) lo = mid + 1;
        else hi = mid;
    }
    return (HorizonZone){true, lo, (end_offset - offset) / 60};
}

static void on_minute(struct tm *tick_time, TimeUnits units) {
    (void)tick_time;
    (void)units;
    if (pulse_visible) {
        refresh_pulse(time(NULL));
        request_feeds();
    }
    redraw();
}

static void on_battery(BatteryChargeState state) {
    (void)state;
    redraw();
}

static void resolve_frame(void) {

    time_t instant = time(NULL);
    struct tm now = *localtime(&instant);
    int minute = now.tm_hour * 60 + now.tm_min;
    CivilDate date = {now.tm_year + 1900, now.tm_mon + 1, now.tm_mday};
    HorizonZone zone = horizon_zone(instant - now.tm_sec, now.tm_gmtoff);
    Profile profile = v9_default_profile;
    profile.journal_mode = display.journal;
    v9_resolve_live(&frame, &profile, date, minute, zone,
                    battery_state_service_peek().charge_percent);
    v9_agenda_apply(&frame, &calendar_snapshot, &calendar_view, instant, localtime);
    SolarDay solar[V9_SOLAR_DAYS];
    v9_weather_solar(&forecast_snapshot, instant, localtime, solar);
    v9_resolve_dated_day(&frame, &profile, date, zone, zone.known ? solar : NULL,
                         display.vacation ? &live_vacation : NULL);
    v9_weather_apply_dated(&frame, &forecast_snapshot, instant, solar, localtime);
    v9_weather_range(&frame, &forecast_snapshot, instant, localtime);
    v9_pulse_apply(&frame, &pulse_history, instant);
    if (pulse_filtered_bpm && pulse_checked_minute == (uint32_t)instant / 60) {
        frame.pulse_bpm = pulse_filtered_bpm;
    }
}

static void draw(Layer *layer, GContext *ctx) {
    GRect bounds = layer_get_bounds(layer);
    GRect visible = layer_get_unobstructed_bounds(window_get_root_layer(window));
    bool measure = log_draw || !grect_equal(&last_visible, &visible);
    time_t start = 0;
    uint16_t start_ms = measure ? time_ms(&start, NULL) : 0;
    uint16_t resolve_ms = 0;
    resolve_frame();
    RenderOptions options = render;
    options.layout = display.layout;
    if (measure) {
        time_t resolved;
        uint16_t ms = time_ms(&resolved, NULL);
        resolve_ms = (uint16_t)((resolved - start) * 1000 + ms - start_ms);
    }
    v9_draw_frame(ctx, visible, &frame, options);
    if (measure) {
        time_t end;
        uint16_t end_ms = time_ms(&end, NULL);
        int elapsed = (int)(end - start) * 1000 + (int)end_ms - (int)start_ms;
        APP_LOG(APP_LOG_LEVEL_INFO, "Waking Dial %s bounds=%dx%d visible=%d,%d %dx%d resolve=%ums draw=%dms free=%luB",
                v9_layout_name(options.layout),
                bounds.size.w, bounds.size.h, visible.origin.x, visible.origin.y,
                visible.size.w, visible.size.h, (unsigned)resolve_ms, elapsed - resolve_ms,
                (unsigned long)heap_bytes_free());
        last_visible = visible;
        log_draw = false;
    }
}

static void on_focus(bool focused) {
    pulse_visible = focused;
    if (focused) {
        refresh_pulse(time(NULL));
        request_feeds();
    }
    if (focused && surface) {
        log_draw = true;
        layer_mark_dirty(surface);
    }
}

int main(void) {
    window = window_create();
    if (!window) return 1;
    Layer *root = window_get_root_layer(window);
    surface = layer_create(layer_get_bounds(root));
    if (!surface) {
        window_destroy(window);
        return 1;
    }
    layer_set_update_proc(surface, draw);
    layer_add_child(root, surface);
    refresh_pulse(time(NULL));
    load_settings();
    load_weather_cache();
    app_message_register_inbox_received(on_phone_message);
    AppMessageResult status = app_message_open(V9_AGENDA_PACKET_SIZE + 32, 32);
    if (status == APP_MSG_OK) {
        connection_service_subscribe((ConnectionHandlers){.pebble_app_connection_handler = on_phone_connection});
    } else {
        APP_LOG(APP_LOG_LEVEL_ERROR, "Waking Dial AppMessage error %d", status);
    }
    tick_timer_service_subscribe(MINUTE_UNIT, on_minute);
    battery_state_service_subscribe(on_battery);
    app_focus_service_subscribe(on_focus);
    window_stack_push(window, false);
    app_event_loop();
    app_focus_service_unsubscribe();
    connection_service_unsubscribe();
    app_message_deregister_callbacks();
    tick_timer_service_unsubscribe();
    battery_state_service_unsubscribe();
    layer_destroy(surface);
    window_destroy(window);
    return 0;
}
