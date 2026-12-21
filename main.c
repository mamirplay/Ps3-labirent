
/* MAMIR Labirent - PS3 PSL1GHT - experimental multiplayer build */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <math.h>
#include <time.h>
#include <stdint.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>
#include <io/pad.h>

#define N 41
#define W 640
#define H 360
#define PI 3.14159265358979323846f
#define PLAYERS 4

static gcmContextData *ctx;
static u32 *screen[2], image[W*H];
static int width,height,run=1,players=1,mode=0,mapOn=1,won=-1;
static char maze[N][N];
static int kx[5],ky[5],collected=0;
static float px[4],py[4],ang[4];
static int oldCross[4],oldStart[4],oldTriangle[4],oldSquare[4],oldCircle[4];
static int oldSelect[4],oldL2[4];

static const u32 keyColor[5]={
    0xFF3333,0x3388FF,0xFFCC22,0xBB44FF,0x33EE66
};
static const u32 playerColor[6]={
    0xFFFFFF,0xFF5555,0x55AAFF,0xFFE055,0xCC66FF,0x55FF99
};
static int character[4]={0,1,2,3};

static void callback(u64 status,u64 param,void *data){
    (void)param;
    (void)data;
    if(status==SYSUTIL_EXIT_GAME)run=0;
}

static void rect(int x,int y,int w,int h,u32 c){
    int a,b;
    for(b=y;b<y+h;b++)
        if(b>=0&&b<H)
            for(a=x;a<x+w;a++)
                if(a>=0&&a<W)
                    image[b*W+a]=c;
}

static void digit(int x,int y,int n,int s,u32 c){
    static const int m[10]={
        63,6,91,79,102,109,125,7,127,111
    };
    int v;
    if(n<0||n>9)return;
    v=m[n];
    if(v&1)rect(x+s,y,3*s,s,c);
    if(v&2)rect(x+4*s,y+s,s,3*s,c);
    if(v&4)rect(x+4*s,y+5*s,s,3*s,c);
    if(v&8)rect(x+s,y+8*s,3*s,s,c);
    if(v&16)rect(x,y+5*s,s,3*s,c);
    if(v&32)rect(x,y+s,s,3*s,c);
    if(v&64)rect(x+s,y+4*s,3*s,s,c);
}

static void keyShape(int x,int y,int s,u32 c){
    if(s<1)s=1;
    rect(x,y,3*s,3*s,c);
    rect(x+s,y+s,s,s,0x151515);
    rect(x+s,y+3*s,s,4*s,c);
    rect(x+2*s,y+5*s,2*s,s,c);
}

static u32 shade(u32 c,float v){
    int r,g,b;
    if(v<.13f)v=.13f;
    if(v>1)v=1;
    r=((c>>16)&255)*v;
    g=((c>>8)&255)*v;
    b=(c&255)*v;
    return (r<<16)|(g<<8)|b;
}

static unsigned hash(int x,int y){
    unsigned a=(unsigned)x*374761393u+(unsigned)y*668265263u;
    a=(a^(a>>13))*1274126177u;
    return a^(a>>16);
}

static char tile(int x,int y){
    if(x<0||y<0||x>=N||y>=N)return '#';
    return maze[y][x];
}

static int solid(int x,int y){
    char c=tile(x,y);
    return c=='#'||c=='I'||(c=='E'&&collected!=31);
}

static int freeAt(float x,float y){
    float r=.18f;
    return !solid((int)(x-r),(int)(y-r))
        &&!solid((int)(x+r),(int)(y-r))
        &&!solid((int)(x-r),(int)(y+r))
        &&!solid((int)(x+r),(int)(y+r));
}

static void resetMaze(void){
    int sx[N*N],sy[N*N];
    int vx[4]={2,-2,0,0},vy[4]={0,0,2,-2};
    int top=0,i,j;

    memset(maze,'#',sizeof(maze));
    sx[0]=sy[0]=1;
    maze[1][1]='.';

    while(top>=0){
        int x=sx[top],y=sy[top],opts[4],count=0,d,a,b;
        for(d=0;d<4;d++){
            a=x+vx[d];
            b=y+vy[d];
            if(a>0&&b>0&&a<N-1&&b<N-1&&maze[b][a]=='#')
                opts[count++]=d;
        }
        if(!count){
            top--;
            continue;
        }
        d=opts[rand()%count];
        a=x+vx[d];
        b=y+vy[d];
        maze[y+vy[d]/2][x+vx[d]/2]='.';
        maze[b][a]='.';
        sx[++top]=a;
        sy[top]=b;
    }

    maze[0][1]='I';
    maze[N-2][N-2]='.';
    maze[N-3][N-2]='.';
    maze[N-1][N-2]='E';

    for(i=0;i<5;i++){
        int x,y,valid;
        do{
            x=1+rand()%(N-2);
            y=1+rand()%(N-2);
            valid=maze[y][x]=='.'&&x+y>12;
            for(j=0;j<i;j++)
                if(abs(x-kx[j])+abs(y-ky[j])<7)
                    valid=0;
        }while(!valid);
        kx[i]=x;
        ky[i]=y;
        maze[y][x]=(char)('1'+i);
    }

    for(i=0;i<4;i++){
        px[i]=1.5f;
        py[i]=1.5f;
        ang[i]=PI/2;
    }
    collected=0;
    won=-1;
}

static int initScreen(void){
    void *host=memalign(1024*1024,32*1024*1024);
    videoState state;
    videoResolution res;
    videoConfiguration cfg;
    int i;

    if(!host||rsxInit(&ctx,1024*1024,32*1024*1024,host)!=0)
        return 0;
    if(videoGetState(0,0,&state)!=0||
       videoGetResolution(state.displayMode.resolution,&res)!=0)
        return 0;

    width=res.width;
    height=res.height;
    memset(&cfg,0,sizeof(cfg));
    cfg.resolution=state.displayMode.resolution;
    cfg.format=VIDEO_BUFFER_FORMAT_XRGB;
    cfg.pitch=width*4;
    cfg.aspect=state.displayMode.aspect;

    if(videoConfigure(0,&cfg,NULL,1)!=0)return 0;
    gcmSetFlipMode(GCM_FLIP_VSYNC);

    for(i=0;i<2;i++){
        u32 offset;
        screen[i]=rsxMemalign(64,width*height*4);
        if(!screen[i]||
           rsxAddressToOffset(screen[i],&offset)!=0||
           gcmSetDisplayBuffer(i,offset,width*4,width,height)!=0)
            return 0;
    }
    return 1;
}

static float analog(int n){
    int v=n-128;
    return v>-22&&v<22?0:(float)v/128.f;
}

static void move(int p,float f,float s,float turn,float speed){
    float dx,dy,nx,ny;
    ang[p]+=turn*.055f;
    dx=cosf(ang[p]);
    dy=sinf(ang[p]);
    nx=(dx*f-dy*s)*speed;
    ny=(dy*f+dx*s)*speed;

    if(freeAt(px[p]+nx,py[p]))px[p]+=nx;
    if(freeAt(px[p],py[p]+ny))py[p]+=ny;

    {
        char c=tile((int)px[p],(int)py[p]);
        if(c>='1'&&c<='5'){
            collected|=1<<(c-'1');
            maze[(int)py[p]][(int)px[p]]='.';
        }
        if(c=='E'&&collected==31&&won<0)
            won=p;
    }
}

static void view(int p,int vx,int vy,int vw,int vh){
    int x,y,i;
    float dx=cosf(ang[p]),dy=sinf(ang[p]);
    float planeX=-dy*.66f,planeY=dx*.66f;

    for(y=0;y<vh;y++){
        float dist=(vh*.5f)/(fabsf(y-vh*.5f)+1);
        float fx=px[p]+dist*(dx-planeX);
        float fy=py[p]+dist*(dy-planeY);
        float sx=2*dist*planeX/vw;
        float sy=2*dist*planeY/vw;

        for(x=0;x<vw;x++){
            unsigned n=hash((int)(fx*48),(int)(fy*48))&23;
            int v=(y<vh/2?73:91)+(int)n;
            u32 c=y<vh/2?
                (v<<16)|(v<<8)|v:
                ((v+18)<<16)|(v<<8)|(v-12);
            if(((int)(fx*48)%48)==0||
               ((int)(fy*48)%48)==0)
                c=0x34302B;
            image[(vy+y)*W+vx+x]=shade(c,1/(1+dist*.14f));
            fx+=sx;
            fy+=sy;
        }
    }

    for(x=0;x<vw;x++){
        float camera=2.f*x/vw-1;
        float rx=dx+planeX*camera;
        float ry=dy+planeY*camera;
        float ddx=fabsf(rx)<.00001f?1e20f:fabsf(1/rx);
        float ddy=fabsf(ry)<.00001f?1e20f:fabsf(1/ry);
        float ax,ay,d,light,wall;
        int mx=(int)px[p],my=(int)py[p];
        int sx=rx<0?-1:1,sy=ry<0?-1:1;
        int side=0,i,hh,top,bottom,tx;
        char t;

        ax=rx<0?(px[p]-mx)*ddx:(mx+1-px[p])*ddx;
        ay=ry<0?(py[p]-my)*ddy:(my+1-py[p])*ddy;

        for(i=0;i<N*N;i++){
            if(ax<ay){
                ax+=ddx;
                mx+=sx;
                side=0;
            }else{
                ay+=ddy;
                my+=sy;
                side=1;
            }
            if(solid(mx,my))break;
        }

        d=side?ay-ddy:ax-ddx;
        if(d<.05f)d=.05f;
        hh=(int)(vh/d);
        if(hh<1)hh=1;
        top=vh/2-hh/2;
        bottom=top+hh;
        wall=side?px[p]+d*rx:py[p]+d*ry;
        wall-=floorf(wall);
        tx=(int)(wall*128);
        t=tile(mx,my);
        light=1/(1+d*.16f);
        if(side)light*=.78f;

        for(y=top<0?0:top;y<bottom&&y<vh;y++){
            int ty=(y-top)*128/hh;
            int n=(int)(hash(tx+mx*128,ty+my*128)&31);
            int v;
            u32 c;

            if(t=='E'||t=='I'){
                v=85+n;
                c=((v+35)<<16)|(v<<8)|(v/2);
                if(tx%24<2)c=0x35251B;
                if(ty>59&&ty<67)c=0x33383A;
                if(tx>95&&tx<108&&ty>60&&ty<72)
                    c=collected==31?0x22FF66:0xFF3333;
            }else{
                int bx=(tx+((ty/24)&1)*32)%64;
                v=125+n;
                c=((v+12)<<16)|(v<<8)|(v-12);
                if(ty%24<2||bx<2)c=0x45413D;
            }
            image[(vy+y)*W+vx+x]=shade(c,light);
        }
    }

    /* Anahtar cizimleri - view fonksiyonunun icinde */
    for(i=0;i<5;i++){
        float ax,ay,forward,side;
        int cx,cy,s;
        if(collected&(1<<i))continue;
        ax=kx[i]+.5f-px[p];
        ay=ky[i]+.5f-py[p];
        forward=ax*dx+ay*dy;
        side=-ax*dy+ay*dx;
        if(forward<.2f)continue;
        cx=vx+vw/2+(int)(side/forward*vw/1.32f);
        cy=vy+vh/2+(int)(vh*.2f/forward);
        s=(int)(vh/(forward*24));
        if(s<1)s=1;
        if(s>12)s=12;
        if(cx>vx+4&&cx<vx+vw-4)
            keyShape(cx-2*s,cy-4*s,s,keyColor[i]);
    }

    rect(vx+vw/2-4,vy+vh/2,9,1,0xFFFFFF);
    rect(vx+vw/2,vy+vh/2-4,1,9,0xFFFFFF);
    rect(vx,vy,vw,3,playerColor[character[p]]);
    digit(vx+7,vy+8,p+1,2,playerColor[character[p]]);
}

static void render(void){
    int i,x,y,vx,vy,vw,vh,count=0;
    for(i=0;i<5;i++)
        if(collected&(1<<i))count++;

    if(players==1){
        view(0,0,0,W,H);
    }else if(players==2){
        view(0,0,0,W,H/2);
        view(1,0,H/2,W,H/2);
        rect(0,H/2-2,W,4,0x080808);
    }else{
        for(i=0;i<players;i++){
            vx=(i%2)*W/2;
            vy=(i/2)*H/2;
            vw=W/2;
            vh=H/2;
            view(i,vx,vy,vw,vh);
        }
        rect(W/2-2,0,4,H,0x080808);
        rect(0,H/2-2,W,4,0x080808);
    }

    rect(W/2-73,H-27,146,25,0x181818);
    for(i=0;i<5;i++)
        keyShape(W/2-67+i*27,H-24,2,
            collected&(1<<i)?keyColor[i]:0x505050);
    digit(W/2+63,H-24,count,2,0xFFFFFF);

    if(mapOn){
        int sc=players>1?2:3;
        rect(3,4,N*sc+8,N*sc+8,0x111111);
        for(y=0;y<N;y++)
            for(x=0;x<N;x++){
                char t=maze[y][x];
                u32 c=t=='#'?0x666666:0x222222;
                if(t=='E')c=0xFF9900;
                if(t>='1'&&t<='5')c=keyColor[t-'1'];
                rect(7+x*sc,8+y*sc,sc,sc,c);
            }
        for(i=0;i<players;i++)
            rect(7+(int)(px[i]*sc)-1,
                 8+(int)(py[i]*sc)-1,
                 3,3,playerColor[character[i]]);
    }

    if(won>=0){
        rect(W/2-90,H/2-28,180,56,0x075E35);
        digit(W/2-8,H/2-18,won+1,4,0xFFFFFF);
    }
}

static void draw(u32 *buf){
    int x,y;
    render();
    for(y=0;y<height;y++){
        int yy=y*H/height;
        for(x=0;x<width;x++)
            buf[y*width+x]=image[yy*W+x*W/width];
    }
}

int main(void){
    int frame=0,first=1,i;
    padData pad;
    padInfo info;

    if(!initScreen())return 1;
    srand((unsigned)time(NULL));
    resetMaze();
    sysUtilRegisterCallback(0,callback,NULL);
    ioPadInit(7);

    while(run){
        sysUtilCheckCallback();
        memset(&info,0,sizeof(info));
        ioPadGetInfo(&info);

        for(i=0;i<4;i++){
            int cross,start,triangle,square,circle,select,l2;
            if(!info.status[i])continue;

            memset(&pad,0,sizeof(pad));
            ioPadGetData(i,&pad);

            cross=!!pad.BTN_CROSS;
            start=!!pad.BTN_START;
            triangle=!!pad.BTN_TRIANGLE;
            square=!!pad.BTN_SQUARE;
            circle=!!pad.BTN_CIRCLE;
            select=!!pad.BTN_SELECT;
            l2=!!pad.BTN_L2;

            if(i==0){
                if(start&&!oldStart[i])
                    resetMaze();
                if(triangle&&!oldTriangle[i])
                    mapOn=!mapOn;
                if(square&&!oldSquare[i]){
                    players=players%4+1;
                    resetMaze();
                }
                if(circle&&!oldCircle[i]){
                    mode=!mode;
                    resetMaze();
                }
                if(select&&!oldSelect[i])
                    run=0;
            }

            if(l2&&!oldL2[i])
                character[i]=(character[i]+1)%6;

            if(i<players&&won<0){
                float f=-analog(pad.ANA_L_V);
                float s=analog(pad.ANA_L_H);
                float r=analog(pad.ANA_R_H);
                float speed=pad.BTN_L1?.105f:.055f;

                if(pad.BTN_UP)f=1;
                if(pad.BTN_DOWN)f=-1;
                if(pad.BTN_LEFT)r=-1;
                if(pad.BTN_RIGHT)r=1;

                move(i,f,s,r,speed);

                if(cross&&!oldCross[i]){
                    float dx=cosf(ang[i]);
                    float dy=sinf(ang[i]);
                    int j;
                    for(j=2;j<17;j++){
                        int tx=(int)(px[i]+dx*j*.1f);
                        int ty=(int)(py[i]+dy*j*.1f);
                        char t=tile(tx,ty);
                        if(t=='#'||t=='I')break;
                        if(t=='E'&&collected==31){
                            maze[ty][tx]='.';
                            break;
                        }
                    }
                }
            }

            oldCross[i]=cross;
            oldStart[i]=start;
            oldTriangle[i]=triangle;
            oldSquare[i]=square;
            oldCircle[i]=circle;
            oldSelect[i]=select;
            oldL2[i]=l2;
        }

        if(!first){
            while(gcmGetFlipStatus()!=0){
                sysUtilCheckCallback();
                if(!run)break;
                usleep(200);
            }
        }

        if(!run)break;
        first=0;
        gcmResetFlipStatus();
        draw(screen[frame]);
        if(gcmSetFlip(ctx,frame)!=0)break;
        rsxFlushBuffer(ctx);
        gcmSetWaitFlip(ctx);
        frame^=1;
    }

    ioPadEnd();
    sysUtilUnregisterCallback(0);
    return 0;
}
