#include "model.h"
#include "agenda.h"
#include "pulse.h"
#include "settings.h"
#include "weather.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static Frame live_frame(const Profile *profile, CivilDate date, int minute,
                        HorizonZone zone, int battery) {
    Frame frame;
    v9_resolve_live(&frame, profile, date, minute, zone, battery);
    return frame;
}

static Frame fixture_frame(Input input) {
    Frame frame;
    v9_resolve(&frame, input);
    return frame;
}

static Frame at(int day, int minute) {
    return fixture_frame((Input){day, minute, FIXTURE_V9, NULL});
}

static const HorizonZone fixed_zone = {.known = true};

static void check_live_day(void) {
    assert(v9_profile_valid(&v9_default_profile));
    Frame sat = live_frame(NULL, (CivilDate){2026, 12, 12}, 359, fixed_zone, 54);
    assert(sat.parts[1]->rest && sat.parts[2]->icon == ART_SUNRISE);
    assert(sat.districts[1].end == 510 && sat.districts[1].part->icon == ART_SUNRISE);
    assert(strcmp(sat.weekday, "SAT") == 0 && strcmp(sat.date, "12 DEC") == 0);
    assert(sat.journal == ART_JOURNAL_SAT && sat.week == 50 && sat.battery == 54);
    assert(sat.headline.kind == HEAD_UNAVAILABLE && !sat.booking_count && !sat.cue_count);
    assert(sat.feeds_missing && !sat.pulse[V9_PULSE_SAMPLES - 1] && !sat.weather.has_later);

    Frame sunday = live_frame(NULL, (CivilDate){2026, 12, 13}, 0, fixed_zone, 54);
    assert(sunday.parts[1]->rest && sunday.journal == ART_COUNT);
    assert(strcmp(sunday.journal_text, "Su") == 0);
    Frame mon = live_frame(NULL, (CivilDate){2026, 12, 14}, 359, fixed_zone, 54);
    assert(mon.districts[1].end == 420 && mon.districts[2].part->icon == ART_BIKE);
    mon = live_frame(NULL, (CivilDate){2026, 12, 14}, 360, fixed_zone, 54);
    assert(mon.parts[0]->rest && mon.parts[1]->icon == ART_SUNRISE);
    assert(mon.parts[2]->icon == ART_BIKE && mon.seam == 263);

    static const ArtId japanese[] = {
        ART_JOURNAL_SUN, ART_JOURNAL_MON, ART_JOURNAL_TUE, ART_JOURNAL_WED,
        ART_JOURNAL_THU, ART_JOURNAL_FRI, ART_JOURNAL_SAT,
    };
    for (int day = 6; day <= 12; ++day) {
        Frame frame = live_frame(NULL, (CivilDate){2026, 12, day}, 0, fixed_zone, 54);
        assert(frame.journal == japanese[day - 6]);
    }
    Frame before_anchor = live_frame(NULL, (CivilDate){2026, 11, 28}, 1439, fixed_zone, 54);
    assert(before_anchor.journal == ART_JOURNAL_SAT);
    Frame anchor = live_frame(NULL, (CivilDate){2026, 11, 29}, 0, fixed_zone, 54);
    assert(anchor.journal == ART_COUNT);

    Frame year_end = live_frame(NULL, (CivilDate){2026, 12, 31}, 1439, fixed_zone, 54);
    Frame new_year = live_frame(NULL, (CivilDate){2027, 1, 1}, 0, fixed_zone, 54);
    assert(strcmp(year_end.weekday, "THU") == 0 && strcmp(new_year.weekday, "FRI") == 0);
    assert(year_end.parts[1] == new_year.parts[1] && year_end.week == 53 && new_year.week == 53);
    Frame leap_day = live_frame(NULL, (CivilDate){2028, 2, 29}, 0, fixed_zone, 54);
    assert(strcmp(leap_day.weekday, "TUE") == 0 && strcmp(leap_day.date, "29 FEB") == 0);
    Frame unknown_zone = live_frame(NULL, (CivilDate){2028, 2, 29}, 0, (HorizonZone){0}, 54);
    assert(unknown_zone.schedule_uncertain && !unknown_zone.district_count);
    assert(unknown_zone.parts[1] == leap_day.parts[1] && unknown_zone.seam == leap_day.seam);
}

static void check_layout_settings(void) {
    DisplaySettings settings = {.journal = JOURNAL_KANJI_EVEN, .layout = V9_LAYOUT_CROSSING};
    const uint8_t v2[] = {2, JOURNAL_KANJI_EVEN, V9_LAYOUT_INVERSE_BEND};
    settings.vacation = true;
    assert(v9_settings_decode(&settings, v2, sizeof v2));
    assert(!settings.vacation && settings.layout == V9_LAYOUT_INVERSE_BEND);
    settings.layout = V9_LAYOUT_CROSSING;
    const uint8_t legacy[] = {1, JOURNAL_KANJI_ODD};
    assert(v9_settings_decode(&settings, legacy, sizeof legacy));
    assert(settings.journal == JOURNAL_KANJI_ODD && settings.layout == V9_LAYOUT_CROSSING);
    for (Layout layout = V9_LAYOUT_CROSSING; layout < V9_LAYOUT_COUNT; ++layout) {
        uint8_t bytes[V9_SETTINGS_SIZE];
        const DisplaySettings saved = {.journal = JOURNAL_KANJI_EVEN, .layout = layout, .vacation = true};
        v9_settings_encode(&saved, bytes);
        assert(bytes[0] == 3 && bytes[1] == JOURNAL_KANJI_EVEN && bytes[2] == layout);
        assert(v9_settings_decode(&settings, bytes, sizeof bytes));
        assert(settings.layout == layout && settings.journal == JOURNAL_KANJI_EVEN && settings.vacation);
        assert(!v9_settings_decode(&settings, bytes, sizeof bytes - 1));
        bytes[2] = V9_LAYOUT_COUNT;
        assert(!v9_settings_decode(&settings, bytes, sizeof bytes));
        assert(settings.layout == layout && settings.journal == JOURNAL_KANJI_EVEN && settings.vacation);
        assert(v9_settings_decode(&settings, legacy, sizeof legacy) && settings.layout == layout);
    }
}

static void check_dial_progress(void) {
    Frame before = at(0, 1319);
    assert(!before.parts[1]->rest && before.progress.part_end - before.progress.offset == 1);
    Frame bedtime = at(0, 1320);
    assert(bedtime.parts[1]->rest && bedtime.progress.part_end - bedtime.progress.offset == 8 * 60);
    assert(bedtime.progress.next_end - bedtime.progress.part_end == 150);
    Frame overnight = at(0, 1590);
    assert(overnight.progress.day == bedtime.progress.day && overnight.parts[1] == bedtime.parts[1]);
    assert(overnight.progress.part_end - overnight.progress.offset == 210);
    Frame before_wake = at(0, DAY_END - 1);
    assert(before_wake.progress.part_end - before_wake.progress.offset == 1);
    Frame wake = at(1, DAY_START);
    assert(!wake.parts[1]->rest && wake.parts[1] == before_wake.parts[2]);
    assert(wake.progress.offset == 0 && wake.progress.part_end == 150);
}

static void check_week_settings(void) {
    Profile profile = v9_default_profile;
    profile.journal_mode = JOURNAL_KANJI_EVEN;
    const struct {
        CivilDate date;
        int week;
        ArtId kanji;
    } cases[] = {
        {{2026, 12, 12}, 50, ART_JOURNAL_SAT},
        {{2026, 12, 13}, 51, ART_JOURNAL_SUN},
        {{2026, 12, 27}, 53, ART_JOURNAL_SUN},
        {{2027, 1, 2}, 53, ART_JOURNAL_SAT},
        {{2027, 1, 3}, 1, ART_JOURNAL_SUN},
        {{2027, 1, 10}, 2, ART_JOURNAL_SUN},
        {{2024, 12, 29}, 1, ART_JOURNAL_SUN},
        {{2028, 2, 29}, 9, ART_JOURNAL_TUE},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        profile.journal_mode = JOURNAL_KANJI_EVEN;
        Frame even = live_frame(&profile, cases[i].date, 0, fixed_zone, 54);
        profile.journal_mode = JOURNAL_KANJI_ODD;
        Frame odd = live_frame(&profile, cases[i].date, 0, fixed_zone, 54);
        assert(even.week == cases[i].week && odd.week == cases[i].week);
        assert(even.journal == (even.week % 2 == 0 ? cases[i].kanji : ART_COUNT));
        assert(odd.journal == (odd.week % 2 == 1 ? cases[i].kanji : ART_COUNT));
        assert(even.parts[1] == odd.parts[1]);
    }
    profile.journal_mode = (JournalMode)3;
    assert(!v9_profile_valid(&profile));
}

static void check_custom_profile(void) {
    Part parts[] = {
        {.offset = 0, .id = 41, .icon = ART_MOON, .color = COLOR_SUN},
        {.offset = 20, .id = 16, .icon = ART_CHAIR, .color = COLOR_COFFEE},
        {.offset = 60, .id = 22, .rest = true, .icon = ART_LAMP, .color = COLOR_HOME},
    };
    const Part single[] = {{.id = 1, .icon = ART_BIKE, .color = COLOR_STARS}};
    DayTemplate templates[] = {{parts, 3}, {single, 1}};
    Profile profile = {
        .version = V9_PROFILE_VERSION, .start_minute = 285,
        .templates = templates, .template_count = 2,
        .weekdays = {0, 1, 0, 0, 0, 0, 1},
        .journal_anchor = {2026, 12, 6},
    };
    assert(v9_profile_valid(&profile));
    Frame sunday = live_frame(&profile, (CivilDate){2026, 12, 6}, 284, fixed_zone, 54);
    assert(sunday.parts[1] == single && sunday.parts[0] == &parts[2] && sunday.parts[2] == parts);
    assert(sunday.journal == ART_COUNT && sunday.district_count == 4);
    assert(sunday.districts[0].end == 285 && sunday.districts[1].end == 305);
    assert(sunday.districts[2].end == 345 && sunday.districts[3].part == &parts[2]);
    assert(sunday.districts[3].end == 524);
    Frame monday = live_frame(&profile, (CivilDate){2026, 12, 7}, 285, fixed_zone, 54);
    assert(monday.parts[1] == single && monday.parts[0] == &parts[2] && monday.parts[2] == parts);
    assert(monday.seam == 263 && monday.district_count == 1);
    Frame tuesday = live_frame(&profile, (CivilDate){2026, 12, 8}, 285, fixed_zone, 54);
    assert(tuesday.parts[1] == parts && !tuesday.parts[1]->rest);
    assert(tuesday.parts[0] == single && tuesday.seam == 263);
    assert(!tuesday.parts[1]->rest && tuesday.progress.part_end == 20 && tuesday.progress.next_end == 60);
    Frame lamp_rest = live_frame(&profile, (CivilDate){2026, 12, 8}, 345, fixed_zone, 54);
    assert(lamp_rest.parts[1]->rest && lamp_rest.parts[1]->icon == ART_LAMP);
    assert(lamp_rest.progress.part_end == V9_DAY_MINUTES && lamp_rest.progress.next_end == V9_DAY_MINUTES + 20);

    profile.weekdays[1] = 2;
    assert(!v9_profile_valid(&profile));
    profile.weekdays[1] = 1;
    profile.journal_anchor.day = 7;
    assert(!v9_profile_valid(&profile));
    profile.journal_anchor.day = 6;
    templates[0].count = V9_MAX_PROFILE_PARTS + 1;
    assert(!v9_profile_valid(&profile));
    templates[0].count = 3;
    parts[2].id = parts[0].id;
    assert(!v9_profile_valid(&profile));
    parts[2].id = 22;
    parts[2].offset = parts[1].offset;
    assert(!v9_profile_valid(&profile));
    Frame fallback = live_frame(&profile, (CivilDate){2026, 12, 8}, 420, fixed_zone, 54);
    assert(fallback.parts[1]->icon == ART_BIKE && fallback.parts[1] != single);
}

static void check_dst(CivilDate date, int start, int shift) {
    // Stockholm 2026. Start one minute before 02:00 CET in spring or 03:00
    // CEST in autumn. Put a profile landmark inside the skipped/repeated hour.
    const Part parts[] = {
        {.id = 1, .icon = ART_LAMP, .color = COLOR_LAMP},
        {.id = 2, .offset = 150, .icon = ART_MOON, .color = COLOR_MOON},
        {.id = 3, .offset = 180, .icon = ART_HOME, .color = COLOR_HOME},
    };
    const DayTemplate day = {parts, 3};
    Profile profile = v9_default_profile;
    profile.start_minute = 0;
    profile.templates = &day;
    profile.template_count = 1;
    memset(profile.weekdays, 0, sizeof profile.weekdays);

    Frame frame = live_frame(&profile, date, start, (HorizonZone){true, 1, shift}, 54);
    assert(frame.districts[0].end == start + 1);
    size_t i = 0;
    for (int ahead = 0; ahead < V9_HORIZON_MINUTES; ++ahead) {
        if (start + ahead == frame.districts[i].end) ++i;
        assert(i < frame.district_count);
        int local = start + ahead + (ahead > 0 ? shift : 0);
        const Part *expected = &parts[local < 150 ? 0 : local < 180 ? 1 : 2];
        assert(frame.districts[i].part == expected);
    }
    assert(i + 1 == frame.district_count &&
           frame.districts[i].end == start + V9_HORIZON_MINUTES);
    Frame after = live_frame(&profile, date, start + 1 + shift, fixed_zone, 54);
    assert(after.parts[1] == frame.districts[1].part);
    if (shift < 0) assert(after.seam > frame.seam);
}

static void check_dense_preview(void) {
    Part parts[V9_MAX_PROFILE_PARTS];
    for (size_t i = 0; i < V9_MAX_PROFILE_PARTS; ++i) {
        parts[i] = (Part){.offset = i, .id = i + 1, .icon = ART_HOME, .color = COLOR_HOME};
    }
    const DayTemplate day = {parts, V9_MAX_PROFILE_PARTS};
    Profile profile = v9_default_profile;
    profile.start_minute = 0;
    profile.templates = &day;
    profile.template_count = 1;
    memset(profile.weekdays, 0, sizeof profile.weekdays);

    Frame frame = live_frame(&profile, (CivilDate){2026, 12, 13}, 0,
                                  (HorizonZone){true, 30, -20}, 54);
    assert(frame.district_count == V9_MAX_PROFILE_PARTS + 20);
    assert(frame.districts[29].part == &parts[29] && frame.districts[29].end == 30);
    assert(frame.districts[30].part == &parts[10] && frame.districts[30].start == 30);
    assert(frame.districts[frame.district_count - 1].end == V9_HORIZON_MINUTES);
}

static void check_agenda(void) {
    // Packet emitted by the phone at t=72000 for the four synthetic event types.
    const uint8_t bytes[] = {
        0x01, 0x04, 0xc4, 0x1c, 0x01, 0x00,
        0x02, 0x02, 0xc8, 0x18, 0x01, 0x00, 0xe4, 0x1a, 0x01, 0x00,
        0x00, 0x00, 0x7c, 0x19, 0x01, 0x00, 0x00, 0x1d, 0x01, 0x00,
        0x03, 0x03, 0xb8, 0x19, 0x01, 0x00, 0x6c, 0x1a, 0x01, 0x00,
        0x01, 0x01, 0x30, 0x1a, 0x01, 0x00, 0x30, 0x1a, 0x01, 0x00,
    };
    AgendaSnapshot snapshot = {0};
    AgendaView view;
    assert(v9_agenda_decode(&snapshot, bytes, sizeof bytes));
    assert(snapshot.count == 4 && snapshot.expires == 72900);
    assert(!v9_agenda_decode(&snapshot, bytes, sizeof bytes - 1) && snapshot.count == 4);
    Frame frame = {.minute = 1200};
    v9_agenda_apply(&frame, &snapshot, &view, 72000, gmtime);
    assert(frame.booking_count == 1 && frame.cue_count == 3 && frame.agenda_pilot);
    assert(frame.next == view.bookings && frame.next->start == 1201);
    assert(view.cues[0].kind == CUE_CHECK_IN && view.cues[0].end == 1207);
    assert(view.cues[1].kind == CUE_BUS && view.cues[1].end == 1202 && view.cues[1].departure == 1205);
    assert(view.cues[2].kind == CUE_POINT && view.cues[2].start == 1204 && view.cues[2].end == 1204);
    assert(frame.headline.cue == &view.cues[1] && frame.headline.urgent && frame.headline.minutes == 2);

    frame = (Frame){.minute = 1204};
    v9_agenda_apply(&frame, &snapshot, &view, 72240, gmtime);
    assert(frame.headline.cue->kind == CUE_POINT && frame.headline.minutes == 0);
    frame = (Frame){.minute = 1207};
    v9_agenda_apply(&frame, &snapshot, &view, 72420, gmtime);
    assert(!frame.cue_count && frame.headline.kind == HEAD_MEETING && frame.headline.remaining);
    frame = (Frame){.minute = 1215};
    v9_agenda_apply(&frame, &snapshot, &view, 72900, gmtime);
    assert(frame.agenda_stale && frame.headline.kind == HEAD_MEETING && frame.booking_count == 1);
    frame = (Frame){.minute = 1216};
    v9_agenda_apply(&frame, &snapshot, &view, 72960, gmtime);
    assert(frame.headline.kind == HEAD_NO_EVENTS && !frame.booking_count && !frame.cue_count);

    snapshot.expires = 72030;
    frame = (Frame){.minute = 1200};
    v9_agenda_apply(&frame, &snapshot, &view, 72031, gmtime);
    assert(frame.agenda_stale && frame.booking_count == 1 && frame.cue_count == 3);
    assert(frame.headline.kind == HEAD_MEETING && !frame.headline.urgent);
    assert(strcmp(frame.headline.title, "Standup") == 0);

    snapshot.count = 1;
    frame = (Frame){.minute = 1205};
    v9_agenda_apply(&frame, &snapshot, &view, 72300, gmtime);
    assert(frame.agenda_stale && frame.headline.kind == HEAD_LATER_CUE && !frame.headline.urgent);
    assert(frame.headline.remaining && frame.headline.cue->clock_minute == 1207);
    frame = (Frame){.minute = 1207};
    v9_agenda_apply(&frame, &snapshot, &view, 72420, gmtime);
    assert(frame.headline.kind == HEAD_NO_EVENTS && !frame.cue_count);

    const uint8_t fresh_empty[] = {2, 0, 0xc4, 0x1c, 0x01, 0x00};
    assert(v9_agenda_decode(&snapshot, fresh_empty, sizeof fresh_empty));
    frame = (Frame){.minute = 1200};
    v9_agenda_apply(&frame, &snapshot, &view, 72031, gmtime);
    assert(!frame.agenda_stale && frame.headline.kind == HEAD_NO_EVENTS && !frame.booking_count);
    const uint8_t revoked[] = {1, 0, 0, 0, 0, 0};
    assert(v9_agenda_decode(&snapshot, revoked, sizeof revoked) && !snapshot.count && !snapshot.expires);

    uint8_t named[] = {
        0x02, 0x01, 0xc4, 0x1c, 0x01, 0x00,
        0x00, 0x07, 0x7c, 0x19, 0x01, 0x00, 0x00, 0x1d, 0x01, 0x00,
        'M', 0xc3, 0xb6, 't', 'e', ' ', 'A',
    };
    assert(v9_agenda_decode(&snapshot, named, sizeof named));
    frame = (Frame){.minute = 1200};
    v9_agenda_apply(&frame, &snapshot, &view, 72000, gmtime);
    assert(strcmp(frame.headline.title, "Möte A") == 0 && frame.booking_count == 1);
    named[18] = 'x';
    assert(!v9_agenda_decode(&snapshot, named, sizeof named));
    assert(strcmp(snapshot.items[0].title, "Möte A") == 0);
}

static void check_free_countdown(void) {
    enum { NOW = 12 * 3600, HOUR = 3600, DAY = 24 * HOUR };
    AgendaSnapshot snapshot = {
        .expires = NOW + 600,
        .count = 3,
        .items = {
            {OCC_COMMITMENT, NOW + 3 * DAY, NOW + 3 * DAY + HOUR, "Far meeting"},
            {OCC_POINT, NOW + 6 * HOUR + HOUR / 2, NOW + 6 * HOUR + HOUR / 2, "Reminder"},
            {OCC_COMMITMENT, NOW - HOUR, NOW, "Ended meeting"},
        },
    };
    AgendaView view;
    Frame frame = {.minute = 720};
    v9_agenda_apply(&frame, &snapshot, &view, NOW, gmtime);
    assert(frame.headline.kind == HEAD_FREE && !frame.agenda_stale);
    assert(frame.agenda_free_seconds == 6 * HOUR + HOUR / 2 && !frame.booking_count && !frame.cue_count);

    uint32_t first = snapshot.items[1].start;
    frame = (Frame){.minute = (first - 4 * HOUR - 1) / 60};
    v9_agenda_apply(&frame, &snapshot, &view, first - 4 * HOUR - 1, gmtime);
    assert(frame.headline.kind == HEAD_FREE && frame.agenda_stale);
    frame = (Frame){.minute = (first - 4 * HOUR) / 60};
    v9_agenda_apply(&frame, &snapshot, &view, first - 4 * HOUR, gmtime);
    assert(frame.headline.kind == HEAD_LATER_CUE && frame.cue_count == 1 && frame.agenda_stale);

    frame = (Frame){.minute = (NOW + 7 * HOUR) / 60};
    v9_agenda_apply(&frame, &snapshot, &view, NOW + 7 * HOUR, gmtime);
    assert(frame.headline.kind == HEAD_FREE && frame.agenda_free_seconds == 3 * DAY - 7 * HOUR);

    char label[36];
    const struct { uint32_t seconds; const char *label; } rounding[] = {
        {6 * HOUR + HOUR / 2 - 1, "Free for 6h"}, {6 * HOUR + HOUR / 2, "Free for 7h"},
        {2 * DAY, "Free for 48h"}, {2 * DAY + 1, "Free for 2d"},
        {2 * DAY + 12 * HOUR, "Free for 3d"},
    };
    for (size_t i = 0; i < sizeof rounding / sizeof rounding[0]; ++i) {
        frame = (Frame){.agenda_free_seconds = rounding[i].seconds};
        v9_format_free_headline(label, sizeof label, &frame, false);
        assert(strcmp(label, rounding[i].label) == 0);
    }
}

static struct tm *utc_plus_one(const time_t *utc) {
    time_t local = *utc + 3600;
    return gmtime(&local);
}

static void check_free_tomorrow(void) {
    // Midnight on 1 January locally, one hour before midnight UTC.
    const uint32_t midnight = 1798758000;
    const uint32_t now = midnight - 2 * 3600;
    const struct { uint32_t minutes; const char *period; } cases[] = {
        {30, "morning"}, {12 * 60, "morning"}, {12 * 60 + 1, "afternoon"},
        {18 * 60 - 1, "afternoon"}, {18 * 60, "evening"},
    };
    AgendaView view;
    Frame frame;
    AgendaSnapshot snapshot = {.count = 1, .expires = midnight};
    char label[36];
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        uint32_t start = midnight + 60 * cases[i].minutes;
        snapshot.items[0] = (Occurrence){OCC_COMMITMENT, start, start + 3600, "Meeting"};
        frame = (Frame){.minute = 22 * 60};
        v9_agenda_apply(&frame, &snapshot, &view, now, utc_plus_one);
        assert(frame.headline.kind == HEAD_FREE && !frame.agenda_stale);
        assert(strcmp(frame.agenda_free_period, cases[i].period) == 0);
        assert(strcmp(frame.agenda_free_weekday, "Fri") == 0);
        if (i == 0) {
            assert(frame.booking_count == 1);
            v9_format_free_headline(label, sizeof label, &frame, false);
            assert(strcmp(label, "Free until tomorrow morning") == 0);
        }
        frame = (Frame){0};
        v9_agenda_apply(&frame, &snapshot, &view, midnight, utc_plus_one);
        assert(!frame.agenda_free_period && frame.agenda_stale);
        assert(frame.headline.kind == (i == 0 ? HEAD_MEETING : HEAD_FREE));
    }

    snapshot.expires = now;
    frame = (Frame){.minute = 22 * 60};
    v9_agenda_apply(&frame, &snapshot, &view, now, utc_plus_one);
    v9_format_free_headline(label, sizeof label, &frame, true);
    assert(strcmp(label, "Free until Fri evening*") == 0);

    snapshot.count = 2;
    snapshot.items[1] = (Occurrence){OCC_COMMITMENT, now + 60, now + 3600, "Earlier meeting"};
    frame = (Frame){.minute = 22 * 60};
    v9_agenda_apply(&frame, &snapshot, &view, now, utc_plus_one);
    assert(frame.headline.kind == HEAD_MEETING && !frame.agenda_free_period);
    frame = (Frame){.minute = 22 * 60 + 2};
    v9_agenda_apply(&frame, &snapshot, &view, now + 120, utc_plus_one);
    assert(frame.headline.kind == HEAD_MEETING && frame.headline.remaining && !frame.agenda_free_period);

    uint32_t monday = midnight + 3 * 24 * 3600;
    snapshot.count = 1;
    snapshot.expires = monday;
    snapshot.items[0].start = monday + 8 * 3600;
    snapshot.items[0].end = monday + 9 * 3600;
    frame = (Frame){.minute = 20 * 60};
    v9_agenda_apply(&frame, &snapshot, &view, monday - 4 * 3600, utc_plus_one);
    assert(frame.headline.kind == HEAD_FREE);
    v9_format_free_headline(label, sizeof label, &frame, true);
    assert(strcmp(label, "Free until Mon morning") == 0);
}

static void check_pulse(void) {
    PulseHistory history = {0};
    Frame frame = {0};
    assert(v9_pulse_prepare(&history, 1440) == 0);
    history.bpm[0] = 81;
    history.bpm[3] = 84;
    history.bpm[58] = 134;
    v9_pulse_apply(&frame, &history, 1440 * 60);
    assert(frame.pulse_bpm == 134 && frame.pulse[0] == 83 && frame.pulse[1] == 0);
    assert(frame.pulse[11] == 134 && frame.pulse[12] == 0);

    history.bpm[59] = 140;
    v9_pulse_apply(&frame, &history, 1440 * 60 + 59);
    assert(frame.pulse_bpm == 140 && frame.pulse[11] == 137 && frame.pulse[12] == 140);
    assert(v9_pulse_prepare(&history, 1441) == 54);
    assert(history.bpm[2] == 84 && history.bpm[58] == 140 && !history.bpm[59]);
    v9_pulse_apply(&frame, &history, 1441 * 60);
    assert(frame.pulse_bpm == 140 && !frame.pulse[12]);

    // Historical points continue to have the right position after a skipped tick.
    v9_pulse_apply(&frame, &history, 1455 * 60 + 1);
    assert(!frame.pulse_bpm && frame.pulse[8] == 137 && !frame.pulse[12]);
    // A long absence or a backwards clock edit rebuilds the hour.
    assert(v9_pulse_prepare(&history, 1480) == 0 && !history.bpm[58]);
    history.bpm[0] = 75;
    assert(v9_pulse_prepare(&history, 1479) == 0 && !history.bpm[0]);
    v9_pulse_apply(&frame, &(PulseHistory){0}, 1479 * 60);
    assert(!frame.pulse_bpm && !frame.pulse[0] && !frame.pulse[12]);
}

static void check_weather(void) {
    // v2, expiry 10800, temperature -1.5°C, clear before sunrise. Series begin at 3600.
    uint8_t bytes[] = {
        2, 0x30, 0x2a, 0, 0, 0xd9, 0x03, 1, 0x10, 0x0e, 0, 0,
        0xe8, 0x03, 0xe8, 0x03, 0xe8, 0x03, 0xe8, 0x03,
        0xc0, 0x03, 0xf2, 0x03, 0xff, 0xff, 0xff, 0xff,
        0x10, 0x0e, 0, 0, 1, 3, 5, 2, 1, 4, 0, 0,
        0x10, 0x0e, 0, 0, 0x20, 0x1c, 0, 0, 0x40, 0x38, 0, 0,
        0, 0, 0, 0, 0, 0, 0, 0,
    };
    WeatherSnapshot snapshot;
    assert(v9_weather_decode(&snapshot, bytes, sizeof bytes));
    Frame frame = {.minute = 1425, .headline = {.kind = HEAD_PARTIAL}};
    v9_weather_apply(&frame, &snapshot, 5400);
    // Forecast at +4h is the midpoint between -4°C and +1°C.
    assert(frame.weather.has_now && frame.weather.now == -1 && frame.weather.now_icon == ART_MOON);
    assert(frame.weather.has_later && frame.weather.later == -1);
    assert(frame.weather.underline && frame.weather.later_icon == ART_RAIN && !frame.weather.has_range);
    assert(frame.weather.wet_count == 1 && frame.weather.wet[0].start == 1455);
    assert(frame.weather.wet[0].end == 1575 && frame.headline.kind == HEAD_PARTIAL);

    bytes[34] = 0;
    bytes[35] = 4;
    assert(v9_weather_decode(&snapshot, bytes, sizeof bytes));
    v9_weather_apply(&frame, &snapshot, 5400);
    assert(frame.weather.wet_count == 2 && frame.weather.wet[0].end == 1515);
    assert(frame.weather.wet[1].start == 1575 && frame.weather.wet[1].icon == ART_SNOW);
    assert(!frame.weather.underline && frame.weather.later_icon == ART_MOON);

    bytes[36] = 4;
    bytes[22] = bytes[23] = 255;
    assert(v9_weather_decode(&snapshot, bytes, sizeof bytes));
    v9_weather_apply(&frame, &snapshot, 5400);
    assert(frame.weather.has_now && !frame.weather.has_later && frame.weather.later_icon == ART_SNOW);
    assert(frame.weather.wet[1].end == 1665 && !frame.weather.underline);

    bytes[34] = 6; // Light snow splits the band.
    bytes[36] = 6; // Light snow can still be the endpoint glyph.
    assert(v9_weather_decode(&snapshot, bytes, sizeof bytes));
    v9_weather_apply(&frame, &snapshot, 5400);
    assert(frame.weather.wet_count == 2 && frame.weather.wet[1].end == 1635);
    assert(frame.weather.later_icon == ART_RAIN && frame.weather.underline);
    bytes[7] = 3;
    assert(v9_weather_decode(&snapshot, bytes, sizeof bytes));
    v9_weather_apply(&frame, &snapshot, 5400);
    assert(frame.weather.later_icon == ART_SNOW && !frame.weather.underline);
    bytes[7] = 1;
    assert(v9_weather_decode(&snapshot, bytes, sizeof bytes));

    bytes[7] = 7;
    assert(!v9_weather_decode(&snapshot, bytes, sizeof bytes));
    assert(!v9_weather_decode(&snapshot, bytes, sizeof bytes - 1));
    v9_weather_apply(&frame, &snapshot, 10800);
    assert(frame.weather.stale && frame.weather.has_now && frame.weather.wet_count == 2);
    v9_weather_apply(&frame, &snapshot, 100000);
    assert(frame.weather.stale && frame.weather.has_now && !frame.weather.has_later && !frame.weather.wet_count);

    snapshot.expires = 0;
    v9_weather_apply(&frame, &snapshot, 100000);
    assert(!frame.weather.stale && !frame.weather.has_now && frame.weather.now_icon == ART_COUNT);

    snapshot.expires = 120000;
    snapshot.condition_start = 86400;
    snapshot.sunrise[1] = 95000;
    snapshot.sunset[1] = 118000;
    for (size_t i = 0; i < V9_WEATHER_HOURS; ++i) snapshot.conditions[i] = 1;
    v9_weather_apply(&frame, &snapshot, 87000);
    assert(frame.weather.now_icon == ART_MOON && frame.weather.later_icon == ART_SUN);
    snapshot.sunrise[1] = 0;
    v9_weather_apply(&frame, &snapshot, 87000);
    assert(frame.weather.now_icon == ART_MOON && frame.weather.later_icon == ART_COUNT);
}

static void put_u32(uint8_t *bytes, uint32_t value) {
    for (int i = 0; i < 4; ++i) bytes[i] = (uint8_t)(value >> (8 * i));
}

static void check_feedback_packets(void) {
    uint8_t bytes[27] = {3, 1};
    put_u32(bytes + 2, 100000);
    put_u32(bytes + 6, 19700101);
    put_u32(bytes + 10, 80000);
    bytes[14] = 2;
    bytes[15] = 1;
    bytes[16] = OCC_COMMITMENT;
    bytes[17] = 1;
    put_u32(bytes + 18, 61200);
    put_u32(bytes + 22, 64800);
    bytes[26] = 'A';

    AgendaSnapshot snapshot;
    assert(v9_agenda_decode(&snapshot, bytes, sizeof bytes));
    assert(!v9_agenda_decode(&snapshot, bytes, sizeof bytes - 1));
    AgendaView view;
    Frame before = {.minute = 780};
    v9_agenda_apply(&before, &snapshot, &view, 46800, gmtime);
    assert(before.later_bookings == 3 && before.calendar_available);
    Frame after = {.minute = 781};
    v9_agenda_apply(&after, &snapshot, &view, 46860, gmtime);
    assert(after.later_bookings == 2 && after.booking_count == 1);
    Frame too_close = {.minute = 1100};
    v9_agenda_apply(&too_close, &snapshot, &view, 66000, gmtime);
    assert(!too_close.later_bookings);
    snapshot.items[0].kind = OCC_POINT;
    snapshot.items[0].end = snapshot.items[0].start;
    snapshot.omitted_bookings = 0;
    snapshot.first_omitted_booking = 0;
    before = (Frame){.minute = 780};
    v9_agenda_apply(&before, &snapshot, &view, 46800, gmtime);
    assert(!before.later_bookings);

    uint8_t forecast[V9_WEATHER_PACKET_SIZE] = {3};
    put_u32(forecast + 1, 90000);
    put_u32(forecast + 44, 27000);
    put_u32(forecast + 48, 64800);
    put_u32(forecast + 52, 86400 + 28800);
    put_u32(forecast + 56, 86400 + 66000);
    put_u32(forecast + 60, 19700101);
    forecast[64] = 0x84;
    forecast[65] = 0x03; // 900 = -10 C
    forecast[66] = 0xfc;
    forecast[67] = 0x03; // 1020 = 2 C
    WeatherSnapshot weather;
    assert(v9_weather_decode(&weather, forecast, sizeof forecast));
    Frame temperatures = {0};
    v9_weather_range(&temperatures, &weather, 46800, gmtime);
    assert(temperatures.weather.has_range && temperatures.weather.min == -10 && temperatures.weather.max == 2);
    temperatures = (Frame){0};
    v9_weather_range(&temperatures, &weather, 86400, gmtime);
    assert(!temperatures.weather.has_range);
    SolarDay sun[V9_SOLAR_DAYS];
    v9_weather_solar(&weather, 86400, gmtime, sun);
    assert(sun[0].rise == 450 - 1440 && sun[0].set == 1080 - 1440);
    assert(sun[1].rise == 480 && sun[1].set == 1100);
}

static CrossingSpan find_span(const Frame *frame, ArtId icon) {
    for (size_t i = 0; i < frame->crossing_count; ++i)
        if (frame->crossing[i].part->icon == icon) return frame->crossing[i];
    assert(false);
    return (CrossingSpan){0};
}

static void check_crossing_overlap(void) {
    Part chunks[] = {
        {.id = 1, .offset = 0, .end = 120, .icon = ART_COFFEE},
        {.id = 2, .offset = 90, .end = 330, .icon = ART_SUN},
        {.id = 3, .offset = 330, .end = 1440, .icon = ART_MOON, .rest = true},
    };
    DayTemplate day = {chunks, 3};
    Profile profile = v9_default_profile;
    profile.start_minute = 480;
    profile.templates = &day;
    profile.template_count = 1;
    memset(profile.weekdays, 0, sizeof(profile.weekdays));
    const CivilDate today = {2026, 12, 14};
    SolarDay solar[V9_SOLAR_DAYS];
    for (int i = 0; i < V9_SOLAR_DAYS; ++i)
        solar[i] = (SolarDay){V9_SOLAR_MISSING, V9_SOLAR_MISSING};
    solar[1] = (SolarDay){580, 600};
    assert(v9_profile_valid(&profile));
    int last = 200;
    for (int minute = 570; minute <= 600; ++minute) {
        Frame frame = {.minute = minute};
        v9_resolve_dated_day(&frame, &profile, today, fixed_zone, solar, NULL);
        CrossingSpan coffee = find_span(&frame, ART_COFFEE);
        CrossingSpan sun = find_span(&frame, ART_SUN);
        // 30/120 and 30/240 of two 163 px patterns share one moving band.
        assert(coffee.end - sun.start == 61);
        assert(sun.start < last);
        last = sun.start;
        if (minute == 570) assert(sun.start == 100);
        if (minute == 600) assert(coffee.end == 100);
        assert(frame.solar_count[0] == 1 && frame.solar_count[1] == 1);
        assert(frame.solar_x[1][0] == coffee.end);
        if (minute == 580) assert(frame.solar_x[0][0] == 100);
        v9_resolve_day(&frame, &profile, today, fixed_zone);
        assert(!frame.solar_count[0] && !frame.solar_count[1]);
        assert(find_span(&frame, ART_SUN).start == sun.start);
        assert(find_span(&frame, ART_COFFEE).end == coffee.end);
    }
    Frame frame = {.minute = 570};
    chunks[0].end = 90;
    v9_resolve_day(&frame, &profile, today, fixed_zone);
    assert(find_span(&frame, ART_COFFEE).end == 100);
    assert(find_span(&frame, ART_SUN).start == 100);
    chunks[0].end = 150;
    v9_resolve_day(&frame, &profile, today, fixed_zone);
    assert(find_span(&frame, ART_COFFEE).end == 206);
    assert(find_span(&frame, ART_SUN).start == 100);

    // Shift the same overlap to 23:50–00:20 and cross the civil date boundary.
    chunks[0].end = 120;
    profile.start_minute = 1340;
    frame.minute = 1439;
    v9_resolve_day(&frame, &profile, today, fixed_zone);
    int before = find_span(&frame, ART_SUN).start;
    frame.minute = 0;
    v9_resolve_day(&frame, &profile, (CivilDate){2026, 12, 15}, fixed_zone);
    assert(find_span(&frame, ART_SUN).start < before);
    assert(find_span(&frame, ART_COFFEE).end > 100);
}

static void check_vacation(void) {
    SolarDay solar[] = {{450-1440, 1080-1440}, {620, 1395}, {1900, 2520},
                        {V9_SOLAR_MISSING, V9_SOLAR_MISSING}};
    VacationDays days;
    const CivilDate today = {2026, 12, 12};
    for (int minute = 0; minute < V9_DAY_MINUTES; ++minute) {
        Frame frame = {.minute = minute};
        v9_resolve_dated_day(&frame, NULL, today, fixed_zone, solar, &days);
        ArtId expected = minute < 620 || minute >= 1380 ? ART_MOON : ART_SUN;
        assert(frame.parts[1]->icon == expected);
        assert(frame.parts[1]->rest == (expected == ART_MOON));
        assert(frame.progress.offset >= frame.parts[1]->offset);
        assert(frame.progress.offset < frame.progress.part_end);
        assert(frame.district_count && frame.districts[0].part == frame.parts[1]);
        assert(frame.districts[frame.district_count-1].end == minute + V9_HORIZON_MINUTES);
        if (minute == 1395)
            assert(frame.solar_count[1] == 1 && frame.solar_x[1][0] == 100);
    }
    Frame time = {.minute = 460};
    v9_resolve_dated_day(&time, NULL, today, fixed_zone, NULL, &days);
    assert(time.parts[1]->icon == ART_SUNRISE);
    assert(strcmp(time.journal_text, "Š") == 0);
    solar[1] = (SolarDay){440, 590};
    time = (Frame){.minute = 590};
    v9_resolve_dated_day(&time, NULL, today, fixed_zone, solar, &days);
    assert(time.parts[1]->icon == ART_STARS);
}

static void check_frame_reuse(void) {
    Frame frame;
    v9_resolve(&frame, (Input){0, 808, FIXTURE_DENSE_AGENDA, NULL});
    assert(frame.booking_count && frame.pulse_bpm);
    for (int day = 12; day <= 14; ++day) {
        for (int minute = 0; minute < V9_DAY_MINUTES; ++minute) {
            v9_resolve_live(&frame, NULL, (CivilDate){2026, 12, day}, minute, fixed_zone, 54);
            assert(frame.minute == minute && frame.live_clock && frame.feeds_missing);
            assert(!frame.booking_count && !frame.cue_count && !frame.next && !frame.pulse_bpm);
            assert(frame.crossing_count && frame.district_count && frame.parts[1]);
            assert(frame.districts[frame.district_count - 1].end == minute + V9_HORIZON_MINUTES);
        }
    }
    v9_resolve(&frame, (Input){0, 808, FIXTURE_NO_FEEDS, NULL});
    assert(!frame.live_clock && !frame.booking_count && !frame.pulse_bpm);
}

int main(int argc, char **argv) {
    check_frame_reuse();
    if (argc == 2 && !strcmp(argv[1], "--live")) {
        puts("Live schedule and frame reuse checks passed for 4,320 minutes.");
        return 0;
    }
    check_feedback_packets();
    check_vacation();
    check_crossing_overlap();
    check_agenda();
    check_free_countdown();
    check_free_tomorrow();
    check_pulse();
    check_weather();
    check_live_day();
    check_week_settings();
    check_layout_settings();
    check_dial_progress();
    check_custom_profile();
    check_dst((CivilDate){2026, 3, 29}, 119, 60);
    check_dst((CivilDate){2026, 10, 25}, 179, -60);
    check_dense_preview();
    const StudyCase *first = &v9_cases[V9_DEFAULT_CASE];
    assert(strcmp(first->id, "L2") == 0 && first->day == 0 && first->minute == 808);

    Frame start = at(0, 808);
    assert(start.seam == 103);
    assert(start.parts[1]->icon == ART_BOWL && start.parts[2]->icon == ART_LAPTOP);
    assert(strcmp(start.headline.title, "Standup") == 0);
    assert(!start.headline.remaining && start.headline.minutes == 2);
    assert(at(0, 809).headline.minutes == 1);
    Frame meeting = at(0, 810);
    assert(meeting.seam - 163 == 100);
    assert(meeting.parts[0]->icon == ART_BOWL && meeting.parts[1]->icon == ART_LAPTOP);
    assert(meeting.headline.remaining && meeting.headline.minutes == 15);
    assert(at(0, 750).headline.minutes == 10);
    assert(strcmp(at(0, 825).headline.title, "Design review") == 0);
    assert(start.weather.now == 7 && start.weather.later == 2);
    assert(start.weather.min == -3 && start.weather.max == 7);
    assert(start.weather.now_icon == ART_CLOUD && start.weather.later_icon == ART_RAIN);
    assert(start.weather.underline);
    assert(start.bookings[2].start == 810 && start.bookings[2].end == 825);
    assert(v9_horizon_x(810 - 808) == 16 && v9_horizon_x(825 - 808) == 69);
    assert(v9_horizon_x(840 - 808) == 77 && v9_horizon_x(885 - 808) == 102);
    assert(v9_horizon_x(950 - 808) == 138 && v9_horizon_x(995 - 808) == 163);
    assert(v9_horizon_x(1035 - 808) == 185);
    assert(v9_horizon_x(start.weather.wet[0].start - 808) == 87);
    assert(v9_horizon_x(start.weather.wet[0].end - 808) == 156);
    assert(start.district_count == 3);
    assert(start.districts[0].part->icon == ART_BOWL && start.districts[0].start == 808);
    assert(start.districts[0].end == 810 && v9_inverse_x(start.districts[0].end - 808) == 9);
    assert(start.districts[1].part->icon == ART_LAPTOP && start.districts[1].start == 810);
    assert(start.districts[1].end == 960 && start.districts[2].part->icon == ART_HOME);
    assert(start.districts[2].end == 1048);

    assert(v9_round_quarters(at(0, 440).headline.minutes) == 9);
    assert(v9_round_quarters(at(0, 455).headline.minutes) == 8);
    assert(v9_round_quarters(at(0, 470).headline.minutes) == 7);
    assert(v9_round_quarters(at(1, 420).headline.minutes) == 16);
    assert(v9_round_quarters(67) == 4 && v9_round_quarters(68) == 5);
    assert(at(0, 780).headline.minutes == 30 && at(0, 781).headline.minutes == 29);
    assert(at(0, 855).headline.minutes == 30 && at(0, 856).headline.minutes == 29);
    assert(v9_horizon_x(15) == 68 && v9_horizon_x(16) == 69);

    assert(at(0, 419).parts[1]->icon == ART_SUNRISE);
    assert(at(0, 420).parts[1]->icon == ART_BIKE);
    assert(at(0, 420).pulse[V9_PULSE_SAMPLES - 1] == 128 && at(0, 420).pulse_bpm == 128);
    assert(at(0, 644).weather.now < at(0, 644).weather.later);
    assert(at(0, 645).weather.now == at(0, 645).weather.later);
    assert(at(0, 646).weather.now > at(0, 646).weather.later);
    assert(at(0, 875).weather.now_icon == ART_RAIN);
    Frame snow = at(1, 690);
    assert(snow.weather.now_icon == ART_SNOW);
    assert(strcmp(snow.headline.title, "Meet Sam") == 0 && snow.headline.minutes == 15);
    assert(strcmp(snow.next->title, "Pick up bike") == 0);
    assert(v9_horizon_x(snow.next->start - snow.minute) == 153);
    assert(v9_horizon_x(snow.next->end - snow.minute) == 175);

    assert(!at(0, 1029).headline.urgent && at(0, 1030).headline.urgent);
    Frame leave = at(0, 1033);
    assert(leave.headline.minutes == 2 && leave.headline.cue->departure == 1038);
    assert(at(0, 1035).headline.kind == HEAD_ACTION);
    assert(at(0, 1035).headline.minutes == 0);
    assert(at(0, 1036).headline.kind == HEAD_LATER_CUE);
    Frame cleared = fixture_frame((Input){0, 1033, FIXTURE_V9, leave.headline.cue});
    assert(cleared.headline.kind == HEAD_LATER_CUE && cleared.headline.cue->kind == CUE_CHECK_IN);
    Frame later_cue = fixture_frame((Input){0, 1250, FIXTURE_V9, leave.headline.cue});
    assert(later_cue.headline.kind == HEAD_ACTION && later_cue.headline.cue->kind == CUE_CHECK_IN);
    assert(at(1, 619).headline.urgent && at(1, 624).headline.minutes == 0);
    assert(strcmp(at(1, 625).headline.title, "Meet Sam") == 0);

    Frame overnight = at(0, 1590);
    assert(strcmp(overnight.weekday, "SAT") == 0 && overnight.parts[1]->icon == ART_MOON);
    assert(overnight.minute_of_day == 150);
    Frame sunday = at(1, 1440);
    assert(sunday.week == 51);
    assert(sunday.weather.now == -8 && sunday.weather.later == -10);
    assert(sunday.weather.min == -10 && sunday.weather.max == 2);
    assert(at(1, DAY_START).parts[1]->icon == ART_SUNRISE);
    Frame missing = fixture_frame((Input){0, 808, FIXTURE_NO_FEEDS, NULL});
    assert(missing.seam == start.seam && missing.parts[1] == start.parts[1]);
    assert(missing.headline.kind == HEAD_UNAVAILABLE && !missing.booking_count);
    assert(at(1, 435).headline.kind == HEAD_MEETING);
    assert(at(0, 1799).headline.kind == HEAD_FREE);

    Frame empty = fixture_frame((Input){0, 808, FIXTURE_EMPTY, NULL});
    Frame partial = fixture_frame((Input){0, 808, FIXTURE_PARTIAL, NULL});
    assert(!empty.booking_count && !partial.booking_count);
    assert(empty.headline.kind == HEAD_FREE && partial.headline.kind == HEAD_PARTIAL);
    assert(empty.weather.has_later && partial.weather.has_later);
    assert(empty.pulse[V9_PULSE_SAMPLES - 1] && partial.pulse[V9_PULSE_SAMPLES - 1]);
    Frame no_forecast = fixture_frame((Input){0, 808, FIXTURE_MISSING_FORECAST, NULL});
    assert(no_forecast.headline.kind == HEAD_MEETING && no_forecast.headline.minutes == 2);
    assert(!no_forecast.weather.has_later && !no_forecast.weather.underline);
    assert(no_forecast.weather.wet_count == 0);
    assert(no_forecast.weather.now == 7 && !no_forecast.pulse[V9_PULSE_SAMPLES - 1]);
    Frame extreme = fixture_frame((Input){0, 808, FIXTURE_EXTREME_TEMPERATURES, NULL});
    assert(extreme.weather.now == -24 && extreme.weather.later == 38 && extreme.weather.has_later);
    Frame dense = fixture_frame((Input){0, 808, FIXTURE_DENSE_AGENDA, NULL});
    assert(dense.booking_count == 4 && dense.bookings[0].start == dense.bookings[2].start);
    assert(strcmp(dense.headline.title, dense.bookings[0].title) == 0);
    assert(dense.headline.minutes == 2 && !dense.headline.remaining);
    Frame ongoing = fixture_frame((Input){0, 810, FIXTURE_DENSE_AGENDA, NULL});
    assert(ongoing.headline.minutes == 15 && ongoing.headline.remaining);
    for (size_t i = 0; i < v9_case_count; ++i) {
        const StudyCase *fixture = &v9_cases[i];
        Frame frame = fixture_frame((Input){fixture->day, fixture->minute, fixture->variant, NULL});
        assert(frame.headline.title && frame.minute_of_day == fixture->minute % 1440);
    }

    assert(v9_ridge_y(0) == 83 && v9_ridge_y(100) == 66 && v9_ridge_y(200) == 83);
    assert(v9_horizon_x(-100) == 8 && v9_horizon_x(240) == 192 && v9_horizon_x(700) == 192);
    assert(v9_inverse_x(-100) == 0 && v9_inverse_x(0) == 0 && v9_inverse_x(15) == 67);
    assert(v9_inverse_x(240) == V9_WIDTH && v9_inverse_x(700) == V9_WIDTH);
    assert(v9_bend_y(0, 0) == 58 && v9_bend_y(0, 100) == 152);
    assert(v9_bend_y(100, 0) == 75 && v9_bend_y(100, 100) == 137);
    assert(v9_bend_y(V9_WIDTH, 0) == 125 && v9_bend_y(V9_WIDTH, 100) == 155);
    TemperatureScale scale = v9_temperature_scale(&start.weather);
    assert(scale.min == -7 && scale.max == 9);
    assert(v9_track_temp_x(-5, scale, 54, 146) == 66);
    assert(v9_track_temp_x(0, scale, 54, 146) == 94);
    assert(v9_track_temp_x(5, scale, 54, 146) == 123);
    assert(v9_track_temp_x(start.weather.min, scale, 54, 146) == 77);
    assert(v9_track_temp_x(start.weather.max, scale, 54, 146) == 135);
    scale = v9_temperature_scale(&extreme.weather);
    assert(scale.min < -24 && scale.max > 38);
    scale = v9_temperature_scale(&(Weather){.has_range = true, .min = 20, .max = 24,
                                           .has_later = true, .later = 27});
    assert(scale.min < -5 && scale.max > 27);
    scale = v9_temperature_scale(&(Weather){.has_range = true, .min = -16, .max = -12,
                                           .has_now = true, .now = -18});
    assert(scale.min < -18 && scale.max > 5);
    scale = v9_temperature_scale(&(Weather){.min = -20, .max = 20});
    assert(scale.min == -6 && scale.max == 6);
    for (int day = 0; day <= 1; ++day) {
        for (int minute = DAY_START; minute < DAY_END; ++minute) {
            Frame frame = at(day, minute);
            assert(frame.parts[1]->offset <= minute - DAY_START && frame.seam >= 100 && frame.seam <= 263);
            assert(frame.progress.offset >= frame.parts[1]->offset &&
                   frame.progress.offset < frame.progress.part_end && frame.progress.part_end < frame.progress.next_end);
            assert(frame.headline.title && frame.headline.minutes >= 0);
            assert(frame.weather.now_icon < ART_COUNT && frame.weather.later_icon < ART_COUNT);
            assert(frame.district_count > 0 && frame.districts[0].part == frame.parts[1]);
            int cursor = minute;
            for (size_t i = 0; i < frame.district_count; ++i) {
                DistrictSpan span = frame.districts[i];
                assert(span.start == cursor && span.start < span.end);
                assert(v9_inverse_x(span.start - minute) <= v9_inverse_x(span.end - minute));
                cursor = span.end;
            }
            assert(cursor == minute + V9_HORIZON_MINUTES);
        }
    }
    puts("V9 agenda, pulse, weather, date, profile, DST, and geometry checks passed, including all 2,880 fixture minutes.");
}
