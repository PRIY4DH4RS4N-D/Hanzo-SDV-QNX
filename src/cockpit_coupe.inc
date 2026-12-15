/* Native perspective projection of the coupe and the road traffic meshes. */
typedef struct {
    short v[3][3];
    signed char normal[3][3];
    unsigned char material, part;
} VehicleFace;

#include "cockpit_coupe_mesh.inc"

typedef struct {
    const VehicleFace *faces;
    size_t count;
} VehicleMesh;

#define VEHICLE_MESH(name) {name##_faces, sizeof(name##_faces)/sizeof(*name##_faces)}
static const VehicleMesh coupe_mesh = VEHICLE_MESH(coupe);
static const VehicleMesh sedan_mesh = VEHICLE_MESH(sedan);
static const VehicleMesh van_mesh = VEHICLE_MESH(van);
static const VehicleMesh truck_mesh = VEHICLE_MESH(truck);
static const VehicleMesh bike_mesh = VEHICLE_MESH(bike);

typedef struct {
    Point origin;
    float scale, yaw, pitch;
    float exposure, ignition;
    uint32_t paint, sky;
    unsigned opacity;
} VehicleView;

/* Leave enough room for the rear wheels between the road and the shortcut bar. */
static const Point dashboard_coupe_origin = {512,465};
static const float dashboard_coupe_scale = 2.15f;
static const float dashboard_coupe_pitch = .22f;

static uint32_t vehicle_shade(VehicleView view, unsigned material, float nx, float ny, float nz)
{
    static const uint32_t mid[] = {0,0x37343b,0x39404d,0xff3c31,0xfff0db,0x9299a5,0x23252d,0x727782,0xf5ebd0};
    if (material==3 || material==4) {
        uint32_t off = material==3 ? 0x24060b : 0x161821;
        return weather_color(off,mid[material],(unsigned)(view.ignition*256));
    }
    if (nz > 0) { nx=-nx; ny=-ny; nz=-nz; }
    float facing = fminf(1,-nz);
    float key = fmaxf(0,fabsf(.43f*nx-.72f*ny+.54f*nz));
    float rim = fabsf(.76f*nx+.48f*ny+.42f*nz);
    float edge = 1-facing;
    float key2 = key*key, rim2 = rim*rim;
    uint32_t base = material==0 ? view.paint : mid[material];
    if (material==8) {
        return weather_color(0x3a2b2d,base,(unsigned)(view.exposure*225));
    }
    float intensity = .22f+.63f*key;
    uint32_t shade = weather_color(0x100d15,base,(unsigned)(intensity*245));
    float clearcoat = .35f*key2*key2 + .28f*rim2*rim2*edge;
    if (material==0 || material==2 || material==5) {
        uint32_t reflection = weather_color(view.sky,0xffe5e0,84);
        shade = weather_color(shade,reflection,(unsigned)(256*clearcoat));
    }
    return weather_color(0x060609,shade,(unsigned)(view.exposure*256));
}

static void render_vehicle(uint32_t *pixels, const VehicleMesh *mesh,
                           const CockpitSuite *ui, VehicleView view)
{
    static float depth[COCKPIT_HGT][COCKPIT_W];
    int radius = (int)ceilf(175*view.scale);
    int left = fmaxf(0,view.origin.x-radius), right = fminf(COCKPIT_W-1,view.origin.x+radius);
    int top = fmaxf(0,view.origin.y-radius), bottom = fminf(COCKPIT_HGT-1,view.origin.y+radius);
    if (left>right || top>bottom || !view.opacity) return;
    for (int y=top; y<=bottom; ++y)
        memset(depth[y]+left,0,(size_t)(right-left+1)*sizeof(float));
    float cy = cosf(view.yaw), sy = sinf(view.yaw);
    float cp = cosf(view.pitch), sp = sinf(view.pitch);
    float focal = 500*view.scale;
    for (size_t face=0; face<mesh->count; ++face) {
        const VehicleFace *f = &mesh->faces[face];
        float px[3], py[3], iz[3];
        for (int i=0; i<3; ++i) {
            float x = f->v[i][0]*.1f, h = f->v[i][1]*.1f, z = f->v[i][2]*.1f;
            if (ui) {
                if (f->part==1) h += 30*ui->explode_amount;
                if (f->part==2) h += ui->bonnet_amount*(z-60)*.65f;
                if (f->part==3) h += ui->boot_amount*(-z-88)*1.25f;
                if (f->part==4) x *= 1+.23f*ui->explode_amount;
                if (f->part==5) h -= 20*ui->explode_amount;
                if (fabsf(x)>32 && z>-36 && z<39)
                    x += copysignf(ui->door_amount*(39-z)*.30f,x);
                if (f->material==2) h -= ui->window_amount*3;
            }
            float along = z*cy-x*sy;
            iz[i] = 1/(500+along*cp-h*sp);
            px[i] = view.origin.x+(x*cy+z*sy)*focal*iz[i];
            py[i] = view.origin.y-(h*cp+along*sp)*focal*iz[i];
        }
        float abx = px[1]-px[0], aby = py[1]-py[0];
        float acx = px[2]-px[0], acy = py[2]-py[0];
        float area = abx*acy-acx*aby;
        if (fabsf(area)<.09f) continue;
        int xmin = fmaxf(left,floorf(fminf(px[0],fminf(px[1],px[2]))));
        int xmax = fminf(right,ceilf(fmaxf(px[0],fmaxf(px[1],px[2]))));
        int ymin = fmaxf(top,floorf(fminf(py[0],fminf(py[1],py[2]))));
        int ymax = fminf(bottom,ceilf(fmaxf(py[0],fmaxf(py[1],py[2]))));
        if (xmin>xmax || ymin>ymax) continue;
        float colors[3][3];
        for (int i=0; i<3; ++i) {
            float x = f->normal[i][0]/127.f, h = f->normal[i][1]/127.f, z = f->normal[i][2]/127.f;
            float along = z*cy-x*sy;
            uint32_t color = vehicle_shade(view,f->material,x*cy+z*sy,h*cp+along*sp,along*cp-h*sp);
            colors[i][0] = color>>16;
            colors[i][1] = (color>>8)&255;
            colors[i][2] = color&255;
        }
        const float inv = 1/area, b_step = acy*inv, c_step = -aby*inv;
        for (int row=ymin; row<=ymax; ++row) {
            float dx = xmin+.5f-px[0], dy = row+.5f-py[0];
            float b = (dx*acy-dy*acx)*inv, c = (abx*dy-aby*dx)*inv;
            for (int col=xmin; col<=xmax; ++col,b+=b_step,c+=c_step) {
                float a = 1-b-c;
                if (a<0 || b<0 || c<0) continue;
                float d = a*iz[0]+b*iz[1]+c*iz[2];
                if (d<=depth[row][col]) continue;
                depth[row][col] = d;
                unsigned red = (unsigned)(a*colors[0][0]+b*colors[1][0]+c*colors[2][0]);
                unsigned green = (unsigned)(a*colors[0][1]+b*colors[1][1]+c*colors[2][1]);
                unsigned blue = (unsigned)(a*colors[0][2]+b*colors[1][2]+c*colors[2][2]);
                uint32_t color = (red<<16)|(green<<8)|blue;
                uint32_t *destination = pixels+row*COCKPIT_W+col;
                *destination = view.opacity==15 ? color : blend(*destination,color,view.opacity);
            }
        }
    }
}

static void render_coupe(uint32_t *pixels, const CockpitSuite *ui, Point origin,
                         float scale, float yaw, float pitch)
{
    render_vehicle(pixels,&coupe_mesh,ui,(VehicleView){origin,scale,yaw,pitch,1,1,0xb3203b,0xc4cbdc,15});
}

static void coupe_contact_shadow(uint32_t *p, Point center, int width, int height)
{
    for (int y=-height; y<=height; ++y) {
        int row = center.y+y;
        if ((unsigned)row>=COCKPIT_HGT) continue;
        float v = (float)y/height;
        int span = (int)(width*sqrtf(1-v*v));
        int left = fmaxf(0,center.x-span), right = fminf(COCKPIT_W-1,center.x+span);
        for (int x=left; x<=right; ++x) {
            float u = (float)(x-center.x)/width;
            unsigned alpha = a15(.77f*fmaxf(0,1-u*u-v*v));
            p[row*COCKPIT_W+x] = blend(p[row*COCKPIT_W+x],0x08060a,alpha);
        }
    }
}
