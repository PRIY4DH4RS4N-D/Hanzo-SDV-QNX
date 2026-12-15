#ifndef COCKPIT_SUITE_H
#define COCKPIT_SUITE_H

#include "cockpit.h"

enum { CX_INTRO_SECONDS = 15, CX_THEME_COUNT = 4, CX_WEATHER_SECONDS = 10, CX_WEATHER_COUNT = 6 };
#define CX_WEATHER_DISSOLVE 2.4f
#define CX_INTRO_DISSOLVE 1.6f
enum { CX_DASH, CX_ASSIST, CX_MAP, CX_CONTROLS, CX_HEALTH, CX_SETTINGS, CX_PAGES };
enum { CX_DOWN, CX_MOVE, CX_UP, CX_WHEEL_UP, CX_WHEEL_DOWN };
enum { CX_NO_ACTION = -1, CX_CLOSE = -2, CX_SKIP = -3 };
enum { CX_DRIVE_VIEW=300, CX_REPLAY_FILM, CX_ROAD_VIEW, CX_LAB_VIEW };
enum {
    CX_PAGE = 10, CX_TAB = 20, CX_CLIMATE = 30, CX_FAN, CX_VOLUME, CX_LIGHT,
    CX_BRIGHT, CX_SEAT, CX_SEAT_COOL, CX_LOCK, CX_WINDOW, CX_DOOR, CX_BONNET, CX_BOOT,
    CX_MODE, CX_GEAR, CX_REGEN, CX_STEER, CX_ASSIST_CASE, CX_ACC, CX_LKA, CX_BSM,
    CX_CAMERA, CX_EXPLODE, CX_COMPONENT, CX_ROUTE, CX_DESTINATION, CX_TRAFFIC,
    CX_SCALE, CX_MEDIA_PLAY, CX_MEDIA_NEXT, CX_MEDIA_PREV, CX_BT, CX_LINK,
    CX_PHONE, CX_VOICE, CX_PROFILE, CX_THEME, CX_MOTION, CX_SOS, CX_GUARD,
    CX_SYNC, CX_V2X, CX_OTA, CX_ROLLBACK, CX_ACK, CX_FILTER, CX_CONFIRM,
    CX_CANCEL, CX_TRIP_RESET, CX_MORE, CX_INFO, CX_MEDIA_SEEK, CX_HEALTH_SCAN, CX_QUICK, CX_CHOOSE_MODE, CX_INDEX, CX_INDEX_PAGE, CX_INDEX_OPEN, CX_VALET_BAY, CX_VALET_RUN, CX_VALET_BLOCK, CX_VALET_RESET, CX_WEATHER_NEXT, CX_WEATHER_AUTO
};
enum { CX_MODAL_NONE, CX_MODAL_SOS, CX_MODAL_OTA, CX_MODAL_PHONE, CX_MODAL_VOICE, CX_MODAL_COMPONENT, CX_MODAL_QUICK, CX_MODAL_INDEX };

typedef struct { int x, y, w, h, action, value; } CxHotspot;
typedef struct { unsigned climate, fan, volume, glow, brightness, seats, cooling, theme, reduced; } CxProfile;
typedef struct { unsigned tick, state, scenario; } CxEvent;

typedef struct {
    unsigned launch_stage, index_page, lab_tab, drive_view;
    unsigned valet_state, valet_bay, valet_blocked, valet_paused;
    float valet_progress;
    float launch_time, weather_time;
    double traffic_seconds, traffic_metres;
    unsigned weather_paused, weather_advancing;
    unsigned page, tab[CX_PAGES], profile;
    CxProfile profiles[3];
    unsigned locked, window, door, bonnet, boot, guard;
    unsigned assist_case, acc, lane, blind, camera, explode, component;
    unsigned route, destination, traffic, playing, track;
    unsigned bluetooth, link, phone, synced, v2x, version, pending, fault_filter;
    unsigned health_scan, modal, previously_connected, panel, wifi_up;
    int snapshot_result;
    unsigned revision, media_revision;
    int hovering, pressing, focus, gesture, anchor_x, anchor_y, pointer_x, pointer_y;
    int pressed_action, pressed_value;
    float seconds, entry, press, ripple, toast_age, nav_x, nav_target, scroll;
    float studio_parallax_x, studio_parallax_y;
    float pointer_light_x, pointer_light_y, pointer_light;
    float angle, zoom, map_zoom, map_pan_x, map_pan_y, tilt, explode_amount;
    float route_progress, media_pos, ota_progress, sync_progress, scan_progress, health;
    float climate_value, fan_value, volume_value, charge_value, speed_value, rpm_value;
    float gear_position, door_amount, bonnet_amount, boot_amount, window_amount, glow_value;
    float modal_open, in_alert, status_glow, theme_mix;
    unsigned previous_theme, next_theme;
    float hold_time;
    unsigned trip_base, tick_base;
    unsigned previous_tick, previous_state, previous_scenario, event_count, event_next;
    unsigned sample_count, sample_next;
    unsigned beacon_count;
    float beacon_phase;
    float speed_history[96], heat_history[96], jitter_history[96];
    CxEvent events[12];
    char toast[96];
    CxHotspot spots[52];
    unsigned spots_count;
} CockpitSuite;

/* Match Screen's buffer to the panel aspect so its single scale preserves vehicle geometry. */
static inline void cx_fit_viewport(int width,int height,int size[2],int offset[2])
{
    size[0] = COCKPIT_W;
    size[1] = COCKPIT_HGT;
    if ((int64_t)width*COCKPIT_HGT>(int64_t)height*COCKPIT_W)
        size[0] = (int)(((int64_t)COCKPIT_HGT*width+height/2)/height);
    else
        size[1] = (int)(((int64_t)COCKPIT_W*height+width/2)/width);
    offset[0] = (size[0]-COCKPIT_W)/2;
    offset[1] = (size[1]-COCKPIT_HGT)/2;
}

typedef struct { unsigned operation, value; } CxCommand;

void cx_init(CockpitSuite *ui);
void cx_load(CockpitSuite *ui, const char *path);
int cx_save(const CockpitSuite *ui, const char *path);
int cx_export_snapshot(const CockpitSuite *ui, const CorexStatus *status, const char *path);
void cx_toast(CockpitSuite *ui, const char *message);
void cx_page(CockpitSuite *ui, unsigned page);
void cx_tick(CockpitSuite *ui, const CorexStatus *status, int online, float dt);
CxCommand cx_action(CockpitSuite *ui, int action, int value, const CorexStatus *status);
int cx_hit(const CockpitSuite *ui, int x, int y);
CxCommand cx_pointer(CockpitSuite *ui, int event, int x, int y, const CorexStatus *status);
CxCommand cx_key(CockpitSuite *ui, int key, int reverse, const CorexStatus *status);
void cx_pinch(CockpitSuite *ui, float ratio, float twist);
int cx_prepare_intro(void);
void cx_draw(uint32_t *pixels, CockpitSuite *ui, const CorexStatus *status,
             int connected, CockpitMotion motion);

#endif
