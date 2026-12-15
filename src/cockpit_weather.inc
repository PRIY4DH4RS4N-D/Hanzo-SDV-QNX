/* Lighting follows the same scene transition as the scenery and effects. */
#include "cockpit_weather_atlas.inc"

typedef struct {
    const char *name;
    const uint16_t *plate;
    unsigned exposure;
    uint32_t reflection, lane;
    float rain, snow, leaves;
} DrivingWeather;

static const DrivingWeather seasons[CX_WEATHER_COUNT] = {
    {"Daylight", weather_plate_0, 226, 0xa6bddc, 0xf5f0e8, 0, 0, 0},
    {"Twilight", weather_plate_1, 219, 0xb887ad, 0xe5d9e7, 0, 0, 0},
    {"Night", weather_plate_1, 103, 0x608bcd, 0x9aace7, 0, 0, 0},
    {"Winter", weather_plate_2, 219, 0xc0ddec, 0xdbeaf3, 0, 1, 0},
    {"Autumn", weather_plate_3, 229, 0xffaf64, 0xe7d8bd, 0, 0, 1},
    {"Rain", weather_plate_4, 209, 0x9bc2d0, 0xb9cfe0, 1, 0, 0}
};

static uint32_t weather_color(uint32_t from, uint32_t to, unsigned mix)
{
    unsigned keep = 256-mix;
    unsigned rb = (((from&0xff00ff)*keep+(to&0xff00ff)*mix)>>8)&0xff00ff;
    unsigned g = (((from&0x00ff00)*keep+(to&0x00ff00)*mix)>>8)&0x00ff00;
    return rb | g;
}

static DrivingWeather weather_view(uint32_t *p, const CockpitSuite *ui)
{
    static uint32_t palette[2][65536];
    static unsigned levels[2] = {~0u,~0u};
    const unsigned phase = (unsigned)(ui->weather_time/CX_WEATHER_SECONDS);
    const float local = ui->weather_time-phase*CX_WEATHER_SECONDS;
    const float linear = fminf(1,fmaxf(0,(local-CX_WEATHER_SECONDS+CX_WEATHER_DISSOLVE)/CX_WEATHER_DISSOLVE));
    const float reveal = linear*linear*(3-2*linear);
    const unsigned mix = (unsigned)(256*reveal);
    const DrivingWeather *a = &seasons[phase%CX_WEATHER_COUNT];
    const DrivingWeather *b = &seasons[(phase+1)%CX_WEATHER_COUNT];
    const DrivingWeather *const layers[] = {a,b};

    for (int layer=0; layer<(mix?2:1); ++layer) {
        unsigned level = layers[layer]->exposure;
        if (levels[layer] == level) continue;
        for (unsigned i=0; i<65536; ++i) {
            unsigned r = (i>>11)*level/31, g = ((i>>5)&63)*level/63, blue = (i&31)*level/31;
            palette[layer][i] = (r<<16)|(g<<8)|blue;
        }
        levels[layer] = level;
    }

    // Two staggered outward passes hide the texture reset at zero opacity.
    // Keep the skyline steady and accelerate the ground towards the viewer.
    float metres=(float)ui->traffic_metres;
    float cycle=fmodf(metres/52.f,1.f);
    float drift=12*sinf(metres*.008f);
    for (int y=0; y<546; ++y) {
        float depth=fminf(1,fmaxf(0,(y-270)/185.f));
        float strength=.018f+.21f*depth*depth;
        float phase=cycle-floorf(cycle*2)*.5f;
        float t=phase*2;
        unsigned weight=(unsigned)(256*t*t*(3-2*t));
        int u[2],step[2],row[2];
        for (int k=0;k<2;++k) {
            float zoom=1-strength*(phase+.5f*(1-k));
            step[k]=(int)(65536*zoom*WEATHER_W/COCKPIT_W);
            u[k]=(int)(65536*(WEATHER_W*.5f+drift))-512*step[k];
            row[k]=(int)((348+(y-348)*zoom)*WEATHER_H/546)*WEATHER_W;
        }
        uint32_t *dest=p+y*COCKPIT_W;
        for (int x=0;x<COCKPIT_W;++x) {
            uint32_t samples[2];
            for (int k=0;k<2;++k) {
                int col=u[k]>>16;
                u[k]+=step[k];
                if (col<0) col=-col;
                if (col>=WEATHER_W) col=2*WEATHER_W-1-col;
                int index=row[k]+col;
                samples[k]=palette[0][a->plate[index]];
                if (mix) samples[k]=weather_color(samples[k],palette[1][b->plate[index]],mix);
            }
            dest[x]=weather_color(samples[0],samples[1],weight);
        }
    }
    return (DrivingWeather){mix<128?a->name:b->name,NULL,
        (a->exposure*(256-mix)+b->exposure*mix)/256,
        weather_color(a->reflection,b->reflection,mix),weather_color(a->lane,b->lane,mix),
        a->rain+(b->rain-a->rain)*reveal,a->snow+(b->snow-a->snow)*reveal,
        a->leaves+(b->leaves-a->leaves)*reveal};
}

static void weather_particles(uint32_t *p, DrivingWeather weather, float time)
{
    for (unsigned i=0; i<(unsigned)(weather.snow*124); ++i) {
        float phase = fmodf(time*(.13f+.007f*(i%11))+i*.618034f,1);
        int x = ((int)(i*197u%1024)+(int)(phase*95+20*sinf(phase*6+i)))%1024;
        if (x<0) x+=1024;
        int y = 74+(int)(phase*449);
        int size = 1+(i%4==0);
        uint32_t base = p[y*COCKPIT_W+x];
        rect(p,x,y,size,size,blend(base,0xe2f1ff,6+i%7));
    }
    for (unsigned i=0; i<(unsigned)(weather.rain*104); ++i) {
        float phase = fmodf(time*(.43f+.025f*(i%13))+i*.618034f,1);
        int x = ((int)(i*197u%1010)+(int)(phase*163))%1010;
        int y = 74+(int)(phase*432);
        uint32_t base = p[y*COCKPIT_W+x];
        line(p,(Point){x,y},(Point){x+2+i%3,y+6+i%8},blend(base,0xcbd4e5,3+i%4),1);
    }
    for (unsigned i=0; i<(unsigned)(weather.leaves*26); ++i) {
        float phase = fmodf(time*(.16f+.015f*(i%7))+i*.618034f,1);
        int x = ((int)(i*211u%1006)+(int)(phase*343))%1006;
        int y = 318+(int)(phase*194)+(int)(13*sinf(phase*18+i));
        uint32_t base = p[y*COCKPIT_W+x];
        uint32_t leaf = blend(base,i%2?0xcf7334:0xec9d47,6+i%7);
        line(p,(Point){x,y},(Point){x+2+i%4,y+(int)(2*sinf(phase*21+i))},leaf,2);
    }
}
