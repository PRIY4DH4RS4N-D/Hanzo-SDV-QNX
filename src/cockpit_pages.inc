/* Drawn through the same framebuffer primitives as the instrument cluster. */
#include "visiondrive_telemetry.h"
static const char *const suite_pages[] = {"Dashboard", "Assist", "Navigation", "Controls", "Health", "Settings"};
static const char *const suite_tracks[] = {"Night Circuit", "Signal Drift", "Red Meridian"};
static const char *const suite_dest[] = {"Technology Park", "Charging Hub", "Test Circuit"};
static const char *const suite_profile_names[] = {"Daily", "Track", "Guest"};
static const char *const suite_modes[] = {"Eco", "Normal", "Sport", "Custom"};
static const char *const suite_gears[] = {"P", "R", "N", "D"};
static const char *const suite_zones[] = {"Front", "Cabin", "Rear", "Power"};
static const char *const suite_components[] = {"Battery enclosure", "Rear motor", "Front axle", "Cabin / doors"};
static const char *const suite_cases[] = {"Clear roads", "Obstacle", "Lane drift", "Blind spot", "Speed sign", "Drowsy", "Distraction", "ACC following"};
static const char *const suite_states[] = {"Startup", "Cruise", "Obstacle brake", "Zone timeout", "Pack thermal"};
static const char *const suite_codes[] = {"--", "--", "C1101", "U0140", "P0A7E"};

typedef struct { uint32_t bg, card, base, edge, accent, text, sub, shadow; } SuiteColors;
static const SuiteColors themes[] = {
    {0x090608,0x53101b,0x1b1014,0x793443,0xff5360,0xfff8f5,0xe4cbd0,0x350910},
    {0x17090d,0x741326,0x31121b,0xa54555,0xff7678,0xfffaf4,0xf5d5d5,0x470711},
    {0x080708,0x410e16,0x181315,0x60313b,0xff4955,0xfff9f7,0xd7c3c5,0x320911},
    {0x030303,0x570313,0x10090b,0xc95c68,0xff777a,0xffffff,0xffeceb,0x45000b}
};
static SuiteColors c;

static SuiteColors suite_palette(unsigned from, unsigned to, unsigned mix)
{
    SuiteColors a = themes[from], b = themes[to];
    return (SuiteColors){blend(a.bg,b.bg,mix), blend(a.card,b.card,mix), blend(a.base,b.base,mix),
        blend(a.edge,b.edge,mix), blend(a.accent,b.accent,mix), blend(a.text,b.text,mix),
        blend(a.sub,b.sub,mix), blend(a.shadow,b.shadow,mix)};
}

static unsigned suite_hot(CockpitSuite *ui, Rect r, int action, int value)
{
    unsigned index = ui->spots_count;
    if (index < sizeof(ui->spots) / sizeof(*ui->spots)) {
        ui->spots[index] = (CxHotspot){r.x, r.y, r.w, r.h, action, value};
        ++ui->spots_count;
    }
    return index;
}

static unsigned a15(float n)
{
    return (unsigned)fmaxf(0, fminf(15, (float)roundf(n * 15)));
}

#include "cockpit_weather.inc"

static int suite_pointer_offset;

static float suite_proximity(const CockpitSuite *ui, Rect r)
{
    if (ui->profiles[ui->profile].reduced) return 0;
    float dx = fmaxf(0,fabsf(ui->pointer_light_x-(r.x+r.w*.5f))-r.w*.5f);
    float py = ui->pointer_light_y+suite_pointer_offset;
    float dy = fmaxf(0,fabsf(py-(r.y+r.h*.5f))-r.h*.5f);
    float near = fmaxf(0,1-(dx+dy)/70);
    return ui->pointer_light*near*near;
}

static void suite_glass(uint32_t *p, const CockpitSuite *ui, Rect r,
                        uint32_t fill, uint32_t edge, float near)
{
    panel(p,r,fill,edge);
    for (int i=1;i<r.h/3;++i)
        rect(p,r.x+1,r.y+i,r.w-2,1,weather_color(fill,c.accent,36*(r.h-3*i)/r.h));
    rect(p,r.x+2,r.y+1,r.w-4,1,blend(edge,c.text,3));
    if (near < .03f) return;
    int center_x = (int)fmaxf(r.x+2,fminf(r.x+r.w-2,ui->pointer_light_x));
    int center_y = (int)fmaxf(r.y+2,fminf(r.y+r.h-2,ui->pointer_light_y+suite_pointer_offset));
    for (int y=fmaxf(r.y+2,center_y-64); y<fminf(r.y+r.h-2,center_y+64); ++y) {
        float reach = 1-abs(y-center_y)/65.f;
        for (int step=4; step>0; --step) {
            int width = (int)(step*21*reach);
            int left = fmaxf(r.x+2,center_x-width), right = fminf(r.x+r.w-2,center_x+width);
            if (right>left) rect(p,left,y,right-left,1,blend(fill,c.accent,a15((5-step)*reach*near*.058f)));
        }
    }
    int a = fmaxf(r.x+4,center_x-29), b = fminf(r.x+r.w-4,center_x+29);
    if (b>a) rect(p,a,r.y,b-a,2,blend(edge,c.accent,a15(near*.85f)));
}

static int visiondrive_read_feed(VisionDriveTelemetry *out, const char *path, const char *preview)
{
    char derived[512];
    if (!path || !*path) {
        if (!preview || !*preview) return 0;
        const char *slash = strrchr(preview, '/');
        if (slash) {
            size_t dir_len = (size_t)(slash - preview + 1);
            if (dir_len + 14 >= sizeof(derived)) return 0;
            memcpy(derived, preview, dir_len);
            memcpy(derived + dir_len, "telemetry.bin", 14);
        } else {
            snprintf(derived, sizeof(derived), "telemetry.bin");
        }
        path = derived;
    }
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(out, 1, sizeof(*out), f);
    fclose(f);
    return n == sizeof(*out) &&
           out->magic == VISIONDRIVE_TELEM_MAGIC &&
           out->version == VISIONDRIVE_TELEM_VERSION;
}

static int visiondrive_read_telemetry(VisionDriveTelemetry *out)
{
    return visiondrive_read_feed(out, getenv("VISIONDRIVE_TELEMETRY"), getenv("VISIONDRIVE_PREVIEW"));
}

static void suite_card(uint32_t *p, const CockpitSuite *ui, Rect r)
{
    float near = suite_proximity(ui,r);
    suite_glass(p,ui,r,blend(c.base,c.card,4),blend(c.edge,c.accent,a15(near*.25f)),near);
}

static void suite_button(uint32_t *p, CockpitSuite *ui, Rect r, const char *title, int action, int value, int on)
{
    unsigned i = suite_hot(ui, r, action, value);
    int hovered = ui->hovering == (int)i;
    int focused = ui->focus == (int)i;
    int held = ui->pressing == (int)i;
    int shrink = held && !ui->profiles[ui->profile].reduced ? (int)roundf(ui->press * 2) : 0;
    r.x += shrink; r.y += shrink; r.w -= shrink * 2; r.h -= shrink * 2;
    float near = suite_proximity(ui,r);
    uint32_t top = blend(c.card,c.accent,on ? 4u : hovered ? 2u : 0u);
    uint32_t edge = focused || held ? c.text : (on ? c.accent : c.edge);
    if (hovered && !held) rect(p, r.x + 3, r.y + r.h + 1, r.w - 6, 2, blend(c.bg, c.accent, 4));
    if (!ui->profiles[ui->profile].reduced) r.y -= (int)(near*3);
    uint32_t enamel=blend(c.bg,top,on?13:7);
    for (int y=0;y<r.h;++y) {
        unsigned shine=(on?48:18)*(r.h-y)/r.h;
        rect(p,r.x,r.y+y,r.w,1,weather_color(enamel,c.accent,shine));
    }
    if (on || focused || hovered) {
        rect(p,r.x,r.y,r.w,1,edge);
        rect(p,r.x,r.y,2,r.h,edge);
        rect(p,r.x+r.w-1,r.y,1,r.h,blend(c.bg,edge,7));
    }
    rect(p,r.x,r.y+r.h-1,r.w,1,blend(c.edge,c.accent,a15(near)));
    if (near>.05f) {
        int radius=(int)(near*(r.w-4)*.5f);
        rect(p,r.x+r.w/2-radius,r.y+r.h-3,radius*2,2,c.accent);
    }
    if (focused) rect(p, r.x + 4, r.y + 4, r.w - 8, 1, c.accent);
    if (focused && ui->ripple < 1 && !ui->profiles[ui->profile].reduced) {
        int expand = (int)(ui->ripple * (r.w - 10));
        rect(p, r.x + (r.w - expand) / 2, r.y + r.h - 4, expand, 2,
             blend(top, c.accent, a15((1 - ui->ripple) * 0.75f)));
    }
    if (on) {
        rect(p,r.x+5,r.y+r.h-3,r.w-10,1,c.accent);
        if (!ui->profiles[ui->profile].reduced) {
            int shine = (int)((r.w-25)*fmodf(ui->seconds*.44f,1));
            rect(p,r.x+5+shine,r.y+r.h-4,15,2,blend(c.accent,c.text,8));
        }
    }
    int shift = (int)roundf(fmaxf(-2,fminf(2,(ui->pointer_light_x-r.x-r.w*.5f)/32))*near);
    center(p,r.x+r.w/2+shift,r.y+(r.h-23)/2,NORMAL,on||focused||hovered?c.text:c.sub,title);
}

static void suite_header(uint32_t *p, CockpitSuite *ui, int connected)
{
    rect(p,0,0,1024,66,c.bg);
    label(p,14,6,LARGE,c.text,"HANZO");
    label(p,15,40,SMALL,c.accent,"SDV / QNX 8");
    indicator(p,115,27,connected?0x72e1bc:AMBER);
    for(unsigned i=0;i<CX_PAGES;++i)
        suite_button(p,ui,(Rect){131+(int)i*105,10,99,44},suite_pages[i],CX_PAGE+(int)i,0,i==ui->page);
    suite_button(p,ui,(Rect){768,10,84,44},"Modes",CX_CHOOSE_MODE,0,0);
    suite_button(p,ui,(Rect){859,10,80,44},"Index",CX_INDEX,0,0);
    suite_button(p,ui,(Rect){947,10,65,44},"Exit",COCKPIT_EXIT,0,0);
    rect(p,132+(int)(105*ui->nav_x),58,96,2,c.accent);
}

static int studio_frame(uint32_t *pixels, float phase, Rect area);

static void suite_tabs(uint32_t *p, CockpitSuite *ui, const char *title, const char *with,
                       const char *const names[], unsigned tabs)
{
    const int step = tabs > 4 ? 126 : 151;
    const int bw = step-6;
    (void)with;
    float phase=ui->profiles[ui->profile].reduced ? 0 : ui->seconds;
    studio_frame(p,phase,(Rect){20,81,166,77});
    rect(p,26,170,972,1,c.edge);
    float reveal=1-(1-ui->entry)*(1-ui->entry);
    int active=999-(int)(tabs-ui->tab[ui->page])*step;
    int length=(int)(bw*reveal);
    rect(p,active+(bw-length)/2,169,length,3,c.accent);
    if (!ui->profiles[ui->profile].reduced && length>24) {
        int glint=(int)((length-22)*(.5f+.5f*sinf(phase*2)));
        rect(p,active+(bw-length)/2+glint,169,22,3,c.text);
    }
    label(p, 198, 92, SMALL, c.accent, "HANZO   /   QNX 8");
    label(p, 198, 116, NORMAL, c.text, title);
    for (unsigned i = 0; i < tabs; ++i)
        suite_button(p, ui, (Rect){999 - (int)(tabs-i) * step, 105, bw, 48}, names[i], CX_TAB, (int)i, ui->tab[ui->page] == i);
}

static void suite_progress(uint32_t *p, Rect r, float fraction, uint32_t color)
{
    fraction = fmaxf(0, fminf(1, fraction));
    panel(p, r, c.bg, c.edge);
    int width = (int)((r.w - 4) * fraction);
    rect(p, r.x + 2, r.y + 2, width, r.h - 4, color);
    if (width >= 3) rect(p, r.x + width - 1, r.y + 1, 3, r.h - 2, c.text);
}

static void suite_slider(uint32_t *p, CockpitSuite *ui, Rect r, const char *name, const char *value,
                         float fraction, int action)
{
    label(p, r.x, r.y - 25, NORMAL, c.text, name);
    right(p, r.x + r.w, r.y - 25, NORMAL, c.accent, value);
    unsigned i = suite_hot(ui, r, action, 0);
    int x = r.x + (int)((r.w - 12) * fmaxf(0, fminf(1, fraction)));
    uint32_t edge = ui->focus == (int)i || ui->pressing == (int)i ? c.text : c.edge;
    panel(p, (Rect){r.x, r.y + 14, r.w, 8}, c.bg, edge);
    rect(p, r.x + 1, r.y + 16, x - r.x + 8, 4, c.accent);
    panel(p, (Rect){x, r.y + 6, 13, 23}, c.accent, edge);
}

static void suite_toggle(uint32_t *p, CockpitSuite *ui, Rect r, const char *name, int action, int value, int on)
{
    unsigned i = suite_hot(ui, r, action, value);
    int focus = ui->focus == (int)i || ui->pressing == (int)i;
    suite_glass(p,ui,r,ui->hovering == (int)i ? c.card : c.base,focus ? c.text : c.edge,
                suite_proximity(ui,r));
    label(p, r.x + 10, r.y + 8, NORMAL, c.text, name);
    const int x = r.x + r.w - 56, y = r.y + 11;
    panel(p, (Rect){x, y, 44, 20}, on ? blend(c.card, c.accent, 5) : c.bg, on ? c.accent : c.edge);
    float trigger = ui->focus == (int)i && ui->ripple < 1 ? ui->ripple : 1;
    int thumb = on ? (int)(22 * trigger) : (int)(22 * (1 - trigger));
    rect(p, x + 3 + thumb, y + 3, 16, 14, on ? c.text : c.sub);
}

static void suite_caption(uint32_t *p, int x, int y, const char *heading, const char *details)
{
    label(p, x, y, LARGE, c.text, heading);
    label(p, x, y + 36, SMALL, c.sub, details);
}

static void suite_metric(uint32_t *p, const CockpitSuite *ui, Rect r, const char *name, const char *value, const char *detail)
{
    suite_card(p, ui, r);
    label(p, r.x + 15, r.y + 11, SMALL, c.sub, name);
    label(p, r.x + 15, r.y + 33, TITLE, c.text, value);
    label(p, r.x + 15, r.y + r.h - 27, SMALL, c.accent, detail);
}

static void suite_wave(uint32_t *p, Rect r, float time, unsigned channel, uint32_t color)
{
    for (int row = 1; row <= 3; ++row) rect(p, r.x, r.y + row * r.h / 4, r.w, 1, c.edge);
    Point last = {r.x, r.y + r.h / 2};
    for (int x = 2; x < r.w; x += 3) {
        float envelope = 0.3f + 0.65f * sinf((float)x / r.w * 3.1415927f);
        int y = r.y + r.h / 2 + (int)(r.h * 0.33f * envelope * sinf(x * 0.064f + time * 3 + channel));
        Point next = {r.x + x, y};
        line(p, last, next, color, 1);
        last = next;
    }
}

static void suite_history(uint32_t *p, const CockpitSuite *ui, Rect r, const float data[],
                          float max, uint32_t color, float reveal)
{
    for (int y = 0; y <= r.h; y += r.h / 4) rect(p, r.x, r.y + y, r.w, 1, c.edge);
    for (int x = 0; x <= r.w; x += r.w / 6) rect(p, r.x + x, r.y, 1, r.h, c.edge);
    if (ui->sample_count < 2) {
        center(p, r.x + r.w / 2, r.y + r.h / 2 - 10, SMALL, c.sub, "Waiting for samples");
        return;
    }
    unsigned count = (unsigned)roundf(reveal * (ui->sample_count - 1));
    Point previous = {0};
    for (unsigned i = 0; i <= count; ++i) {
        unsigned index = (ui->sample_next + 96 - ui->sample_count + i) % 96;
        int x = r.x + (int)(i * (unsigned)(r.w - 2) / (ui->sample_count - 1));
        int y = r.y + r.h - 1 - (int)(fminf(1, fmaxf(0, data[index] / max)) * (r.h - 2));
        if (i) line(p, previous, (Point){x, y}, color, 2);
        previous = (Point){x, y};
    }
    indicator(p, previous.x - 3, previous.y - 3, c.text);
}

static Point cluster_polar(float angle, float rx, float ry, int cy)
{
    return (Point){512+(int)roundf(rx*cosf(angle)),cy+(int)roundf(ry*sinf(angle))};
}

static void cluster_sweep(uint32_t *p,float rx,float ry,int cy,float start,float end,uint32_t color,int weight)
{
    Point last=cluster_polar(start,rx,ry,cy);
    for(int segment=1;segment<=64;++segment) {
        Point next=cluster_polar(start+(end-start)*segment/64,rx,ry,cy);
        line(p,last,next,color,weight);
        last=next;
    }
}

#include "cockpit_coupe.inc"
#include "cockpit_intro.inc"

/* Camera 2.2 m above the road. Positive z points down the track. */
static Point road_point(float lateral,float z,float turn)
{
    float scale=570/z;
    return (Point){512+(int)((lateral+turn*z*z*.0008f)*scale),348+(int)(2.2f*scale)};
}

static void lane_mark(uint32_t *p,float x,float z,float length,float turn,uint32_t color)
{
    Point near=road_point(x,z,turn),far=road_point(x,z+length,turn);
    line(p,near,far,color,(int)fmaxf(1,60/z));
}

/* Opposite relative speeds make one lane pass HANZO while HANZO catches the other. */
static void suite_traffic(uint32_t *p,const CockpitSuite *ui,DrivingWeather weather,float turn)
{
    typedef struct { const VehicleMesh *mesh; float width, offset; int lane; uint32_t paint; } RoadVehicle;
    static const RoadVehicle fleet[] = {
        {&bike_mesh,.86f,12,-1,0x575b62}, {&sedan_mesh,1.85f,42,-1,0x376578},
        {&van_mesh,1.99f,72,-1,0x6d3544}, {&sedan_mesh,1.85f,102,-1,0x8295a2},
        {&truck_mesh,2.54f,15,1,0xc0c1c7}, {&van_mesh,1.98f,45,1,0x8f918b},
        {&sedan_mesh,1.99f,75,1,0xa28473}, {&truck_mesh,2.54f,105,1,0x748797}
    };
    typedef struct { float z; unsigned index; } DepthSlot;
    DepthSlot order[sizeof(fleet)/sizeof(*fleet)];
    for (unsigned i=0; i<sizeof(fleet)/sizeof(*fleet); ++i) {
        double speed = fleet[i].lane<0 ? 25.5 : 14.2;
        double along = fleet[i].offset+speed*ui->traffic_seconds-ui->traffic_metres;
        float z = (float)(along-120*floor((along+7)/120));
        unsigned j = i;
        for (;j && order[j-1].z<z;--j) order[j]=order[j-1];
        order[j]=(DepthSlot){z,i};
    }
    for (unsigned i=0; i<sizeof(order)/sizeof(*order); ++i) {
        float z = order[i].z;
        if (z<2.25f) continue;
        const RoadVehicle *vehicle = &fleet[order[i].index];
        float lateral = vehicle->lane*4.25f+.15f*sinf((float)ui->traffic_seconds*.94f+order[i].index);
        Point road = road_point(lateral,z,turn);
        float width = 570*vehicle->width/z;
        unsigned opacity = a15(fminf(1,(113-z)/21));
        if (!opacity) continue;
        if (z<39) coupe_contact_shadow(p,road,fmaxf(3,width*.54f),fmaxf(2,width*.09f));
        float yaw = -.80f*atanf(lateral/z);
        float scale = width/(vehicle->mesh==&bike_mesh ? 32.f : 97.f);
        float light = .43f+weather.exposure/475.f;
        render_vehicle(p,vehicle->mesh,NULL,(VehicleView){
            road,scale,yaw,.14f,light,1,vehicle->paint,weather.reflection,opacity});

    }
}

static unsigned char *read_animation(const char *path, size_t size)
{
    FILE *file=fopen(path,"rb");
    if (!file) return NULL;
    unsigned char *data=malloc(size);
    if (data && fread(data,1,size,file)!=size) {
        free(data);
        data=NULL;
    }
    fclose(file);
    return data;
}

static unsigned char *road_frames(void)
{
    static unsigned char *frames;
    static int attempted;
    if (!attempted) {
        attempted=1;
        const char *path=getenv("HANZO_ROAD_COUPE");
        frames=read_animation(path ? path : "road-coupe.rgba",25*260*170*4);
    }
    return frames;
}

static int road_coupe(uint32_t *p, float camera, unsigned light)
{
    const unsigned char *frames=road_frames();
    if (!frames) return 0;
    int index=(int)roundf(12+camera/.006f);
    if (index<0 || index>=25) return 0;
    const unsigned char *pixel=frames+index*260*170*4;
    for (int y=0;y<170;++y) {
        uint32_t *row=p+(349+y)*COCKPIT_W+382;
        for (int x=0;x<260;++x,pixel+=4) {
            if (!pixel[3]) continue;
            uint32_t rgb=(pixel[0]<<16)|(pixel[1]<<8)|pixel[2];
            row[x]=blend(row[x],blend(0x060e1b,rgb,light),pixel[3]>>4);
        }
    }
    return 1;
}

static void suite_dash(uint32_t *p, CockpitSuite *ui, const CorexStatus *status,
                       int connected, CockpitMotion motion)
{
    char text[80];
    const CxProfile *profile = &ui->profiles[ui->profile];
    unsigned trip = status->distance_mm >= ui->trip_base ? status->distance_mm-ui->trip_base : 0;
    int threat = connected && status->state >= COREX_BRAKING;
    uint32_t signal = threat ? AMBER : c.accent;
    float speed = connected ? motion.speed_kmh : 0;

    DrivingWeather weather = weather_view(p,ui);
    float metres = (float)ui->traffic_metres;
    float turn = .23f*sinf(metres*.008f);
    for (int stripe = 0; stripe < 27; ++stripe) {
        float z = 6.9f + stripe*6 - fmodf(metres,6), end = z+2.9f;
        z = fmaxf(6.6f,z);
        if (end <= z) continue;
        for (int side = -1; side <= 1; side += 2)
            lane_mark(p,side*2.2f,z,end-z,turn,weather.lane);
    }
    for (int side = -1; side <= 1; side += 2)
        for (int i = 0; i < 34; ++i) lane_mark(p,side*6.35f,6.6f+4*i,4,turn,0x64627a);
    // Roadside delineators share the lane projection and odometry.
    for (int i=7;i>=0;--i) {
        float z=8+16*i-fmodf(metres,16);
        if (z<7) continue;
        for (int side=-1;side<=1;side+=2) {
            Point foot=road_point(side*6.85f,z,turn);
            int h=(int)(500/z),w=1+h/12;
            rect(p,foot.x-w/2,foot.y-h,w,h,blend(weather.lane,0x14202d,6));
            rect(p,foot.x-w/2,foot.y-h+h/7,w,1+h/4,0x121c25);
            rect(p,foot.x-w/2,foot.y-h+h/5,w,1+h/9,side<0?0xffaf60:weather.lane);
        }
    }
    if (connected) suite_traffic(p,ui,weather,turn);
    if (connected && status->sample.distance_m >= 0) {
        float z = fmaxf(9,status->sample.distance_m+8.f);
        Point lead = road_point(0,z,turn);
        float scale = 11/z;
        render_vehicle(p,&sedan_mesh,NULL,(VehicleView){
            lead,scale,0,.17f,.86f,1,0x5e748f,weather.reflection,15});
        int width = (int)(112*scale);
        approach_marks(p,lead.x-width/2-4,lead.y-(int)(54*scale),width+8,(int)(56*scale),signal);

    }
    for (int band = 0; band < 3; ++band) {
        float spread = fmodf(motion.road_phase+band/3.f,1);
        uint32_t ring = blend(0x251721,signal,a15((1-spread)*.76f));
        cluster_sweep(p,81+spread*37,11+spread*20,493,-3.14f,3.14f,ring,2);
    }
    float camera = profile->reduced ? 0 : .068f*sinf((float)ui->traffic_seconds*.36f);
    coupe_contact_shadow(p,(Point){512,504},143,24);
    if (!road_coupe(p,camera,a15(.73f+weather.exposure/950.f)))
        render_vehicle(p,&coupe_mesh,ui,(VehicleView){
        dashboard_coupe_origin,dashboard_coupe_scale,camera,dashboard_coupe_pitch,
        .60f+weather.exposure/575.f,1,0xb21834,weather.reflection,15});
    if (!profile->reduced) weather_particles(p,weather,ui->seconds);

    rect(p,0,0,1024,67,c.bg);
    rect(p,0,65,1024,1,c.edge);
    label(p,21,12,LARGE,c.text,"HANZO");
    label(p,133,23,SMALL,c.accent,"SDV    /    QNX 8");
    suite_button(p,ui,(Rect){251,10,98,44},"Modes",CX_CHOOSE_MODE,0,0);
    indicator(p,853,30,connected?0x7de5bd:AMBER);
    label(p,867,15,SMALL,c.text,connected?"QNX SIMULATION":"SUPERVISOR OFFLINE");
    suite_button(p,ui,(Rect){357,10,150,44},"Overview",CX_DRIVE_VIEW,0,0);
    suite_button(p,ui,(Rect){515,10,150,44},"Vehicle studio",CX_INDEX_OPEN,CX_ASSIST*4+1,0);
    suite_button(p,ui,(Rect){673,10,139,44},"Valet parking",CX_INDEX_OPEN,CX_ASSIST*4+3,0);

    suite_card(p, ui, (Rect){22,98,254,231});
    label(p,40,108,SMALL,c.sub,"DRIVER DISPLAY");
    snprintf(text,sizeof(text),"%u",(unsigned)roundf(speed));
    label(p,35,125,SPEED,c.text,connected?text:"--");
    label(p,46,247,NORMAL,c.sub,"km/h");
    snprintf(text,sizeof(text),"%s  /  %s",suite_gears[status->drive.gear%4],suite_modes[status->drive.mode%4]);
    right(p,260,247,NORMAL,c.text,text);
    for (int tick=0; tick<24; ++tick) {
        int lit = (tick+1)*140/24 <= speed;
        rect(p,42+tick*9,281,6,lit?12:8,lit?signal:c.edge);
    }
    snprintf(text,sizeof(text),"%u RPM",status->motor_rpm);
    label(p,42,302,SMALL,c.sub,text);

    suite_card(p, ui, (Rect){763,98,239,231});
    label(p,781,111,SMALL,c.sub,"BATTERY");
    snprintf(text,sizeof(text),"%d%%",status->sample.charge);
    label(p,781,134,TITLE,c.text,connected?text:"--");
    snprintf(text,sizeof(text),"%u km",(unsigned)(ui->charge_value*3.6f));
    right(p,985,149,NORMAL,c.sub,text);
    suite_progress(p,(Rect){781,185,203,8},connected?ui->charge_value/100.f:0,c.accent);
    rect(p,781,207,203,1,c.edge);
    label(p,781,218,SMALL,c.sub,"NAVIGATION");
    suite_button(p,ui,(Rect){780,246,205,49},ui->route?suite_dest[ui->destination]:"Choose route",
                 CX_INDEX_OPEN,CX_MAP*4,ui->route);
    if (ui->route) suite_progress(p,(Rect){782,308,200,5},ui->route_progress,c.accent);
    else label(p,782,302,SMALL,c.sub,"Offline route library");

    int pill_width = threat ? 236 : 164;
    panel(p,(Rect){512-pill_width/2,89,pill_width,31},c.base,threat?signal:c.edge);
    center(p,512,94,SMALL,threat?signal:c.text,connected?suite_states[status->state%5]:"Telemetry offline");

    VisionDriveTelemetry vd_tel;
    if (visiondrive_read_telemetry(&vd_tel)) {
        uint32_t vd_col = c.accent;
        if (vd_tel.alert_flags & (VD_ALERT_FCW_CRIT | VD_ALERT_PEDESTRIAN)) vd_col = RED;
        else if (vd_tel.alert_flags & (VD_ALERT_FCW_WARN | VD_ALERT_LANE_DRIFT | VD_ALERT_OBSTACLE)) vd_col = AMBER;
        panel(p, (Rect){341, 126, 342, 28}, c.base, vd_col);
        char vd_msg[64];
        snprintf(vd_msg, sizeof(vd_msg), "ADAS: %.18s | %.1f FPS | %u OBJ",
                 vd_tel.primary_alert, (double)vd_tel.fps, (unsigned)vd_tel.active_tracks);
        center(p, 512, 130, SMALL, vd_col, vd_msg);
    }

    snprintf(text,sizeof(text),"%u.%02u km trip",trip/1000000u,(trip/10000u)%100u);
    suite_button(p,ui,(Rect){22,399,217,46},text,CX_INFO,0,ui->panel);
    suite_button(p,ui,(Rect){765,399,236,46},suite_tracks[ui->track],CX_INDEX_OPEN,CX_MAP*4+2,ui->playing);
    if (ui->playing) {
        for (int i=0; i<14; ++i) {
            float motion = profile->reduced ? 0 : ui->seconds;
            int height = 3 + (int)(11*fabsf(sinf(motion*5.2f+i*.85f)));
            rect(p,830+8*i,461-height/2,3,height,c.accent);
        }
    }

    rect(p,0,533,1024,67,c.bg);
    rect(p,0,533,1024,1,c.edge);
    label(p,22,554,SMALL,c.sub,"SCENARIOS");
    const char *const scenarios[] = {"Cruise","Obstacle","Zone loss","Overheat"};
    for (int i=0; i<4; ++i)
        suite_button(p,ui,(Rect){114+i*121,542,113,47},scenarios[i],i,0,connected && (int)status->scenario==i);
    suite_button(p,ui,(Rect){626,542,109,47},"Assist",CX_PAGE+CX_ASSIST,0,0);
    suite_button(p,ui,(Rect){743,542,126,47},"Controls",CX_PAGE+CX_CONTROLS,0,0);
    suite_button(p,ui,(Rect){877,542,125,47},"All functions",CX_QUICK,0,0);

    if (ui->panel) {
        unsigned moving = status->moving_ticks > ui->tick_base ? status->moving_ticks-ui->tick_base : 0;
        unsigned average = moving ? (unsigned)((uint64_t)trip*72u/((uint64_t)moving*1000u)) : 0;
        suite_card(p, ui, (Rect){22,339,409,173});
        snprintf(text,sizeof(text),"%u km/h avg   %u:%02u moving",average,moving/1200,moving/20%60);
        label(p,40,353,NORMAL,c.text,text);
        snprintf(text,sizeof(text),"%u.%u kWh/100 km",status->energy_tenths/10u,status->energy_tenths%10u);
        label(p,40,380,NORMAL,c.sub,text);
        suite_button(p,ui,(Rect){41,448,153,44},"All functions",CX_QUICK,0,0);
        suite_button(p,ui,(Rect){248,448,153,44},"Reset trip",CX_TRIP_RESET,0,0);
    }
}

static void suite_vehicle_mesh(uint32_t *p,const CockpitSuite *ui,const CorexStatus *status,Point origin,float scale,float angle)
{
    (void)status;
    render_coupe(p,ui,origin,scale,angle,.32f+ui->tilt*.5f);
}

#include "cockpit_valet.inc"

static void suite_assist(uint32_t *p, CockpitSuite *ui, const CorexStatus *status, int connected, int offset,
                         CockpitMotion motion)
{
    const char *const tabs[] = {"Driver assist", "3D / cameras", "Driver monitor", "Valet parking", "Road footage"};
    unsigned tab = ui->tab[CX_ASSIST];
    const int fullscreen = tab == 5;
    if (!fullscreen) suite_tabs(p, ui, "Assist", "Driving simulation and recorded-road perception", tabs, 5);
    if (tab == 3) { valet_view(p,ui); return; }
    if (tab == 4 || fullscreen) {
        const int y = 208 + offset;
        if (fullscreen) rect(p, 0, 0, COCKPIT_W, COCKPIT_HGT, 0x080b10);
        else {
        suite_card(p, ui, (Rect){26, y, 614, 342});
        suite_card(p, ui, (Rect){654, y, 346, 342});
        label(p, 42, y + 12, NORMAL, c.text, "VisionDrive / Recorded Road");
        label(p, 670, y + 12, NORMAL, c.text, "On-device Perception");
        }

        VisionDriveTelemetry vd_tel;
        const char *preview = getenv("VISIONDRIVE_ROAD_PREVIEW");
        const int has_tel = visiondrive_read_feed(&vd_tel, getenv("VISIONDRIVE_ROAD_TELEMETRY"), preview);
        uint32_t vd_col = 0x7de5bd;
        if (has_tel) {
            if (vd_tel.alert_flags & (VD_ALERT_FCW_CRIT | VD_ALERT_PEDESTRIAN)) vd_col = RED;
            else if (vd_tel.alert_flags & (VD_ALERT_FCW_WARN | VD_ALERT_LANE_DRIFT | VD_ALERT_OBSTACLE)) vd_col = AMBER;
            right(p, fullscreen ? 790 : 624, fullscreen ? 16 : y + 14, SMALL, vd_col, vd_tel.primary_alert);
        } else {
            right(p, fullscreen ? 790 : 624, fullscreen ? 16 : y + 14, SMALL, AMBER, "OFFLINE");
        }

        int rendered = 0;
        if (preview && *preview) {
            static unsigned char rgb[320 * 180 * 3];
            FILE *file = fopen(preview, "rb");
            if (file) {
                size_t size = fread(rgb, 1, sizeof(rgb), file);
                fclose(file);
                if (size == sizeof(rgb)) {
                    const int width = fullscreen ? 960 : 496;
                    const int height = fullscreen ? 540 : 279;
                    const int left = fullscreen ? 32 : 85;
                    const int top = fullscreen ? 52 : y + 48;
                    for (int row = 0; row < height; ++row) {
                        for (int col = 0; col < width; ++col) {
                            const unsigned char *sample = rgb + 3 * ((row * 180 / height) * 320 + col * 320 / width);
                            p[(top + row) * COCKPIT_W + left + col] =
                                ((uint32_t)sample[0] << 16) | ((uint32_t)sample[1] << 8) | sample[2];
                        }
                    }
                    rendered = 1;
                }
            }
        }
        if (!rendered) {
            panel(p, (Rect){53, y + 48, 560, 280}, c.bg, c.edge);
            center(p, 333, y + 170, NORMAL, c.sub, "Waiting for recorded road footage");
        }
        suite_button(p, ui, (Rect){fullscreen ? 820 : 470, fullscreen ? 6 : 161, 176, 40},
                     fullscreen ? "Exit full screen" : "Full screen", CX_TAB, fullscreen ? 4 : 5, 0);
        if (fullscreen) {
            label(p, 32, 14, NORMAL, c.text, "HANZO   /   QNX 8    +    ROAD PERCEPTION");
            return;
        }

        if (has_tel) {
            char row_buf[64];
            panel(p, (Rect){670, y + 46, 314, 34}, c.bg, vd_col);
            center(p, 827, y + 52, NORMAL, vd_col, vd_tel.primary_alert);

            snprintf(row_buf, sizeof(row_buf), "%.1f FPS", (double)vd_tel.fps);
            label(p, 670, y + 94, NORMAL, c.text, "Throughput");
            right(p, 982, y + 94, NORMAL, c.accent, row_buf);

            snprintf(row_buf, sizeof(row_buf), "%.1f ms", (double)vd_tel.inference_ms);
            label(p, 670, y + 122, NORMAL, c.text, "TFLite latency");
            right(p, 982, y + 122, NORMAL, c.text, row_buf);

            snprintf(row_buf, sizeof(row_buf), "%.0f%% / %.1f MB", (double)vd_tel.cpu_percent, (double)vd_tel.ram_mb);
            label(p, 670, y + 150, NORMAL, c.text, "CPU / RAM");
            right(p, 982, y + 150, NORMAL, c.sub, row_buf);

            snprintf(row_buf, sizeof(row_buf), "V:%u  P:%u  C:%u  S:%u",
                     (unsigned)vd_tel.vehicle_count, (unsigned)vd_tel.pedestrian_count,
                     (unsigned)vd_tel.cyclist_count, (unsigned)vd_tel.sign_count);
            label(p, 670, y + 182, NORMAL, c.text, "Tracked");
            right(p, 982, y + 182, SMALL, c.accent, row_buf);

            if (vd_tel.closest_distance_m < 80.0f) {
                snprintf(row_buf, sizeof(row_buf), "%.1f m (TTC %.1fs)",
                         (double)vd_tel.closest_distance_m, (double)vd_tel.min_ttc_sec);
            } else {
                snprintf(row_buf, sizeof(row_buf), "Clear");
            }
            label(p, 670, y + 210, NORMAL, c.text, "Closest path");
            right(p, 982, y + 210, SMALL, vd_col, row_buf);

            label(p, 670, y + 240, NORMAL, c.text, "Lane / Road");
            snprintf(row_buf, sizeof(row_buf), "%s / %s",
                     vd_tel.lane_valid ? ((vd_tel.alert_flags & VD_ALERT_LANE_DRIFT) ? "DRIFT" : "OK") : "N/A",
                     vd_tel.drivable_ok ? "CLEAR" : "OBST");
            right(p, 982, y + 240, SMALL, vd_tel.drivable_ok ? 0x7de5bd : AMBER, row_buf);

            label(p, 670, y + 270, NORMAL, c.text, "Traffic sign");
            right(p, 982, y + 270, SMALL, c.text, vd_tel.detected_sign);

            snprintf(row_buf, sizeof(row_buf), "Frame #%u  |  Unknown obs: %u",
                     (unsigned)vd_tel.frame_index, (unsigned)vd_tel.unknown_obstacles);
            label(p, 670, y + 306, SMALL, c.sub, row_buf);
        } else {
            label(p, 670, y + 60, SMALL, c.sub, "Start visiondrive --loop to stream");
            label(p, 670, y + 84, SMALL, c.sub, "live bounding boxes & ADAS alerts.");
        }
        return;
    }
    if (tab == 0) {
        Rect view = {26, 208 + offset, 614, 342};
        suite_card(p, ui, view);
        const int y = view.y;
        const int mid = 331;
        const int drift = ui->assist_case == 2 ? (int)(25 * motion.alert + (ui->lane ? 17 : 56)) : 0;
        for (int iy = 66; iy < 247; ++iy) {
            float depth = (float)(iy - 66) / 181.0f;
            int half = 30 + (int)(depth * depth * 238);
            rect(p, mid - half, y + iy, half * 2, 1, blend(c.bg, c.shadow, a15(depth)));
            uint32_t lane = ui->lane && ui->assist_case == 2 ? AMBER : c.edge;
            rect(p, mid - half, y + iy, 2, 1, lane);
            rect(p, mid + half, y + iy, 2, 1, lane);
            if (fmodf(depth * 6 - motion.road_phase * 6 + 7.0f, 1) < 0.4f)
                rect(p, mid, y + iy, 2, 1, c.sub);
        }
        render_coupe(p,ui,(Point){mid+drift,y+221},.85f,0,.22f);
        if (status->sample.distance_m >= 0) {
            char meters[24];
            snprintf(meters, sizeof(meters), "%d m", status->sample.distance_m);
            approach_marks(p, mid - 38, y + 93, 76, 58, motion.alert > 0.5f ? RED : AMBER);
            vehicle(p, mid, y + 104, 46, 29, RED);
            center(p, mid, y + 70, SMALL, AMBER, meters);
        }
        if (ui->assist_case == 3 && ui->blind) {
            panel(p, (Rect){mid + 109, y + 124, 58, 58}, c.shadow, AMBER);
            center(p, mid + 138, y + 133, TITLE, AMBER, "!");
        }
        if (ui->assist_case == 4) {
            panel(p, (Rect){mid + 159, y + 77, 58, 50}, c.base, RED);
            center(p, mid + 188, y + 80, TITLE, c.text, "50");
        }
        label(p, 42, y + 12, NORMAL, c.text, suite_cases[ui->assist_case]);
        right(p, 625, y + 14, SMALL, c.accent, connected ? "SENSOR SIMULATION" : "IPC OFFLINE");
        suite_toggle(p, ui, (Rect){42, y + 271, 176, 42}, "ACC", CX_ACC, 0, ui->acc);
        suite_toggle(p, ui, (Rect){235, y + 271, 176, 42}, "Lane keep", CX_LKA, 0, ui->lane);
        suite_toggle(p, ui, (Rect){428, y + 271, 176, 42}, "Blind spot", CX_BSM, 0, ui->blind);
        suite_card(p, ui, (Rect){654, y, 346, 342});
        label(p, 670, y + 12, NORMAL, c.text, "Scenario selection");
        for (unsigned i = 0; i < 8; ++i)
            suite_button(p, ui, (Rect){670, y + 44 + 36 * (int)i, 314, 32}, suite_cases[i],
                         CX_ASSIST_CASE, (int)i, ui->assist_case == i);
    } else if (tab == 1) {
        int y = 208 + offset;
        suite_card(p, ui, (Rect){26, y, 613, 350});
        float phase = ui->profiles[ui->profile].reduced ? 0 : fmodf(ui->seconds*.23f,1);
        studio_floor(p,(Rect){28,y+58,609,240},y+184,phase,7);
        float yaw = ui->angle;
        float pitch = .32f+ui->tilt*.5f;
        if (ui->camera == 4 && !ui->gesture && !ui->profiles[ui->profile].reduced) {
            yaw += ui->studio_parallax_x;
            pitch += ui->studio_parallax_y;
        }
        render_coupe(p,ui,(Point){330,y+243},ui->zoom*1.64f,yaw,pitch);
        label(p, 42, y + 13, NORMAL, c.text, "HANZO vehicle studio");
        label(p, 42, y + 312, SMALL, c.sub, "Drag to orbit  /  pinch or use zoom controls");
        suite_card(p, ui, (Rect){654, y, 346, 350});
        const char *const angles[] = {"Front", "Rear", "Left", "Right"};
        for (unsigned i = 0; i < 4; ++i)
            suite_button(p, ui, (Rect){671 + (int)(i % 2) * 158, y + 16 + (int)(i / 2) * 47, 149, 40},
                         angles[i], CX_CAMERA, (int)i, ui->camera == i);
        suite_button(p, ui, (Rect){671, y + 124, 149, 43}, "Exploded view", CX_EXPLODE, 0, ui->explode);
        suite_button(p, ui, (Rect){829, y + 124, 149, 43}, "Auto orbit", CX_CAMERA, 4, ui->camera == 4);
        suite_button(p, ui, (Rect){671, y + 178, 149, 38}, "Zoom -", CX_SCALE, -1, 0);
        suite_button(p, ui, (Rect){829, y + 178, 149, 38}, "Zoom +", CX_SCALE, 1, 0);
        for (unsigned i = 0; i < 4; ++i)
            suite_button(p, ui, (Rect){671 + (int)(i % 2) * 158, y + 233 + (int)(i / 2) * 49, 149, 41},
                         i == 0 ? "Battery" : i == 1 ? "Motor" : i == 2 ? "Axle" : "Cabin", CX_COMPONENT, (int)i, 0);
    } else {
        int y = 208 + offset;
        const int concern = ui->assist_case == 5 || ui->assist_case == 6;
        suite_card(p, ui, (Rect){26, y, 625, 336});
        suite_caption(p, 48, y + 20, concern ? (ui->assist_case == 5 ? "Drowsiness alert" : "Distraction alert") : "Driver available",
                      "Scenario-driven attention model / no camera recording");
        for (int i = 0; i < 12; ++i) {
            int s = 16 + i * 7;
            approach_marks(p, 330 - s, y + 175 - s, s * 2, s * 2,
                           blend(c.base, concern ? AMBER : c.accent, (unsigned)(3 + i / 2)));
        }
        rect(p, 294, y + 162, 19, concern ? 4 : 9, concern ? AMBER : c.accent);
        rect(p, 347, y + 162, 19, concern ? 4 : 9, concern ? AMBER : c.accent);
        suite_wave(p, (Rect){52, y + 247, 571, 59}, ui->profiles[ui->profile].reduced ? 0 : ui->seconds, 3,
                   concern ? AMBER : c.accent);
        suite_metric(p, ui, (Rect){665, y, 335, 126}, "ATTENTION ESTIMATE", concern ? "42%" : "96%", "SIMULATED ATTENTION");
        suite_button(p, ui, (Rect){665, y + 141, 335, 50}, "Attentive", CX_ASSIST_CASE, 0, !concern);
        suite_button(p, ui, (Rect){665, y + 202, 335, 50}, "Drowsiness", CX_ASSIST_CASE, 5, ui->assist_case == 5);
        suite_button(p, ui, (Rect){665, y + 263, 335, 50}, "Distraction", CX_ASSIST_CASE, 6, ui->assist_case == 6);
    }
}


static void map_line(uint32_t *p, Rect clip, Point first, Point last, uint32_t color, int thickness)
{
    const int dx = last.x - first.x, dy = last.y - first.y;
    const int slopes[] = {-dx, dx, -dy, dy};
    const int bounds[] = {first.x - clip.x, clip.x + clip.w - 1 - first.x,
                          first.y - clip.y, clip.y + clip.h - 1 - first.y};
    float start = 0, end = 1;
    for (unsigned i = 0; i < 4; ++i) {
        if (!slopes[i]) { if (bounds[i] < 0) return; continue; }
        float t = (float)bounds[i] / slopes[i];
        if (slopes[i] < 0) start = fmaxf(start, t);
        else end = fminf(end, t);
    }
    if (start <= end)
        line(p, (Point){first.x + (int)(start * dx), first.y + (int)(start * dy)},
                (Point){first.x + (int)(end * dx), first.y + (int)(end * dy)}, color, thickness);
}

static Point map_transform(const CockpitSuite *ui, Rect clip, Point v)
{
    return (Point){clip.x + clip.w / 2 + (int)((v.x - 300) * ui->map_zoom + ui->map_pan_x),
                   clip.y + clip.h / 2 + (int)((v.y - 155) * ui->map_zoom + ui->map_pan_y)};
}

static void suite_map(uint32_t *p, CockpitSuite *ui, int offset)
{
    const char *const tabs[] = {"Route", "Traffic", "Media"};
    suite_tabs(p, ui, "Navigation", "Offline demo map / local media player", tabs, 3);
    unsigned tab = ui->tab[CX_MAP];
    const int y = 209 + offset;
    if (tab == 2) {
        suite_card(p, ui, (Rect){26, y, 622, 351});
        label(p, 50, y + 18, SMALL, c.accent, "ON-DEVICE MEDIA");
        label(p, 50, y + 43, TITLE, c.text, suite_tracks[ui->track]);
        label(p, 50, y + 85, SMALL, c.sub, "Original HANZO SDV demo audio");
        suite_wave(p, (Rect){52, y + 122, 568, 73}, ui->playing && !ui->profiles[ui->profile].reduced ? ui->seconds : 0,
                   ui->track, c.accent);
        char time[24];
        snprintf(time, sizeof(time), "0:%02u / 0:36", (unsigned)ui->media_pos);
        suite_slider(p, ui, (Rect){52, y + 241, 568, 37}, "Playback", time, ui->media_pos / 36.0f, CX_MEDIA_SEEK);
        suite_button(p, ui, (Rect){52, y + 287, 176, 45}, "Previous", CX_MEDIA_PREV, 0, 0);
        suite_button(p, ui, (Rect){244, y + 287, 185, 45}, ui->playing ? "Pause" : "Play", CX_MEDIA_PLAY, 0, ui->playing);
        suite_button(p, ui, (Rect){445, y + 287, 175, 45}, "Next", CX_MEDIA_NEXT, 0, 0);
        suite_card(p, ui, (Rect){664, y, 336, 351});
        suite_caption(p, 682, y + 18, "Audio controls", ui->playing ? "Playback active" : "Playback paused");
        snprintf(time, sizeof(time), "%u%%", (unsigned)roundf(ui->volume_value));
        suite_slider(p, ui, (Rect){682, y + 118, 297, 40}, "Volume", time, ui->volume_value / 100, CX_VOLUME);
        for (unsigned i = 0; i < 3; ++i) {
            label(p, 687, y + 180 + (int)i * 40, NORMAL, ui->track == i ? c.accent : c.sub, suite_tracks[i]);
            if (ui->track == i) indicator(p, 969, y + 186 + (int)i * 40, c.accent);
        }
        return;
    }

    static const Point junctions[] = {{37,233},{113,202},{200,209},{260,158},{355,142},{423,95},{501,101},
                                      {557,44},{480,255},{351,239},{154,87},{243,88},{320,40},{416,272}};
    static const unsigned sides[][2] = {{0,1},{1,2},{2,3},{3,4},{4,5},{5,6},{6,7},{2,9},{9,13},
                                      {13,8},{4,9},{6,8},{1,10},{10,11},{11,12},{12,5},{11,3},
                                      {9,8},{3,9},{5,8},{7,12}};
    static const unsigned routes[][8] = {{0,1,2,3,4,5,6,7},{0,1,2,9,13,8,8,8},{0,1,10,11,12,5,6,6}};
    static const unsigned bypass[][8] = {{0,1,10,11,12,5,6,7},{0,1,10,11,3,9,13,8},{0,1,2,3,4,5,6,6}};
    const Rect map = {41, y + 15, 602, 311};
    suite_card(p, ui, (Rect){26, y, 631, 342});
    rect(p, map.x, map.y, map.w, map.h, c.bg);
    for (int grid = 0; grid < map.w + 20; grid += 24) {
        int x = map.x + grid + ((int)ui->map_pan_x % 24);
        if (x >= map.x && x < map.x + map.w) rect(p, x, map.y, 1, map.h, blend(c.bg, c.edge, 5));
    }
    for (int grid = 0; grid < map.h + 20; grid += 24) {
        int row = map.y + grid + ((int)ui->map_pan_y % 24);
        if (row >= map.y && row < map.y + map.h) rect(p, map.x, row, map.w, 1, blend(c.bg, c.edge, 5));
    }
    for (unsigned i = 0; i < sizeof(sides) / sizeof(*sides); ++i) {
        Point a = map_transform(ui, map, junctions[sides[i][0]]), b = map_transform(ui, map, junctions[sides[i][1]]);
        uint32_t tone = ui->traffic && (i == 3 || i == 7 || i == 13) ? (i == 3 ? RED : AMBER) : c.edge;
        map_line(p, map, a, b, tone, i % 3 ? 3 : 5);
    }
    const unsigned *route = (ui->traffic ? bypass : routes)[ui->destination];
    if (ui->route) {
        for (unsigned i = 1; i < 8; ++i) {
            Point a = map_transform(ui, map, junctions[route[i - 1]]), b = map_transform(ui, map, junctions[route[i]]);
            map_line(p, map, a, b, blend(c.bg, c.accent, 4), 9);
            map_line(p, map, a, b, c.accent, 4);
        }
        float segment = fminf(ui->route_progress * 7, 6.999f);
        unsigned i = (unsigned)segment;
        Point a = map_transform(ui, map, junctions[route[i]]), b = map_transform(ui, map, junctions[route[i + 1]]);
        Point vehicle_at = {a.x + (int)((b.x - a.x) * (segment - i)), a.y + (int)((b.y - a.y) * (segment - i))};
        if (vehicle_at.x > map.x && vehicle_at.x < map.x + map.w && vehicle_at.y > map.y && vehicle_at.y < map.y + map.h)
            indicator(p, vehicle_at.x, vehicle_at.y, c.text);
    }
    suite_button(p, ui, (Rect){53, y + 281, 54, 36}, "-", CX_SCALE, -1, 0);
    suite_button(p, ui, (Rect){112, y + 281, 54, 36}, "+", CX_SCALE, 1, 0);
    suite_card(p, ui, (Rect){670, y, 330, 342});
    suite_caption(p, 686, y + 10, tab == 1 ? "Traffic layer" : "Destinations",
                  tab == 1 ? "Synthetic congestion / select for detour" : "Select an offline route");
    for (unsigned i = 0; i < 3; ++i)
        suite_button(p, ui, (Rect){686, y + 67 + (int)i * 43, 297, 36}, suite_dest[i], CX_DESTINATION, (int)i, ui->destination == i);
    suite_toggle(p, ui, (Rect){686, y + 201, 297, 38}, "Show traffic", CX_TRAFFIC, 0, ui->traffic);
    char eta[45];
    unsigned min = (ui->traffic ? 7u : 4u) + ui->destination * 2;
    snprintf(eta, sizeof(eta), "%u min  /  %u.%u km", min, (ui->destination + 1u) * 2u, ui->traffic ? 8u : 3u);
    label(p, 689, y + 251, NORMAL, c.sub, eta);
    suite_button(p, ui, (Rect){686, y + 284, 297, 44}, ui->route ? "End route" : "Start route", CX_ROUTE, 0, ui->route);
}

static void suite_controls(uint32_t *p, CockpitSuite *ui, const CorexStatus *status, int offset)
{
    const char *const tabs[] = {"Comfort", "Drive settings", "Body"};
    suite_tabs(p, ui, "Vehicle controls", "Bench vehicle commands / profile preferences", tabs, 3);
    unsigned tab = ui->tab[CX_CONTROLS];
    const CxProfile *profile = &ui->profiles[ui->profile];
    int y = 208 + offset;
    char value[48];
    if (tab == 0) {
        suite_card(p, ui, (Rect){26, y, 620, 350});
        suite_caption(p, 45, y + 16, "Climate & lighting", "Profile preferences are saved locally");
        snprintf(value, sizeof(value), "%.0f C", ui->climate_value);
        suite_slider(p, ui, (Rect){47, y + 111, 576, 39}, "Temperature", value, (ui->climate_value - 16) / 14, CX_CLIMATE);
        snprintf(value, sizeof(value), "%.0f / 7", ui->fan_value);
        suite_slider(p, ui, (Rect){47, y + 185, 576, 39}, "Fan speed", value, ui->fan_value / 7, CX_FAN);
        snprintf(value, sizeof(value), "%.0f%%", ui->glow_value);
        suite_slider(p, ui, (Rect){47, y + 260, 576, 39}, "Ambient light", value, ui->glow_value / 100.0f, CX_LIGHT);
        suite_card(p, ui, (Rect){660, y, 340, 350});
        suite_caption(p, 677, y + 16, "Seat comfort", "Tap to cycle level 0 through 3");
        snprintf(value, sizeof(value), "Heating  /  %u", profile->seats);
        suite_button(p, ui, (Rect){677, y + 94, 302, 52}, value, CX_SEAT, 0, profile->seats > 0);
        snprintf(value, sizeof(value), "Ventilation  /  %u", profile->cooling);
        suite_button(p, ui, (Rect){677, y + 164, 302, 52}, value, CX_SEAT_COOL, 0, profile->cooling > 0);
        suite_wave(p, (Rect){680, y + 249, 296, 69}, profile->reduced ? 0 : ui->seconds, 2,
                   blend(c.edge, c.accent, a15(ui->glow_value / 100.0f)));
    } else if (tab == 1) {
        suite_card(p, ui, (Rect){26, y, 974, 350});
        suite_caption(p, 46, y + 15, "Drive mode & transmission", "Commands go to the QNX bench supervisor");
        for (unsigned i = 0; i < 4; ++i)
            suite_button(p, ui, (Rect){45 + (int)i * 237, y + 85, 224, 60}, suite_modes[i], CX_MODE, (int)i, status->drive.mode == i);
        for (unsigned i = 0; i < 4; ++i)
            suite_button(p, ui, (Rect){45 + (int)i * 118, y + 176, 106, 58}, suite_gears[i], CX_GEAR, (int)i, status->drive.gear == i);
        rect(p, 45 + (int)roundf(ui->gear_position * 118), y + 240, 106, 2, c.accent);
        snprintf(value, sizeof(value), "Regen level  %u", status->drive.regen);
        suite_button(p, ui, (Rect){525, y + 176, 217, 58}, value, CX_REGEN, 0, status->drive.regen > 0);
        const char *const steering[] = {"Light steering", "Normal steering", "Sport steering"};
        suite_button(p, ui, (Rect){755, y + 176, 223, 58}, steering[status->drive.steering % 3], CX_STEER, 0, 0);
        snprintf(value, sizeof(value), "Target %.1f km/h    Motor %lu RPM", status->target_tenths / 10.0,
                 (unsigned long)status->motor_rpm);
        label(p, 46, y + 274, LARGE, c.accent, value);
    } else {
        suite_card(p, ui, (Rect){26, y, 562, 350});
        suite_caption(p, 47, y + 18, "Vehicle body", "Openings require a stopped bench vehicle");
        suite_vehicle_mesh(p, ui, status, (Point){308, y + 205}, 1.30f, 0.68f);
        const char *security = ui->locked ? "Doors locked" : "Doors unlocked";
        label(p, 47, y + 303, NORMAL, ui->locked ? c.accent : c.sub, security);
        suite_card(p, ui, (Rect){602, y, 398, 350});
        suite_toggle(p, ui, (Rect){621, y + 24, 358, 44}, "Central locking", CX_LOCK, 0, ui->locked);
        suite_toggle(p, ui, (Rect){621, y + 84, 358, 44}, "Power windows", CX_WINDOW, 0, ui->window);
        suite_toggle(p, ui, (Rect){621, y + 144, 358, 44}, "Front door", CX_DOOR, 0, ui->door);
        suite_toggle(p, ui, (Rect){621, y + 204, 358, 44}, "Bonnet", CX_BONNET, 0, ui->bonnet);
        suite_toggle(p, ui, (Rect){621, y + 264, 358, 44}, "Liftgate", CX_BOOT, 0, ui->boot);
    }
}

static int studio_frame(uint32_t *pixels, float phase, Rect area)
{
    enum { width=768, height=352, frames=120 };
    static unsigned char *data;
    static int attempted;
    if (!attempted) {
        attempted=1;
        const char *path=getenv("HANZO_STUDIO");
        data=read_animation(path ? path : "hanzo-hd.rgb",width*height*frames*3);
    }
    if (!data) return 0;
    int frame=(int)(fmodf(phase,8.f)*15)%frames;
    const unsigned char *src=data+frame*width*height*3;
    for (int y=0;y<area.h;++y) {
        uint32_t *dest=pixels+(area.y+y)*COCKPIT_W+area.x;
        const unsigned char *row=src+(y*height/area.h)*width*3;
        for (int x=0;x<area.w;++x) {
            const unsigned char *rgb=row+3*(x*width/area.w);
            // Grade the cool studio sweep without tinting the red paint or white decals.
            uint32_t original=(rgb[0]<<16)|(rgb[1]<<8)|rgb[2];
            int cool=(int)rgb[2]-rgb[0];
            unsigned light=rgb[1];
            uint32_t ruby=((light*3/4)<<16)|((light/8)<<8)|(light/6);
            dest[x]=cool>0?weather_color(original,ruby,cool>24?256:cool*10):original;
        }
    }
    return 1;
}

static void vehicle_lab(uint32_t *p, CockpitSuite *ui, const CorexStatus *s, int connected)
{
    const char *tabs[] = {"Update", "Occupants", "Zones", "Digital twin", "V2X guard"};
    for (int y=176; y<558; ++y) {
        unsigned depth=a15(.55f*(1-abs(y-365)/200.f));
        rect(p,0,y,COCKPIT_W,1,blend(c.bg,c.card,depth));
    }
    for (int i=0; i<5; ++i)
        suite_button(p,ui,(Rect){26+i*196,187,188,44},tabs[i],COREX_LAB,100+i,ui->lab_tab==(unsigned)i);
    const CxProfile profile=ui->profiles[ui->profile];
    float phase=profile.reduced ? 0 : ui->seconds;
    rect(p,26,244,470,307,c.base);
    rect(p,510,244,488,307,c.base);
    rect(p,26,244,470,1,c.edge);
    rect(p,510,244,488,1,c.edge);
    label(p,46,258,SMALL,c.accent,"HANZO    /    QNX 8    /    DIGITAL TWIN");
    right(p,475,260,SMALL,connected?0x7de5bd:AMBER,connected?"IPC ONLINE":"OFFLINE");
    if (!studio_frame(p,phase,(Rect){45,284,432,200}))
        render_coupe(p,ui,(Point){263,433},1.39f,.8f+.36f*sinf(phase*.65f),.36f);
    char info[100];
    snprintf(info,sizeof(info),"%.1f km/h     %d%% charge     %d C     %u rpm",
             s->speed_tenths*.1,s->sample.charge,s->sample.battery_temp,s->motor_rpm);
    center(p,260,487,NORMAL,c.text,info);
    suite_progress(p,(Rect){47,527,426,6},s->speed_tenths/1000.f,c.accent);
    if (!connected) { center(p,750,385,NORMAL,AMBER,"Waiting for supervisor"); return; }
    const char *titles[]={"Behavior update","Driver presets","Body controller","Battery forecast","Message integrity"};
    int slide=(int)((1-ui->entry)*22);
    label(p,532+slide,261,LARGE,c.text,titles[ui->lab_tab]);
    rect(p,532,306,35+(int)(ui->entry*52),2,c.accent);
    const char *actions[3]={0};
    int command=COREX_LAB, first=1;
    unsigned active=0;
    const char *detail="";
    float fraction=0;
    switch (ui->lab_tab) {
    case 0:
        snprintf(info,sizeof(info),"Slot %s    /    Drive target %.1f km/h",s->package&1?"B":"A",s->target_tenths*.1);
        detail=s->package&2?"Health check failed  /  reverting in 3 s":
               s->package&4?"Recovered previous drive limits":s->package&1?"Performance package  /  +8 km/h":"Factory limits active";
        fraction=s->package&2?1-(s->rollback_tick-s->ticks)/60.f:s->target_tenths/1000.f;
        actions[0]="Install B"; actions[1]="Bad patch"; actions[2]="Restore A";
        break;
    case 1:
        snprintf(info,sizeof(info),"Seat %u     %u C     Sound %u%%     Glow %u%%",
                 profile.seats,profile.climate,profile.volume,profile.glow);
        detail="Simulate a driver entering the cabin";
        fraction=profile.glow/100.f;
        command=CX_PROFILE; first=0; active=1u<<ui->profile;
        actions[0]="Commute"; actions[1]="Highway"; actions[2]="Rest";
        break;
    case 2:
        snprintf(info,sizeof(info),"Front lights %s    Wipers %s    Seat %s",s->actuators&1?"on":"off",
                 s->actuators&2?"on":"off",s->actuators&4?"on":"off");
        detail="Front and cabin outputs  /  QNX message passing";
        active=s->actuators; first=LAB_LIGHT;
        fraction=((active&1)+((active>>1)&1)+((active>>2)&1))/3.f;
        actions[0]="Lights"; actions[1]="Wipers"; actions[2]="Seat heat";
        break;
    case 3:
        snprintf(info,sizeof(info),"Model %d C    /    Stress test %d C",s->sample.battery_temp,
                 s->sample.battery_temp+(int)s->drift);
        fraction=s->drift/20.f;
        detail=s->drift>=12?"Power limited  /  40 km/h ceiling":s->drift>=6?"Rising temperature  /  inspect cooling":"Thermal trend within range";
        first=LAB_STRESS; actions[0]=s->stress?"Reset stress":"Inject stress"; active=s->stress;
        break;
    default:
        snprintf(info,sizeof(info),"%u beacons    /    %u rejected",ui->beacon_count,s->rejected);
        detail=s->isolated?"Channel isolated  /  local control active":ui->v2x?"Simulated channel active":"Simulated channel idle";
        first=LAB_SPOOF; actions[0]="Spoof event"; actions[1]="Recover";
        fraction=s->isolated?1:ui->beacon_phase;
        suite_button(p,ui,(Rect){828,463,145,56},"Beacons",CX_V2X,0,ui->v2x);
    }
    label(p,532+slide,324,NORMAL,c.text,info);
    label(p,532+slide,368,SMALL,c.sub,detail);
    suite_progress(p,(Rect){532,415,440,7},fraction,
                   (ui->lab_tab==4 && s->isolated)||(ui->lab_tab==3 && s->drift>=6)?AMBER:c.accent);
    for(int i=0;i<3;++i)
        if(actions[i]) suite_button(p,ui,(Rect){532+148*i,463,144,56},actions[i],command,first+i,active&(1u<<i));
}

static void suite_health(uint32_t *p, CockpitSuite *ui, const CorexStatus *status, int connected, int offset)
{
    const char *const tabs[] = {"Diagnostics", "Telemetry", "Predictive", "SDV platform", "Vehicle lab"};
    unsigned tab = ui->tab[CX_HEALTH];
    suite_tabs(p, ui, tab==4?"Vehicle lab":"Vehicle health",
               tab==4?"QNX 8    /    SIMULATION":"QNX timing and simulated signals", tabs, 5);
    if (tab==4) { vehicle_lab(p,ui,status,connected); return; }
    const int y = 209 + offset;
    char value[48];
    if (tab == 3) {
        const char *const names[] = {"Central compute / HAL / IPC", "Front / rear / left / right zones",
            "Automotive Ethernet / SOME-IP", "Hypervisor / Linux / AAOS", "OTA A/B / rollback",
            "Cloud / V2X / cellular", "Offline road perception", "Root of trust / IDS / zero trust",
            "ISO 26262 / 21434 / UN R155"};
        const char *const states[] = {"QNX processes / local IPC", "Simulation", "Hardware integration pending",
            "Platform integration pending", "Cockpit demonstration", "Cockpit demonstration",
            "QNX / local recording", "Security engineering pending", "Assessment pending"};
        suite_card(p, ui, (Rect){26,y,974,341});
        for (int i=0;i<9;++i) {
            label(p, 44, y+14+i*35, NORMAL, c.text, names[i]);
            right(p, 980, y+16+i*35, SMALL, i==0 || i==6 ? 0x7de5bd : AMBER, states[i]);
        }
        return;
    }
    if (tab == 0) {
        suite_card(p, ui, (Rect){26, y, 610, 341});
        suite_caption(p, 43, y + 12, "Diagnostic history", "Newest events first / scroll to inspect history");
        unsigned skip = (unsigned)ui->scroll;
        unsigned shown = 0;
        for (unsigned order = 0; order < ui->event_count && shown < 5; ++order) {
            CxEvent event = ui->events[(ui->event_next + 11u - order) % 12u];
            if (ui->fault_filter && event.state < COREX_BRAKING) continue;
            if (skip) { --skip; continue; }
            const int row = y + 79 + (int)shown * 42;
            if (shown % 2 == 0) rect(p, 43, row, 576, 38, c.bg);
            unsigned state = event.state < 5 ? event.state : 0;
            label(p, 55, row + 3, NORMAL, state >= 2 ? AMBER : c.sub, suite_codes[state]);
            label(p, 143, row + 3, NORMAL, c.text, suite_states[state]);
            snprintf(value, sizeof(value), "Tick %u", event.tick);
            right(p, 606, row + 6, SMALL, c.sub, value);
            ++shown;
        }
        if (!shown) center(p, 324, y + 148, NORMAL, c.sub, "No matching events");
        suite_button(p, ui, (Rect){44, y + 295, 202, 37}, ui->fault_filter ? "Show all" : "Faults only", CX_FILTER, 0, ui->fault_filter);
        suite_button(p, ui, (Rect){261, y + 295, 171, 37}, "Acknowledge", CX_ACK, 0, 0);
        suite_button(p, ui, (Rect){444, y + 295, 82, 37}, "Up", CX_MORE, -2, 0);
        suite_button(p, ui, (Rect){536, y + 295, 82, 37}, "Down", CX_MORE, 2, 0);
        snprintf(value, sizeof(value), "%lu us", (unsigned long)status->last_jitter_us);
        suite_metric(p, ui, (Rect){650, y, 350, 107}, "LAST LOOP JITTER", connected ? value : "--", "50 MS CONTROL PERIOD");
        snprintf(value, sizeof(value), "%lu us", (unsigned long)status->peak_jitter_us);
        suite_metric(p, ui, (Rect){650, y + 117, 350, 107}, "PEAK LOOP JITTER", connected ? value : "--", "MONOTONIC CLOCK");
        snprintf(value, sizeof(value), "%lu", (unsigned long)status->ticks);
        suite_metric(p, ui, (Rect){650, y + 234, 350, 107}, "CONTROL TICKS", connected ? value : "--", "NATIVE QNX IPC");
    } else if (tab == 1) {
        suite_card(p, ui, (Rect){26, y, 610, 341});
        suite_caption(p, 44, y + 12, "Streaming telemetry", "Speed / pack temperature / QNX scheduling jitter");
        const float *curves[] = {ui->speed_history, ui->heat_history, ui->jitter_history};
        const char *const names[] = {"Speed", "Pack temperature", "Scheduling jitter"};
        const float maxes[] = {105, 90, 12000};
        const uint32_t paints[] = {c.accent, AMBER, c.text};
        for (unsigned i = 0; i < 3; ++i) {
            const int top = y + 80 + (int)i * 82;
            label(p, 45, top, SMALL, c.sub, names[i]);
            suite_history(p, ui, (Rect){49, top + 22, 558, 47}, curves[i], maxes[i], paints[i], ui->entry);
        }
        suite_card(p, ui, (Rect){650, y, 350, 341});
        label(p, 669, y + 17, LARGE, c.text, "Vehicle network");
        label(p, 670, y + 53, SMALL, c.sub, "Four QNX zone publishers / CAN model");
        const Point hub = {827, y + 192};
        for (unsigned i = 0; i < 4; ++i) {
            Point node = {i % 2 ? 935 : 710, y + (i < 2 ? 109 : 259)};
            int online = connected && (status->online & (1u << i));
            line(p, hub, node, online ? c.accent : c.edge, 2);
            if (online) {
                float phase = ui->profiles[ui->profile].reduced ? 0.7f : fmodf(ui->seconds * 0.7f + i * 0.22f, 1);
                indicator(p, hub.x + (int)((node.x - hub.x) * phase), hub.y + (int)((node.y - hub.y) * phase), c.text);
            }
            indicator(p, node.x, node.y, online ? ON : RED);
            center(p, node.x, node.y + 15, SMALL, c.sub, suite_zones[i]);
        }
        panel(p, (Rect){779, y + 170, 98, 44}, c.base, c.accent);
        center(p, 828, y + 178, NORMAL, c.text, "Supervisor");
    } else {
        suite_card(p, ui, (Rect){26, y, 571, 343});
        suite_caption(p, 47, y + 12, "Battery & tire health", "Live simulated temperatures and per-wheel pressures");
        char health[24];
        snprintf(health, sizeof(health), "%.0f%%", ui->health);
        label(p, 47, y + 79, TITLE, ui->health < 75 ? AMBER : c.accent, health);
        label(p, 48, y + 124, SMALL, c.sub, "RULE-BASED HEALTH ESTIMATE");
        uint32_t heat = status->sample.battery_temp >= 60 ? RED : c.accent;
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 10; ++col) {
                float center_heat = (1 - fabsf((col - 4.5f) / 6)) * 0.7f;
                float wave = ui->profiles[ui->profile].reduced ? 0 : sinf(ui->seconds * 2 + col * 0.6f + row) * 0.08f;
                panel(p, (Rect){48 + col * 29, y + 156 + row * 21, 25, 18}, blend(c.card, heat, a15(center_heat + wave)), c.edge);
            }
        char temp[24];
        snprintf(temp, sizeof(temp), "%d C", status->sample.battery_temp);
        label(p, 49, y + 252, NORMAL, heat, temp);
        const char *const wheel[] = {"FL", "FR", "RL", "RR"};
        for (unsigned i = 0; i < 4; ++i) {
            const int x = 357 + (int)(i % 2) * 112, yy = y + 151 + (int)(i / 2) * 64;
            suite_card(p, ui, (Rect){x, yy, 101, 53});
            label(p, x + 7, yy + 3, SMALL, c.sub, wheel[i]);
            label(p, x + 7, yy + 22, SMALL, i == 2 && ui->assist_case == 3 ? AMBER : c.text,
                  i == 2 && ui->assist_case == 3 ? "29 PSI" : "35 PSI");
        }
        suite_card(p, ui, (Rect){612, y, 388, 343});
        suite_caption(p, 630, y + 12, "Maintenance assistant", "Bench rule engine / interpretable estimate");
        label(p, 632, y + 97, NORMAL, ui->health < 75 ? AMBER : c.text,
              ui->health < 75 ? "Inspect thermal or zone fault" : "No maintenance flags");
        suite_wave(p, (Rect){631, y + 138, 347, 61}, ui->health_scan && ui->scan_progress < 1 ? ui->seconds : 0, 0, c.accent);
        suite_progress(p, (Rect){631, y + 217, 347, 12}, ui->scan_progress, c.accent);
        suite_button(p, ui, (Rect){630, y + 273, 348, 45}, ui->health_scan && ui->scan_progress < 1 ? "Scanning..." : "Run health scan", CX_HEALTH_SCAN, 0, ui->health_scan);
    }
}

static void suite_settings(uint32_t *p, CockpitSuite *ui, int connected, int offset)
{
    const char *const tabs[] = {"Profiles", "Connectivity", "Software"};
    suite_tabs(p, ui, "Settings", "Local preferences / connectivity and software demos", tabs, 3);
    unsigned tab = ui->tab[CX_SETTINGS];
    const CxProfile *profile = &ui->profiles[ui->profile];
    const int y = 208 + offset;
    if (tab == 0) {
        suite_card(p, ui, (Rect){26, y, 532, 342});
        suite_caption(p, 46, y + 17, "Driver profiles", "Independent comfort, theme and accessibility");
        for (unsigned i = 0; i < 3; ++i)
            suite_button(p, ui, (Rect){46, y + 82 + (int)i * 70, 490, 53}, suite_profile_names[i], CX_PROFILE, (int)i, ui->profile == i);
        suite_card(p, ui, (Rect){572, y, 428, 342});
        suite_caption(p, 593, y + 17, "Display & motion", "Changes are saved with the current profile");
        const char *const variants[] = {"Carmine","Ruby","Carbon","High contrast"};
        for (unsigned i=0; i<CX_THEME_COUNT; ++i) {
            Rect option = {593+(int)(i%2)*196,y+76+(int)(i/2)*49,184,43};
            suite_button(p,ui,option,variants[i],CX_THEME,(int)i,profile->theme==i);
            rect(p,option.x+8,option.y+13,8,17,themes[i].accent);
        }
        char bright[20];
        snprintf(bright, sizeof(bright), "%u%%", profile->brightness);
        suite_slider(p, ui, (Rect){594, y + 199, 386, 39}, "UI brightness", bright, profile->brightness / 100.0f, CX_BRIGHT);
        suite_toggle(p, ui, (Rect){594, y + 261, 386, 47}, "Reduced motion", CX_MOTION, 0, profile->reduced);
        suite_button(p,ui,(Rect){46,y+275,236,46},"Next scene",CX_WEATHER_NEXT,0,0);
        if (!profile->reduced)
            suite_button(p,ui,(Rect){294,y+275,242,46},ui->weather_paused?"Resume cycle":"Pause cycle",
                         CX_WEATHER_AUTO,0,ui->weather_paused);
    } else if (tab == 1) {
        suite_card(p, ui, (Rect){26, y, 495, 345});
        suite_caption(p, 45, y + 15, "Phone & internet", "Bluetooth and projection use bench services");
        indicator(p, 49, y + 88, ui->wifi_up ? ON : RED);
        label(p, 67, y + 79, NORMAL, c.text, ui->wifi_up ? "Pi Wi-Fi connected" : "Pi Wi-Fi has no IP");
        suite_toggle(p, ui, (Rect){44, y + 120, 459, 41}, "Demo Bluetooth pairing", CX_BT, 0, ui->bluetooth);
        suite_button(p, ui, (Rect){44, y + 176, 219, 42}, "Android Auto", CX_LINK, 1, ui->link == 1);
        suite_button(p, ui, (Rect){284, y + 176, 219, 42}, "Apple CarPlay", CX_LINK, 2, ui->link == 2);
        suite_button(p, ui, (Rect){44, y + 235, 219, 43}, ui->phone ? "Active demo call" : "Phone", CX_PHONE, 0, ui->phone);
        suite_button(p, ui, (Rect){284, y + 235, 219, 43}, "Sample voice commands", CX_VOICE, 0, 0);
        label(p, 45, y + 303, SMALL, c.sub, "Calls and projection stay inside the demo");
        suite_card(p, ui, (Rect){535, y, 465, 345});
        suite_caption(p, 554, y + 15, "Connected services", "Simulated bus messages and sync transfers");
        suite_toggle(p, ui, (Rect){553, y + 89, 428, 43}, "V2X beacons", CX_V2X, 0, ui->v2x);
        suite_button(p, ui, (Rect){553, y + 146, 428, 43}, "Sync bench snapshot", CX_SYNC, 0, ui->synced);
        suite_progress(p, (Rect){553, y + 205, 428, 11}, ui->sync_progress, c.accent);
        if (ui->v2x || (ui->synced && ui->sync_progress < 1))
            suite_wave(p, (Rect){556, y + 231, 421, 44}, profile->reduced ? 0 : ui->seconds, 0, c.accent);
        else label(p, 556, y + 239, SMALL, c.sub, ui->snapshot_result > 0 ? "Local snapshot saved" :
                   ui->snapshot_result < 0 ? "Local snapshot unavailable" : "Cloud and V2X demo idle");
        if (ui->v2x) {
            char count[36];
            snprintf(count, sizeof(count), "Simulated beacons  %u", ui->beacon_count);
            label(p, 560, y + 241, NORMAL, c.text, count);
        }
        suite_toggle(p, ui, (Rect){553, y + 289, 195, 40}, "Theft guard", CX_GUARD, 0, ui->guard);
        suite_button(p, ui, (Rect){761, y + 289, 220, 40}, "Emergency SOS drill", CX_SOS, 0, 0);
    } else {
        suite_card(p, ui, (Rect){26, y, 974, 345});
        suite_caption(p, 47, y + 17, "Vehicle software manager", "Bench update lifecycle / local version manifest");
        const char *const systems[] = {"QNX supervisor", "Cockpit interface", "Vehicle simulation", "Diagnostics"};
        for (unsigned i = 0; i < 4; ++i) {
            int row = y + 84 + (int)i * 47;
            rect(p, 47, row, 494, 42, c.bg);
            indicator(p, 588, row + 16, connected ? ON : AMBER);
            label(p, 57, row + 9, NORMAL, c.text, systems[i]);
            right(p, 530, row + 11, SMALL, c.sub, ui->version == 2 ? "BENCH 2.0" : "BENCH 1.0");
        }
        label(p, 624, y + 80, LARGE, c.text, ui->pending ? "Applying update" : ui->version == 1 ? "Update available" : "Version 2.0 active");
        const char *const stages[] = {"Simulated download", "Checking bench manifest", "Staging local version", "Activating bench version"};
        unsigned stage = (unsigned)fminf(3, ui->ota_progress * 4);
        label(p, 625, y + 125, SMALL, c.sub, ui->pending ? stages[stage] : "Optional simulated OTA package");
        suite_progress(p, (Rect){625, y + 165, 342, 13}, ui->pending ? ui->ota_progress : ui->version == 2, c.accent);
        if (!ui->pending && ui->version == 1)
            suite_button(p, ui, (Rect){625, y + 200, 342, 48}, "Install bench update", CX_OTA, 0, 0);
        if (ui->pending || ui->version == 2)
            suite_button(p, ui, (Rect){625, y + 200, 342, 48}, ui->pending ? "Cancel update" : "Roll back to 1.0", CX_ROLLBACK, 0, 0);
    }
}

static void suite_dialog(uint32_t *p, CockpitSuite *ui)
{
    unsigned modal = ui->modal;
    if (!modal) return;
    for (int y = 0; y < COCKPIT_HGT; ++y)
        for (int x = 0; x < COCKPIT_W; ++x) {
            uint32_t *pixel = p + y * COCKPIT_W + x;
            *pixel = blend(*pixel, c.bg, a15(ui->modal_open * 0.67f));
        }
    if (modal == CX_MODAL_INDEX) {
        static const struct { const char *name; unsigned page, tab; } features[] = {
#include "cockpit_features.inc"
        };
        const unsigned count = sizeof(features) / sizeof(*features);
        const unsigned per_page = 12;
        unsigned start = ui->index_page * per_page;
        ui->spots_count = 0;
        suite_card(p, ui, (Rect){56,48,912,504});
        char title[64];
        snprintf(title,sizeof(title),"Feature index   /   %u entries",count);
        label(p,78,64,TITLE,c.text,title);
        for(unsigned i=0;i<per_page && i+start<count;++i) {
            unsigned j=start+i;
            suite_button(p,ui,(Rect){78+(int)(i%3)*292,144+(int)(i/3)*74,276,58},
                         features[j].name,CX_INDEX_OPEN,(int)(features[j].page*4+features[j].tab),0);
        }
        if(start) suite_button(p,ui,(Rect){78,465,160,52},"Previous",CX_INDEX_PAGE,(int)ui->index_page-1,0);
        if(start+per_page<count) suite_button(p,ui,(Rect){254,465,160,52},"Next",CX_INDEX_PAGE,(int)ui->index_page+1,0);
        suite_button(p,ui,(Rect){778,465,160,52},"Close",CX_CANCEL,0,0);
        return;
    }
    if (modal == CX_MODAL_QUICK) {
        ui->spots_count = 0;
        const Point hub = {COCKPIT_W / 2, 321};
        const unsigned pages[] = {CX_DASH, CX_ASSIST, CX_MAP, CX_CONTROLS, CX_HEALTH, CX_SETTINGS};
        float expand = 0.4f + 0.6f * ui->modal_open;
        for (unsigned i = 0; i < CX_PAGES; ++i) {
            float phase = i * 1.04719755f - 1.57079633f;
            Point at = {hub.x + (int)(cosf(phase) * 224 * expand), hub.y + (int)(sinf(phase) * 132 * expand)};
            line(p, hub, at, blend(c.edge, c.accent, a15(ui->modal_open * 0.6f)), 2);
            suite_button(p, ui, (Rect){at.x - 77, at.y - 25, 154, 50}, suite_pages[pages[i]],
                         CX_PAGE + (int)pages[i], 0, ui->page == pages[i]);
        }
        suite_button(p, ui, (Rect){hub.x - 55, hub.y - 24, 110, 48}, "Close", CX_CANCEL, 0, 0);
        return;
    }
    int shift = (int)((1 - ui->modal_open) * 25);
    const int y = 170 + shift;
    suite_card(p, ui, (Rect){246, y, 532, 254});
    ui->spots_count = 0;
    const char *title = "", *detail = "", *okay = "Confirm";
    switch (modal) {
    case CX_MODAL_SOS: title = "Emergency assistance drill"; detail = "This bench exercise does not place an emergency call."; okay = "Run SOS drill"; break;
    case CX_MODAL_OTA: title = "Install bench update"; detail = "Applies the version 2.0 demo manifest. Rollback is available."; okay = "Apply update"; break;
    case CX_MODAL_PHONE: title = ui->phone ? "Demo call active" : "Demo contact"; detail = "Simulated phone session on the bench."; okay = ui->phone ? "End demo call" : "Start demo call"; break;
    case CX_MODAL_VOICE: title = "Voice assistant preview"; detail = "Choose a sample intent to execute locally."; break;
    case CX_MODAL_COMPONENT: title = suite_components[ui->component]; detail = "Interactive virtual component / simulated hardware."; break;
    }
    suite_caption(p, 271, y + 23, title, detail);
    if (modal == CX_MODAL_VOICE) {
        suite_wave(p, (Rect){272, y + 94, 477, 43}, ui->profiles[ui->profile].reduced ? 0 : ui->seconds, 2, c.accent);
        suite_button(p, ui, (Rect){270, y + 179, 147, 47}, "Open health", CX_CONFIRM, 0, 1);
        suite_button(p, ui, (Rect){429, y + 179, 148, 47}, "Open map", CX_CONFIRM, 1, 0);
    } else if (modal == CX_MODAL_COMPONENT) {
        label(p, 272, y + 109, NORMAL, c.sub, "Connected through the bench vehicle model");
    } else {
        suite_button(p, ui, (Rect){270, y + 179, 278, 47}, okay, CX_CONFIRM, 0, 1);
    }
    suite_button(p, ui, (Rect){589, y + 179, 164, 47}, "Close", CX_CANCEL, 0, 0);
}

static void suite_overview(uint32_t *p,CockpitSuite *ui,const CorexStatus *s,int connected,CockpitMotion motion)
{
    float phase=ui->profiles[ui->profile].reduced ? 0 : ui->seconds;
    rect(p,0,0,1024,600,c.bg);
    suite_header(p,ui,connected);
    label(p,26,90,SMALL,c.accent,"HANZO    /    DIGITAL COCKPIT");
    label(p,24,114,TITLE,c.text,"Vehicle overview");
    right(p,996,91,SMALL,c.sub,"QNX OS 8.0    /    ARM64");
    right(p,996,122,NORMAL,connected?c.accent:AMBER,connected?"Simulator online":"Supervisor offline");
    rect(p,24,163,976,1,c.edge);
    char value[72];
    label(p,26,192,SMALL,c.sub,"SPEED   /   KM/H");
    snprintf(value,sizeof(value),"%.0f",motion.speed_kmh);
    label(p,21,212,SPEED,c.text,connected?value:"--");
    snprintf(value,sizeof(value),"%s   /   %s",suite_gears[s->drive.gear%4],suite_modes[s->drive.mode%4]);
    label(p,26,344,NORMAL,c.accent,value);
    snprintf(value,sizeof(value),"%u rpm",s->motor_rpm);
    label(p,26,389,NORMAL,c.text,value);
    suite_progress(p,(Rect){26,431,163,5},s->speed_tenths/1100.f,c.accent);
    if (!studio_frame(p,phase,(Rect){209,178,606,281}))
        render_coupe(p,ui,(Point){512,399},1.8f,phase*.4f,.3f);
    label(p,841,192,SMALL,c.sub,"BATTERY");
    snprintf(value,sizeof(value),"%d%%",s->sample.charge);
    label(p,840,225,TITLE,c.text,connected?value:"--");
    suite_progress(p,(Rect){841,285,156,5},s->sample.charge/100.f,c.accent);
    snprintf(value,sizeof(value),"%d C    /    %d V",s->sample.battery_temp,s->sample.battery_voltage);
    label(p,841,309,NORMAL,c.text,value);
    label(p,841,377,SMALL,c.sub,"DRIVE STATE");
    label(p,841,405,NORMAL,s->state>=2?AMBER:c.accent,connected?suite_states[s->state%5]:"Offline");
    rect(p,24,479,976,1,c.edge);
    const char *names[]={"Drive view","Road footage","Vehicle lab","3D studio","Replay intro"};
    const int actions[]={CX_DRIVE_VIEW,CX_ROAD_VIEW,CX_LAB_VIEW,CX_INDEX_OPEN,CX_REPLAY_FILM};
    for (int i=0;i<5;++i)
        suite_button(p,ui,(Rect){24+i*196,500,188,57},names[i],actions[i],i==3?CX_ASSIST*4+1:0,i==0);
    label(p,26,573,SMALL,c.sub,"Powered by QNX    /    Local simulation");
    right(p,997,573,SMALL,c.sub,"HANZO SDV");
}

void cx_draw(uint32_t *p, CockpitSuite *ui, const CorexStatus *status, int connected, CockpitMotion motion)
{
    const CxProfile *profile = &ui->profiles[ui->profile];
    suite_pointer_offset = 0;
    c = suite_palette(ui->previous_theme, ui->next_theme, a15(ui->theme_mix));
    if (ui->launch_stage) {
        ui->spots_count=0;
        if (ui->launch_stage == 1) {
            if (ui->launch_time>CX_INTRO_SECONDS-CX_INTRO_DISSOLVE) {
                suite_dash(p,ui,status,connected,motion);
                ui->spots_count = 0;
            }
            suite_intro(p,ui);
        } else {
            float t = profile->reduced ? 0 : ui->seconds;
            studio_floor(p,(Rect){0,0,1024,600},339,fmodf(t*.22f,1),10);
            if (!studio_frame(p,t,(Rect){306,127,712,330}))
                render_coupe(p,ui,(Point){669,470},3.1f,.37f+.14f*sinf(t*.55f),.24f);
            rect(p,0,0,300,600,c.base);
            label(p,32,45,SMALL,c.accent,"HANZO SDV");
            label(p,30,78,TITLE,c.text,"Drive modes");
            const char *const names[]={"Eco     52 km/h","Normal     66 km/h","Sport     92 km/h","Custom     74 km/h"};
            for(int i=0;i<4;++i)
                suite_button(p,ui,(Rect){30,158+i*72,233,55},names[i],CX_MODE,i,(unsigned)i==status->drive.mode);
            label(p,30,488,SMALL,c.sub,"Select a mode or press 1 to 4");
        }
        return;
    }
    unsigned focus = ui->focus < 0 ? ~0u : (unsigned)ui->focus;
    ui->spots_count = 0;
    if (ui->page == CX_ASSIST && ui->tab[CX_ASSIST] == 5 && !ui->launch_stage) {
        suite_assist(p, ui, status, connected, 0, motion);
        return;
    }
    if (profile->reduced) {
        motion.boot = 1;
        motion.road_phase = 0.3f;
        motion.alert = 0.5f;
        motion.speed_kmh = status->speed_tenths / 10.0f;
    }
    if (ui->page == CX_DASH) {
        if (ui->drive_view) suite_dash(p, ui, status, connected, motion);
        else suite_overview(p,ui,status,connected,motion);
    } else {
        unsigned glow = profile->reduced ? 5u : (unsigned)(6 + sinf(ui->seconds * 0.7f) * 2);
        for (int y = 0; y < COCKPIT_HGT; ++y)
            rect(p, 0, y, COCKPIT_W, 1, blend(c.bg, c.shadow, glow * (unsigned)y / COCKPIT_HGT));
        int offset = profile->reduced ? 0 : (int)(12.0f * (1 - ui->entry) * (1 - ui->entry));
        suite_pointer_offset = 11;
        switch (ui->page) {
        case CX_ASSIST: suite_assist(p, ui, status, connected, offset, motion); break;
        case CX_MAP: suite_map(p, ui, offset); break;
        case CX_CONTROLS: suite_controls(p, ui, status, offset); break;
        case CX_HEALTH: suite_health(p, ui, status, connected, offset); break;
        case CX_SETTINGS: suite_settings(p, ui, connected, offset); break;
        default: break;
        }
        if (!profile->reduced && ui->entry < 0.65f)
            rect(p, 26, 200, (int)(970.0f * ui->entry / 0.65f), 1,
                 blend(c.bg, c.accent, a15(1 - ui->entry / 0.65f)));
    }
    if (ui->page != CX_DASH) {
        memmove(p+66*COCKPIT_W,p+77*COCKPIT_W,523u*COCKPIT_W*sizeof(*p));
        rect(p,0,589,1024,11,c.bg);
        for(unsigned i=0;i<ui->spots_count;++i) ui->spots[i].y-=11;
        suite_pointer_offset = 0;
        suite_header(p,ui,connected);
    }
    if (!profile->reduced && ui->seconds < 0.55f) {
        unsigned fade = a15(1 - ui->seconds / 0.55f);
        for (int y = 77; y < COCKPIT_HGT; ++y)
            for (int x = 0; x < COCKPIT_W; ++x)
                p[y * COCKPIT_W + x] = blend(p[y * COCKPIT_W + x], c.bg, fade);
    }
    if (ui->in_alert > 0.2f && ui->page != CX_DASH) {
        rect(p, 24, 72, 976, 2, blend(c.edge, RED, a15(ui->in_alert * motion.alert)));
        char alert[36];
        snprintf(alert, sizeof(alert), "%s", suite_states[status->state < 5 ? status->state : 0]);
        right(p, 995, 90, SMALL, AMBER, alert);
    }
    if (ui->toast_age) {
        float f = profile->reduced ? 1 : fminf(1, fminf(ui->toast_age * 6, (3.2f - ui->toast_age) * 4));
        int y = 536 + (int)(48 * (1 - f));
        finish(p, (Rect){236, y, 548, 42}, c.card, c.bg, c.accent);
        center(p, 510, y + 8, NORMAL, c.text, ui->toast);
        rect(p, 241, y + 39, (int)(538 * (1 - ui->toast_age / 3.2f)), 2, c.accent);
    }
    suite_dialog(p, ui);
    if (focus >= ui->spots_count) ui->focus = -1;
    if (profile->brightness < 85) {
        unsigned dim = (85 - profile->brightness) / 15;
        if (dim > 4) dim = 4;
        if (dim) {
            for (unsigned i = 0; i < COCKPIT_W * COCKPIT_HGT; ++i) p[i] = blend(p[i], 0, dim);
        }
    }
}

