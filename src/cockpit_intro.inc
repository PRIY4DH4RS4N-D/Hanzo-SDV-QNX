// Native-width Blender shots. Load before starting the clock so SD reads
// never consume a camera move. The existing turntable remains a fallback.
enum { SHOT_H=468, SHOT_COUNT=32, SHOT_BYTES=COCKPIT_W*SHOT_H*3 };
static unsigned char *read_animation(const char *path, size_t size);
static unsigned char *shots[2];
static unsigned char *road_frames(void);

int cx_prepare_intro(void)
{
    const char *studio=getenv("HANZO_STUDIO");
    const char *names[]={"flank.rgb","tail.rgb"};
    const char *slash=studio?strrchr(studio,'/'):NULL;
    const char *back=studio?strrchr(studio,92):NULL;
    if (back && (!slash || back>slash)) slash=back;
    for (int i=0;i<2;++i) {
        char path[1024];
        int n=snprintf(path,sizeof(path),"%.*s%s",slash?(int)(slash-studio+1):0,studio?studio:"",names[i]);
        if (!shots[i] && n>0 && (size_t)n<sizeof(path))
            shots[i]=read_animation(path,SHOT_COUNT*SHOT_BYTES);
    }
    (void)road_frames();
    return shots[0] && shots[1];
}

static uint32_t film_rgb(const unsigned char *p)
{
    return (p[0]<<16)|(p[1]<<8)|p[2];
}

static void film_shot(uint32_t *p,int shot,float progress,float light)
{
    float sample=progress*(SHOT_COUNT-1);
    int index=(int)sample;
    unsigned mix=(unsigned)((sample-index)*256);
    unsigned gain=(unsigned)(light*256);
    const unsigned char *a=shots[shot]+index*SHOT_BYTES;
    const unsigned char *b=index<SHOT_COUNT-1?a+SHOT_BYTES:a;
    uint32_t *out=p+((COCKPIT_HGT-SHOT_H)/2)*COCKPIT_W;
    for (int k=0;k<SHOT_BYTES;k+=3) {
        uint32_t color=weather_color(film_rgb(a+k),film_rgb(b+k),mix);
        *out++=gain==256?color:weather_color(0x080305,color,gain);
    }
}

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
        rect(p,x,y,1+i%3,1+i%2,blend(base,0xff3548,glow));
    }
}

// Split H blades close around the illuminated crossbar.
static void hanzo_emblem(uint32_t *p,float t,float fade)
{
    float lock=film_ease((t-.38f)/.96f);
    int gap=26+(int)(185*(1-lock));
    for (int y=-32;y<=32;++y) {
        int x=512-y/3;
        unsigned shine=a15(1-fabsf(y+42-55*(t-1))/17);
        uint32_t red=blend(0xb4021a,0xff3340,a15(.5f-y/64.f));
        uint32_t metal=blend(0x080305,blend(red,0xffd6c8,shine),a15(fade));
        for (int side=-1;side<=1;side+=2) {
            rect(p,x+side*gap-8,136+y,16,1,metal);
            rect(p,x+side*(gap+14)-2,136+y,4,1,metal);
        }
        if (abs(y)<6 && lock>.85f) {
            int w=(int)(22*film_ease((t-1.12f)/.36f));
            rect(p,x-w,136+y,2*w,1,metal);
        }
    }
}

static void cinema_title(uint32_t *p, float time)
{
    static uint32_t mask[COCKPIT_W*COCKPIT_HGT];
    static int ready;
    if (!ready) {
        center(mask,430,237,WORDMARK,0xffffff,"HANZO");
        center(mask,640,237,WORDMARK,0xffffff,"SDV");
        ready=1;
    }
    const float arrive=film_ease(time/1.55f);
    const float fade=film_ease(time/.25f)*film_ease((3.4f-time)/.55f);
    const float scale=.23f+.77f*arrive;
    const unsigned solid=a15(film_ease((time-1.05f)/.8f));
    rect(p,0,0,1024,600,0x080305);
    if (solid<15) {
        if (shots[0]) film_shot(p,0,film_ease(time/1.85f),1);
        else studio_frame(p,3.7f+time*.9f,(Rect){0,64,1024,470});
    }
    int sweep=(int)(time*566)-670;
    for (int y=0;y<600;++y) {
        int sy=289+(int)((y-289)*scale);
        int shine=sweep-y/3;
        for (int x=0;x<1024;++x) {
            int sx=512+(int)((x-512)*scale);
            unsigned coverage=mask[sy*1024+sx]&255;
            uint32_t *pixel=p+y*1024+x;
            if (!coverage) { *pixel=0x080305; continue; }
            uint32_t metal=blend(0xff464a,0xfff6ee,a15(1-fabsf(y-262.f)/135.f));
            uint32_t fill=blend(*pixel,metal,solid);
            fill=blend(fill,0xffffff,a15(1-abs(x-shine)/65.f));
            *pixel=blend(0x080305,fill,a15(fade*coverage/255.f));
        }
    }
    hanzo_emblem(p,time,fade);
    unsigned accent=a15(arrive*fade);
    int span=(int)(248*arrive);
    rect(p,512-span,212,2*span,3,blend(0x080305,0xff192d,accent));
    rect(p,512-span,355,2*span,3,blend(0x080305,0xff192d,accent));
    center(p,512,379,NORMAL,blend(0x080305,0xff4a51,accent),"P O W E R E D   B Y   Q N X");
    cinema_motes(p,time,accent/2);
}

static void cinema_stage(uint32_t *p, float time, float light)
{
    uint32_t ink = 0x07070d;
    int sweep = 508+(int)(312*sinf(time*.88f));
    for (int y=0; y<600; ++y) {
        float horizon = fmaxf(0,1-abs(y-360)/300.f);
        uint32_t base = weather_color(ink,0x510613,(unsigned)(105*horizon*light));
        int reach = 175+(int)(260*horizon);
        rect(p,0,y,1024,1,base);
        int left = fmaxf(0,sweep-reach), right = fminf(1024,sweep+reach);
        float inv = 1.f/reach, intensity = light*horizon*104;
        for (int x=left; x<right; ++x) {
            float falloff = 1-abs(x-sweep)*inv;
            p[y*COCKPIT_W+x] = weather_color(base,0xad1528,(unsigned)(intensity*falloff*falloff));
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
    cinema_bloom(p,259,time<8.8f?0xffe9db:0xff312e);
    cinema_motes(p,time,a15(glow*.47f));
    for (int i=0; i<3; ++i) {
        float fade = film_ease((time-3.4f)/.8f);
        rect(p,0,24-i,1024,1,blend(0x08070d,0x452138,a15(fade*.34f)));
    }
}

static void suite_intro(uint32_t *p, CockpitSuite *ui)
{
    static uint32_t film[COCKPIT_W*COCKPIT_HGT];
    const float time=ui->launch_time;
    const float cut=CX_INTRO_SECONDS-CX_INTRO_DISSOLVE;
    const float dissolve=time>=CX_INTRO_SECONDS?1:film_ease(((time-cut)/CX_INTRO_DISSOLVE-.48f)/.52f);
    uint32_t *frame=time>cut ? film : p;
    if (time<3.4f) {
        cinema_title(frame,time);
    } else if (time<5.7f) {
        cinema_car(frame,ui);
        unsigned dim=(unsigned)(256*film_ease((time-5.32f)/.38f));
        if (dim) for (int j=0;j<1024*600;++j) frame[j]=weather_color(frame[j],0x080305,dim);
    } else {
        int rear=time>=9.75f;
        float travel=rear?film_ease((time-9.75f)/(cut-9.75f)):film_ease((time-5.7f)/4.05f);
        float light=film_ease((time-5.7f)/.6f)*film_ease(fabsf(time-9.75f)/.42f);
        // Dip through burgundy instead of shrinking a rectangle over the road car.
        light*=1-film_ease((time-cut)/(.48f*CX_INTRO_DISSOLVE));
        rect(frame,0,0,1024,600,0x080305);
        if (light>0 && shots[rear]) film_shot(frame,rear,travel,light);
        else if (light>0) {
            float phase=(rear?95+5.52f*travel:64+8*travel)/15.f;
            if (!studio_frame(frame,phase,(Rect){0,66,1024,468})) cinema_car(frame,ui);
            unsigned gain=(unsigned)(light*256);
            for (int j=0;j<1024*600;++j) frame[j]=weather_color(0x080305,frame[j],gain);
        }
        if (time<cut) {
            float show=light*film_ease((time-6)/.5f)*film_ease((cut-time)/.6f);
            center(frame,512,24,NORMAL,weather_color(0x080305,0xff4651,(unsigned)(256*show)),
                   rear?"P O W E R E D   B Y   Q N X":"H A N Z O    /    S D V");
        }
    }
    rect(frame,28,573,790,2,0x522132);
    rect(frame,28,573,(int)(790*time/CX_INTRO_SECONDS),2,0xff3040);
    suite_button(frame,ui,(Rect){874,548,132,43},"Skip intro",CX_SKIP,0,0);
    if (time>cut) {
        unsigned alpha=(unsigned)(256*dissolve);
        for (int j=0;j<1024*600;++j) p[j]=weather_color(film[j],p[j],alpha);
    }
}
