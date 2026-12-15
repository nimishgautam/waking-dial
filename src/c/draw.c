#include "draw.h"
#include "agenda_palette.h"

#include <stdio.h>
#include <stdlib.h>

enum {
    INK = 0x000000, PAPER = 0xffffff, DIM = 0xaaaaaa,
    ORANGE = 0xffaa55, SKY = 0x55ffff, PULSE = 0xff5555, BADGE = 0xaa5555,
    TRACK = 0x555555, FAR = 0xaaaaff,
};

typedef struct {
    uint32_t ground;
    bool light_ink;
} Swatch;

static const Swatch district_palette[COLOR_COUNT] = {
    [COLOR_SUNRISE] = DISTRICT_SUNRISE,
    [COLOR_BIKE] = DISTRICT_BIKE,
    [COLOR_PLAN] = DISTRICT_PLAN,
    [COLOR_BOWL] = DISTRICT_BOWL,
    [COLOR_LAPTOP] = DISTRICT_LAPTOP,
    [COLOR_HOME] = DISTRICT_HOME,
    [COLOR_LAMP] = DISTRICT_LAMP,
    [COLOR_MOON] = DISTRICT_MOON,
    [COLOR_COFFEE] = DISTRICT_COFFEE,
    [COLOR_SUN] = DISTRICT_SUN,
    [COLOR_PACK] = DISTRICT_PACK,
    [COLOR_CHAIR] = DISTRICT_CHAIR,
    [COLOR_STARS] = DISTRICT_STARS,
};

static uint32_t contrasting_ink(uint32_t color) {
    unsigned brightness = ((color >> 16) & 255) * 299 +
                          ((color >> 8) & 255) * 587 + (color & 255) * 114;
    return brightness >= 128000 ? INK : PAPER;
}

static Swatch district_swatch(const Part *part) {
    return district_palette[part->color];
}

typedef struct {
    uint8_t y;
    uint8_t x;
    uint8_t run_and_role;
} Span;

typedef struct {
    const Span *spans;
    uint16_t count;
    uint8_t size;
} ArtMask;

#define MASK(rows, size) {rows, sizeof(rows) / sizeof((rows)[0]), size}
#include "art_data.h"

static void fill(GContext *ctx, int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    graphics_context_set_fill_color(ctx, GColorFromHEX(color));
    graphics_fill_rect(ctx, GRect(x, y, w, h), 0, GCornerNone);
}

static void line(GContext *ctx, int x, int y, int x2, int y2, uint32_t color) {
    graphics_context_set_stroke_color(ctx, GColorFromHEX(color));
    graphics_draw_line(ctx, GPoint(x, y), GPoint(x2, y2));
}

static void dot(GContext *ctx, int x, int y, int radius, uint32_t color) {
    graphics_context_set_fill_color(ctx, GColorFromHEX(color));
    graphics_fill_circle(ctx, GPoint(x, y), radius);
}

static void ring(GContext *ctx, int x, int y, int radius, uint32_t color) {
    graphics_context_set_stroke_color(ctx, GColorFromHEX(color));
    graphics_draw_circle(ctx, GPoint(x, y), radius);
}

static void text(GContext *ctx, const char *value, const char *font, int x, int y,
                 int width, int height, GTextAlignment align, uint32_t color) {
    if (width <= 0) return;
    graphics_context_set_text_color(ctx, GColorFromHEX(color));
    graphics_draw_text(ctx, value, fonts_get_system_font(font), GRect(x, y, width, height),
                       GTextOverflowModeTrailingEllipsis, align, NULL);
}

static int text_width(const char *value, const char *font) {
    return graphics_text_layout_get_content_size(value, fonts_get_system_font(font),
             GRect(0, 0, 2 * V9_WIDTH, 24), GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft).w;
}

static void art(GContext *ctx, ArtId id, int x, int y, int size,
                uint32_t ink, uint32_t highlight, uint32_t cutout) {
    if ((unsigned)id >= ART_COUNT) return;
    const ArtMask *mask = &masks[id][size >= 24];
    uint32_t colors[] = {0, ink, highlight, cutout};
    x -= size / 2;
    y -= size / 2;
    for (size_t i = 0; i < mask->count; ++i) {
        const Span *span = &mask->spans[i];
        int y1 = (span->y * size + mask->size / 2) / mask->size;
        int y2 = ((span->y + 1) * size + mask->size / 2) / mask->size;
        int x1 = (span->x * size + mask->size / 2) / mask->size;
        int length = span->run_and_role & 63;
        int x2 = ((span->x + length) * size + mask->size / 2) / mask->size;
        fill(ctx, x + x1, y + y1, x2 - x1, y2 - y1, colors[span->run_and_role >> 6]);
    }
}

static void clock_face(GContext *ctx, const Frame *frame, int top, const char *font) {
    char value[12];
    v9_format_clock(value, sizeof value, frame->minute_of_day);
    text(ctx, value, font, 38, top, 124, 40, GTextAlignmentCenter, PAPER);
}

static void battery_meter(GContext *ctx, int x, int y, int percent) {
    fill(ctx, x, y, 19, 7, DIM);
    fill(ctx, x + 19, y + 2, 2, 3, DIM);
    fill(ctx, x + 1, y + 1, 17, 5, INK);
    fill(ctx, x + 2, y + 2, 16 * percent / 100, 3, DIM);
}

static void date_badge(GContext *ctx, const Frame *frame, bool high_contrast) {
    char value[12];
    const char *font = FONT_KEY_GOTHIC_14_BOLD;
    text(ctx, frame->weekday, font, 9, 3, 37, 17, GTextAlignmentLeft, PAPER);
    text(ctx, frame->date, FONT_KEY_GOTHIC_14, 9, 17, 42, 17, GTextAlignmentLeft, DIM);
    uint32_t badge_ink = high_contrast ? INK : PAPER;
    uint32_t badge_fill = high_contrast ? PAPER : BADGE;
    dot(ctx, 178, 17, 13, high_contrast ? 0xaa0000 : BADGE);
    if (high_contrast) dot(ctx, 178, 17, 11, badge_fill);
    if (frame->journal < ART_COUNT) {
        art(ctx, frame->journal, 178, 17, high_contrast ? 20 : 16,
            badge_ink, badge_ink, badge_fill);
    } else if (frame->journal_text[0] == (char)0xc5 && frame->journal_text[1] == (char)0xa0) {
        art(ctx, ART_LATIN_SAT, 178, 17, 18, badge_ink, badge_ink, badge_fill);
    } else {
        text(ctx, frame->journal_text, FONT_KEY_GOTHIC_18_BOLD, 165, 5, 26, 22,
             GTextAlignmentCenter, badge_ink);
    }
    if (!frame->live_clock || frame->agenda_pilot) {
        const char *format = frame->live_clock && frame->schedule_uncertain ? "%d TZ?" : "%d";
        snprintf(value, sizeof value, format, frame->week);
        text(ctx, value, font, 155, 30, 46, 17, GTextAlignmentCenter, PAPER);
    } else if (frame->schedule_uncertain) {
        text(ctx, "TZ?", font, 153, 30, 47, 17, GTextAlignmentCenter, DIM);
    } else {
        text(ctx, "TRIAL", font, 153, 30, 47, 17,
             GTextAlignmentCenter, DIM);
    }
}

static void pulse_trace(GContext *ctx, const Frame *frame, bool compact) {
    char value[12];
    int heart_x = compact ? 14 : 68;
    int heart_y = compact ? 144 : 46;
    art(ctx, ART_HEART, heart_x, heart_y, 12, PULSE, PULSE, INK);
    if (frame->pulse_bpm) snprintf(value, sizeof value, "%d", frame->pulse_bpm);
    text(ctx, frame->pulse_bpm ? value : "--", FONT_KEY_GOTHIC_14_BOLD,
         heart_x + 8, heart_y - 9, 28, 17, GTextAlignmentLeft,
         frame->pulse_bpm ? PAPER : DIM);
    // Five-minute bins can be sparse at the watch's default sampling rate.
    enum { MAX_TRACE_STEP = 3 };
    int start_x = compact ? 8 : 105;
    int step = compact ? 2 : 3;
    int base_y = compact ? 132 : 52;
    int last_index = -1;
    int last_y = 0;
    for (int i = 0; i < V9_PULSE_SAMPLES; ++i) {
        int bpm = frame->pulse[i];
        if (!bpm) continue;
        int y = v9_clamp(base_y - (bpm - 50) * 23 / 100, base_y - 12, base_y);
        int x = start_x + i * step;
        if (last_index >= 0 && i - last_index <= MAX_TRACE_STEP) {
            line(ctx, start_x + last_index * step, last_y, x, y, PULSE);
        }
        if (i == V9_PULSE_SAMPLES - 1) dot(ctx, x, y, 1, PAPER);
        else fill(ctx, x, y, 1, 1, PULSE);
        last_index = i;
        last_y = y;
    }
}

static void solar_marks(GContext *ctx, const Frame *frame, bool ridge) {
    if (!frame->solar_count[0] && !frame->solar_count[1]) return;
    bool occupied[V9_WIDTH] = {false};
    // Draw the marks nearest the pointer first when there is too little space for both.
    for (int distance = 0; distance <= 100; ++distance) {
        for (int kind = 0; kind < 2; ++kind) {
            for (size_t i = 0; i < frame->solar_count[kind]; ++i) {
                int x = frame->solar_x[kind][i];
                if (abs(x - 100) != distance || occupied[x]) continue;
                for (int k = v9_clamp(x - 8, 0, 199); k <= v9_clamp(x + 8, 0, 199); ++k)
                    occupied[k] = true;
                int y = ridge ? v9_ridge_y(x) + 2 : 151;
                dot(ctx, x, y, 4, INK);
                dot(ctx, x, y, 3, PAPER);
                if (!kind) dot(ctx, x, y, 1, INK);
            }
        }
    }
}

static void crossing_district(GContext *ctx, const Frame *frame, RenderOptions options) {
    static const uint8_t dither[] = {0, 5, 2, 7, 4, 1, 6, 3};
    int covered = -12;
    for (size_t i = 0; i < frame->crossing_count; ++i) {
        CrossingSpan span = frame->crossing[i];
        Swatch swatch = district_swatch(span.part);
        int shared_end = covered < span.end ? covered : span.end;
        int overlap = shared_end - span.start;
        int left = 100;
        for (int y = 66; y < 156; ++y) {
            while (left > 0 && v9_ridge_y(left - 1) <= y) --left;
            int right = V9_WIDTH - left;
            int row = (y - 65) / 4;
            int k = row * 4 + 10;
            int back = 101 - k;
            int shift = (10 * back * back - 36 * back * k + 9 * k * k) / 10201;
            int start = span.start + shift;
            int solid = v9_clamp(start + (overlap > 0 ? overlap : 0), left, right);
            int end = v9_clamp(span.end + shift, left, right);
            fill(ctx, solid, y, end - solid, 1, swatch.ground);
            // Anchor the hash cells to the moving start, including when clipped.
            if (overlap <= 0 || start >= right || start + overlap <= left) continue;
            int first = left > start ? (left - start) / 2 : 0;
            for (int j = first; 2*j < overlap && start + 2*j < right; ++j) {
                int threshold = dither[(j + row * 3) % 8];
                if ((2*j + 1) * 8 <= threshold * overlap) continue;
                int x = start + 2*j;
                int from = v9_clamp(x, left, right);
                int to = v9_clamp(x + 2, left, solid);
                fill(ctx, from, y, to - from, 1, swatch.ground);
            }
        }
        if (span.end > covered) covered = span.end;
    }

    covered = -12;
    for (size_t i = 0; i < frame->crossing_count; ++i) {
        CrossingSpan span = frame->crossing[i];
        Swatch swatch = district_swatch(span.part);
        int start = span.start > covered ? span.start : covered;
        if (span.end > covered) covered = span.end;
        int end = span.end;
        if (i + 1 < frame->crossing_count && frame->crossing[i+1].start < end)
            end = frame->crossing[i+1].start;
        int begin = v9_clamp(start, 0, V9_WIDTH);
        int width = v9_clamp(end, 0, V9_WIDTH) - begin;
        uint32_t ink = swatch.light_ink ? PAPER : INK;
        if (width < 23) {
            if (span.part != frame->parts[1] || span.start > 100 || span.end < 100) continue;
            int center = v9_clamp((span.start + span.end) / 2, 13, V9_WIDTH - 13);
            uint32_t ground = swatch.light_ink ? INK : PAPER;
            dot(ctx, center, 114, 12, ground);
            art(ctx, span.part->icon, center, 114, 18, ink, ground, ground);
            continue;
        }
        uint32_t detail = swatch.light_ink ? INK : PAPER;
        art(ctx, span.part->icon, begin + width / 2, 114, v9_clamp(width - 15, 14, 62),
            ink, detail, swatch.ground);
    }
    if (!options.solar_hidden) solar_marks(ctx, frame, options.solar_ridge);
    // Ink outline separates the fixed pointer from the moving ridge.
    for (int y = 55; y <= 71; ++y) {
        int half = (72 - y) * 10 / 17;
        fill(ctx, 100 - half, y, 2 * half + 1, 1, INK);
        if (y >= 57 && y <= 67 && half > 1) {
            fill(ctx, 102 - half, y, 2 * half - 3, 1, PAPER);
        }
    }
}

static GRect dial_circle(int radius) {
    return GRect(100 - radius, 81 - radius, 2 * radius, 2 * radius);
}

static void dial_arc(GContext *ctx, int start, int end, int radius, int thickness, uint32_t color) {
    if (end <= start) return;
    graphics_context_set_fill_color(ctx, GColorFromHEX(color));
    graphics_fill_radial(ctx, dial_circle(radius), GOvalScaleModeFitCircle, thickness, start, end);
}

static GPoint dial_point(int angle, int radius) {
    return gpoint_from_polar(dial_circle(radius), GOvalScaleModeFitCircle, angle);
}

static void dial_segment(GContext *ctx, const Part *part, int start, int end, Swatch swatch) {
    int sweep = end - start;
    int gap = v9_clamp(sweep / 4, 0, DEG_TO_TRIGANGLE(1));
    dial_arc(ctx, start + gap, end - gap, 73, 19, swatch.ground);
    int size = v9_clamp((sweep - 2 * gap) * 360 / TRIG_MAX_ANGLE - 2, 0, 16);
    if (size >= 9) {
        GPoint center = dial_point(start + sweep / 2, 63);
        art(ctx, part->icon, center.x, center.y, size, swatch.light_ink ? PAPER : INK, PAPER, swatch.ground);
    }
}

static void waking_dial(GContext *ctx, const Frame *frame) {
    const DayProgress *progress = &frame->progress;
    const Part *current = frame->parts[1];
    Swatch swatch = district_swatch(current);
    int bead_angle;
    int bead_radius;
    if (current->rest) {
        int bottom = DEG_TO_TRIGANGLE(180);
        int span = progress->next_end - current->offset;
        int wake_angle = bottom + TRIG_MAX_ANGLE * (progress->part_end - current->offset) / span;
        bead_angle = bottom + TRIG_MAX_ANGLE * (progress->offset - current->offset) / span;
        bead_radius = 63;
        int gap = DEG_TO_TRIGANGLE(1);
        dial_arc(ctx, bottom + gap, wake_angle - gap, 73, 19, swatch.ground);
        dial_arc(ctx, bottom + gap, bead_angle, 73, 19, FAR);
        const Part *next = frame->parts[2];
        dial_segment(ctx, next, wake_angle, bottom + TRIG_MAX_ANGLE, district_swatch(next));
        for (int minute = current->offset + 60; minute < progress->part_end; minute += 60) {
            int angle = bottom + TRIG_MAX_ANGLE * (minute - current->offset) / span;
            GPoint inner = dial_point(angle, 68);
            GPoint outer = dial_point(angle, 73);
            uint32_t ink = swatch.light_ink && minute >= progress->offset ? PAPER : INK;
            line(ctx, inner.x, inner.y, outer.x, outer.y, ink);
        }
    } else {
        const DayTemplate *day = progress->day;
        size_t count = day->count;
        const Part *last = &day->parts[count - 1];
        int limit = progress->day_end;
        int origin = DEG_TO_TRIGANGLE(180);
        int sweep = TRIG_MAX_ANGLE;
        if (last->rest) {
            limit = last->offset;
            origin = DEG_TO_TRIGANGLE(198);
            sweep = DEG_TO_TRIGANGLE(324);
            --count;
            art(ctx, last->icon, 100, 144, 16, FAR, PAPER, INK);
            line(ctx, 82, 149, 86, 138, DIM);
            line(ctx, 114, 149, 118, 138, DIM);
        }
        for (size_t i = 0; i < count; ++i) {
            const Part *part = &day->parts[i];
            int start = origin + sweep * part->offset / limit;
            int end = i + 1 == count ? origin + sweep : origin + sweep * day->parts[i + 1].offset / limit;
            dial_segment(ctx, part, start, end, district_swatch(part));
        }
        dial_arc(ctx, origin + sweep * current->offset / limit, origin + sweep * progress->part_end / limit,
                 51, 2, swatch.ground);
        bead_angle = origin + sweep * progress->offset / limit;
        bead_radius = 53;
    }

    GPoint bead = dial_point(bead_angle, bead_radius);
    dot(ctx, bead.x, bead.y, 7, INK);
    dot(ctx, bead.x, bead.y, 5, PAPER);
    dot(ctx, bead.x, bead.y, 2, INK);
    art(ctx, current->icon, 100, 54, 25, current->rest || swatch.light_ink ? PAPER : swatch.ground, FAR, INK);
    clock_face(ctx, frame, 62, FONT_KEY_GOTHIC_28_BOLD);

}

static void hour_mark(GContext *ctx, int x, int y, int hours, uint32_t color) {
    if (hours == 1) {
        dot(ctx, x, y, 6, color);
    } else if (hours > 1) {
        dot(ctx, x, y, 2, color);
        ring(ctx, x, y, hours == 2 ? 6 : 5, color);
        if (hours == 3) ring(ctx, x, y, 8, color);
    }
}

static int countdown_marks(GContext *ctx, int y, int minutes, uint32_t color) {
    int quarters = v9_round_quarters(minutes);
    int extra = (quarters - 1) / 4;
    int last = quarters - 4 * extra;
    hour_mark(ctx, 166, y, extra, color);
    if (last == 4) {
        hour_mark(ctx, 185, y, 1, color);
    } else {
        graphics_context_set_fill_color(ctx, GColorFromHEX(color));
        graphics_fill_radial(ctx, GRect(179, y - 6, 13, 13), GOvalScaleModeFitCircle,
                             7, 0, last * TRIG_MAX_ANGLE / 4);
        ring(ctx, 185, y, 6, color);
    }
    return extra ? 153 : 173;
}

static void headline(GContext *ctx, const Frame *frame, int top, bool exact) {
    const Headline *head = &frame->headline;
    bool stale = frame->agenda_stale;
    const char *mark = stale ? "*" : "";
    char left[36];
    char right[28];
    char value[16];
    const char *title = head->title;
    const char *font = FONT_KEY_GOTHIC_18_BOLD;
    const char *right_font = font;
    int edge = 192;
    uint32_t color = PAPER;
    bool use_countdown = head->kind == HEAD_MEETING ||
                         (head->kind == HEAD_ACTION && head->minutes > 0);
    uint32_t title_color = head->urgent ? INK : PAPER;
    if (head->kind == HEAD_ACTION) color = ORANGE;
    if (head->kind == HEAD_FREE || head->kind == HEAD_LATER_CUE ||
        head->kind == HEAD_UNAVAILABLE || head->kind == HEAD_PARTIAL) color = DIM;
    if (head->urgent) color = INK;
    fill(ctx, 0, top, V9_WIDTH, 25, head->urgent ? ORANGE : INK);
    if (frame->agenda_pilot && head->kind == HEAD_FREE) {
        v9_format_free_headline(left, sizeof left, frame, false);
        if (frame->agenda_free_period && text_width(left, font) > V9_WIDTH - 16) {
            v9_format_free_headline(left, sizeof left, frame, true);
        }
        text(ctx, left, font, 8, top + 1, V9_WIDTH - 16, 21, GTextAlignmentLeft, PAPER);
        return;
    }
    if (head->kind == HEAD_NO_EVENTS) {
        snprintf(left, sizeof left, "%s%s", title, mark);
        text(ctx, left, font, 8, top + 1, V9_WIDTH - 16, 21, GTextAlignmentLeft, PAPER);
        return;
    }
    if (stale && head->kind == HEAD_MEETING) {
        v9_format_duration(value, sizeof value, head->minutes);
        right_font = FONT_KEY_GOTHIC_14_BOLD;
        snprintf(right, sizeof right, head->remaining ? "%s left*" : "in %s*", value);
    } else if (stale && head->kind == HEAD_LATER_CUE) {
        v9_format_clock(value, sizeof value, head->cue->clock_minute);
        right_font = FONT_KEY_GOTHIC_14_BOLD;
        const char *verb = head->cue->kind == CUE_BUS ? "by" :
                           head->cue->kind == CUE_POINT ? "due" : head->remaining ? "closes" : "opens";
        snprintf(right, sizeof right, "%s %.5s*", verb, value);
    } else if (head->kind == HEAD_ACTION && head->cue->kind == CUE_BUS) {
        if (head->minutes) {
            snprintf(left, sizeof left, "Leave in %dm", head->minutes);
        } else {
            snprintf(left, sizeof left, "Leave now");
        }
        title = left;
        v9_format_clock(value, sizeof value, head->cue->departure);
        if (frame->agenda_pilot) snprintf(right, sizeof right, "Dep %s", value);
        else snprintf(right, sizeof right, "%s  %s", head->title, value);
    } else if (use_countdown) {
        if (!exact && head->minutes >= 30) {
            edge = countdown_marks(ctx, top + 13, head->minutes, color);
            right_font = FONT_KEY_GOTHIC_14_BOLD;
            snprintf(right, sizeof right, "%s", head->remaining ? "left" : "in");
        } else {
            v9_format_duration(value, sizeof value, head->minutes);
            snprintf(right, sizeof right, head->remaining ? "%s left" : "in %s", value);
        }
    } else if (head->kind == HEAD_ACTION) {
        snprintf(right, sizeof right, "%s", head->cue->kind == CUE_POINT ? "now" : "Closes now");
    } else if (head->kind == HEAD_LATER_CUE) {
        v9_format_clock(value, sizeof value, head->cue->clock_minute);
        const char *verb = head->cue->kind == CUE_BUS ? "leave" :
                           head->cue->kind == CUE_POINT ? "due" : "opens";
        snprintf(right, sizeof right, "%s %s", verb, value);
    } else if (head->kind == HEAD_PARTIAL) {
        snprintf(right, sizeof right, "partial");
    } else {
        snprintf(right, sizeof right, "%s", head->kind == HEAD_FREE ? "next 4h" : "unavailable");
    }
    int reserved = text_width(right, right_font) + 2;
    int right_y = top + (edge < 192 ? 4 : 1);
    text(ctx, right, right_font, edge - reserved, right_y, reserved, 23, GTextAlignmentRight, color);
    text(ctx, title, font, 8, top + 1, edge - reserved - 14, 21, GTextAlignmentLeft, title_color);
}

static void diamond(GContext *ctx, int x, int y, int radius) {
    for (int offset = -radius; offset <= radius; ++offset) {
        int w = radius - abs(offset);
        fill(ctx, x - w, y + offset, 2 * w + 1, 1, AGENDA_DEPARTURE);
    }
}

static int linear_x(int ahead, int edge) {
    if (ahead <= 15) return v9_horizon_x(ahead);
    if (ahead >= V9_HORIZON_MINUTES) return edge;
    int x = 68 + ((edge - 68) * (ahead - 15) + 112) / 225;
    return v9_clamp(x, 68, edge - 1);
}

static int corner_width(int ahead) {
    return v9_clamp(4 - ahead / 6, 1, 4);
}

static void linear_booking(GContext *ctx, const Booking *meeting, int minute, int edge) {
    int start = meeting->start - minute;
    int end = meeting->end - minute;
    int left = linear_x(start, edge), right = linear_x(end, edge);
    if (right <= left) return;
    int cap_limit = (right - left) / 2;
    int start_cap = start < 0 ? 0 : v9_clamp(corner_width(start), 0, cap_limit);
    int end_cap = end > V9_HORIZON_MINUTES ? 0 : v9_clamp(corner_width(end), 0, cap_limit);
    for (int x = left; x < right; ++x) {
        int half = x < 68 ? 5 : 3;
        int inset = v9_clamp(start_cap - (x - left), 0, 2);
        int end_inset = v9_clamp(end_cap - (right - 1 - x), 0, 2);
        if (end_inset > inset) inset = end_inset;
        fill(ctx, x, 189 - half + inset, 1, 2 * (half - inset),
             start <= 15 ? AGENDA_NEAR : AGENDA_FAR);
    }
}

static int overflow_edge(GContext *ctx, const Frame *frame, bool bend) {
    if (!frame->later_bookings) return 192;
    const char *font = FONT_KEY_GOTHIC_14_BOLD;
    char count[12];
    snprintf(count, sizeof count, "+%u", frame->later_bookings);
    int width = text_width(count, font) + 2;
    text(ctx, count, font, 196 - width, bend ? 93 : 180, width, 18,
         GTextAlignmentRight, PAPER);
    return 196 - width - 8;
}

static void linear_agenda(GContext *ctx, const Frame *frame, int edge) {
    int minute = frame->minute;
    fill(ctx, 8, 187, edge - 8, 4, TRACK);
    for (size_t i = 0; i < frame->booking_count; ++i)
        linear_booking(ctx, &frame->bookings[i], minute, edge);
    fill(ctx, 67, 182, 2, 14, PAPER);
    if (frame->next && frame->next->start - minute <= 15) {
        int x = linear_x(frame->next->start - minute, edge);
        for (int i = 0; i < 4; ++i) fill(ctx, x - 4 + i, 181 + i, 8 - 2 * i, 1, PAPER);
        fill(ctx, x - 1, 185, 2, 9, PAPER);
    }
    for (size_t i = 0; i < frame->cue_count; ++i) {
        const Cue *cue = &frame->cues[i];
        if (cue->end < minute || cue == frame->cleared_cue) continue;
        int r = linear_x(cue->end - minute, edge);
        if (cue->kind == CUE_BUS && cue->end - minute <= 240) {
            diamond(ctx, r, 189, 6);
        } else if (cue->kind == CUE_POINT && cue->end - minute <= 240) {
            dot(ctx, r, 189, 3, AGENDA_POINT);
        } else if (cue->kind == CUE_CHECK_IN && cue->start < minute + 240) {
            int l = linear_x(cue->start - minute, edge);
            fill(ctx, l, 184, r - l + 1, 2, AGENDA_WINDOW);
            fill(ctx, l, 184, 1, 10, AGENDA_WINDOW);
            fill(ctx, r, 184, 1, 10, AGENDA_WINDOW);
        }
    }
}

static void linear_weather_band(GContext *ctx, const Frame *frame, int edge) {
    for (size_t i = 0; i < frame->weather.wet_count; ++i) {
        const WetSpan *span = &frame->weather.wet[i];
        int left = linear_x(span->start - frame->minute, edge);
        int right = linear_x(span->end - frame->minute, edge);
        fill(ctx, left, 198, right - left, 3, SKY);
    }
}

// Fill half-open spans using the same snapped x edges as the district strip.
static void bend_lane(GContext *ctx, int left, int right, int top, int bottom, uint32_t color) {
    graphics_context_set_fill_color(ctx, GColorFromHEX(color));
    for (int x = left; x < right;) {
        int y1 = v9_bend_y(x, top);
        int y2 = v9_bend_y(x, bottom);
        int end = x + 1;
        while (end < right && v9_bend_y(end, top) == y1 && v9_bend_y(end, bottom) == y2) {
            ++end;
        }
        graphics_fill_rect(ctx, GRect(x, y1, end - x, y2 - y1), 0, GCornerNone);
        x = end;
    }
}

static void bend_slice(GContext *ctx, int x, int top, int bottom, int width, uint32_t color) {
    x = v9_clamp(x, 0, V9_WIDTH - width);
    int y1 = v9_bend_y(x, top);
    fill(ctx, x, y1, width, v9_bend_y(x, bottom) - y1, color);
}

static void bend_window(GContext *ctx, int left, int right, int depth, bool urgent) {
    int top = 7;
    int bottom = depth - 7;
    if (right - left <= 5) {
        bend_slice(ctx, right, top, bottom, 3, AGENDA_WINDOW);
        return;
    }
    if (urgent) bend_lane(ctx, left, right, top, bottom, AGENDA_WINDOW);
    bend_lane(ctx, left, right, top, top + 3, AGENDA_WINDOW);
    bend_lane(ctx, left, right, bottom - 3, bottom, AGENDA_WINDOW);
    bend_slice(ctx, left, top, bottom, 2, AGENDA_WINDOW);
    bend_slice(ctx, right - 2, top, bottom, 2, AGENDA_WINDOW);
    if (right - left >= 26) {
        int x = (left + right) / 2;
        int y = v9_bend_y(x, depth / 2);
        uint32_t ink = urgent ? INK : AGENDA_WINDOW;
        line(ctx, x - 7, y, x - 2, y + 5, ink);
        line(ctx, x - 2, y + 5, x + 8, y - 6, ink);
    }
}

static bool bend_booking_overlaps(const Frame *frame, const Booking *meeting) {
    for (size_t i = 0; i < frame->booking_count; ++i) {
        const Booking *other = &frame->bookings[i];
        if (meeting != other && other->end > frame->minute &&
            meeting->start < other->end && other->start < meeting->end) return true;
    }
    return false;
}

static void inverse_bend(GContext *ctx, const Frame *frame) {
    int minute = frame->minute;
    int wet_left[V9_WET_SPANS];
    int wet_right[V9_WET_SPANS];
    int cut = 100;
    for (size_t i = 0; i < frame->weather.wet_count; ++i) {
        wet_left[i] = v9_inverse_x(frame->weather.wet[i].start - minute);
        wet_right[i] = v9_inverse_x(frame->weather.wet[i].end - minute);
        if (wet_right[i] > wet_left[i]) cut = 72;
    }
    if (frame->headline.kind != HEAD_UNAVAILABLE && frame->headline.kind != HEAD_PARTIAL) {
        bend_lane(ctx, 0, V9_WIDTH, 0, 100, TRACK);
    }

    for (size_t i = 0; i < frame->booking_count; ++i) {
        const Booking *meeting = &frame->bookings[i];
        int left = v9_inverse_x(meeting->start - minute);
        int right = v9_inverse_x(meeting->end - minute);
        if (right <= left) continue;
        int depth = 100;
        for (size_t j = 0; j < frame->weather.wet_count; ++j) {
            if (wet_right[j] > wet_left[j] && left < wet_right[j] && wet_left[j] < right) depth = cut;
        }
        uint32_t fill_color = meeting->start - minute <= 15 ? AGENDA_NEAR : AGENDA_FAR;
        int cap_limit = (right - left) / 2;
        int start_cap = meeting->start < minute ? 0 :
            v9_clamp(corner_width(meeting->start - minute), 0, cap_limit);
        int end_cap = meeting->end > minute + V9_HORIZON_MINUTES ? 0 :
            v9_clamp(corner_width(meeting->end - minute), 0, cap_limit);
        // Keep the bulk of each booking in one continuous lane.
        bend_lane(ctx, left + start_cap, right - end_cap, 0, depth, fill_color);
        for (int i = 0; i < start_cap; ++i) {
            int inset = 4 * (start_cap - i);
            bend_lane(ctx, left + i, left + i + 1, inset, depth - inset, fill_color);
        }
        for (int i = 0; i < end_cap; ++i) {
            int inset = 4 * (end_cap - i);
            bend_lane(ctx, right - 1 - i, right - i, inset, depth - inset, fill_color);
        }
        uint32_t booking_ink = contrasting_ink(fill_color);
        if (right - left >= 23 && !bend_booking_overlaps(frame, meeting)) {
            const char *font = FONT_KEY_GOTHIC_14_BOLD;
            char duration[12];
            snprintf(duration, sizeof duration, "%dm", meeting->end - meeting->start);
            int y = v9_bend_y((left + right) / 2, depth / 2);
            int booked_width = text_width(duration, font);
            bool show_name = (left + right) / 2 < 120 && text_width(meeting->title, font) + 6 <= right - left;
            if (show_name) {
                text(ctx, meeting->title, font, left, y - 18, right - left, 18, GTextAlignmentCenter, booking_ink);
            }
            if (booked_width + 2 <= right - left) {
                text(ctx, duration, font, left, show_name ? y - 3 : y - 9,
                     right - left, 18, GTextAlignmentCenter, booking_ink);
            }
        }
    }
    for (size_t i = 0; i < frame->weather.wet_count; ++i) {
        int left = wet_left[i], right = wet_right[i];
        if (right <= left) continue;
        bend_lane(ctx, left, right, cut, 100, SKY);
        if (right - left > 22) {
            int x = (left + right) / 2;
            art(ctx, frame->weather.wet[i].icon, x, v9_bend_y(x, 86), 12, INK, INK, SKY);
        }
    }
    int tick = v9_inverse_x(15);
    bend_slice(ctx, tick, 0, 12, 2, PAPER);
    bend_slice(ctx, tick, 88, 100, 2, PAPER);
    for (size_t i = 0; i < frame->cue_count; ++i) {
        const Cue *cue = &frame->cues[i];
        if (cue->end < minute || cue == frame->cleared_cue) continue;
        int right = v9_inverse_x(cue->end - minute);
        if (cue->kind == CUE_BUS && cue->end - minute <= V9_HORIZON_MINUTES) {
            bend_slice(ctx, right, 0, cut, 2, AGENDA_DEPARTURE);
            int x = v9_clamp(right, 10, V9_WIDTH - 10);
            diamond(ctx, x, v9_bend_y(x, cut / 2), 8);
        } else if (cue->kind == CUE_POINT && cue->end - minute <= V9_HORIZON_MINUTES) {
            int x = v9_clamp(right, 4, V9_WIDTH - 4);
            dot(ctx, x, v9_bend_y(x, cut / 2), 3, AGENDA_POINT);
        } else if (cue->kind == CUE_CHECK_IN && cue->start < minute + V9_HORIZON_MINUTES) {
            int left = v9_inverse_x(cue->start - minute);
            bend_window(ctx, left, right, cut, frame->headline.urgent && frame->headline.cue == cue);
        }
    }

    overflow_edge(ctx, frame, true);
    if (!frame->district_count) return;
    enum { STRIP_TOP = 183, STRIP_HEIGHT = 17 };
    for (size_t i = 0; i < frame->district_count; ++i) {
        const DistrictSpan *span = &frame->districts[i];
        int left = v9_inverse_x(span->start - minute);
        int right = v9_inverse_x(span->end - minute);
        Swatch swatch = district_swatch(span->part);
        fill(ctx, left, STRIP_TOP, right - left, STRIP_HEIGHT, swatch.ground);
        if (right - left >= 18) {
            art(ctx, span->part->icon, (left + right) / 2, 191, 16,
                swatch.light_ink ? PAPER : INK, PAPER, swatch.ground);
        }
    }
    // Mirror two shallow notches around the funnel's +15-minute x coordinate.
    for (int row = 0; row < 3; ++row) {
        int half_width = 4 - 2 * row;
        fill(ctx, tick - half_width, STRIP_TOP + row, 2 * half_width + 1, 1, INK);
        fill(ctx, tick - half_width, STRIP_TOP + STRIP_HEIGHT - 1 - row,
             2 * half_width + 1, 1, INK);
    }
}

// Weather values have a measured single-line box. A signed number must stay whole.
static int weather_value(GContext *ctx, const char *value, const char *font_key,
                         int anchor, int top, GTextAlignment align, uint32_t color) {
    int width = text_width(value, font_key) + 2;
    int x = align == GTextAlignmentRight ? anchor - width : anchor;
    graphics_context_set_text_color(ctx, GColorFromHEX(color));
    graphics_draw_text(ctx, value, fonts_get_system_font(font_key), GRect(x, top, width, 22),
                       GTextOverflowModeWordWrap, align, NULL);
    return x + width / 2;
}

static void weather_extreme(GContext *ctx, int degrees, int anchor, bool low) {
    char value[12];
    snprintf(value, sizeof value, "%d", degrees);
    int x = weather_value(ctx, value, FONT_KEY_GOTHIC_14, anchor, 206,
                          low ? GTextAlignmentRight : GTextAlignmentLeft, DIM);
    int tip = low ? 226 : 222;
    line(ctx, x, 222, x, 226, DIM);
    line(ctx, x - 2, 224, x, tip, DIM);
    line(ctx, x + 2, 224, x, tip, DIM);
}

static void weather_range_labels(GContext *ctx, const Weather *w, int low, int high,
                                 int left, int right) {
    const char *font = FONT_KEY_GOTHIC_14;
    char min[12], max[12];
    snprintf(min, sizeof min, "%d", w->min);
    snprintf(max, sizeof max, "%d", w->max);
    int min_width = text_width(min, font) + 2;
    int max_width = text_width(max, font) + 2;
    int min_x = v9_clamp(low - min_width / 2, left, right - min_width);
    int max_x = v9_clamp(high - max_width / 2, left, right - max_width);
    if (min_x + min_width + 3 > max_x) {
        int group_width = min_width + 3 + max_width;
        min_x = v9_clamp((low + high - group_width) / 2, left, right - group_width);
        max_x = min_x + min_width + 3;
    }
    weather_value(ctx, min, font, min_x, 211, GTextAlignmentLeft, DIM);
    weather_value(ctx, max, font, max_x, 211, GTextAlignmentLeft, DIM);
}

static void weather(GContext *ctx, const Weather *w, bool extrema) {
    const char *font = FONT_KEY_GOTHIC_14_BOLD;
    const char *now_font = w->has_now && w->now <= -10 ? FONT_KEY_GOTHIC_14 : font;
    const char *later_font = w->has_later && w->later <= -10 ? FONT_KEY_GOTHIC_14 : font;
    char now_text[16] = "--", later_text[16] = "--";
    if (w->has_now) snprintf(now_text, sizeof now_text, "%d°", w->now);
    if (w->has_later) snprintf(later_text, sizeof later_text, "%d°", w->later);
    art(ctx, w->now_icon, 12, 216, 19, SKY, SKY, INK);
    if (w->underline) fill(ctx, 179, 224, 17, 2, SKY);
    weather_value(ctx, now_text, now_font, 22, 206, GTextAlignmentLeft, w->has_now ? PAPER : DIM);
    art(ctx, w->later_icon, 188, 216, 19, SKY, SKY, INK);
    weather_value(ctx, later_text, later_font, 177, 206, GTextAlignmentRight, w->has_later ? PAPER : DIM);
    if (w->stale) {
        text(ctx, "Weather stale", font, 64, 206, 72, 22, GTextAlignmentCenter, DIM);
        if (extrema && w->has_range) {
            weather_extreme(ctx, w->min, 66, true);
            weather_extreme(ctx, w->max, 135, false);
        }
        return;
    }
    int left = v9_clamp(22 + text_width(now_text, now_font) + 7, 54, 100);
    int right = v9_clamp(177 - text_width(later_text, later_font) - 7, 100, 146);
    TemperatureScale scale = v9_temperature_scale(w);
    int low = v9_track_temp_x(w->min, scale, left, right);
    int high = v9_track_temp_x(w->max, scale, left, right);
    int zero = v9_track_temp_x(0, scale, left, right);
    fill(ctx, left, 207, right - left + 1, 2, TRACK);
    fill(ctx, v9_track_temp_x(-5, scale, left, right), 204, 1, 7, DIM);
    fill(ctx, zero, 202, 1, 10, DIM);
    fill(ctx, v9_track_temp_x(5, scale, left, right), 204, 1, 7, DIM);
    if (w->has_range) fill(ctx, low, 206, high - low + 1, 4, SKY);
    int now = v9_track_temp_x(w->now, scale, left, right);
    int later = v9_track_temp_x(w->later, scale, left, right);
    if (w->has_later) dot(ctx, later, 208, 3, PAPER);
    if (w->has_now) dot(ctx, now, 208, w->has_later && now == later ? 2 : 3, PULSE);
    if (extrema && w->has_range) {
        weather_range_labels(ctx, w, low, high, left, right);
    }
}

void v9_draw_frame(GContext *ctx, GRect visible, const Frame *frame, RenderOptions options) {
    graphics_context_set_antialiased(ctx, false);
    graphics_context_set_stroke_width(ctx, 1);
    fill(ctx, 0, 0, V9_WIDTH, V9_HEIGHT, INK);
    bool dial = options.layout == V9_LAYOUT_WAKING_DIAL;
    if (dial) {
        waking_dial(ctx, frame);
    } else {
        clock_face(ctx, frame, 0, FONT_KEY_LECO_32_BOLD_NUMBERS);
        if (options.layout == V9_LAYOUT_CROSSING) {
            crossing_district(ctx, frame, options);
        }
    }
    date_badge(ctx, frame, options.high_contrast_badge);
    battery_meter(ctx, dial ? 172 : 8, dial ? 141 : 38, frame->battery);
    pulse_trace(ctx, frame, dial);
    if (options.layout == V9_LAYOUT_INVERSE_BEND) {
        inverse_bend(ctx, frame);
    } else {
        int edge = overflow_edge(ctx, frame, false);
        if (frame->calendar_available || frame->booking_count || frame->cue_count)
            linear_agenda(ctx, frame, edge);
        linear_weather_band(ctx, frame, edge);
    }
    const Weather *w = &frame->weather;
    if (!w->has_now && !w->has_later && w->now_icon == ART_COUNT &&
        w->later_icon == ART_COUNT && !w->wet_count && !w->has_range) {
        text(ctx, "Weather unavailable", FONT_KEY_GOTHIC_14_BOLD, 8, 204, 184, 20,
             GTextAlignmentCenter, DIM);
    } else {
        weather(ctx, w, options.extrema && w->has_range);
    }
    int bottom = visible.origin.y + visible.size.h;
    int headline_y = v9_clamp(bottom - 25, 56, 156);
    headline(ctx, frame, headline_y, options.exact);
}
