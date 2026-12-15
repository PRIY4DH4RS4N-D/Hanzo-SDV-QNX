#include "cockpit.h"
#include "cockpit_suite.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t pixels[COCKPIT_W * COCKPIT_HGT];

static void advance(CorexEngine *engine, uint64_t *time, unsigned milliseconds)
{
    for (unsigned elapsed = 0; elapsed < milliseconds; elapsed += COREX_TICK_MS) {
        *time += COREX_TICK_MS * 1000u;
        for (unsigned zone = 0; zone < COREX_ZONE_COUNT; ++zone) {
            if (engine->status.scenario == COREX_ZONE_LOSS && zone == COREX_REAR)
                continue;
            CorexSample sample = corex_simulate(engine->status.scenario, zone, elapsed);
            corex_receive(engine, zone, sample, *time);
        }
        corex_tick(engine, *time);
    }
}

static void save_pixels(const char *path)
{
    FILE *file = fopen(path, "wb");
    assert(file);
    fprintf(file, "P6\n%d %d\n255\n", COCKPIT_W, COCKPIT_HGT);
    for (size_t i = 0; i < sizeof(pixels) / sizeof(pixels[0]); ++i) {
        fputc((pixels[i] >> 16) & 255u, file);
        fputc((pixels[i] >> 8) & 255u, file);
        fputc(pixels[i] & 255u, file);
    }
    assert(fclose(file) == 0);
}

static void save_frame(const char *path, const CorexStatus *status)
{
    cockpit_draw(pixels, status, 1, 0);
    save_pixels(path);
}

static void test_weather_and_pointer(const CorexStatus *status)
{
    CockpitSuite ui;
    cx_init(&ui);
    ui.seconds = 2;
    ui.weather_time = 9.9f;
    cx_tick(&ui, status, 1, .2f);
    assert(ui.weather_time > 10 && ui.weather_time < 10.2f);
    cx_action(&ui, CX_WEATHER_AUTO, 0, status);
    float paused = ui.weather_time;
    cx_tick(&ui, status, 1, 1);
    assert(ui.weather_time == paused);
    cx_action(&ui, CX_WEATHER_NEXT, 0, status);
    assert(ui.weather_advancing);
    cx_tick(&ui, status, 1, 3);
    assert(!ui.weather_advancing && ui.weather_time == 20);
    ui.profiles[0].reduced = 1;
    ui.weather_time = 50;
    cx_action(&ui, CX_WEATHER_NEXT, 0, status);
    assert(ui.weather_time == 0);
    ui.profiles[0].reduced = 0;

    CockpitMotion motion = {66, .4f, 1, .7f};
    cx_draw(pixels, &ui, status, 1, motion);
    uint32_t plain = pixels[205*COCKPIT_W+196];
    cx_pointer(&ui, CX_MOVE, 200, 208, status);
    cx_tick(&ui, status, 1, .4f);
    cx_draw(pixels, &ui, status, 1, motion);
    assert(pixels[205*COCKPIT_W+196] != plain);
    ui.profiles[0].reduced = 1;
    cx_draw(pixels, &ui, status, 1, motion);
    assert(pixels[205*COCKPIT_W+196] == plain);
    puts("PASS weather timing, manual advance, pause, wrap and pointer response");
}

static void test_intro_handoff_and_traffic(const CorexStatus *status)
{
    static const int panels[][2] = {{1920,1080},{800,480},{1024,768},{2560,1080}};
    for (unsigned i=0; i<sizeof(panels)/sizeof(*panels); ++i) {
        int size[2],offset[2];
        int w = panels[i][0], h = panels[i][1];
        cx_fit_viewport(w,h,size,offset);
        int area_error = w*size[1]-h*size[0];
        assert(area_error<=w/2+h/2 && area_error>=-w/2-h/2);
        assert(size[0]>=COCKPIT_W && size[1]>=COCKPIT_HGT && offset[0]>=0 && offset[1]>=0);
    }
    CockpitSuite ui;
    cx_init(&ui);
    ui.seconds = 16;
    CockpitMotion motion = {66,.3f,1,.5f};
    cx_tick(&ui,status,1,2.f);
    assert(ui.traffic_seconds==2 && ui.traffic_metres>36 && ui.traffic_metres<37);
    ui.profiles[0].reduced = 1;
    cx_tick(&ui,status,1,2.f);
    assert(ui.traffic_seconds==2);
    double held=ui.traffic_metres;
    assert(held>36 && held<37);
    CorexStatus stopped=*status;
    stopped.speed_tenths=0;
    CockpitSuite scene=ui;
    scene.profiles[0].reduced=0;
    cx_tick(&scene,&stopped,1,1.f);
    assert(scene.traffic_metres==held);
    for (unsigned i=0;i<CX_WEATHER_COUNT;++i) {
        scene.weather_time=i*CX_WEATHER_SECONDS;
        scene.traffic_metres=0;
        cx_draw(pixels,&scene,status,1,motion);
        uint32_t strip[200];
        for (int x=0;x<200;++x) strip[x]=pixels[365*COCKPIT_W+x];
        scene.traffic_metres=17;
        cx_draw(pixels,&scene,status,1,motion);
        int changed=0;
        for (int x=0;x<200;++x) changed+=strip[x]!=pixels[365*COCKPIT_W+x];
        assert(changed>20);
    }
    ui.profiles[0].reduced = 0;
    cx_action(&ui,CX_THEME,CX_THEME_COUNT-1,status);
    assert(ui.profiles[0].theme==CX_THEME_COUNT-1);
    cx_action(&ui,CX_THEME,CX_THEME_COUNT,status);
    assert(ui.profiles[0].theme==CX_THEME_COUNT-1);

    cx_draw(pixels,&ui,status,1,motion);
    static uint32_t dashboard[COCKPIT_W*COCKPIT_HGT];
    memcpy(dashboard,pixels,sizeof(dashboard));
    ui.launch_stage = 1;
    if (cx_prepare_intro()) {
        // Adjacent display times must not hold the same studio image.
        for (int i=0;i<2;++i) {
            static uint32_t previous[1024*468];
            ui.launch_time=i?11.4f:7.4f;
            cx_draw(pixels,&ui,status,1,motion);
            memcpy(previous,pixels+66*1024,sizeof(previous));
            ui.launch_time+=1.f/60;
            cx_draw(pixels,&ui,status,1,motion);
            assert(memcmp(previous,pixels+66*1024,sizeof(previous))!=0);
        }
        puts("PASS native flank and rear subframe motion");
    }
    ui.launch_time = CX_INTRO_SECONDS;
    cx_draw(pixels,&ui,status,1,motion);
    assert(ui.spots_count==1 && ui.spots[0].action==CX_SKIP);
    assert(memcmp(dashboard,pixels,sizeof(dashboard))==0);
    puts("PASS traffic travel, palette selection, viewport proportions and cinematic handoff");
}

static void test_suite(const CorexStatus *initial, const char *dest)
{
    CockpitSuite ui;
    cx_init(&ui);
    CorexStatus status = *initial;
    CockpitMotion motion = {66, 0.4f, 1, 0.7f};
    ui.launch_stage = 1;
    ui.launch_time = 5;
    cx_draw(pixels, &ui, &status, 1, motion);
    assert(ui.spots_count == 1 && ui.spots[0].action == CX_SKIP);
    cx_key(&ui, ' ', 0, &status);
    assert(ui.launch_stage == 0);
    if (dest) {
        char frame[260];
        snprintf(frame, sizeof(frame), "%s/ignition.ppm", dest);
        save_pixels(frame);
    }
    ui.launch_stage = 2;
    cx_draw(pixels, &ui, &status, 1, motion);
    assert(ui.spots_count == 4);
    if (dest) {
        char frame[260];
        snprintf(frame, sizeof(frame), "%s/modes.ppm", dest);
        save_pixels(frame);
    }
    CxCommand selected = cx_key(&ui, '3', 0, &status);
    assert(!ui.launch_stage && selected.operation == COREX_CONFIGURE && (selected.value & 255u) == COREX_SPORT);
    cx_action(&ui, CX_INDEX, 0, &status);
    unsigned indexed = 0;
    for (int batch = 0; batch < 12; ++batch) {
        cx_action(&ui, CX_INDEX_PAGE, batch, &status);
        cx_draw(pixels, &ui, &status, 1, motion);
        for (unsigned j = 0; j < ui.spots_count; ++j) {
            CxHotspot spot = ui.spots[j];
            if (spot.action != CX_INDEX_OPEN) continue;
            ++indexed;
            cx_action(&ui, spot.action, spot.value, &status);
            assert(!ui.modal && ui.page == (unsigned)spot.value / 4 && ui.tab[ui.page] == (unsigned)spot.value % 4);
            cx_action(&ui, CX_INDEX, 0, &status);
        }
    }
    assert(indexed == 136);
    cx_action(&ui, CX_CANCEL, 0, &status);
    puts("PASS ignition, drive chooser and 136 feature index destinations");
    cx_action(&ui,CX_VALET_BAY,2,&status);
    cx_action(&ui,CX_VALET_RUN,0,&status);
    cx_tick(&ui,&status,1,3);
    float progress=ui.valet_progress;
    cx_action(&ui,CX_VALET_BLOCK,0,&status);
    cx_tick(&ui,&status,1,3);
    assert(ui.valet_progress==progress);
    cx_action(&ui,CX_VALET_BLOCK,0,&status);
    cx_tick(&ui,&status,1,9);
    assert(ui.valet_state==2 && ui.valet_bay==2);
    cx_action(&ui,CX_VALET_RUN,0,&status);
    cx_tick(&ui,&status,1,10);
    assert(ui.valet_state==0 && ui.valet_progress==0);
    static const unsigned tabs[] = {1,5,3,3,5,3};
    for (unsigned page = 0; page < CX_PAGES; ++page) {
        cx_page(&ui, page);
        for (unsigned tab = 0; tab < tabs[page]; ++tab) {
            cx_action(&ui, CX_TAB, (int)tab, &status);
            for (unsigned tick = 0; tick < 32; ++tick) {
                ++status.ticks;
                cx_tick(&ui, &status, 1, 0.05f);
            }
            cx_draw(pixels, &ui, &status, 1, motion);
            assert(ui.spots_count >= 8 && ui.spots_count < 52);
            for (unsigned index = 0; index < ui.spots_count; ++index) {
                CxHotspot b = ui.spots[index];
                assert(b.x >= 0 && b.y >= 0 && b.x + b.w <= COCKPIT_W && b.y + b.h <= COCKPIT_HGT);
            }
            if (dest) {
                char filename[260];
                snprintf(filename, sizeof(filename), "%s/page-%u-%u.ppm", dest, page, tab);
                save_pixels(filename);
            }
        }
    }

    cx_page(&ui, CX_CONTROLS);
    cx_action(&ui, CX_TAB, 0, &status);
    cx_tick(&ui, &status, 1, 0.5f);
    cx_draw(pixels, &ui, &status, 1, motion);
    int hit = cx_hit(&ui, 335, 320);
    assert(hit >= 0 && ui.spots[hit].action == CX_CLIMATE);
    cx_pointer(&ui, CX_DOWN, 600, 320, &status);
    cx_pointer(&ui, CX_MOVE, 606, 320, &status);
    cx_pointer(&ui, CX_UP, 606, 320, &status);
    assert(ui.profiles[0].climate == 30);
    cx_action(&ui, CX_PROFILE, 1, &status);
    assert(ui.profiles[ui.profile].climate == 20);
    cx_action(&ui, CX_MOTION, 0, &status);
    assert(ui.profiles[1].reduced == 1);
    cx_page(&ui, CX_DASH);
    cx_draw(pixels, &ui, &status, 1, motion);
    cx_pointer(&ui, CX_DOWN, 126, 419, &status);
    cx_tick(&ui, &status, 1, 0.7f);
    cx_pointer(&ui, CX_UP, 126, 419, &status);
    assert(ui.modal == CX_MODAL_QUICK);
    cx_tick(&ui, &status, 1, 0.1f);
    cx_draw(pixels, &ui, &status, 1, motion);
    assert(ui.spots_count == 7);
    cx_action(&ui, CX_PAGE + CX_CONTROLS, 0, &status);
    assert(ui.modal == CX_MODAL_NONE && ui.page == CX_CONTROLS);
    CorexStatus stopped = status;
    stopped.speed_tenths = 0;
    cx_action(&ui, CX_LOCK, 0, &stopped);
    cx_action(&ui, CX_DOOR, 0, &stopped);
    assert(!ui.door);
    cx_action(&ui, CX_LOCK, 0, &stopped);
    cx_action(&ui, CX_DOOR, 0, &stopped);
    cx_action(&ui, CX_BONNET, 0, &stopped);
    cx_action(&ui, CX_BOOT, 0, &stopped);
    cx_action(&ui, CX_WINDOW, 0, &stopped);
    cx_tick(&ui, &stopped, 1, 0.1f);
    assert(ui.door_amount == 1 && ui.bonnet_amount == 1 && ui.boot_amount == 1 && ui.window_amount == 1);
    cx_page(&ui, CX_ASSIST);
    cx_action(&ui, CX_TAB, 1, &status);
    cx_pinch(&ui, 1.4f, 0.7f);
    assert(ui.zoom > 1.3f && ui.angle > 0.5f);
    cx_action(&ui, CX_EXPLODE, 0, &status);
    cx_tick(&ui, &status, 1, 0.1f);
    assert(ui.explode_amount > 0.7f);
    CxCommand following = cx_action(&ui, CX_ASSIST_CASE, 7, &status);
    assert(following.operation == COREX_ASSIST_CONFIG && (following.value & (COREX_ACC | COREX_FOLLOW)) ==
           (COREX_ACC | COREX_FOLLOW));
    CxCommand disabled = cx_action(&ui, CX_ACC, 0, &status);
    assert(disabled.operation == COREX_ASSIST_CONFIG && !(disabled.value & COREX_ACC));
    cx_action(&ui, CX_SOS, 0, &status);
    assert(ui.modal == CX_MODAL_SOS);
    cx_key(&ui, 27, 0, &status);
    assert(ui.modal == CX_MODAL_NONE);
    cx_action(&ui, CX_OTA, 0, &status);
    cx_action(&ui, CX_CONFIRM, 0, &status);
    for (unsigned tick = 0; tick < 150; ++tick) cx_tick(&ui, &status, 1, 0.05f);
    assert(ui.version == 2 && !ui.pending);
    cx_action(&ui, CX_ROLLBACK, 0, &status);
    assert(ui.version == 1);
    cx_action(&ui, CX_LINK, 2, &status);
    assert(ui.link == 2 && ui.bluetooth);
    cx_action(&ui, CX_PHONE, 0, &status);
    cx_action(&ui, CX_CONFIRM, 0, &status);
    assert(ui.phone);
    cx_action(&ui, CX_BT, 0, &status);
    assert(!ui.link && !ui.bluetooth && !ui.phone);
    cx_action(&ui, CX_VOICE, 0, &status);
    cx_action(&ui, CX_CONFIRM, 1, &status);
    assert(ui.page == CX_MAP);
    cx_action(&ui, CX_ROUTE, 0, &status);
    cx_tick(&ui, &status, 1, 0.2f);
    assert(ui.route_progress > 0);
    CxCommand drive = cx_action(&ui, CX_MODE, COREX_SPORT, &status);
    assert(drive.operation == COREX_CONFIGURE && (drive.value & 255u) == COREX_SPORT);
    cx_action(&ui, CX_MEDIA_PLAY, 0, &status);
    cx_action(&ui, CX_MEDIA_SEEK, 35, &status);
    cx_tick(&ui, &status, 1, 1.1f);
    assert(ui.playing && ui.track == 1 && ui.media_pos == 0);
    cx_action(&ui, CX_SYNC, 0, &status);
    cx_action(&ui, CX_V2X, 0, &status);
    cx_action(&ui, CX_HEALTH_SCAN, 0, &status);
    cx_tick(&ui, &status, 1, 3);
    assert(ui.sync_progress == 1 && ui.scan_progress == 1 && ui.beacon_count == 12);
    if (dest) {
        char prefs[260], snapshot[260];
        snprintf(prefs, sizeof(prefs), "%s/profile-test.txt", dest);
        snprintf(snapshot, sizeof(snapshot), "%s/snapshot-test.json", dest);
        remove(prefs);
        remove(snapshot);
        assert(cx_save(&ui, prefs) == 0);
        CockpitSuite loaded;
        cx_init(&loaded);
        cx_load(&loaded, prefs);
        assert(loaded.profile == ui.profile && loaded.profiles[0].climate == 30 && loaded.profiles[1].reduced == 1);
        assert(cx_export_snapshot(&ui, &status, snapshot) == 0);
        FILE *file = fopen(snapshot, "r");
        assert(file);
        char json[256];
        assert(fgets(json, sizeof(json), file) && strstr(json, "\"source\":\"HANZO SDV bench\"") &&
               strstr(json, "\"bench_version\":1"));
        assert(fclose(file) == 0);
        remove(prefs);
        remove(snapshot);
    }
    puts("PASS 20 layouts, gestures, quick access, profiles, snapshots, media and OTA");
}

int main(int argc, char **argv)
{
    uint64_t now = 1000000;
    CorexEngine engine;
    corex_init(&engine, now);
    assert(engine.status.state == COREX_READY);

    advance(&engine, &now, 4000);
    assert(engine.status.state == COREX_TRACKING && engine.status.speed_tenths == 660);
    assert(engine.status.online == 15 && engine.status.last_jitter_us == 0);
    if (argc >= 2) save_frame(argv[1], &engine.status);

    corex_select(&engine, COREX_OBSTACLE);
    advance(&engine, &now, 1600);
    assert(engine.status.state == COREX_BRAKING && engine.status.speed_tenths < 660);
    if (argc >= 3) save_frame(argv[2], &engine.status);
    advance(&engine, &now, 3000);
    assert(engine.status.state == COREX_BRAKING && engine.status.speed_tenths == 0);

    corex_select(&engine, COREX_ZONE_LOSS);
    advance(&engine, &now, 400);
    assert(engine.status.online == 15);
    advance(&engine, &now, 100);
    assert(engine.status.state == COREX_ZONE_TIMEOUT && engine.status.online == 11);

    corex_select(&engine, COREX_OVERHEAT);
    advance(&engine, &now, 4000);
    assert(engine.status.state == COREX_THERMAL_LIMIT && engine.status.speed_tenths == 280);

    corex_select(&engine, COREX_CRUISE);
    advance(&engine, &now, 4000);
    assert(engine.status.state == COREX_TRACKING && engine.status.speed_tenths == 660);

    assert(cockpit_hit(100, 532) == COREX_CRUISE);
    assert(cockpit_hit(375, 532) == COREX_OBSTACLE);
    assert(cockpit_hit(625, 532) == COREX_ZONE_LOSS);
    assert(cockpit_hit(875, 532) == COREX_OVERHEAT);
    assert(cockpit_hit(961, 40) == COCKPIT_EXIT);
    assert(cockpit_hit(872, 40) == COCKPIT_DIAGNOSTICS);
    assert(cockpit_hit(260, 512) == -1 && cockpit_hit(900, 578) == -1);
    test_weather_and_pointer(&engine.status);
    test_intro_handoff_and_traffic(&engine.status);
    test_suite(&engine.status, argc >= 4 ? argv[3] : NULL);
    assert(corex_configure(&engine, (CorexDrive){COREX_SPORT, COREX_REVERSE, 2, 0}) < 0);
    assert(corex_configure(&engine, (CorexDrive){COREX_SPORT, COREX_DRIVE, 2, 0}) == 0);
    advance(&engine, &now, 4500);
    assert(engine.status.speed_tenths == 920 && engine.status.motor_rpm == 5520);
    assert(corex_configure(&engine, (CorexDrive){COREX_ECO, COREX_PARK, 3, 2}) == 0);
    advance(&engine, &now, 5000);
    assert(engine.status.speed_tenths == 0);
    puts("PASS cruise, obstacle stop, zone timeout, thermal limit, recovery, and cockpit hit areas");
    return 0;
}
