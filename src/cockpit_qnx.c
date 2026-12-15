#define _POSIX_C_SOURCE 200809L
#include "cockpit.h"
#include "cockpit_audio.h"
#include "cockpit_suite.h"

#include <errno.h>
#include <ifaddrs.h>
#include <math.h>
#include <net/if.h>
#include <screen/screen.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/keycodes.h>
#include <sys/socket.h>

typedef struct { int id, x, y, active; } Contact;

typedef struct {
    screen_context_t context;
    screen_window_t window;
    screen_event_t event;
    int display_size[2];
    int buffer_size[2];
    int offset[2];
    int mouse_down;
    int pinched;
    Contact contacts[2];
} CockpitScreen;

static volatile sig_atomic_t stopping;

static void stop(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

static unsigned wifi_available(void)
{
    struct ifaddrs *interfaces = NULL;
    if (getifaddrs(&interfaces) != 0) return 0;
    unsigned up = 0;
    for (const struct ifaddrs *i = interfaces; i; i = i->ifa_next) {
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP) &&
            (strncmp(i->ifa_name, "bcm", 3) == 0 || strncmp(i->ifa_name, "wlan", 4) == 0)) {
            up = 1;
            break;
        }
    }
    freeifaddrs(interfaces);
    return up;
}

static int open_screen(CockpitScreen *screen)
{
    const int format = SCREEN_FORMAT_RGBX8888;
    const int usage = SCREEN_USAGE_WRITE;
    const int visible = 1;
    if (screen_create_context(&screen->context, SCREEN_APPLICATION_CONTEXT) != 0 ||
        screen_create_window(&screen->window, screen->context) != 0 ||
        screen_create_event(&screen->event) != 0)
        return -1;

    screen_display_t display;
    if (screen_get_window_property_pv(screen->window, SCREEN_PROPERTY_DISPLAY, (void **)&display) != 0 ||
        screen_get_display_property_iv(display, SCREEN_PROPERTY_SIZE, screen->display_size) != 0)
        return -1;
    if (screen->display_size[0] <= 0 || screen->display_size[1] <= 0) {
        errno = ENODEV;
        return -1;
    }
    cx_fit_viewport(screen->display_size[0],screen->display_size[1],screen->buffer_size,screen->offset);

    if (screen_set_window_property_cv(screen->window, SCREEN_PROPERTY_ID_STRING, 9, "HANZO SDV") != 0 ||
        screen_set_window_property_iv(screen->window, SCREEN_PROPERTY_FORMAT, &format) != 0 ||
        screen_set_window_property_iv(screen->window, SCREEN_PROPERTY_USAGE, &usage) != 0 ||
        screen_set_window_property_iv(screen->window, SCREEN_PROPERTY_SIZE, screen->display_size) != 0 ||
        screen_set_window_property_iv(screen->window, SCREEN_PROPERTY_BUFFER_SIZE, screen->buffer_size) != 0 ||
        screen_create_window_buffers(screen->window, 2) != 0 ||
        screen_set_window_property_iv(screen->window, SCREEN_PROPERTY_VISIBLE, &visible) != 0)
        return -1;
    return 0;
}

static int present(CockpitScreen *screen, const uint32_t *pixels)
{
    screen_buffer_t buffers[2];
    void *address;
    int stride;
    int dirty[] = {0, 0, screen->buffer_size[0], screen->buffer_size[1]};
    if (screen_get_window_property_pv(screen->window, SCREEN_PROPERTY_RENDER_BUFFERS,
                                      (void **)buffers) != 0 ||
        screen_get_buffer_property_pv(buffers[0], SCREEN_PROPERTY_POINTER, &address) != 0 ||
        screen_get_buffer_property_iv(buffers[0], SCREEN_PROPERTY_STRIDE, &stride) != 0)
        return -1;

    // Clear letterbox margins only. Screen uses little-endian BGRA.
    int left=screen->offset[0]*4, top=screen->offset[1];
    unsigned char *row=address;
    if (top) memset(row,0,(size_t)top*stride);
    row+=top*stride;
    for (int y=0;y<COCKPIT_HGT;++y,row+=stride) {
        memset(row,0,left);
        uint32_t *dest=(uint32_t *)(row+left);
        for (int x=0;x<COCKPIT_W;++x) dest[x]=pixels[x]|0xff000000u;
        pixels+=COCKPIT_W;
        memset(row+left+4*COCKPIT_W,0,4*(screen->buffer_size[0]-COCKPIT_W)-left);
    }
    int bottom=screen->buffer_size[1]-COCKPIT_HGT-top;
    if (bottom) memset(row,0,(size_t)bottom*stride);
    return screen_post_window(screen->window, buffers[0], 1, dirty, 0);
}

static int point_in_window(CockpitScreen *screen, int point[2])
{
    screen_event_t event = screen->event;
    int flags = 0;
    screen_get_event_property_iv(event, SCREEN_PROPERTY_FLAGS, &flags);
    if ((flags & SCREEN_FLAG_SOURCE_POSITION_VALID) &&
        screen_get_event_property_iv(event, SCREEN_PROPERTY_SOURCE_POSITION, point) == 0) {
        point[0] -= screen->offset[0];
        point[1] -= screen->offset[1];
        return 0;
    }
    if (screen_get_event_property_iv(event, SCREEN_PROPERTY_POSITION, point) != 0) return -1;
    point[0] = point[0] * screen->buffer_size[0] / screen->display_size[0] - screen->offset[0];
    point[1] = point[1] * screen->buffer_size[1] / screen->display_size[1] - screen->offset[1];
    return 0;
}

static CxCommand screen_input(CockpitScreen *screen, CockpitSuite *ui, int type, const CorexStatus *status)
{
    screen_event_t event = screen->event;
    if (type == SCREEN_EVENT_KEYBOARD) {
        int flags = 0, key;
        int modifiers = 0;
        if (screen_get_event_property_iv(event, SCREEN_PROPERTY_FLAGS, &flags) != 0 ||
            !(flags & SCREEN_FLAG_KEY_DOWN) ||
            screen_get_event_property_iv(event, SCREEN_PROPERTY_SYM, &key) != 0)
            return (CxCommand){0};
        screen_get_event_property_iv(event, SCREEN_PROPERTY_MODIFIERS, &modifiers);
        if (key == KEYCODE_ESCAPE) key = 27;
        if (key == KEYCODE_TAB) key = '\t';
        if (key == KEYCODE_RETURN) key = '\r';
        int reverse = (modifiers & KEYMOD_SHIFT) != 0;
        if (key == KEYCODE_LEFT || key == KEYCODE_RIGHT) {
            if (ui->focus >= 0 && (unsigned)ui->focus < ui->spots_count) {
                CxHotspot spot = ui->spots[ui->focus];
                const CxProfile p = ui->profiles[ui->profile];
                int value = 0, is_slider = 1;
                switch (spot.action) {
                case CX_CLIMATE: value = (int)p.climate; break;
                case CX_FAN: value = (int)p.fan; break;
                case CX_VOLUME: value = (int)p.volume; break;
                case CX_LIGHT: value = (int)p.glow; break;
                case CX_BRIGHT: value = (int)p.brightness; break;
                case CX_MEDIA_SEEK: value = (int)ui->media_pos; break;
                default: is_slider = 0; break;
                }
                if (is_slider) return cx_action(ui, spot.action, value + (key == KEYCODE_RIGHT ? 1 : -1), status);
            }
            if (!ui->modal)
                cx_page(ui, (ui->page + (key == KEYCODE_RIGHT ? 1u : CX_PAGES - 1u)) % CX_PAGES);
            return (CxCommand){0};
        }
        return cx_key(ui, key, reverse, status);
    }
    if (type == SCREEN_EVENT_CLOSE) {
        screen_window_t closed = NULL;
        screen_get_event_property_pv(event, SCREEN_PROPERTY_WINDOW, (void **)&closed);
        return (CxCommand){0, closed == screen->window};
    }
    if (type != SCREEN_EVENT_POINTER && type != SCREEN_EVENT_MTOUCH_TOUCH &&
        type != SCREEN_EVENT_MTOUCH_MOVE && type != SCREEN_EVENT_MTOUCH_RELEASE)
        return (CxCommand){0};
    int point[2];
    if (point_in_window(screen,point)!=0) {
        if (type==SCREEN_EVENT_POINTER && !screen->mouse_down) {
            ui->pointer_x = ui->pointer_y = -1;
            ui->hovering = -1;
        }
        return (CxCommand){0};
    }

    if (type == SCREEN_EVENT_POINTER) {
        if (screen->contacts[0].active || screen->contacts[1].active) return (CxCommand){0};
        int buttons = 0, wheel = 0;
        screen_get_event_property_iv(event, SCREEN_PROPERTY_BUTTONS, &buttons);
        screen_get_event_property_iv(event, SCREEN_PROPERTY_MOUSE_WHEEL, &wheel);
        int down = (buttons & SCREEN_LEFT_MOUSE_BUTTON) != 0;
        int phase = down == screen->mouse_down ? CX_MOVE : down ? CX_DOWN : CX_UP;
        screen->mouse_down = down;
        if (wheel) phase = wheel > 0 ? CX_WHEEL_UP : CX_WHEEL_DOWN;
        return cx_pointer(ui, phase, point[0], point[1], status);
    }

    int id = 0;
    screen_get_event_property_iv(event, SCREEN_PROPERTY_TOUCH_ID, &id);
    int index = -1;
    for (int i = 0; i < 2; ++i) {
        if (screen->contacts[i].active && screen->contacts[i].id == id) index = i;
    }
    if (index < 0 && type == SCREEN_EVENT_MTOUCH_TOUCH) {
        for (int i = 0; i < 2; ++i) {
            if (!screen->contacts[i].active) { index = i; break; }
        }
    }
    if (index < 0) return (CxCommand){0};
    int both = screen->contacts[0].active && screen->contacts[1].active;
    float dx = screen->contacts[1].x - screen->contacts[0].x;
    float dy = screen->contacts[1].y - screen->contacts[0].y;
    float previous = both ? hypotf(dx, dy) : 0;
    float angle = both ? atan2f(dy, dx) : 0;
    screen->contacts[index] = (Contact){id, point[0], point[1], type != SCREEN_EVENT_MTOUCH_RELEASE};
    if (type == SCREEN_EVENT_MTOUCH_RELEASE && screen->pinched) {
        if (!screen->contacts[0].active && !screen->contacts[1].active) {
            screen->pinched = 0;
            ui->gesture = 0;
            ui->pressing = -1;
        }
        return (CxCommand){0};
    }
    if (screen->contacts[0].active && screen->contacts[1].active) {
        screen->pinched = 1;
        if (both && previous >= 8) {
            dx = screen->contacts[1].x - screen->contacts[0].x;
            dy = screen->contacts[1].y - screen->contacts[0].y;
            cx_pinch(ui, hypotf(dx, dy) / previous, remainderf(atan2f(dy, dx) - angle, 6.2831853f));
        }
        return (CxCommand){0};
    }
    if (screen->pinched) return (CxCommand){0};
    return cx_pointer(ui, type == SCREEN_EVENT_MTOUCH_TOUCH ? CX_DOWN :
                      type == SCREEN_EVENT_MTOUCH_RELEASE ? CX_UP : CX_MOVE, point[0], point[1], status);
}

int main(int argc, char **argv)
{
    CockpitScreen screen = {0};
    CockpitSuite ui;
    CockpitAudio audio = {0};
    cx_init(&ui);
    const char *home = getenv("HOME");
    char prefs[448];
    int n = snprintf(prefs, sizeof(prefs), "%s/.sdv-corex-profiles", home ? home : ".");
    int has_prefs = n > 0 && (size_t)n < sizeof(prefs);
    if (has_prefs) cx_load(&ui, prefs);
    char snapshot[448];
    n = snprintf(snapshot, sizeof(snapshot), "%s/sdv-corex-bench-snapshot.json", home ? home : ".");
    int has_snapshot = n > 0 && (size_t)n < sizeof(snapshot);
    int tour = argc == 2 && strcmp(argv[1], "--tour") == 0;
    uint32_t *pixels = malloc(COCKPIT_W * COCKPIT_HGT * sizeof(*pixels));
    int result = 1;
    if (!pixels || open_screen(&screen) != 0) {
        perror("opening the QNX Screen cockpit");
        goto cleanup;
    }

    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    printf("Intro source: %s\n",cx_prepare_intro()?"native 1024x468":"studio fallback");
    cx_audio_start(&audio);
    printf("Screen %dx%d, buffer %dx%d\n", screen.display_size[0], screen.display_size[1],
           screen.buffer_size[0], screen.buffer_size[1]);
    fflush(stdout);
    const uint64_t frame_period = 16667;
    const uint64_t started = corex_now();
    uint64_t next_draw = started;
    uint64_t previous_frame = started;
    uint64_t next_sample = started;
    uint64_t next_network = started;
    ui.launch_stage = 1;
    uint64_t film_started = started;
    uint64_t next_tour = started + (CX_INTRO_SECONDS + 2) * 1000000u;
    uint64_t save_after = 0;
    unsigned saved_revision = ui.revision;
    unsigned tour_screen = 0;
    unsigned measured_frames = 0, shot_frames[2]={0,0};
    uint64_t shot_first[2]={0,0},shot_last[2]={0,0},shot_gap[2]={0,0};
    int measured = 0;
    int connected = 0;
    CorexStatus status = {0};
    CockpitMotion motion = {0};
    while (!stopping) {
        uint64_t now = corex_now();
        if (now >= next_network) {
            ui.wifi_up = wifi_available();
            next_network = now + 2000000;
        }
        if (now >= next_sample) {
            connected = corex_request(COREX_GET, 0, 0, (CorexSample){0}, &status) == 0;
            now = corex_now();
            next_sample = now + (connected ? 50000 : 250000);
        }
        if (now >= next_draw) {
            const float dt = fminf((float)(now - previous_frame) / 1000000.0f, 0.08f);
            const float target = connected ? status.speed_tenths / 10.0f : 0.0f;
            motion.speed_kmh += (target - motion.speed_kmh) * fminf(dt * 17.0f, 1.0f);
            motion.road_phase = fmodf(motion.road_phase + dt * motion.speed_kmh / 128.0f, 1.0f);
            motion.boot = fminf((float)(now - started) / 840000.0f, 1.0f);
            motion.alert = 0.5f + 0.5f * sinf((float)((now - started) % 850000u) * 0.0000073920f);
            previous_frame = now;
            cx_tick(&ui, &status, connected, dt);
            if (tour && now >= next_tour) {
                ++tour_screen;
                const unsigned pages[] = {CX_DASH, CX_ASSIST, CX_ASSIST, CX_ASSIST, CX_ASSIST, CX_MAP, CX_MAP, CX_MAP,
                    CX_CONTROLS, CX_CONTROLS, CX_CONTROLS, CX_HEALTH, CX_HEALTH, CX_HEALTH, CX_SETTINGS, CX_SETTINGS, CX_SETTINGS};
                if (tour_screen >= sizeof(pages) / sizeof(*pages)) break;
                const unsigned tabs[] = {0,0,1,2,3,0,1,2,0,1,2,0,1,2,0,1,2};
                cx_page(&ui, pages[tour_screen]);
                cx_action(&ui, CX_TAB, (int)tabs[tour_screen], &status);
                if (pages[tour_screen] == CX_MAP && tabs[tour_screen] == 2)
                    cx_action(&ui, CX_MEDIA_PLAY, 0, &status);
                else if (ui.playing) cx_action(&ui, CX_MEDIA_PLAY, 0, &status);
                printf("Tour page %u tab %u\n", ui.page, tabs[tour_screen]);
                fflush(stdout);
                next_tour = now + 1500000;
            }
            ui.launch_time = (float)(now - film_started) / 1000000.0f;
            if (ui.launch_stage == 1 && ui.launch_time >= CX_INTRO_SECONDS) ui.launch_stage = 0;
            cx_draw(pixels, &ui, &status, connected, motion);
            if (present(&screen, pixels) != 0) {
                perror("posting the cockpit frame");
                goto cleanup;
            }
            if (!measured && ui.launch_stage==1 && ui.launch_time>=5.7f &&
                ui.launch_time<CX_INTRO_SECONDS-CX_INTRO_DISSOLVE) {
                int shot=ui.launch_time>=9.75f;
                uint64_t posted=corex_now();
                if (!shot_frames[shot]++) shot_first[shot]=posted;
                else if (posted-shot_last[shot]>shot_gap[shot]) shot_gap[shot]=posted-shot_last[shot];
                shot_last[shot]=posted;
            }
            next_draw += frame_period;
            if (next_draw <= now) next_draw = now + frame_period;
            if (!measured && now - started >= CX_INTRO_SECONDS * 1000000u) {
                printf("Display cadence %.1f fps over the first 15 seconds\n",
                       measured_frames * 1000000.0 / (double)(now - started));
                fflush(stdout);
                for (int i=0;i<2;++i) if (shot_last[i]>shot_first[i])
                    printf("%s shot %.1f fps, longest post gap %.1f ms\n",i?"Rear":"Side",
                           (shot_frames[i]-1)*1000000.0/(shot_last[i]-shot_first[i]),shot_gap[i]/1000.0);
                fflush(stdout);
                measured = 1;
            }
            ++measured_frames;
            cx_audio_update(&audio, &ui);
            if (ui.synced && ui.sync_progress >= 1 && !ui.snapshot_result) {
                int saved = has_snapshot && connected && cx_export_snapshot(&ui, &status, snapshot) == 0;
                ui.snapshot_result = saved ? 1 : -1;
                cx_toast(&ui, saved ? "Local telemetry snapshot saved" : "Snapshot unavailable");
            }
            if (has_prefs && saved_revision != ui.revision) {
                if (!save_after) save_after = now + 300000;
                if (now >= save_after && !ui.gesture) {
                    if (cx_save(&ui, prefs) != 0) cx_toast(&ui, "Unable to save driver preferences");
                    saved_revision = ui.revision;
                    save_after = 0;
                }
            }
        }

        int type;
        now = corex_now();
        uint64_t wake = next_draw < next_sample ? next_draw : next_sample;
        uint64_t wait_ns = wake > now ? (wake - now) * 1000u : 0;
        if (screen_get_event(screen.context, screen.event, wait_ns) != 0 ||
            screen_get_event_property_iv(screen.event, SCREEN_PROPERTY_TYPE, &type) != 0) {
            if (errno == EINTR) continue;
            perror("reading QNX Screen events");
            goto cleanup;
        }
        unsigned previous_stage = ui.launch_stage;
        CxCommand cmd = screen_input(&screen, &ui, type, &status);
        if (previous_stage != 1 && ui.launch_stage == 1) film_started = corex_now();
        if (!cmd.operation && cmd.value == 1) break;
        if (cmd.operation) {
            if (corex_request(cmd.operation, cmd.value, 0, (CorexSample){0}, &status) != 0) {
                cx_toast(&ui, errno == EINVAL ? "Command blocked. Stop the simulated vehicle first." : "QNX supervisor unavailable");
            } else if (cmd.operation == COREX_CONFIGURE) {
                if (status.drive.gear == COREX_REVERSE && ui.page == CX_CONTROLS) {
                    cx_page(&ui, CX_ASSIST);
                    cx_action(&ui, CX_TAB, 1, &status);
                    cx_action(&ui, CX_CAMERA, 1, &status);
                }
                cx_toast(&ui, "Bench drive settings applied");
            }
            next_sample = corex_now();
        }
    }
    if (has_prefs && saved_revision != ui.revision) cx_save(&ui, prefs);
    result = 0;

cleanup:
    cx_audio_stop(&audio);
    if (screen.event) screen_destroy_event(screen.event);
    if (screen.window) screen_destroy_window(screen.window);
    if (screen.context) screen_destroy_context(screen.context);
    free(pixels);
    return result;
}
