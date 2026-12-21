
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <math.h>
#include <time.h>
#include <stdint.h>
#include <pthread.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>
#include <io/pad.h>
#include <audio/audio.h>

#define N 41
#define W 640
#define H 360
#define PI 3.14159265359f

static gcmContextData *ctx;
static u32 *screen[2];
static u32 image[W*H];
static float zbuffer[W];
static int width,height;
static volatile int running=1;
static char maze[N][N];
static int kx[5],ky[5];
static int keys,opened,won,warning;
static int showMap=1;
static float px,py,angle;
static time_t started;

static const u32 colors[5]={
    0xFF3333,0x3388FF,0xFFCC22,
    0xBB44FF,0x33EE66
};

static volatile int event=0;
static u32 port;
static audioPortConfig ac;
static pthread_t audioThread;
static int audioReady=0;

static void *audioLoop(void *arg)
{
    unsigned int sample=0;
    int fx=0,left=0;
    u64 last=~(u64)0;

    while(running){
        u64 now=*(volatile u64*)(uintptr_t)
            ac.readIndex;

        if(now==last){
            usleep(1000);
            continue;
        }

        last=now;

        if(event){
            fx=event;
            event=0;
            left=fx==3?72000:24000;
        }

        float *out=(float*)(uintptr_t)
            ac.audioDataStart;

        out+=((now+2)%8)*512;

        for(int i=0;i<256;i++){
            float t=sample/48000.0f;
            float v=0.025f*sinf(t*2*PI*55)
                   +0.015f*sinf(t*2*PI*82.4f);

            if(left>0){
                float e=left/72000.0f;

                if(fx==1)
                    v+=0.7f*e*
                    (sinf(t*2*PI*880)
                    +0.4f*sinf(t*2*PI*1320));

                if(fx==2)
                    v+=0.6f*e*
                    sinf(t*2*PI*90)*
                    sinf(t*2*PI*19);

                if(fx==3)
                    v+=0.12f*e*
                    (sinf(t*2*PI*523)
                    +sinf(t*2*PI*659)
                    +sinf(t*2*PI*784));

                if(fx==4)
                    v+=0.5f*e*
                    sinf(t*2*PI*140);

                if(fx==5)
                    v+=0.15f*e*
                    sinf(t*2*PI*60);

                left--;
            }

            out[i*2]=v;
            out[i*2+1]=v;
            sample++;
        }
    }

    return NULL;
}

static void initAudio(void)
{
    audioPortParam p;
    memset(&p,0,sizeof(p));

    if(audioInit()!=0) return;

    p.numChannels=AUDIO_PORT_2CH;
    p.numBlocks=AUDIO_BLOCK_8;
    p.level=1.0f;

    if(audioPortOpen(&p,&port)!=0){
        audioQuit();
        return;
    }

    if(audioGetPortConfig(port,&ac)!=0){
        audioPortClose(port);
        audioQuit();
        return;
    }

    memset((void*)(uintptr_t)
        ac.audioDataStart,0,8*512*sizeof(float));

    if(audioPortStart(port)!=0){
        audioPortClose(port);
        audioQuit();
        return;
    }

    if(pthread_create(&audioThread,NULL,
        audioLoop,NULL)!=0){
        audioPortStop(port);
        audioPortClose(port);
        audioQuit();
        return;
    }

    audioReady=1;
}

static void generateMaze(void)
{
    memset(maze,'#',sizeof(maze));

    int sx[N*N],sy[N*N];
    int vx[4]={2,-2,0,0};
    int vy[4]={0,0,2,-2};

    int top=0;
    sx[0]=1;
    sy[0]=1;
    maze[1][1]='.';

    while(top>=0){
        int x=sx[top],y=sy[top];
        int choices[4],count=0;

        for(int d=0;d<4;d++){
            int a=x+vx[d];
            int b=y+vy[d];

            if(a>0&&b>0&&a<N-1&&b<N-1
                &&maze[b][a]=='#')
                choices[count++]=d;
        }

        if(!count){
            top--;
            continue;
        }

        int d=choices[rand()%count];
        int a=x+vx[d],b=y+vy[d];

        maze[y+vy[d]/2][x+vx[d]/2]='.';
        maze[b][a]='.';

        top++;
        sx[top]=a;
        sy[top]=b;
    }

    maze[0][1]='I';
    maze[N-1][N-2]='E';

    for(int i=0;i<5;i++){
        int x,y,valid;

        do{
            x=1+rand()%(N-2);
            y=1+rand()%(N-2);

            valid=maze[y][x]=='.'
                &&x+y>12;

            if(x==N-2&&y==N-2)
                valid=0;

            for(int j=0;j<i;j++)
                if(abs(x-kx[j])+abs(y-ky[j])<7)
                    valid=0;

        }while(!valid);

        kx[i]=x;
        ky[i]=y;
        maze[y][x]='1'+i;
    }

    px=1.5f;
    py=1.5f;
    angle=PI/2;

    keys=0;
    opened=0;
    won=0;
    warning=0;
    started=time(NULL);
}

static void callback(u64 status,u64 param,void *data)
{
    if(status==SYSUTIL_EXIT_GAME)
        running=0;
}

static int initScreen(void)
{
    void *host=memalign(
        1024*1024,32*1024*1024);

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

        screen[i]=rsxMemalign(
            64,width*height*4);

        if(!screen[i]) return 0;

        if(rsxAddressToOffset(
            screen[i],&offset)!=0)
            return 0;

        if(gcmSetDisplayBuffer(i,offset,
            width*4,width,height)!=0)
            return 0;
    }

    return 1;
}

static char tile(int x,int y)
{
    if(x<0||y<0||x>=N||y>=N)
        return '#';

    return maze[y][x];
}

static int solid(int x,int y)
{
    char t=tile(x,y);

    return t=='#'||t=='I'
        ||(t=='E'&&!opened);
}

static int freePosition(float x,float y)
{
    float r=0.18f;

    return !solid(x-r,y-r)
        && !solid(x+r,y-r)
        && !solid(x-r,y+r)
        && !solid(x+r,y+r);
}

static void movePlayer(float x,float y)
{
    if(freePosition(px+x,py))
        px+=x;

    if(freePosition(px,py+y))
        py+=y;

    int a=(int)px,b=(int)py;
    char t=tile(a,b);

    if(t>='1'&&t<='5'){
        keys|=1<<(t-'1');
        maze[b][a]='.';
        event=1;
    }

    if(t=='E'&&opened&&!won){
        won=1;
        event=3;
    }
}

static void interact(void)
{
    float dx=cosf(angle);
    float dy=sinf(angle);

    for(float d=0.2f;d<1.7f;d+=0.1f){
        int x=px+dx*d;
        int y=py+dy*d;
        char t=tile(x,y);

        if(t=='#'||t=='I') return;

        if(t=='E'){
            if(keys==31){
                if(!opened) event=2;
                opened=1;
            }else{
                warning=120;
                event=4;
            }
            return;
        }
    }
}

static u32 shade(u32 c,float l)
{
    if(l<0.12f) l=0.12f;
    if(l>1) l=1;

    int r=((c>>16)&255)*l;
    int g=((c>>8)&255)*l;
    int b=(c&255)*l;

    return (r<<16)|(g<<8)|b;
}

static unsigned int hash(int x,int y)
{
    unsigned int n=
        (unsigned int)x*374761393u+
        (unsigned int)y*668265263u;

    n=(n^(n>>13))*1274126177u;

    return n^(n>>16);
}

static void rect(int x,int y,int w,int h,u32 c)
{
    for(int j=y;j<y+h;j++)
        for(int i=x;i<x+w;i++)
            if(i>=0&&i<W&&j>=0&&j<H)
                image[j*W+i]=c;
}

static void drawKey(int x,int y,int s,u32 c)
{
    if(s<1) s=1;

    rect(x,y,s*3,s*3,c);
    rect(x+s,y+s,s,s,0x202020);
    rect(x+s,y+s*3,s,s*4,c);
    rect(x+s*2,y+s*5,s*2,s,c);
    rect(x+s*2,y+s*6,s,s,c);
}

static void digit(int x,int y,int n,int s,u32 c)
{
    static const int mask[10]={
        63,6,91,79,102,109,125,7,127,111
    };

    if(n<0||n>9) return;

    int m=mask[n];

    if(m&1) rect(x+s,y,3*s,s,c);
    if(m&2) rect(x+4*s,y+s,s,3*s,c);
    if(m&4) rect(x+4*s,y+5*s,s,3*s,c);
    if(m&8) rect(x+s,y+8*s,3*s,s,c);
    if(m&16) rect(x,y+5*s,s,3*s,c);
    if(m&32) rect(x,y+s,s,3*s,c);
    if(m&64) rect(x+s,y+4*s,3*s,s,c);
}

static void render(void)
{
    float dx=cosf(angle);
    float dy=sinf(angle);

    float planeX=-dy*0.66f;
    float planeY=dx*0.66f;

    for(int y=0;y<H;y++){
        float dist=(H*0.5f)/
            (fabsf(y-H*0.5f)+1);

        float fx=px+dist*(dx-planeX);
        float fy=py+dist*(dy-planeY);

        float stepX=2*dist*planeX/W;
        float stepY=2*dist*planeY/W;

        float light=1/(1+dist*0.15f);

        for(int x=0;x<W;x++){
            int tx=(int)(fx*64);
            int ty=(int)(fy*64);

            unsigned int noise=hash(tx,ty)&31;

            u32 c;

            if(y<H/2){
                int v=100+noise;
                c=(v<<16)|(v<<8)|v;

                if((tx&63)<2||(ty&63)<2)
                    c=0x333333;
            }else{
                int v=105+noise;
                c=((v+20)<<16)|(v<<8)|(v-20);

                if((tx&63)<2||(ty&63)<2)
                    c=0x3A3028;
            }

            image[y*W+x]=shade(c,light);

            fx+=stepX;
            fy+=stepY;
        }
    }

    for(int x=0;x<W;x++){
        float camera=2.0f*x/W-1;
        float rx=dx+planeX*camera;
        float ry=dy+planeY*camera;

        int mx=(int)px,my=(int)py;

        float ddx=fabsf(rx)<0.00001f?
            1e20f:fabsf(1/rx);

        float ddy=fabsf(ry)<0.00001f?
            1e20f:fabsf(1/ry);

        int sx=rx<0?-1:1;
        int sy=ry<0?-1:1;

        float ax=rx<0?
            (px-mx)*ddx:(mx+1-px)*ddx;

        float ay=ry<0?
            (py-my)*ddy:(my+1-py)*ddy;

        int side=0;

        for(int i=0;i<N*2;i++){
            if(ax<ay){
                ax+=ddx;
                mx+=sx;
                side=0;
            }else{
                ay+=ddy;
                my+=sy;
                side=1;
            }

            if(solid(mx,my)) break;
        }

        float d=side?ay-ddy:ax-ddx;

        if(d<0.05f) d=0.05f;

        zbuffer[x]=d;

        int h=(int)(H/d);
        int top=H/2-h/2;
        int bottom=top+h;

        float wall=side?
            px+d*rx:py+d*ry;

        wall-=floorf(wall);

        int tx=(int)(wall*128);
        char t=tile(mx,my);

        float light=1/(1+d*0.16f);

        if(side) light*=0.78f;

        for(int y=top<0?0:top;
            y<bottom&&y<H;y++){

            int ty=(y-top)*128/h;

            unsigned int n=
                hash(tx+mx*128,
                     ty+my*128)&31;

            u32 c;

            if(t=='E'||t=='I'){
                int v=90+n;

                c=((v+35)<<16)|
                    (v<<8)|(v/2);

                if((tx%24)<2)
                    c=0x39261B;

                if(ty>58&&ty<67)
                    c=0x33383A;

                if(tx>95&&tx<108
                    &&ty>60&&ty<72)
                    c=keys==31?
                        0x22FF66:0xFF3333;
            }else{
                int row=ty/24;
                int bx=(tx+(row&1)*32)%64;

                int v=135+n;

                c=((v+12)<<16)|
                    (v<<8)|(v-12);

                if(ty%24<2||bx<2)
                    c=0x45413D;

                if(ty%24==2||bx==2)
                    c=0xB9B0A0;
            }

            image[y*W+x]=shade(c,light);
        }
    }

    for(int i=0;i<5;i++){
        if(keys&(1<<i)) continue;

        float ax=kx[i]+0.5f-px;
        float ay=ky[i]+0.5f-py;

        float forward=ax*dx+ay*dy;
        float side=-ax*dy+ay*dx;

        if(forward<=0.1f) continue;

        int cx=W/2+
            (int)(side/forward*W/1.32f);

        int cy=H/2+(int)(H*0.2f/forward);
        int s=(int)(H/(forward*24));

        if(s<1) s=1;
        if(s>20) s=20;

        if(cx<0||cx>=W) continue;
        if(forward>zbuffer[cx]) continue;

        drawKey(cx-s*2,cy-s*4,s,colors[i]);
    }

    rect(W/2-5,H/2,11,1,0xFFFFFF);
    rect(W/2,H/2-5,1,11,0xFFFFFF);

    rect(W/2-110,H-43,220,38,0x181818);

    int count=0;

    for(int i=0;i<5;i++){
        int found=keys&(1<<i);

        if(found) count++;

        drawKey(W/2-100+i*34,H-38,4,
            found?colors[i]:0x454545);
    }

    digit(W/2+77,H-32,count,3,0xFFFFFF);

    if(showMap){
        int scale=3;

        rect(5,5,N*scale+8,N*scale+8,
            0x181818);

        for(int y=0;y<N;y++)
            for(int x=0;x<N;x++){

                char t=maze[y][x];

                u32 c=t=='#'?
                    0x666666:0x252525;

                if(t=='E') c=0xFF9900;
                if(t=='I') c=0xFFFFFF;

                if(t>='1'&&t<='5')
                    c=colors[t-'1'];

                rect(9+x*scale,
                     9+y*scale,
                     scale,scale,c);
            }

        rect(9+(int)(px*scale)-1,
             9+(int)(py*scale)-1,
             4,4,0xFFFFFF);
    }

    int elapsed=(int)(time(NULL)-started);

    rect(W-102,5,97,30,0x181818);

    digit(W-96,8,(elapsed/600)%10,2,0xFFFFFF);
    digit(W-82,8,(elapsed/60)%10,2,0xFFFFFF);
    rect(W-67,14,3,3,0xFFFFFF);
    rect(W-67,21,3,3,0xFFFFFF);
    digit(W-60,8,(elapsed/10)%6,2,0xFFFFFF);
    digit(W-46,8,elapsed%10,2,0xFFFFFF);

    if(warning>0){
        rect(W/2-65,20,130,14,0xAA2222);
        warning--;
    }

    if(won){
        rect(W/2-110,H/2-75,
            220,150,0x075E35);

        for(int i=0;i<40;i++)
            rect(W/2-65+i,
                 H/2+i,8,8,0xFFFFFF);

        for(int i=0;i<90;i++)
            rect(W/2-25+i,
                 H/2+40-i,8,8,0xFFFFFF);
    }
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

    if(n>-22&&n<22) return 0;

    return n/128.0f;
}

int main(void)
{
    if(!initScreen()) return 1;

    srand((unsigned int)time(NULL));

    generateMaze();

    sysUtilRegisterCallback(0,callback,NULL);
    ioPadInit(7);
    initAudio();

    int frame=0,first=1;
    int oldX=0,oldTriangle=0,oldStart=0;
    int steps=0;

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

            if(pad.BTN_START&&!oldStart)
                generateMaze();

            if(pad.BTN_TRIANGLE&&!oldTriangle)
                showMap=!showMap;

            if(!won){
                float f=-analog(pad.ANA_L_V);
                float s=analog(pad.ANA_L_H);
                float r=analog(pad.ANA_R_H);

                if(pad.BTN_UP) f=1;
                if(pad.BTN_DOWN) f=-1;
                if(pad.BTN_LEFT) r=-1;
                if(pad.BTN_RIGHT) r=1;

                angle+=r*0.045f;

                float dx=cosf(angle);
                float dy=sinf(angle);

                movePlayer(
                    (dx*f-dy*s)*0.055f,
                    (dy*f+dx*s)*0.055f
                );

                if(fabsf(f)+fabsf(s)>0.2f){
                    steps++;

                    if(steps>=22){
                        if(!event) event=5;
                        steps=0;
                    }
                }

                if(pad.BTN_CROSS&&!oldX)
                    interact();
            }

            oldX=pad.BTN_CROSS;
            oldTriangle=pad.BTN_TRIANGLE;
            oldStart=pad.BTN_START;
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

    running=0;

    if(audioReady){
        pthread_join(audioThread,NULL);
        audioPortStop(port);
        audioPortClose(port);
        audioQuit();
    }

    ioPadEnd();
    sysUtilUnregisterCallback(0);

    return 0;
}
