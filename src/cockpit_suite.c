#include "cockpit_suite.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float bound(float value, float low, float high)
{
    return fmaxf(low, fminf(value, high));
}

static float approach(float current, float target, float dt)
{
    return current + (target - current) * fminf(dt * 13.0f, 1.0f);
}

void cx_init(CockpitSuite *ui)
{
    *ui = (CockpitSuite){0};
    ui->profiles[0] = (CxProfile){22, 2, 55, 55, 85, 0, 0, 0, 0};
    ui->profiles[1] = (CxProfile){20, 3, 65, 75, 95, 1, 0, 1, 0};
    ui->profiles[2] = (CxProfile){24, 1, 35, 20, 55, 0, 0, 2, 1};
    ui->hovering = ui->pressing = ui->focus = -1;
    ui->pointer_x = ui->pointer_y = -1;
    ui->zoom = ui->map_zoom = 1;
    ui->angle = .28f;
    ui->camera = 4;
    ui->acc = ui->lane = ui->blind = ui->guard = 1;
    ui->version = 1;
    ui->drive_view = 1;
    ui->previous_state = ui->previous_scenario = ~0u;
    ui->health = 100;
    ui->climate_value = 22;
    ui->fan_value = 2;
    ui->volume_value = 55;
    ui->glow_value = 55;
    ui->gear_position = COREX_DRIVE;
    ui->theme_mix = 1;
}

void cx_load(CockpitSuite *ui, const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) return;
    unsigned profile, version;
    CxProfile profiles[3];
    int valid = fscanf(in, "COREX2 %u %u", &profile, &version) == 2;
    for (unsigned i = 0; i < 3 && valid; ++i) {
        CxProfile *p = &profiles[i];
        valid = fscanf(in, "%u %u %u %u %u %u %u %u %u", &p->climate, &p->fan, &p->volume,
                       &p->glow, &p->brightness, &p->seats, &p->cooling, &p->theme, &p->reduced) == 9 &&
                p->climate >= 16 && p->climate <= 30 && p->fan <= 7 && p->volume <= 100 &&
                p->glow <= 100 && p->brightness <= 100 && p->seats <= 3 && p->cooling <= 3 &&
                p->theme < CX_THEME_COUNT && p->reduced <= 1;
    }
    fclose(in);
    if (valid && profile < 3 && (version == 1 || version == 2)) {
        ui->profile = profile;
        ui->version = version;
        memcpy(ui->profiles, profiles, sizeof(profiles));
        ui->previous_theme = ui->next_theme = ui->profiles[profile].theme;
    }
}

int cx_save(const CockpitSuite *ui, const char *path)
{
    char work[512];
    int n = snprintf(work, sizeof(work), "%s.new", path);
    if (n < 0 || (size_t)n >= sizeof(work)) return -1;
    FILE *out = fopen(work, "w");
    if (!out) return -1;
    fprintf(out, "COREX2 %u %u\n", ui->profile, ui->version);
    for (unsigned i = 0; i < 3; ++i) {
        const CxProfile *p = &ui->profiles[i];
        fprintf(out, "%u %u %u %u %u %u %u %u %u\n", p->climate, p->fan, p->volume,
                p->glow, p->brightness, p->seats, p->cooling, p->theme, p->reduced);
    }
    if (fclose(out) != 0) return -1;
    return rename(work, path);
}

int cx_export_snapshot(const CockpitSuite *ui, const CorexStatus *status, const char *path)
{
    char work[512];
    int n = snprintf(work, sizeof(work), "%s.new", path);
    if (n < 0 || (size_t)n >= sizeof(work)) return -1;
    FILE *out = fopen(work, "w");
    if (!out) return -1;
    fprintf(out, "{\"source\":\"HANZO SDV bench\",\"tick\":%lu,\"zones\":%lu,"
                 "\"speed_tenths\":%lu,\"battery_temp_c\":%d,\"battery_percent\":%d,"
                 "\"bench_version\":%u,\"v2x_beacons\":%u}\n",
            (unsigned long)status->ticks, (unsigned long)status->online, (unsigned long)status->speed_tenths,
            status->sample.battery_temp, status->sample.charge, ui->version, ui->beacon_count);
    if (fclose(out) != 0) return -1;
    return rename(work, path);
}

void cx_toast(CockpitSuite *ui, const char *message)
{
    snprintf(ui->toast, sizeof(ui->toast), "%s", message);
    ui->toast_age = 0.001f;
}

void cx_page(CockpitSuite *ui, unsigned page)
{
    if (page >= CX_PAGES || ui->page == page) return;
    ui->page = page;
    ui->entry = ui->scroll = 0;
    ui->hovering = ui->pressing = ui->focus = -1;
    ui->nav_target = (float)page;
    ui->panel = 0;
}

void cx_tick(CockpitSuite *ui, const CorexStatus *status, int online, float dt)
{
    const CxProfile *p = &ui->profiles[ui->profile];
    float step = p->reduced ? 1.0f : dt;
    ui->seconds += dt;
    if (online && !p->reduced && !ui->launch_stage && ui->page==CX_DASH) {
        ui->traffic_seconds += dt;
        ui->traffic_metres += (double)dt*status->speed_tenths/36;
    }
    float pointer_mix = 1-expf(-dt*13);
    int on_screen = ui->pointer_x>=0 && ui->pointer_y>=0 &&
                    ui->pointer_x<COCKPIT_W && ui->pointer_y<COCKPIT_HGT;
    if (on_screen) {
        ui->pointer_light_x += (ui->pointer_x-ui->pointer_light_x)*pointer_mix;
        ui->pointer_light_y += (ui->pointer_y-ui->pointer_light_y)*pointer_mix;
    }
    ui->pointer_light += (on_screen-ui->pointer_light)*pointer_mix;
    if (ui->weather_advancing || (!ui->weather_paused && !p->reduced && !ui->launch_stage && ui->page == CX_DASH)) {
        unsigned scene = (unsigned)(ui->weather_time/CX_WEATHER_SECONDS);
        ui->weather_time += dt;
        if (ui->weather_advancing && ui->weather_time >= (scene+1)*CX_WEATHER_SECONDS) {
            ui->weather_time = (float)((scene+1)*CX_WEATHER_SECONDS);
            ui->weather_advancing = 0;
        }
        ui->weather_time = fmodf(ui->weather_time,CX_WEATHER_SECONDS*CX_WEATHER_COUNT);
    }
    if (!ui->valet_blocked && !ui->valet_paused) {
        if (ui->valet_state == 1) {
            ui->valet_progress = fminf(1, ui->valet_progress + dt/9);
            if (ui->valet_progress >= 1) ui->valet_state = 2;
        } else if (ui->valet_state == 3) {
            ui->valet_progress = fmaxf(0, ui->valet_progress - dt/9);
            if (ui->valet_progress <= 0) ui->valet_state = 0;
        }
    }
    ui->entry = fminf(1.0f, ui->entry + step * 2.8f);
    ui->press = approach(ui->press, ui->pressing >= 0 ? 1 : 0, step);
    ui->ripple = fminf(1.0f, ui->ripple + step * 2.5f);
    ui->nav_x = approach(ui->nav_x, ui->nav_target, step);
    ui->climate_value = approach(ui->climate_value, p->climate, step);
    ui->fan_value = approach(ui->fan_value, p->fan, step);
    ui->volume_value = approach(ui->volume_value, p->volume, step);
    ui->glow_value = approach(ui->glow_value, p->glow, step);
    ui->charge_value = approach(ui->charge_value, online ? status->sample.charge : 0, step);
    ui->rpm_value = approach(ui->rpm_value, online ? status->motor_rpm : 0, step);
    ui->speed_value = approach(ui->speed_value, online ? status->speed_tenths / 10.0f : 0, step);
    ui->explode_amount = approach(ui->explode_amount, ui->explode ? 1 : 0, step);
    ui->gear_position = approach(ui->gear_position, status->drive.gear, step);
    ui->door_amount = approach(ui->door_amount, ui->door, step);
    ui->bonnet_amount = approach(ui->bonnet_amount, ui->bonnet, step);
    ui->boot_amount = approach(ui->boot_amount, ui->boot, step);
    ui->window_amount = approach(ui->window_amount, ui->window, step);
    ui->modal_open = approach(ui->modal_open, ui->modal ? 1 : 0, step);
    ui->status_glow = approach(ui->status_glow, online ? 1 : 0, step);
    if (p->theme != ui->next_theme) {
        ui->previous_theme = ui->next_theme;
        ui->next_theme = p->theme;
        ui->theme_mix = 0;
    }
    ui->theme_mix = fminf(1, ui->theme_mix + step * 3.0f);
    if (ui->gesture && ui->pressing >= 0) ui->hold_time += dt;
    if (ui->toast_age) {
        ui->toast_age += dt;
        if (ui->toast_age >= 3.2f) ui->toast_age = 0;
    }
    if (ui->camera == 4 && !ui->gesture && !p->reduced && ui->page == CX_ASSIST && ui->tab[CX_ASSIST] == 1) {
        ui->angle = fmodf(ui->angle + dt * .25f,6.2831853f);
        float x = 0, y = 0;
        if (ui->pointer_x > 28 && ui->pointer_x < 635 && ui->pointer_y > 242 && ui->pointer_y < 490) {
            x = (ui->pointer_x-330)*.00045f;
            y = (ui->pointer_y-366)*.00045f;
        }
        ui->studio_parallax_x += (x-ui->studio_parallax_x)*fminf(1,dt*5);
        ui->studio_parallax_y += (y-ui->studio_parallax_y)*fminf(1,dt*5);
    }
    if (ui->route && online)
        ui->route_progress = fminf(1, ui->route_progress + dt * ui->speed_value / 1900.0f);
    if (ui->playing) {
        ui->media_pos += dt;
        if (ui->media_pos >= 36.0f) {
            ui->track = (ui->track + 1u) % 3u;
            ui->media_pos = 0;
            ++ui->media_revision;
        }
    }
    if (ui->pending) {
        ui->ota_progress = fminf(1, ui->ota_progress + dt / 7.0f);
        if (ui->ota_progress >= 1) {
            ui->pending = 0;
            ui->version = 2;
            ++ui->revision;
            cx_toast(ui, "Bench update applied");
        }
    }
    if (ui->synced && ui->sync_progress < 1) ui->sync_progress = fminf(1, ui->sync_progress + dt * 0.45f);
    if (ui->v2x && !status->isolated) {
        ui->beacon_phase += dt * 4;
        while (ui->beacon_phase >= 1) { ui->beacon_phase -= 1; ++ui->beacon_count; }
    }
    if (ui->health_scan && ui->scan_progress < 1) ui->scan_progress = fminf(1, ui->scan_progress + dt * 0.52f);

    if (online && status->ticks != ui->previous_tick) {
        if ((status->ticks / 4u != ui->previous_tick / 4u) || ui->sample_count == 0) {
            unsigned i = ui->sample_next;
            ui->speed_history[i] = status->speed_tenths / 10.0f;
            ui->heat_history[i] = (float)status->sample.battery_temp;
            ui->jitter_history[i] = (float)status->last_jitter_us;
            ui->sample_next = (i + 1u) % 96u;
            if (ui->sample_count < 96u) ++ui->sample_count;
        }
        ui->previous_tick = status->ticks;
        if (ui->previous_state != status->state || ui->previous_scenario != status->scenario) {
            unsigned i = ui->event_next;
            ui->events[i] = (CxEvent){status->ticks, status->state, status->scenario};
            ui->event_next = (i + 1u) % 12u;
            if (ui->event_count < 12u) ++ui->event_count;
            ui->previous_state = status->state;
            ui->previous_scenario = status->scenario;
        }
    }
    float thermal = online ? fmaxf(0, status->sample.battery_temp - 35.0f) * 1.1f : 40;
    float network = online && status->online != 15u ? 18.0f : 0.0f;
    ui->health = approach(ui->health, fmaxf(20, 100 - thermal - network), step);
    ui->in_alert = approach(ui->in_alert, online && status->state >= COREX_BRAKING ? 1 : 0, step);
    ui->previously_connected = online != 0;
}

static CxCommand drive_command(CorexDrive drive)
{
    return (CxCommand){COREX_CONFIGURE, drive.mode | (drive.gear << 8) |
                       (drive.regen << 16) | (drive.steering << 24)};
}

static CxCommand assist_command(const CockpitSuite *ui)
{
    return (CxCommand){COREX_ASSIST_CONFIG, (ui->acc ? COREX_ACC : 0u) |
        (ui->lane ? COREX_LKA : 0u) | (ui->blind ? COREX_BSM : 0u) |
        (ui->assist_case == 7 ? COREX_FOLLOW : 0u)};
}

CxCommand cx_action(CockpitSuite *ui, int action, int value, const CorexStatus *status)
{
    if (action == CX_SKIP && ui->launch_stage == 1) {
        ui->launch_stage = 0;
        ui->focus = -1;
        return (CxCommand){0};
    }
    if (action == CX_CHOOSE_MODE) { ui->launch_stage = 2; ui->focus = -1; return (CxCommand){0}; }
    if (ui->launch_stage == 2 && action == CX_MODE) { ui->launch_stage = 0; cx_page(ui, CX_DASH); }
    if (action >= CX_PAGE && action < CX_PAGE + CX_PAGES) {
        ui->modal = CX_MODAL_NONE;
        cx_page(ui, (unsigned)(action - CX_PAGE));
        return (CxCommand){0};
    }
    if (action >= 0 && action < (int)COREX_SCENARIO_COUNT) {
        ui->assist_case = 0;
        return (CxCommand){COREX_SET, (unsigned)action};
    }
    CxProfile *p = &ui->profiles[ui->profile];
    CorexDrive drive = status->drive;
    ui->ripple = 0;
    switch (action) {
    case CX_DRIVE_VIEW: ui->drive_view=!ui->drive_view; ui->entry=0; break;
    case CX_REPLAY_FILM:
        ui->launch_stage=1;
        ui->launch_time=0;
        ui->drive_view=1;
        ui->focus=-1;
        break;
    case CX_ROAD_VIEW: case CX_LAB_VIEW:
        cx_page(ui,action==CX_ROAD_VIEW ? CX_ASSIST : CX_HEALTH);
        ui->tab[ui->page]=4;
        break;
    case COREX_LAB:
        if (value >= 100) { ui->lab_tab = (unsigned)value-100; ui->entry = 0; break; }
        return (CxCommand){COREX_LAB,(unsigned)value};
    case COCKPIT_EXIT: return (CxCommand){0, 1};
    case COCKPIT_DIAGNOSTICS: cx_page(ui, ui->page == CX_HEALTH ? CX_DASH : CX_HEALTH); break;
    case CX_TAB: ui->tab[ui->page] = (unsigned)value; ui->entry = ui->scroll = 0; ui->focus = -1; break;
    case CX_CLIMATE: p->climate = (unsigned)bound((float)value, 16, 30); ++ui->revision; break;
    case CX_FAN: p->fan = (unsigned)bound((float)value, 0, 7); ++ui->revision; break;
    case CX_VOLUME: {
        unsigned volume = (unsigned)bound((float)value, 0, 100);
        if (p->volume != volume) { p->volume = volume; ++ui->revision; }
        break;
    }
    case CX_LIGHT: p->glow = (unsigned)bound((float)value, 0, 100); ++ui->revision; break;
    case CX_BRIGHT: p->brightness = (unsigned)bound((float)value, 0, 100); ++ui->revision; break;
    case CX_SEAT: p->seats = (p->seats + 1) % 4; ++ui->revision; break;
    case CX_SEAT_COOL: p->cooling = (p->cooling + 1) % 4; ++ui->revision; break;
    case CX_LOCK: ui->locked = !ui->locked; cx_toast(ui, ui->locked ? "Bench doors locked" : "Bench doors unlocked"); break;
    case CX_WINDOW: ui->window = !ui->window; break;
    case CX_DOOR:
        if (ui->locked) cx_toast(ui, ui->guard ? "Theft guard: blocked bench door request" : "Unlock the bench doors first");
        else if (status->speed_tenths > 10) cx_toast(ui, "Stop the simulated vehicle before opening doors");
        else ui->door = !ui->door;
        break;
    case CX_BONNET: if (status->speed_tenths <= 10) ui->bonnet = !ui->bonnet; else cx_toast(ui, "Stop the simulated vehicle first"); break;
    case CX_BOOT: if (status->speed_tenths <= 10) ui->boot = !ui->boot; else cx_toast(ui, "Stop the simulated vehicle first"); break;
    case CX_MODE: drive.mode = (unsigned)value; ui->entry = 0.25f; return drive_command(drive);
    case CX_GEAR: drive.gear = (unsigned)value; return drive_command(drive);
    case CX_REGEN: drive.regen = (drive.regen + 1) % 4; return drive_command(drive);
    case CX_STEER: drive.steering = (drive.steering + 1) % 3; return drive_command(drive);
    case CX_ASSIST_CASE:
        ui->assist_case = (unsigned)value;
        ui->entry = 0;
        if (value == 7) return assist_command(ui);
        return (CxCommand){COREX_SET, value == 1 ? COREX_OBSTACLE : COREX_CRUISE};
    case CX_ACC: ui->acc = !ui->acc; return assist_command(ui);
    case CX_LKA: ui->lane = !ui->lane; return assist_command(ui);
    case CX_BSM: ui->blind = !ui->blind; return assist_command(ui);
    case CX_CAMERA: {
        static const float yaw[] = {3.1415927f, 0, -1.5707963f, 1.5707963f};
        if ((unsigned)value <= 4) {
            ui->camera = (unsigned)value;
            if (value < 4) ui->angle = yaw[value];
        }
        break;
    }
    case CX_EXPLODE: ui->explode = !ui->explode; break;
    case CX_COMPONENT: ui->component = (unsigned)value; ui->modal = CX_MODAL_COMPONENT; break;
    case CX_ROUTE: ui->route = !ui->route; ui->route_progress = 0; cx_toast(ui, ui->route ? "Offline route active" : "Route cleared"); break;
    case CX_DESTINATION: ui->destination = (unsigned)value; ui->route_progress = 0; break;
    case CX_TRAFFIC: ui->traffic = !ui->traffic; break;
    case CX_SCALE: if (ui->page == CX_MAP) ui->map_zoom = bound(ui->map_zoom + value * 0.15f, 0.8f, 2.5f); else ui->zoom = bound(ui->zoom + value * 0.15f, 0.7f, 1.6f); break;
    case CX_MEDIA_PLAY: ui->playing = !ui->playing; ++ui->media_revision; break;
    case CX_MEDIA_NEXT: ui->track = (ui->track + 1) % 3; ui->media_pos = 0; ++ui->media_revision; break;
    case CX_MEDIA_PREV: ui->track = (ui->track + 2) % 3; ui->media_pos = 0; ++ui->media_revision; break;
    case CX_MEDIA_SEEK: ui->media_pos = bound((float)value, 0, 35); ++ui->media_revision; break;
    case CX_BT: ui->bluetooth = !ui->bluetooth; if (!ui->bluetooth) { ui->link = 0; ui->phone = 0; } break;
    case CX_LINK: ui->bluetooth = 1; ui->link = ui->link == (unsigned)value ? 0u : (unsigned)value; cx_toast(ui, "Projection session simulated"); break;
    case CX_PHONE: ui->modal = CX_MODAL_PHONE; break;
    case CX_VOICE: ui->modal = CX_MODAL_VOICE; break;
    case CX_PROFILE: ui->profile = (unsigned)value; ++ui->revision; ++ui->media_revision; cx_toast(ui, "Driver profile loaded"); break;
    case CX_THEME:
        if ((unsigned)value<CX_THEME_COUNT) {
            p->theme = (unsigned)value;
            ++ui->revision;
            ui->entry = .25f;
        }
        break;
    case CX_MOTION: p->reduced = !p->reduced; ++ui->revision; break;
    case CX_SOS: ui->modal = CX_MODAL_SOS; break;
    case CX_GUARD: ui->guard = !ui->guard; cx_toast(ui, ui->guard ? "Bench guard armed" : "Bench guard disarmed"); break;
    case CX_SYNC: ui->synced = 1; ui->sync_progress = 0; ui->snapshot_result = 0; break;
    case CX_V2X: ui->v2x = !ui->v2x; break;
    case CX_OTA: if (!ui->pending && ui->version == 1) ui->modal = CX_MODAL_OTA; break;
    case CX_ROLLBACK: ui->pending = 0; ui->version = 1; ui->ota_progress = 0; ++ui->revision; cx_toast(ui, "Bench version restored"); break;
    case CX_HEALTH_SCAN: ui->health_scan = 1; ui->scan_progress = 0; break;
    case CX_ACK: cx_toast(ui, "Event acknowledged; diagnostic history retained"); break;
    case CX_FILTER: ui->fault_filter = !ui->fault_filter; ui->scroll = 0; break;
    case CX_CONFIRM:
        if (ui->modal == CX_MODAL_SOS) cx_toast(ui, "SOS drill complete. No call placed.");
        if (ui->modal == CX_MODAL_PHONE) { ui->phone = !ui->phone; cx_toast(ui, ui->phone ? "Demo call active" : "Demo call ended"); }
        if (ui->modal == CX_MODAL_OTA) { ui->pending = 1; ui->ota_progress = 0; }
        if (ui->modal == CX_MODAL_VOICE) cx_page(ui, value ? CX_MAP : CX_HEALTH);
        ui->modal = CX_MODAL_NONE;
        break;
    case CX_CANCEL: ui->modal = CX_MODAL_NONE; break;
    case CX_TRIP_RESET: ui->trip_base = status->distance_mm; ui->tick_base = status->moving_ticks; cx_toast(ui, "Trip reset"); break;
    case CX_MORE: ui->scroll = bound(ui->scroll + (float)value, 0, 12); break;
    case CX_INFO: ui->panel = !ui->panel; break;
    case CX_INDEX: ui->modal = CX_MODAL_INDEX; ui->focus = -1; break;
    case CX_INDEX_PAGE: ui->index_page = (unsigned)value; ui->focus = -1; break;
    case CX_INDEX_OPEN:
        ui->modal = CX_MODAL_NONE;
        cx_page(ui, (unsigned)value / 4);
        ui->tab[ui->page] = (unsigned)value % 4;
        ui->entry = 0;
        break;
    case CX_WEATHER_NEXT: {
        unsigned boundary = ((unsigned)(ui->weather_time/CX_WEATHER_SECONDS)+1)*CX_WEATHER_SECONDS;
        if (p->reduced)
            ui->weather_time = (float)(boundary%(CX_WEATHER_SECONDS*CX_WEATHER_COUNT));
        else {
            ui->weather_time = fmaxf(ui->weather_time,boundary-CX_WEATHER_DISSOLVE);
            ui->weather_advancing = 1;
        }
        break;
    }
    case CX_WEATHER_AUTO: ui->weather_paused = !ui->weather_paused; break;
    case CX_VALET_BAY:
        if (!ui->valet_state && value >= 0 && value < 3) ui->valet_bay = (unsigned)value;
        else cx_toast(ui,"Select a bay at drop-off");
        break;
    case CX_VALET_RUN:
        if (ui->valet_state == 0 || ui->valet_state == 2) ++ui->valet_state;
        else ui->valet_paused = !ui->valet_paused;
        break;
    case CX_VALET_BLOCK: ui->valet_blocked = !ui->valet_blocked; break;
    case CX_VALET_RESET:
        ui->valet_state = ui->valet_paused = ui->valet_blocked = 0;
        ui->valet_progress = 0; break;
    case CX_QUICK: ui->modal = CX_MODAL_QUICK; ui->focus = -1; break;
    default: break;
    }
    return (CxCommand){0};
}

int cx_hit(const CockpitSuite *ui, int x, int y)
{
    for (unsigned i = ui->spots_count; i > 0; --i) {
        CxHotspot b = ui->spots[i - 1];
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return (int)i - 1;
    }
    return -1;
}

static int slider_action(int action)
{
    return action == CX_CLIMATE || action == CX_FAN || action == CX_VOLUME || action == CX_LIGHT ||
           action == CX_BRIGHT || action == CX_MEDIA_SEEK;
}

static int slider_value(CxHotspot b, int x)
{
    float fraction = bound((float)(x - b.x) / (float)b.w, 0, 1);
    if (b.action == CX_CLIMATE) return 16 + (int)roundf(fraction * 14);
    if (b.action == CX_FAN) return (int)roundf(fraction * 7);
    if (b.action == CX_MEDIA_SEEK) return (int)roundf(fraction * 35);
    return (int)roundf(fraction * 100);
}

CxCommand cx_pointer(CockpitSuite *ui, int event, int x, int y, const CorexStatus *status)
{
    int hit = cx_hit(ui, x, y);
    ui->hovering = hit;
    if (event == CX_WHEEL_UP || event == CX_WHEEL_DOWN) {
        int change = event == CX_WHEEL_UP ? 1 : -1;
        return cx_action(ui, ui->page == CX_HEALTH ? CX_MORE : CX_SCALE, change, status);
    }
    if (event == CX_DOWN) {
        ui->gesture = 1;
        ui->pressing = ui->focus = hit;
        ui->anchor_x = ui->pointer_x = x;
        ui->anchor_y = ui->pointer_y = y;
        ui->hold_time = 0;
        ui->pressed_action = hit >= 0 ? ui->spots[hit].action : CX_NO_ACTION;
        ui->pressed_value = hit >= 0 ? ui->spots[hit].value : 0;
    }
    if ((event == CX_DOWN || event == CX_MOVE) && ui->gesture && ui->pressing >= 0 &&
        (unsigned)ui->pressing < ui->spots_count && slider_action(ui->pressed_action)) {
        return cx_action(ui, ui->pressed_action, slider_value(ui->spots[ui->pressing], x), status);
    }
    if (event == CX_MOVE && ui->gesture && ui->pressed_action < 0 && !ui->modal) {
        int delta_x = x - ui->pointer_x, delta_y = y - ui->pointer_y;
        if (ui->page == CX_MAP && ui->tab[CX_MAP] < 2 && ui->anchor_y < 490) {
            ui->map_pan_x = bound(ui->map_pan_x + delta_x, -125, 125);
            ui->map_pan_y = bound(ui->map_pan_y + delta_y, -60, 60);
        } else if (ui->page == CX_ASSIST && ui->tab[CX_ASSIST] == 1) {
            ui->angle += delta_x * 0.013f;
            ui->tilt = bound(ui->tilt + delta_y * 0.003f, -0.5f, 0.5f);
        }
    }
    if (event == CX_MOVE) { ui->pointer_x = x; ui->pointer_y = y; }
    if (event == CX_UP && ui->gesture) {
        int action = ui->pressed_action, value = ui->pressed_value;
        int dx = x - ui->anchor_x, dy = y - ui->anchor_y;
        ui->gesture = 0;
        ui->pressing = -1;
        if (ui->hold_time >= 0.65f && action == CX_INFO && abs(dx) < 24 && abs(dy) < 24)
            return cx_action(ui, CX_QUICK, 0, status);
        if (abs(dx) > 100 && abs(dy) < 75 && action < 0 && ui->anchor_y >= 490 && !ui->modal)
            cx_page(ui, (ui->page + (dx < 0 ? 1u : CX_PAGES - 1u)) % CX_PAGES);
        if (hit >= 0 && ui->spots[hit].action == action && ui->spots[hit].value == value && !slider_action(action))
            return cx_action(ui, action, value, status);
    }
    return (CxCommand){0};
}

CxCommand cx_key(CockpitSuite *ui, int key, int reverse, const CorexStatus *status)
{
    if (ui->launch_stage == 1 && (key == 27 || key == '\r' || key == ' '))
        return cx_action(ui, CX_SKIP, 0, status);
    if (key == 27) return cx_action(ui, ui->modal ? CX_CANCEL : COCKPIT_EXIT, 0, status);
    if (key == '\t' && ui->spots_count) {
        int count = (int)ui->spots_count;
        if (ui->focus < 0 || ui->focus >= count) ui->focus = reverse ? count - 1 : 0;
        else ui->focus = (ui->focus + (reverse ? count - 1 : 1)) % count;
        return (CxCommand){0};
    }
    if ((key == '\r' || key == ' ') && ui->focus >= 0 && (unsigned)ui->focus < ui->spots_count) {
        CxHotspot b = ui->spots[ui->focus];
        return cx_action(ui, b.action, slider_action(b.action) ? slider_value(b, b.x + b.w / 2) : b.value, status);
    }
    if (ui->modal) return (CxCommand){0};
    if ((key == 'f' || key == 'F') && ui->page == CX_ASSIST &&
        (ui->tab[CX_ASSIST] == 4 || ui->tab[CX_ASSIST] == 5))
        return cx_action(ui, CX_TAB, ui->tab[CX_ASSIST] == 5 ? 4 : 5, status);
    if (key == 'q') return cx_action(ui, CX_QUICK, 0, status);
    if (ui->launch_stage) {
        if (ui->launch_stage == 2 && key >= '1' && key <= '4') return cx_action(ui, CX_MODE, key - '1', status);
        return (CxCommand){0};
    }
    if (key == 'm' || key == 'M') return cx_action(ui, CX_CHOOSE_MODE, 0, status);
    if (key >= '1' && key <= '4') return cx_action(ui, key - '1', 0, status);
    if (key == 'd' || key == 'D') return cx_action(ui, COCKPIT_DIAGNOSTICS, 0, status);
    if (key == 'a') cx_page(ui, CX_ASSIST);
    if (key == 'n') cx_page(ui, CX_MAP);
    if (key == 'v') cx_page(ui, CX_CONTROLS);
    if (key == 's') cx_page(ui, CX_SETTINGS);
    if (key == 'h') cx_page(ui, CX_DASH);
    if (key == '+' || key == '-') return cx_action(ui, CX_SCALE, key == '+' ? 1 : -1, status);
    return (CxCommand){0};
}

void cx_pinch(CockpitSuite *ui, float ratio, float twist)
{
    if (!isfinite(ratio) || ratio <= 0 || !isfinite(twist)) return;
    ui->pressed_action = CX_NO_ACTION;
    ui->pressing = -1;
    if (ui->page == CX_MAP) ui->map_zoom = bound(ui->map_zoom * ratio, 0.8f, 2.5f);
    if (ui->page == CX_ASSIST) { ui->zoom = bound(ui->zoom * ratio, 0.7f, 1.6f); ui->angle += twist; }
}
