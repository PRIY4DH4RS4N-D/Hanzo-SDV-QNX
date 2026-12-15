/* The opening and the studio share the same projected vehicle mesh. */
static float film_ease(float t)
{
    t = fminf(1, fmaxf(0,t));
    return t*t*(3-2*t);
}

static void studio_floor(uint32_t *p, Rect stage, int horizon, float phase, unsigned light)
{
    for (int y = stage.y; y < stage.y + stage.h; ++y) {
        unsigned glow = a15(fmaxf(0, 1 - abs(y-horizon)/(stage.h*.55f)) * .52f);
        rect(p,stage.x,y,stage.w,1,blend(0x08090d,blend(0x34343d,0x652333,light),glow));
    }
    int mid = stage.x + stage.w/2, floor = stage.y + stage.h - 1;
    for (int i = -7; i <= 7; ++i)
        line(p,(Point){mid+i*12,horizon},(Point){mid+i*stage.w/15,floor},0x292229,1);
    for (int i = 0; i < 10; ++i) {
        float depth = (i + phase)/10.f;
        int width = (int)(stage.w * (.13f + depth*.87f));
        int y = horizon + (int)((floor-horizon)*depth*depth);
        rect(p,mid-width/2,y,width,1,blend(0x201a23,0x503240,a15(depth)));
    }
}


static void cinema_motes(uint32_t *p, float time, unsigned strength)
{
    for (unsigned i=0; i<45; ++i) {
        float phase = fmodf(time*(.11f+(i%11)*.02f)+i*.618034f,1);
        int x = (int)(i*193u%990)+(int)(100*(phase-.5f));
        int y = 530-(int)(phase*455);
        if ((unsigned)x>=COCKPIT_W) continue;
        uint32_t base = p[y*COCKPIT_W+x];
        unsigned glow = (unsigned)(4*phase*(1-phase)*strength);
        rect(p,x,y,1+i%3,1+i%2,blend(base,0xee8d66,glow));
    }
}

static void cinema_title(uint32_t *p, float time)
{
    uint32_t black = 0x08060c, wine = 0x7f011f;
    float arrival = film_ease((time-.27f)/1.16f);
    float departure = film_ease((3.4f-time)/.62f);
    float visibility = arrival*departure;
    unsigned alpha = a15(visibility);
    rect(p,0,0,1024,600,black);
    int pass = (int)(time*335)-412;
    for (int y=60; y<543; ++y) {
        float gain = fmaxf(0,1-abs(y-307)/253.f);
        rect(p,0,y,1024,1,weather_color(black,wine,(unsigned)(gain*gain*95*visibility)));
        for (int band=0; band<5; ++band) {
            int x = pass+band*218-y/2;
            rect(p,x,y,82-band*9,1,weather_color(black,wine,(unsigned)(gain*visibility*(132-band*18))));
            rect(p,x+3,y,2,1,blend(black,0xf86a4c,a15(gain*visibility*.55f)));
        }
    }
    cinema_motes(p,time,a15(visibility*.7f));
    int offset = (int)((1-arrival)*55);
    center(p,512,212+offset,WORDMARK,blend(black,0xf5ebd0,alpha),"HANZO");
    center(p,512,324+offset,NORMAL,blend(black,0xe5b9a3,alpha),"S D V     /     P O W E R E D   B Y   Q N X");
    int rail = (int)(224*arrival);
    rect(p,512-rail,202+offset,rail*2,2,blend(black,0xca3b50,alpha));
    rect(p,512-rail,365+offset,rail*2,1,blend(black,0xca3b50,alpha));
}

static void cinema_stage(uint32_t *p, float time, float light)
{
    uint32_t ink = 0x07070d;
    int sweep = 508+(int)(312*sinf(time*.88f));
    for (int y=0; y<600; ++y) {
        float horizon = fmaxf(0,1-abs(y-360)/300.f);
        uint32_t base = weather_color(ink,0x391826,(unsigned)(105*horizon*light));
        int reach = 175+(int)(260*horizon);
        rect(p,0,y,1024,1,base);
        int left = fmaxf(0,sweep-reach), right = fminf(1024,sweep+reach);
        float inv = 1.f/reach, intensity = light*horizon*104;
        for (int x=left; x<right; ++x) {
            float falloff = 1-abs(x-sweep)*inv;
            p[y*COCKPIT_W+x] = weather_color(base,0x744459,(unsigned)(intensity*falloff*falloff));
        }
    }
}

static void cinema_bloom(uint32_t *p, int top, uint32_t tint)
{
    static unsigned char lamp[COCKPIT_HGT][COCKPIT_W];
    for (int y=top; y<COCKPIT_HGT; ++y)
        for (int x=0; x<COCKPIT_W; ++x) {
            uint32_t value = p[y*COCKPIT_W+x];
            lamp[y][x] = (value>>16)>211 && ((value>>8)&255)>42;
        }
    for (int y=top+6; y<COCKPIT_HGT-6; ++y)
        for (int x=6; x<COCKPIT_W-6; ++x) {
            if (lamp[y][x]) continue;
            unsigned glow = 3*(lamp[y-1][x]+lamp[y+1][x])+
                2*(lamp[y-3][x-2]+lamp[y+3][x+2])+
                lamp[y-6][x+4]+lamp[y+6][x-4]+lamp[y][x-6]+lamp[y][x+6];
            if (glow) p[y*COCKPIT_W+x] = blend(p[y*COCKPIT_W+x],tint,glow);
        }
}

static void cinema_car(uint32_t *p, const CockpitSuite *ui)
{
    float time = ui->launch_time;
    const float dissolve = CX_INTRO_SECONDS-CX_INTRO_DISSOLVE;
    VehicleView shot = {dashboard_coupe_origin,dashboard_coupe_scale,0,dashboard_coupe_pitch,1,1,0xb21834,0xb6a9c0,15};
    float glow = 1;
    if (time<5.85f) {
        float t = film_ease((time-3.4f)/2.45f);
        shot.origin.y = 495+(int)(14*(1-t));
        shot.yaw = 3.16f-.03f*t;
        shot.pitch = .10f;
        shot.scale = 5.7f-1.55f*t;
        shot.exposure = .018f+.19f*t;
        // One ignition pulse followed by a steady headlamp beam.
        shot.ignition = fmaxf(film_ease((time-3.90f)/.32f)*film_ease((4.71f-time)/.31f),
                              film_ease((time-4.85f)/.43f));
        glow = .19f+shot.ignition*.21f;
    } else if (time<11.7f) {
        float t = film_ease((time-5.85f)/5.85f);
        shot.yaw = 3.13f-(3.13f+.24f)*t;
        shot.origin.y = 487+(int)(10*sinf(t*3.14159f));
        shot.pitch = .10f+.20f*t;
        shot.scale = 4.15f-.62f*t-.46f*sinf(t*3.14159f);
        shot.exposure = .23f+.77f*film_ease((time-5.85f)/.94f);
        shot.sky = weather_color(0xdab4a6,0xadc5e5,(unsigned)(t*256));
        glow = .42f+.52f*film_ease((time-5.85f)/.94f);
    } else {
        float t = film_ease((time-11.7f)/(dissolve-11.7f));
        shot.origin.y = 487-(int)((487-dashboard_coupe_origin.y)*t);
        shot.yaw = -.24f*(1-t);
        shot.pitch = .30f+(.22f-.30f)*t;
        shot.scale = 3.53f+(dashboard_coupe_scale-3.53f)*t;
    }
    cinema_stage(p,time,glow);
    int contact = shot.origin.y + (int)(shot.scale*(4+104*sinf(shot.pitch)*fabsf(cosf(shot.yaw))));
    coupe_contact_shadow(p,(Point){512,contact},(int)(shot.scale*64),(int)(shot.scale*8));
    render_vehicle(p,&coupe_mesh,ui,shot);
    cinema_bloom(p,259,time<8.8f?0xff7685:0xff312e);
    cinema_motes(p,time,a15(glow*.47f));
    for (int i=0; i<3; ++i) {
        float fade = film_ease((time-3.4f)/.8f);
        rect(p,0,24-i,1024,1,blend(0x08070d,0x452138,a15(fade*.34f)));
    }
}

static void suite_intro(uint32_t *p, CockpitSuite *ui)
{
    static uint32_t film[COCKPIT_W*COCKPIT_HGT];
    const float time = ui->launch_time;
    const float cut = CX_INTRO_SECONDS-CX_INTRO_DISSOLVE;
    Rect skip = {874,555,132,43};
    if (time<=cut) {
        if (time<3.4f) cinema_title(p,time);
        else if (time<5.85f) cinema_car(p,ui);
        else {
            rect(p,0,0,1024,600,0x070e15);
            if (!studio_frame(p,time-5.85f,(Rect){0,62,1024,474})) cinema_car(p,ui);
            label(p,28,21,NORMAL,0x71edf0,"HANZO   /   QNX 8");
        }
        rect(p,28,563,173,2,0x381932);
        rect(p,28,563,(int)(173*time/cut),2,0xec5e27);
        suite_button(p,ui,skip,"Skip intro",CX_SKIP,0,0);
    } else {
        rect(film,0,0,1024,600,0x070e15);
        if (!studio_frame(film,time-5.85f,(Rect){0,62,1024,474})) cinema_car(film,ui);
        label(film,28,21,NORMAL,0x71edf0,"HANZO   /   QNX 8");
        suite_button(film,ui,skip,"Skip intro",CX_SKIP,0,0);
        unsigned progress = (unsigned)(256*film_ease((time-cut)/CX_INTRO_DISSOLVE)+.001f);
        for (int i=0; i<COCKPIT_W*COCKPIT_HGT; ++i)
            p[i] = weather_color(film[i],p[i],progress);
    }
}
