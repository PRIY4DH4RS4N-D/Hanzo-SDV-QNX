/* Overhead garage camera. World coordinates are in metres. */
static Point garage_project(float x,float z,float h)
{
    return (Point){338+(int)(x*25),412+(int)(z*23-h*4)};
}

static void garage_quad(uint32_t *p,const Point v[4],uint32_t color)
{
    int top=v[0].y,bottom=top;
    for(int i=1;i<4;++i) { if(v[i].y<top) top=v[i].y; if(v[i].y>bottom) bottom=v[i].y; }
    for(int y=top;y<bottom;++y) {
        int left=10000,right=-10000;
        for(int i=0;i<4;++i) {
            Point a=v[i],b=v[(i+1)%4];
            if((a.y<=y && b.y>y)||(b.y<=y && a.y>y)) {
                int x=a.x+(y-a.y)*(b.x-a.x)/(b.y-a.y);
                if(x<left) left=x;
                if(x>right) right=x;
            }
        }
        if(right>=left) rect(p,left,y,right-left+1,1,color);
    }
}

/* Straight aisle followed by a quarter-circle into the selected bay. */
static void valet_pose(const CockpitSuite *ui,float progress,float *x,float *z,float *yaw)
{
    float bay=-4.5f+ui->valet_bay*4.5f;
    float radius=2.8f,straight=bay-radius+10,arc=radius*1.5707963f;
    float distance=progress*(straight+arc+2.8f);
    if(distance<=straight) {
        *x=-10+distance; *z=1.6f; *yaw=1.5707963f;
    } else if(distance<straight+arc) {
        float angle=(distance-straight)/radius;
        *x=bay-radius+radius*sinf(angle);
        *z=1.6f-radius*(1-cosf(angle));
        *yaw=1.5707963f-angle;
    } else {
        *x=bay; *z=1.6f-radius-(distance-straight-arc); *yaw=0;
    }
}

static void valet_view(uint32_t *p,CockpitSuite *ui)
{
    static const char *const stages[]={"At drop-off","Parking","Parked","Retrieving"};
    suite_card(p,ui,(Rect){26,195,634,368});
    label(p,43,205,LARGE,c.text,"Valet garage");
    right(p,638,215,SMALL,c.sub,"BENCH SIMULATION");
    for(int row=0;row<290;++row) {
        rect(p,35,252+row,614,1,blend(0x232c33,0x121b22,(unsigned)(row/20)));
        for(int col=(row*19)%47;col<610;col+=47)
            rect(p,35+col,252+row,2,1,0x26313a);
    }
    for(int i=0;i<12;++i) rect(p,43+i*52,485,26,2,0x71818b);
    for(int slot=0;slot<5;++slot) {
        float x=-9+slot*4.5f;
        Point bay[]={garage_project(x-1.8f,-6.5f,0),garage_project(x+1.8f,-6.5f,0),
                     garage_project(x+1.8f,-1.6f,0),garage_project(x-1.8f,-1.6f,0)};
        int selected=slot==(int)ui->valet_bay+1;
        garage_quad(p,bay,selected?0x15576a:0x14283a);
        for(int k=0;k<4;++k) line(p,bay[k],bay[(k+1)%4],selected?c.accent:0x4c7080,1);
        if(slot==0||slot==4)
            render_vehicle(p,&van_mesh,NULL,(VehicleView){garage_project(x,-4,0),.45f,slot?0:3.14159f,1.56f,.9f,1,0x668090,0x90b2c4,15});
        else {
            char name[8];
            snprintf(name,sizeof(name),"A%d",slot);
            center(p,bay[0].x+45,260,SMALL,selected?c.accent:c.sub,name);
        }
    }
    float wave=ui->profiles[ui->profile].reduced?0:ui->seconds;
    for(int i=0;i<42;++i) {
        float x,z,yaw;
        valet_pose(ui,i/41.f,&x,&z,&yaw);
        Point q=garage_project(x,z,0);
        rect(p,q.x,q.y,5,3,(i+(int)(wave*9))%9<4?0xb4fff6:0x30777f);
    }
    float x,z,yaw;
    valet_pose(ui,ui->valet_progress,&x,&z,&yaw);
    render_coupe(p,ui,garage_project(x,z,0),.44f,yaw,1.56f);
    if(ui->valet_blocked) {
        Point q=garage_project(x+1,z+1,0);
        tapered(p,q.x,q.y-16,2,7,16,AMBER);
    }
    suite_card(p,ui,(Rect){675,195,325,368});
    label(p,692,208,LARGE,c.text,ui->valet_blocked?"Obstacle hold":stages[ui->valet_state]);
    const char *bays[]={"A1","A2","A3"};
    for(int i=0;i<3;++i) suite_button(p,ui,(Rect){692+i*98,273,90,44},bays[i],CX_VALET_BAY,i,ui->valet_bay==(unsigned)i);
    suite_progress(p,(Rect){692,340,286,8},ui->valet_progress,c.accent);
    suite_button(p,ui,(Rect){692,371,286,48},ui->valet_state==2?"Retrieve vehicle":ui->valet_state==0?"Start parking":ui->valet_paused?"Resume":"Pause",CX_VALET_RUN,0,1);
    suite_button(p,ui,(Rect){692,433,286,45},ui->valet_blocked?"Clear obstacle":"Place obstacle",CX_VALET_BLOCK,0,ui->valet_blocked);
    suite_button(p,ui,(Rect){692,491,286,43},"Reset simulation",CX_VALET_RESET,0,0);
}

