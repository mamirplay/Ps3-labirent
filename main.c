
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>
#include <io/pad.h>

#define W 320
#define H 180
#define MW 20
#define MH 16

static gcmContextData *ctx;
static u32 *screen[2];
static u32 image[W*H];
static int width,height,running=1;

static float px=9.5f,py=13.5f;
static float dx=0,dy=-1;

static char house[MH][MW+1]={
"####################",
"#BBBB..#..TTT......#",
"#BBBB..#..TTT..CCC.#",
"#......#.......CCC.#",
"#......D...........#",
"####D#######D#######",
"#......#...........#",
"#.BB...#..SSSS.....#",
"#.BB...D..SSSS.....#",
"#......#...........#",
"####D###.....#######",
"#......#.....#.....#",
"#.BBB..#.....D.CCC.#",
"#.BBB..D.....#.....#",
"#......#.....#.....#",
"####################"
};

static void callback(u64 status,u64 param,void *data)
{
    if(status==SYSUTIL_EXIT_GAME)
        running=0;
}

static int initScreen(void)
{
    void *host=memalign(1024*1024,32*1024*1024);
    if(!host) return 0;

    if(rsxInit(&ctx,1024*1024,
        32*1024*1024,host)!=0)
        return 0;

    videoState state;
    videoResolution res;
    videoConfiguration config;

    if(videoGetState(0,0,&state)!=0)
        return 0;

    if(videoGetResolution(
        state.displayMode.resolution,&res)!=0)
        return 0;

    width=res.width;
    height=res.height;

    memset(&config,0,sizeof(config));
    config.resolution=state.displayMode.resolution;
    config.format=VIDEO_BUFFER_FORMAT_XRGB;
    config.pitch=width*4;
    config.aspect=state.displayMode.aspect;

    if(videoConfigure(0,&config,NULL,1)!=0)
        return 0;

    gcmSetFlipMode(GCM_FLIP_VSYNC);

    for(int i=0;i<2;i++){
        u32 offset;
        screen[i]=rsxMemalign(64,width*height*4);

        if(!screen[i]) return 0;

        if(rsxAddressToOffset(screen[i],&offset)!=0)
            return 0;

        if(gcmSetDisplayBuffer(i,offset,
            width*4,width,height)!=0)
            return 0;
    }
    return 1;
}

static float absolute(float x)
{
    return x<0?-x:x;
}

static char tile(float x,float y)
{
    int a=(int)x,b=(int)y;

    if(x<0||y<0||a>=MW||b>=MH)
        return '#';

    return house[b][a];
}

static int solid(float x,float y)
{
    char t=tile(x,y);
    return t!='.'&&t!=' ';
}

static int freePosition(float x,float y)
{
    float r=0.18f;

    return !solid(x-r,y-r)
        && !solid(x+r,y-r)
        && !solid(x-r,y+r)
        && !solid(x+r,y+r);
}

static void move(float x,float y)
{
    if(freePosition(px+x,py))
        px+=x;

    if(freePosition(px,py+y))
        py+=y;
}

static void turn(float a)
{
    float c=1.0f-a*a*0.5f;
    float s=a-a*a*a/6.0f;
    float old=dx;

    dx=dx*c-dy*s;
    dy=old*s+dy*c;

    float correction=
        (3.0f-dx*dx-dy*dy)*0.5f;

    dx*=correction;
    dy*=correction;
}

static void door(void)
{
    for(float d=0.2f;d<1.6f;d+=0.1f){
        int x=(int)(px+dx*d);
        int y=(int)(py+dy*d);

        if(x<0||x>=MW||y<0||y>=MH)
            return;

        if(house[y][x]=='D'){
            house[y][x]='.';
            return;
        }

        if(house[y][x]!='.')
            return;
    }
}

static u32 shade(u32 color,float light)
{
    if(light<0.25f) light=0.25f;
    if(light>1.0f) light=1.0f;

    int r=((color>>16)&255)*light;
    int g=((color>>8)&255)*light;
    int b=(color&255)*light;

    return (r<<16)|(g<<8)|b;
}

static u32 material(char t)
{
    switch(t){
        case '#':return 0xE6D7BB;
        case 'D':return 0x80502C;
        case 'B':return 0x6289AC;
        case 'S':return 0x536B50;
        case 'T':return 0xA87848;
        case 'C':return 0xD8D8D0;
        default:return 0xBBBBBB;
    }
}

static void render(void)
{
    for(int y=0;y<H;y++){
        for(int x=0;x<W;x++){
            if(y<H/2){
                image[y*W+x]=
                    shade(0xF5EDE0,
                    0.75f+0.25f*y/(H/2));
            }else{
                float d=90.0f/(y-H/2+1);
                float c=(2.0f*x/W-1)*0.66f;

                float fx=px+d*(dx-dy*c);
                float fy=py+d*(dy+dx*c);

                int pattern=
                    ((int)(fx*2)+(int)(fy*2))&1;

                image[y*W+x]=shade(
                    pattern?0xB58B60:0xC49B72,
                    1.0f/(1.0f+d*0.06f));
            }
        }
    }

    for(int x=0;x<W;x++){
        float camera=(2.0f*x/W-1)*0.66f;
        float rx=dx-dy*camera;
        float ry=dy+dx*camera;

        float dist=0.05f;
        float hitX=px,hitY=py;
        char hit='.';

        while(dist<25.0f){
            hitX=px+rx*dist;
            hitY=py+ry*dist;
            hit=tile(hitX,hitY);

            if(hit!='.'&&hit!=' ')
                break;

            dist+=0.025f;
        }

        if(dist<0.08f) dist=0.08f;

        int wallHeight=(int)(H/dist);
        int bottom=H/2+wallHeight/2;
        int top=H/2-wallHeight/2;

        if(hit=='B'||hit=='S')
            top=bottom-wallHeight*0.38f;

        if(hit=='T')
            top=bottom-wallHeight*0.48f;

        if(hit=='C')
            top=bottom-wallHeight*0.70f;

        int originalTop=top;

        if(top<0) top=0;
        if(bottom>=H) bottom=H-1;

        float light=1.0f/(1.0f+dist*0.13f);

        float tx=hitX-(int)hitX;
        float ty=hitY-(int)hitY;

        float edgeX=tx<0.5f?tx:1.0f-tx;
        float edgeY=ty<0.5f?ty:1.0f-ty;

        float texture=edgeX<edgeY?ty:tx;

        if(edgeX<edgeY) light*=0.85f;

        for(int y=top;y<=bottom;y++){
            u32 color=material(hit);

            if(hit=='#'){
                if(y>H/2+wallHeight*0.40f)
                    color=0x795A3B;

                if(texture<0.025f)
                    color=0xC2B39A;
            }

            if(hit=='D'){
                if(((int)(texture*8))%2)
                    color=0x986039;

                if(texture>0.72f&&texture<0.85f
                    &&absolute(y-H/2)<wallHeight*0.035f)
                    color=0xE5C252;
            }

            if(hit=='B'||hit=='S'||hit=='T'){
                if(y<originalTop+3)
                    color=0xC4BBA8;
            }

            image[y*W+x]=shade(color,light);
        }
    }

    /* Nisangah */
    for(int i=-3;i<=3;i++){
        image[(H/2)*W+W/2+i]=0xFFFFFF;
        image[(H/2+i)*W+W/2]=0xFFFFFF;
    }

    /* Mini harita */
    for(int y=0;y<MH;y++){
        for(int x=0;x<MW;x++){
            char t=house[y][x];

            u32 color=t=='#'?0x999999:
                t=='D'?0xC48A35:
                t=='.'?0x303030:
                material(t);

            for(int j=0;j<3;j++)
                for(int i=0;i<3;i++)
                    image[(4+y*3+j)*W+
                        4+x*3+i]=color;
        }
    }

    int mx=4+(int)(px*3);
    int my=4+(int)(py*3);

    image[my*W+mx]=0x00FF55;
    image[my*W+mx+1]=0x00FF55;
}

static void draw(u32 *buf)
{
    render();

    for(int y=0;y<height;y++){
        int sy=y*H/height;

        for(int x=0;x<width;x++)
            buf[y*width+x]=
                image[sy*W+x*W/width];
    }
}

static float analog(int v)
{
    int n=v-128;

    if(n>-22&&n<22)
        return 0;

    return n/128.0f;
}

int main(void)
{
    if(!initScreen()) return 1;

    sysUtilRegisterCallback(0,callback,NULL);
    ioPadInit(7);

    int frame=0,first=1;
    int oldX=0;

    padData pad;
    memset(&pad,0,sizeof(pad));

    while(running){
        sysUtilCheckCallback();

        padInfo info;
        memset(&info,0,sizeof(info));
        ioPadGetInfo(&info);

        if(info.status[0]){
            ioPadGetData(0,&pad);

            if(pad.BTN_SELECT)
                running=0;

            if(pad.BTN_START){
                px=9.5f;
                py=13.5f;
                dx=0;
                dy=-1;
            }

            float forward=
                -analog(pad.ANA_L_V);

            float side=
                analog(pad.ANA_L_H);

            float rotation=
                analog(pad.ANA_R_H);

            if(pad.BTN_UP) forward=1;
            if(pad.BTN_DOWN) forward=-1;
            if(pad.BTN_LEFT) rotation=-1;
            if(pad.BTN_RIGHT) rotation=1;

            turn(rotation*0.045f);

            move(
                (dx*forward-dy*side)*0.055f,
                (dy*forward+dx*side)*0.055f
            );

            if(pad.BTN_CROSS&&!oldX)
                door();

            oldX=pad.BTN_CROSS;
        }

        if(!first){
            while(gcmGetFlipStatus()!=0){
                sysUtilCheckCallback();
                if(!running) break;
                usleep(200);
            }
        }

        if(!running) break;

        first=0;
        gcmResetFlipStatus();

        draw(screen[frame]);

        if(gcmSetFlip(ctx,frame)!=0)
            break;

        rsxFlushBuffer(ctx);
        gcmSetWaitFlip(ctx);

        frame^=1;
    }

    ioPadEnd();
    sysUtilUnregisterCallback(0);

    return 0;
}
