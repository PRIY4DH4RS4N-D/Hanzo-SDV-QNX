#include "cockpit.h"
#include "cockpit_suite.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DARK = 0x09070b, EDGE = 0x55313e,
    WHITE = 0xfff6f5, DIM = 0xcfafb6, SCARLET = 0xe34553,
    ON = 0xdd939c, AMBER = 0xffc588, RED = 0xff5664
};

typedef struct { unsigned offset; int x, y, w, h, advance; } Glyph;
typedef struct { const Glyph *glyphs; int first, count, ascent; } Font;
typedef struct { int x, y, w, h; } Rect;
typedef struct { int x, y; } Point;

#include "cockpit_font.h"
#include "cockpit_vehicle.h"

enum { SMALL, NORMAL, LARGE, TITLE, SPEED, WORDMARK };
static const Rect controls[] = {
    {22, 512, 234, 66}, {270, 512, 234, 66},
    {518, 512, 234, 66}, {766, 512, 236, 66},
    {944, 16, 58, 49}, {801, 16, 132, 49}
};

static uint32_t blend(uint32_t below, uint32_t above, unsigned alpha)
{
    unsigned inv = 15u - alpha;
    unsigned r = (((below >> 16) & 255) * inv + ((above >> 16) & 255) * alpha) / 15;
    unsigned g = (((below >> 8) & 255) * inv + ((above >> 8) & 255) * alpha) / 15;
    unsigned b = ((below & 255) * inv + (above & 255) * alpha) / 15;
    return (r << 16) | (g << 8) | b;
}

static void rect(uint32_t *p, int x, int y, int w, int h, uint32_t color)
{
    int right = x + w < COCKPIT_W ? x + w : COCKPIT_W;
    int bottom = y + h < COCKPIT_HGT ? y + h : COCKPIT_HGT;
    for (int row = y < 0 ? 0 : y; row < bottom; ++row)
        for (int col = x < 0 ? 0 : x; col < right; ++col)
            p[row * COCKPIT_W + col] = color;
}

static void line(uint32_t *p, Point a, Point b, uint32_t color, int width)
{
    int dx = abs(b.x - a.x), dy = -abs(b.y - a.y);
    int sx = a.x < b.x ? 1 : -1, sy = a.y < b.y ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        rect(p, a.x, a.y, width, width, color);
        if (a.x == b.x && a.y == b.y) break;
        int step = 2 * error;
        if (step >= dy) { error += dy; a.x += sx; }
        if (step <= dx) { error += dx; a.y += sy; }
    }
}

static void panel(uint32_t *p, Rect r, uint32_t fill, uint32_t outline)
{
    rect(p, r.x + 2, r.y, r.w - 4, r.h, outline);
    rect(p, r.x, r.y + 2, r.w, r.h - 4, outline);
    rect(p, r.x + 1, r.y + 2, r.w - 2, r.h - 4, fill);
    rect(p, r.x + 2, r.y + 1, r.w - 4, r.h - 2, fill);
}

static int label_width(int face, const char *text)
{
    const Font *font = &faces[face];
    int width = 0;
    for (; *text; ++text) {
        int index = (unsigned char)*text - font->first;
        if (index >= 0 && index < font->count)
            width += font->glyphs[index].advance;
    }
    return width;
}

static void label(uint32_t *p, int x, int y, int face, uint32_t color, const char *text)
{
    const Font *font = &faces[face];
    for (; *text; ++text) {
        int index = (unsigned char)*text - font->first;
        if (index < 0 || index >= font->count) continue;
        const Glyph *g = &font->glyphs[index];
        const unsigned char *source = font_pixels + g->offset;
        int col = 0, row = 0;
        const int x0 = x + g->x, y0 = y + font->ascent + g->y;
        while (g->w && row < g->h) {
            unsigned run = *source++;
            unsigned alpha = run & 15u;
            for (unsigned count = 1 + (run >> 4); count > 0; --count) {
                int px = x0 + col, py = y0 + row;
                if (alpha && (unsigned)px < COCKPIT_W && (unsigned)py < COCKPIT_HGT) {
                    uint32_t *pixel = &p[py * COCKPIT_W + px];
                    *pixel = alpha == 15 ? color : blend(*pixel, color, alpha);
                }
                if (++col == g->w) { col = 0; ++row; }
            }
        }
        x += g->advance;
    }
}

static void center(uint32_t *p, int x, int y, int face, uint32_t color, const char *text)
{
    label(p, x - label_width(face, text) / 2, y, face, color, text);
}

static void right(uint32_t *p, int x, int y, int face, uint32_t color, const char *text)
{
    label(p, x - label_width(face, text), y, face, color, text);
}

static void finish(uint32_t *p, Rect area, uint32_t top, uint32_t bottom, uint32_t rim)
{
    panel(p, area, bottom, rim);
    for (int y = 1; y < area.h - 1; ++y) {
        unsigned mix = 255u * (unsigned)y / (unsigned)area.h;
        const unsigned rb = (((top & 0xff00ffu) * (255u - mix) + (bottom & 0xff00ffu) * mix) >> 8) & 0xff00ffu;
        const unsigned g = (((top & 0x00ff00u) * (255u - mix) + (bottom & 0x00ff00u) * mix) >> 8) & 0x00ff00u;
        rect(p, area.x + 2, area.y + y, area.w - 4, 1, rb | g);
    }
}

static Point dial_point(int radius, double degrees)
{
    const double angle = degrees * 0.0174532925199433;
    return (Point){253 + (int)round(radius * cos(angle)), 247 + (int)round(radius * sin(angle))};
}

static void arc(uint32_t *p, int radius, int first, int last, uint32_t color)
{
    Point previous = dial_point(radius, first);
    for (int degree = first + 1; degree <= last; ++degree) {
        Point next = dial_point(radius, degree);
        line(p, previous, next, color, 1);
        previous = next;
    }
}

static void dial(uint32_t *p, const CorexStatus *status, CockpitMotion motion, int connected)
{
    const int first = 136, sweep = 268;
    const float speed = fminf(140.0f, fmaxf(0.0f, motion.speed_kmh));
    const float shakedown = motion.boot < 1.0f ? 1.0f - fabsf(2.0f * motion.boot - 1.0f) : 0.0f;
    const int tip = first + (int)(sweep * fmaxf(speed / 140.0f, shakedown));
    const int braking = connected && status->state == COREX_BRAKING;

    arc(p, 142, first, first + sweep, 0x43202a);
    arc(p, 140, first, first + sweep, 0xa34652);
    arc(p, 139, first, first + sweep, 0x552630);
    arc(p, 128, first, first + sweep, 0x371a22);
    for (int degree = first; degree <= first + sweep; degree += 2) {
        const int hot = degree <= tip;
        const uint32_t metal = hot ? (degree >= tip - 13 ? 0xff737c : 0xce3142) : 0x48242b;
        line(p, dial_point(130, degree), dial_point(136, degree), metal, hot ? 2 : 1);
    }
    if (tip > first) {
        arc(p, 141, first, tip, SCARLET);
        Point spark = dial_point(133, tip);
        rect(p, spark.x - 3, spark.y - 3, 7, 7, 0xff9297);
        rect(p, spark.x - 1, spark.y - 1, 3, 3, WHITE);
    }
    for (unsigned tick = 0; tick <= 28; ++tick) {
        double angle = first + tick * (sweep / 28.0);
        const int major = tick % 4 == 0;
        const uint32_t tint = tick * 5 <= speed ? 0xf3848b : (major ? 0xad858d : 0x69424b);
        line(p, dial_point(major ? 109 : 115, angle), dial_point(121, angle), tint, major ? 2 : 1);
        if (major) {
            char mark[8];
            snprintf(mark, sizeof(mark), "%u", tick * 5);
            Point at = dial_point(95, angle);
            center(p, at.x, at.y - 10, SMALL, DIM, mark);
        }
    }

    if (connected) {
        char value[12];
        snprintf(value, sizeof(value), "%u", (status->speed_tenths + 5u) / 10u);
        center(p, 253, 166, SPEED, WHITE, value);
    } else {
        center(p, 253, 222, TITLE, DIM, "---");
    }
    center(p, 253, 286, NORMAL, 0xe2b5ba, "km/h");
    const uint32_t indicator = braking ? blend(0xc63a4a, 0xff9090, (unsigned)(motion.alert * 15)) : SCARLET;
    rect(p, 232, 337, 42, 2, indicator);
    center(p, 253, 346, SMALL, DIM, connected ? "Vehicle speed" : "Telemetry unavailable");
}

static void tapered(uint32_t *p, int x, int y, int top, int bottom, int height, uint32_t color)
{
    for (int row = 0; row < height; ++row) {
        int half = top + (bottom - top) * row / height;
        rect(p, x - half, y + row, half * 2 + 1, 1, color);
    }
}

static void vehicle(uint32_t *p, int x, int y, int width, int height, uint32_t tint)
{
    if (width < 16 || height < 12)
        return;

    const int half = width / 2;
    const int body = height * 5 / 8;
    tapered(p, x, y, half * 59 / 100, half * 92 / 100, height / 4, 0x63232c);
    tapered(p, x, y + height / 16, half * 54 / 100, half * 78 / 100, height / 4, 0x19171e);
    tapered(p, x, y + height / 4, half * 91 / 100, half, body, tint);
    int glass = width * 64 / 100;
    tapered(p, x, y + height * 3 / 10, glass / 2 - 3, glass / 2 + 2, height / 6, 0x141218);
    tapered(p, x, y + height * 49 / 100, half, half - 1, height / 5, 0x942e3b);
    rect(p, x - half + 4, y + height * 65 / 100, width - 8, height / 20 + 1, 0x420f1c);
    rect(p, x - half + 5, y + height * 65 / 100, width - 10, 2, 0xff6a74);
    rect(p, x - half + 6, y + height * 77 / 100, width - 12, height / 11, 0x120a10);
    rect(p, x - half + 4, y + height * 77 / 100, width / 8, height / 6, 0x110c12);
    rect(p, x + half - width / 8 - 3, y + height * 77 / 100, width / 8, height / 6, 0x110c12);
}

static int lane_half(float depth)
{
    return 24 + (int)(depth * depth * 187.0f);
}

static void approach_marks(uint32_t *p, int x, int y, int w, int h, uint32_t tone)
{
    rect(p, x, y, 12, 2, tone);
    rect(p, x, y, 2, 11, tone);
    rect(p, x + w - 12, y, 12, 2, tone);
    rect(p, x + w - 2, y, 2, 11, tone);
    rect(p, x, y + h - 2, 12, 2, tone);
    rect(p, x, y + h - 11, 2, 11, tone);
    rect(p, x + w - 12, y + h - 2, 12, 2, tone);
    rect(p, x + w - 2, y + h - 11, 2, 11, tone);
}

static void ego_vehicle(uint32_t *p, int x, int y)
{
    const int left = x - VEHICLE_W / 2;
    for (int row = 0; row < VEHICLE_H; ++row) {
        for (int col = 0; col < VEHICLE_W; ++col) {
            uint32_t pixel = vehicle_pixels[row * VEHICLE_W + col];
            unsigned alpha = pixel >> 24;
            if (alpha) {
                uint32_t *target = p + (y + row) * COCKPIT_W + left + col;
                *target = alpha == 15 ? pixel & 0xffffff : blend(*target, pixel, alpha);
            }
        }
    }
}

static void road(uint32_t *p, const CorexStatus *status, CockpitMotion motion, int connected)
{
    Rect view = {488, 83, 512, 322};
    finish(p, view, 0x29151c, 0x0c0b10, EDGE);
    const int horizon = 150, bottom = 371;
    const int axis = 743;
    const int threat = connected && status->state == COREX_BRAKING;
    const int front = connected && (status->online & (1u << COREX_FRONT));

    for (int y = horizon; y < bottom; ++y) {
        float depth = (float)(y - horizon) / (float)(bottom - horizon);
        int half = lane_half(depth);
        unsigned light = (unsigned)(depth * 13.0f);
        uint32_t paving = blend(0x180e14, 0x2e222b, light);
        if (threat)
            paving = blend(paving, 0xa91b30, (unsigned)(depth * motion.alert * 4.0f));
        rect(p, axis - half, y, half * 2 + 1, 1, paving);
        rect(p, axis - half - 3, y, 3, 1, blend(0x6e2632, 0xb84954, light));
        rect(p, axis + half + 1, y, 3, 1, blend(0x6e2632, 0xb84954, light));
        if (depth > 0.12f) {
            const float travel = sqrtf(depth) * 6.0f - motion.road_phase * 6.0f;
            const float band = travel - floorf(travel);
            if (band < 0.39f) {
                int shoulder = half * 74 / 100;
                int weight = 1 + (int)(depth * 2);
                rect(p, axis - shoulder, y, weight, 1, blend(0x6b4650, 0xbc999d, light));
                rect(p, axis + shoulder, y, weight, 1, blend(0x6b4650, 0xbc999d, light));
            }
            if (band < 0.026f)
                rect(p, axis - half, y, half * 2, 1, blend(paving, SCARLET, 2));
        }
    }
    rect(p, 489, horizon, 510, 1, 0x612632);

    const int distance = status->sample.distance_m;
    if (front && distance >= 0) {
        int proximity = 54 - distance;
        if (proximity < 0) proximity = 0;
        if (proximity > 54) proximity = 54;
        int width = 35 + proximity;
        int height = width * 3 / 8;
        int y = 161 + 2 * proximity;
        uint32_t red = threat ? blend(SCARLET, 0xffa2a9, (unsigned)(motion.alert * 9)) : AMBER;
        vehicle(p, axis, y, width, height, red);
        approach_marks(p, axis - width / 2 - 7, y - 6, width + 14, height + 13, red);
    }
    for (int depth = 0; depth < 11; ++depth) {
        int half = 76 + depth * 2;
        uint32_t tint = blend(0x171016, threat ? 0xad2036 : 0x601e2c,
                              threat ? (unsigned)(motion.alert * (10 - depth)) : (unsigned)(10 - depth));
        rect(p, axis - half, 358 + depth, half * 2, 1, tint);
    }
    ego_vehicle(p, axis, 363 - VEHICLE_H);

    label(p, 505, 100, SMALL, DIM, "DRIVER ASSIST");
    const char *title = "Road clear";
    uint32_t color = WHITE;
    char reading[32] = "";
    if (!front) {
        title = "Front sensor offline";
        color = AMBER;
    } else if (distance >= 0) {
        title = threat ? "Emergency braking" : (status->assist_flags & COREX_FOLLOW) ? "Following traffic" : "Obstacle detected";
        color = threat ? 0xff8189 : AMBER;
        snprintf(reading, sizeof(reading), "%d m", distance);
    }
    label(p, 505, 116, LARGE, color, title);
    right(p, 980, 113, LARGE, color, reading);
    rect(p, 489, bottom + 1, 510, 33, 0x171018);
    label(p, 506, 378, SMALL, DIM, "SIMULATED FRONT SENSOR");
    right(p, 981, 378, SMALL, color, front ? "FRONT ZONE" : "SIGNAL LOST");
}

static void indicator(uint32_t *p, int x, int y, uint32_t color)
{
    rect(p, x + 1, y, 6, 8, color);
    rect(p, x, y + 1, 8, 6, color);
}

static void telemetry(uint32_t *p, const CorexStatus *status, int connected)
{
    static const char *const zones[] = {"Front", "Cabin", "Rear", "Power"};
    finish(p, (Rect){22, 421, 980, 73}, 0x2f1821, 0x191017, EDGE);

    int online = connected && (status->online & (1u << COREX_POWER));
    int charge = status->sample.charge;
    if (charge < 0) charge = 0;
    if (charge > 100) charge = 100;
    char value[24];
    if (online) snprintf(value, sizeof(value), "%d%%", charge);
    else snprintf(value, sizeof(value), "--");
    label(p, 43, 435, TITLE, WHITE, value);
    label(p, 135, 435, SMALL, DIM, "BATTERY");
    rect(p, 136, 463, 112, 5, EDGE);
    rect(p, 136, 463, online ? 112 * charge / 100 : 0, 5, SCARLET);
    rect(p, 271, 437, 1, 39, EDGE);

    if (online) snprintf(value, sizeof(value), "%d V", status->sample.battery_voltage);
    label(p, 288, 432, LARGE, WHITE, value);
    label(p, 288, 464, SMALL, DIM, "VOLTAGE");
    if (online) snprintf(value, sizeof(value), "%d C", status->sample.battery_temp);
    label(p, 401, 432, LARGE, status->sample.battery_temp >= 60 ? AMBER : WHITE, value);
    label(p, 401, 464, SMALL, DIM, "PACK TEMP");
    rect(p, 515, 437, 1, 39, EDGE);

    for (unsigned zone = 0; zone < COREX_ZONE_COUNT; ++zone) {
        const int x = 536 + (int)zone * 111;
        online = connected && (status->online & (1u << zone));
        indicator(p, x, 440, online ? ON : RED);
        label(p, x + 15, 432, NORMAL, WHITE, zones[zone]);
        label(p, x, 464, SMALL, online ? DIM : 0xff9099, online ? "Online" : "No link");
    }
}

static void diagnostics(uint32_t *p, const CorexStatus *status, int connected)
{
    const char *names[] = {"Control period", "Last tick jitter", "Peak tick jitter", "Control ticks"};
    const uint32_t values[] = {COREX_TICK_MS, status->last_jitter_us, status->peak_jitter_us, status->ticks};
    const char *units[] = {" ms", " us", " us", ""};
    for (unsigned i = 0; i < 4; ++i) {
        const int x = 22 + (int)(i % 2) * 498;
        const int y = 83 + (int)(i / 2) * 166;
        finish(p, (Rect){x, y, 482, 153}, 0x331723, 0x140b11, EDGE);
        rect(p, x + 20, y + 115, 442, 1, EDGE);
        rect(p, x + 20, y + 115, connected ? 85 : 0, 2, SCARLET);
        label(p, x + 20, y + 22, NORMAL, DIM, names[i]);
        char value[40];
        if (connected)
            snprintf(value, sizeof(value), "%lu%s", (unsigned long)values[i], units[i]);
        else
            snprintf(value, sizeof(value), "---");
        label(p, x + 20, y + 56, TITLE, WHITE, value);
    }
}

static void controls_bar(uint32_t *p, const CorexStatus *status, int connected)
{
    static const char *const names[] = {"Cruise", "Obstacle", "Zone loss", "Overheat"};
    for (unsigned i = 0; i < COREX_SCENARIO_COUNT; ++i) {
        Rect r = controls[i];
        int active = connected && i == status->scenario;
        finish(p, r, active ? 0x983041 : 0x30202b, active ? 0x571a2b : 0x190f17,
               active ? 0xc14656 : EDGE);
        rect(p, r.x + 2, r.y + 1, r.w - 4, 1, active ? SCARLET : 0x4c303d);
        char key[] = {(char)('1' + i), '\0'};
        panel(p, (Rect){r.x + 14, r.y + 19, 29, 28}, active ? 0x5b1926 : 0x20151e,
              active ? 0xc05a65 : EDGE);
        center(p, r.x + 28, r.y + 22, SMALL, active ? WHITE : DIM, key);
        label(p, r.x + 56, r.y + 16, LARGE, active ? WHITE : 0xe6cfd4, names[i]);
    }
}

void cockpit_draw(uint32_t *p, const CorexStatus *status, int connected, unsigned frame)
{
    CockpitMotion motion = {status->speed_tenths / 10.0f, (float)(frame % 60u) / 60.0f, 1.0f, 0.65f};
    cockpit_draw_view(p, status, connected, motion, 0);
}

void cockpit_draw_view(uint32_t *p, const CorexStatus *status, int connected,
                       CockpitMotion motion, int show_diagnostics)
{
    static const char *const states[] = {"Starting", "Cruise active", "Braking active", "Zone link lost", "Thermal limit"};
    unsigned state = status->state < sizeof(states) / sizeof(states[0]) ? status->state : COREX_READY;
    for (int y = 0; y < COCKPIT_HGT; ++y)
        rect(p, 0, y, COCKPIT_W, 1, blend(0x160d14, DARK, (unsigned)y / 40));

    rect(p, 22, 69, 980, 1, EDGE);
    rect(p, 22, 69, 270, 2, SCARLET);
    for (int i = 0; i < 36; ++i)
        rect(p, 24 + (35 - i) / 3, 19 + i, 8, 1, blend(SCARLET, 0x9f2239, (unsigned)i / 3));
    label(p, 53, 13, TITLE, WHITE, "HANZO SDV");
    label(p, 259, 26, SMALL, DIM, "QNX NEUTRINO 8");
    indicator(p, 568, 35, connected ? ON : AMBER);
    label(p, 584, 26, NORMAL, DIM, connected ? "IPC online" : "IPC offline");
    panel(p, controls[COCKPIT_DIAGNOSTICS], show_diagnostics ? 0x592030 : 0x261721, EDGE);
    center(p, 867, 27, NORMAL, WHITE, show_diagnostics ? "Drive view" : "Diagnostics");
    panel(p, controls[COCKPIT_EXIT], 0x231820, EDGE);
    center(p, 973, 27, NORMAL, DIM, "Exit");

    if (show_diagnostics) {
        diagnostics(p, status, connected);
    } else {
        finish(p, (Rect){22, 83, 449, 322}, 0x3d1c29, 0x110b12, EDGE);
        label(p, 40, 100, SMALL, DIM, "DRIVE");
        dial(p, status, motion, connected);
        uint32_t accent = state == COREX_TRACKING ? 0xf1969f : state == COREX_BRAKING ? RED : AMBER;
        label(p, 41, 374, NORMAL, accent, connected ? states[state] : "Supervisor offline");
        right(p, 451, 378, SMALL, DIM, "BENCH SIMULATION");
        road(p, status, motion, connected);
    }
    telemetry(p, status, connected);
    controls_bar(p, status, connected);
}

int cockpit_hit(int x, int y)
{
    for (unsigned i = 0; i < sizeof(controls) / sizeof(*controls); ++i) {
        Rect r = controls[i];
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
            return (int)i;
    }
    return -1;
}

#include "cockpit_pages.inc"

