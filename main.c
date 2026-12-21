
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

#define W 640
#define H 360
#define N 41
#define P 4
#define PI 3.14159265359f

static gcmContextData *ctx;
static u32 *fb[2],pixels[W*H];
static int sw,sh,running=1,state=0,menu=0;
static int players=1,mode=0,showMap=1,winner=-1;
static int selected[P]={0,1,2,3};
static int ready[P],keys[P],opened[P];
static int oldUp[P],oldDown[P],oldLeft[P],oldRight[P];
static int oldX[P],oldO[P],oldStart[P],oldTri[P];
static char maze[N][N];
static int kx[5],ky[5];
static float px[P],py[P],angle[P],phase[P];
static float depth[W];
static int clipX=0,clipY=0,clipW=W,clipH=H;
static const u32 colors[6]={
    0x956344,0x426D54,0x394D68,
    0xAE704B,0x85629C,0xA45A63
};
static const u32 kc[5]={
    0xFF4444,0x44BBFF,0xFFCC33,
    0xCC77FF,0x55FF66
};
static const char *names[6]={
    "ATLAS","DEMIR","ARAS","ASYA","ELIF","DURU"
};

static const unsigned char font[][7]={
 {0,0,0,0,0,0,0},
 {14,17,17,31,17,17,17},
 {30,17,17,30,17,17,30},
 {14,17,16,16,16,17,14},
 {30,17,17,17,17,17,30},
 {31,16,16,30,16,16,31},
 {31,16,16,30,16,16,16},
 {14,17,16,23,17,17,14},
 {17,17,17,31,17,17,17},
 {31,4,4,4,4,4,31},
 {7,2,2,2,18,18,12},
 {17,18,20,24,20,18,17},
 {16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},
 {17,25,21,19,17,17,17},
 {14,17,17,17,17,17,14},
 {30,17,17,30,16,16,16},
 {14,17,17,17,21,18,13},
 {30,17,17,30,20,18,17},
 {15,16,16,14,1,1,30},
 {31,4,4,4,4,4,4},
 {17,17,17,17,17,17,14},
 {17,17,17,17,17,10,4},
 {17,17,17,21,21,21,10},
 {17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},
 {31,1,2,4,8,16,31},
 {14,17,19,21,25,17,14},
 {4,12,4,4,4,4,14},
 {14,17,1,2,4,8,31},
 {30,1,1,14,1,1,30},
 {2,6,10,18,31,2,2},
 {31,16,30,1,1,17,14},
 {6,8,16,30,17,17,14},
 {31,1,2,4,8,8,8},
 {14,17,17,14,17,17,14},
 {14,17,17,15,1,2,12}
};

static void callback(u64 status,u64 param,void *arg){
    (void)param;
    (void)arg;
    if(status==SYSUTIL_EXIT_GAME)running=0;
}

static void box(int x,int y,int w,int h,u32 c){
    int a,b;
    int x2=x+w,y2=y+h;
    if(x<clipX)x=clipX;
    if(y<clipY)y=clipY;
    if(x2>clipX+clipW)x2=clipX+clipW;
    if(y2>clipY+clipH)y2=clipY+clipH;
    for(b=y;b<y2;b++)
        for(a=x;a<x2;a++)
            pixels[b*W+a]=c;
}

static void circle(int x,int y,int r,u32 c){
    int a,b;
    for(b=-r;b<=r;b++)
        for(a=-r;a<=r;a++)
            if(a*a+b*b<=r*r)
                box(x+a,y+b,1,1,c);
}

static void text(int x,int y,const char *s,int z,u32 c){
    int a,b,g;
    while(*s){
        char ch=*s++;
        g=0;
        if(ch>='A'&&ch<='Z')g=ch-'A'+1;
        if(ch>='0'&&ch<='9')g=ch-'0'+27;
        for(b=0;b<7;b++)
            for(a=0;a<5;a++)
                if(font[g][b]&(16>>a))
                    box(x+a*z,y+b*z,z,z,c);
        x+=6*z;
    }
}

static void center(int y,const char *s,int z,u32 c){
    text((W-(int)strlen(s)*6*z)/2,y,s,z,c);
}

static u32 shade(u32 c,float f){
    int r,g,b;
    if(f<.08f)f=.08f;
    if(f>1)f=1;
    r=((c>>16)&255)*f;
    g=((c>>8)&255)*f;
    b=(c&255)*f;
    return (r<<16)|(g<<8)|b;
}

static unsigned hash(int x,int y){
    unsigned a=(unsigned)x*374761393u+
               (unsigned)y*668265263u;
    a=(a^(a>>13))*1274126177u;
    return a^(a>>16);
}

static int inventory(int p){
    return mode?keys[0]:keys[p];
}

static char tile(int x,int y){
    if(x<0||y<0||x>=N||y>=N)return '#';
    return maze[y][x];
}

static int solid(int p,int x,int y){
    char c=tile(x,y);
    return c=='#'||c=='I'||(c=='E'&&!opened[p]);
}

static int freeAt(int p,float x,float y){
    float r=.18f;
    return !solid(p,(int)floorf(x-r),(int)floorf(y-r))
        && !solid(p,(int)floorf(x+r),(int)floorf(y-r))
        && !solid(p,(int)floorf(x-r),(int)floorf(y+r))
        && !solid(p,(int)floorf(x+r),(int)floorf(y+r));
}

static void newMaze(void){
    int sx[N*N],sy[N*N],top=0;
    int dx[4]={2,-2,0,0};
    int dy[4]={0,0,2,-2};
    int i,j;

    memset(maze,'#',sizeof(maze));
    sx[0]=sy[0]=1;
    maze[1][1]='.';

    while(top>=0){
        int x=sx[top],y=sy[top];
        int opts[4],count=0,d,a,b;

        for(d=0;d<4;d++){
            a=x+dx[d];
            b=y+dy[d];
            if(a>0&&b>0&&a<N-1&&b<N-1
                &&maze[b][a]=='#')
                opts[count++]=d;
        }

        if(!count){
            top--;
            continue;
        }

        d=opts[rand()%count];
        a=x+dx[d];
        b=y+dy[d];
        maze[y+dy[d]/2][x+dx[d]/2]='.';
        maze[b][a]='.';
        sx[++top]=a;
        sy[top]=b;
    }

    maze[0][1]='I';
    maze[N-1][N-2]='E';

    for(i=0;i<5;i++){
        int x,y,ok;
        do{
            x=1+rand()%(N-2);
            y=1+rand()%(N-2);
            ok=maze[y][x]=='.'&&x+y>10;
            if(x==N-2&&y==N-2)ok=0;
            for(j=0;j<i;j++)
                if(abs(x-kx[j])+abs(y-ky[j])<5)
                    ok=0;
        }while(!ok);

        kx[i]=x;
        ky[i]=y;
    }

    for(i=0;i<P;i++){
        px[i]=1.5f;
        py[i]=1.5f;
        angle[i]=PI/2;
        phase[i]=0;
        keys[i]=0;
        opened[i]=0;
    }
    winner=-1;
}

static void flame(int x,int y,int s,unsigned tick){
    int a=(int)(tick%3)-1;
    if(s<1)s=1;
    circle(x,y,s+2,0x713812);
    circle(x,y,s,0xFF7722);
    circle(x+a,y-s,s,0xFFBB33);
    circle(x,y-s/2,s/2+1,0xFFFFAA);
}

static void keyDraw(int x,int y,int s,u32 c){
    if(s<1)s=1;
    box(x,y,s*3,s*3,c);
    box(x+s,y+s,s,s,0x222222);
    box(x+s,y+s*3,s,s*4,c);
    box(x+s*2,y+s*5,s*2,s,c);
}

static void human(int x,int y,int s,int id,int direction,float step){
    int swing=(int)(sinf(step)*s*.5f);
    u32 skin=0xC69470;
    u32 coat=colors[id];

    if(s<1)s=1;
    if(id>=3)
        box(x-s-1,y-s,2*s+2,3*s,0x493020);

    circle(x,y,s,skin);
    box(x-s,y-s,2*s,s/2+1,0x39291F);

    if(direction==0){
        box(x-s/2,y,1,1,0x202020);
        box(x+s/2,y,1,1,0x202020);
    }

    box(x-2*s,y+s,4*s,3*s,coat);
    box(x-3*s,y+s+swing,s,3*s,shade(coat,.8f));
    box(x+2*s,y+s-swing,s,3*s,shade(coat,.8f));

    box(x-2*s,y+4*s,s,3*s+swing,0x403D38);
    box(x+s,y+4*s,s,3*s-swing,0x403D38);

    box(x-2*s,y+7*s+swing,s+1,s/2+1,0x241C17);
    box(x+s,y+7*s-swing,s+1,s/2+1,0x241C17);
}

static void hands(int p,int vx,int vy,int vw,int vh,unsigned tick){
    int s=vh/100;
    int bob=(int)(sinf(phase[p])*3);
    int x=vx+vw*3/4;
    int y=vy+vh+bob;
    if(s<1)s=1;

    box(x-9*s,y-22*s,18*s,24*s,colors[selected[p]]);
    box(x-4*s,y-30*s,10*s,12*s,0xB88964);
    box(x,y-47*s,3*s,25*s,0x795032);
    flame(x+s,y-48*s,4*s,tick);
}

static void otherPlayer(int p,int q,int vx,int vy,int vw,int vh,unsigned tick){
    float dx=cosf(angle[p]),dy=sinf(angle[p]);
    float ax=px[q]-px[p],ay=py[q]-py[p];
    float f=ax*dx+ay*dy;
    float side=-ax*dy+ay*dx;
    int cx,s,y,direction;

    if(f<.35f)return;

    cx=vw/2+(int)(side/f*vw/1.32f);
    if(cx<0||cx>=vw||f>depth[cx])return;

    s=(int)(vh/(f*10));
    if(s<1)s=1;
    if(s>vh/8)s=vh/8;

    y=vy+vh/2-4*s;
    direction=cosf(angle[q]-atan2f(py[p]-py[q],px[p]-px[q]))>0?0:1;

    human(vx+cx,y,s,selected[q],direction,phase[q]);
    flame(vx+cx+3*s,y+2*s,s,tick);
}

static void view(int p,int vx,int vy,int vw,int vh,unsigned tick){
    int x,y,i;
    float dx=cosf(angle[p]);
    float dy=sinf(angle[p]);
    float planeX=-dy*.66f;
    float planeY=dx*.66f;
    int horizon=vh/2+(int)(sinf(phase[p])*2);

    clipX=vx;
    clipY=vy;
    clipW=vw;
    clipH=vh;

    for(y=0;y<vh;y++){
        u32 c=y<horizon?0x201D1B:0x514437;
        float l=.45f+fabsf((float)y/vh-.5f)*.5f;
        box(vx,vy+y,vw,1,shade(c,l));
    }

    for(x=0;x<vw;x++){
        float camera=2.f*x/vw-1;
        float rx=dx+planeX*camera;
        float ry=dy+planeY*camera;
        float ddx=fabsf(rx)<.00001f?1e20f:fabsf(1/rx);
        float ddy=fabsf(ry)<.00001f?1e20f:fabsf(1/ry);

        int mx=(int)px[p],my=(int)py[p];
        int sx=rx<0?-1:1,sy=ry<0?-1:1;
        int side=0,h,top,bottom,tx;
        float ax=rx<0?(px[p]-mx)*ddx:(mx+1-px[p])*ddx;
        float ay=ry<0?(py[p]-my)*ddy:(my+1-py[p])*ddy;
        float d,hit,light;
        char t;

        for(i=0;i<N*2;i++){
            if(ax<ay){
                ax+=ddx;
                mx+=sx;
                side=0;
            }else{
                ay+=ddy;
                my+=sy;
                side=1;
            }
            if(solid(p,mx,my))break;
        }

        d=side?ay-ddy:ax-ddx;
        if(d<.05f)d=.05f;
        depth[x]=d;

        h=(int)(vh*1.55f/d);
        if(h<1)h=1;

        top=horizon-h/2;
        bottom=top+h;

        hit=side?px[p]+d*rx:py[p]+d*ry;
        hit-=floorf(hit);
        tx=(int)(hit*128);
        t=tile(mx,my);

        light=1/(1+d*.18f);
        if(side)light*=.8f;

        for(y=top<0?0:top;y<bottom&&y<vh;y++){
            int ty=(y-top)*128/h;
            int brick=(tx+((ty/20)&1)*32)%64;
            int n=hash(tx+mx*128,ty+my*128)&23;
            int v=105+n;
            u32 c;

            if(t=='E'||t=='I'){
                c=0x80532E;
                if(tx%24<2)c=0x342219;
                if(ty>60&&ty<67)c=0x363636;
            }else{
                c=((v+13)<<16)|(v<<8)|(v-10);
                if(ty%20<2||brick<2)c=0x393530;
                if(ty%20==2)c=0xA99B86;
            }

            pixels[(vy+y)*W+vx+x]=shade(c,light);
        }

        if(t=='#'&&(mx+my*3)%7==0&&tx>58&&tx<70){
            int yy=horizon-h/5;
            int z=(int)(vh/(d*35));
            if(z<1)z=1;
            if(z>15)z=15;

            for(y=yy-z*3;y<yy+z*4;y++){
                if(y>=0&&y<vh){
                    u32 c=y<yy?0xFFAA33:0x704322;
                    if(y<yy-z)c=0xFFDD66;
                    pixels[(vy+y)*W+vx+x]=c;
                }
            }
        }
    }

    for(i=0;i<players;i++)
        if(i!=p)
            otherPlayer(p,i,vx,vy,vw,vh,tick);

    for(i=0;i<5;i++){
        float ax,ay,f,s;
        int cx,cy,z;
        if(inventory(p)&(1<<i))continue;

        ax=kx[i]+.5f-px[p];
        ay=ky[i]+.5f-py[p];
        f=ax*dx+ay*dy;
        s=-ax*dy+ay*dx;

        if(f<.2f)continue;

        cx=vw/2+(int)(s/f*vw/1.32f);
        if(cx<0||cx>=vw||f>depth[cx])continue;

        cy=horizon+(int)(vh*.2f/f);
        z=(int)(vh/(f*24));
        if(z<1)z=1;
        if(z>12)z=12;

        keyDraw(vx+cx-z,vy+cy-z*3,z,kc[i]);
    }

    hands(p,vx,vy,vw,vh,tick);

    box(vx+vw/2-4,vy+horizon,9,1,0xFFFFFF);
    box(vx+vw/2,vy+horizon-4,1,9,0xFFFFFF);
    box(vx,vy,vw,3,colors[selected[p]]);

    text(vx+7,vy+8,names[selected[p]],1,0xFFFFFF);

    for(i=0;i<5;i++)
        keyDraw(vx+10+i*19,vy+vh-19,2,
            inventory(p)&(1<<i)?kc[i]:0x555555);

    clipX=clipY=0;
    clipW=W;
    clipH=H;
}

static void drawMap(void){
    int x,y,i,s=2;

    box(4,25,N*s+8,N*s+8,0x111111);

    for(y=0;y<N;y++)
        for(x=0;x<N;x++){
            char t=tile(x,y);
            u32 c=t=='#'?0x777777:0x252525;
            if(t=='E')c=0xFFAA33;
            if(t=='I')c=0xFFFFFF;
            box(8+x*s,29+y*s,s,s,c);
        }

    for(i=0;i<5;i++)
        if(!(inventory(0)&(1<<i)))
            box(8+kx[i]*s,29+ky[i]*s,3,3,kc[i]);

    for(i=0;i<players;i++)
        box(8+(int)(px[i]*s),29+(int)(py[i]*s),
            3,3,colors[selected[i]]);
}

static void menuDraw(unsigned tick){
    int i,x,y;
    const char *items[]={
        "OYUNA BASLA",
        "OYUNCU SAYISI",
        "OYUN MODU",
        "KARAKTER SECIMI",
        "NASIL OYNANIR",
        "CIKIS"
    };

    box(0,0,W,H,0x201713);

    for(y=0;y<H;y+=30)
        for(x=0;x<W;x+=64){
            int xx=x+((y/30)&1)*32;
            box(xx,y,62,28,0x342B24);
            box(xx,y,62,1,0x514236);
        }

    box(55,68,8,55,0x795032);
    box(W-63,68,8,55,0x795032);

    flame(59,65,10,tick);
    flame(W-59,65,10,tick);

    center(25,"MAMIR LABIRENT",4,0xEAC06A);

    for(i=0;i<6;i++){
        int yy=88+i*38;
        box(150,yy,340,32,
            i==menu?0x795329:0x211C18);
        center(yy+9,items[i],2,
            i==menu?0xFFFFFF:0xCDB99B);
    }

    center(333,"X SEC   YON TUSLARI",2,0xC6B391);
}

static void settingsDraw(void){
    int i;
    char number[2]={0,0};

    box(0,0,W,H,0x201913);
    center(25,"MAMIR LABIRENT",3,0xEAC06A);

    if(state==1){
        center(100,"OYUNCU SAYISI",3,0xFFFFFF);
        number[0]='0'+players;
        center(155,number,7,0xEAC06A);
        center(265,"SOL SAG DEGISTIR",2,0xFFFFFF);
        center(300,"X ONAY",2,0xFFFFFF);
    }else if(state==2){
        center(100,"OYUN MODU",3,0xFFFFFF);
        center(170,mode?"TAKIM":"YARIS",4,0xEAC06A);
        center(265,"SOL SAG DEGISTIR",2,0xFFFFFF);
    }else if(state==3){
        center(75,"KARAKTER SECIMI",3,0xFFFFFF);

        for(i=0;i<players;i++){
            int x=80+i*150;
            box(x-58,120,116,160,0x392D24);
            human(x,145,10,selected[i],0,0);
            text(x-35,245,names[selected[i]],2,0xFFFFFF);
            text(x-30,265,ready[i]?"HAZIR":"SEC",1,
                ready[i]?0x55FF77:0xEAC06A);
        }

        center(310,"SOL SAG SEC   X HAZIR",2,0xFFFFFF);
    }else{
        center(90,"NASIL OYNANIR",3,0xEAC06A);
        text(55,145,"SOL ANALOG HAREKET",2,0xFFFFFF);
        text(55,175,"SAG ANALOG DONUS",2,0xFFFFFF);
        text(55,205,"L1 KOSMA",2,0xFFFFFF);
        text(55,235,"UCGEN HARITA",2,0xFFFFFF);
        text(55,265,"X KAPI AC",2,0xFFFFFF);
        text(55,295,"5 ANAHTAR TOPLA",2,0xFFFFFF);
    }

    text(15,340,"O GERI",2,0xEAC06A);
}

static void gameDraw(unsigned tick){
    int i;

    if(players==1){
        view(0,0,0,W,H,tick);
    }else if(players==2){
        view(0,0,0,W,H/2,tick);
        view(1,0,H/2,W,H/2,tick);
        box(0,H/2-2,W,4,0x080808);
    }else{
        for(i=0;i<players;i++)
            view(i,(i%2)*W/2,(i/2)*H/2,W/2,H/2,tick);

        if(players==3)
            box(W/2,H/2,W/2,H/2,0x15110E);

        box(W/2-2,0,4,H,0x080808);
        box(0,H/2-2,W,4,0x080808);
    }

    if(showMap)drawMap();

    if(winner>=0){
        char num[2]={(char)('1'+winner),0};
        box(100,110,440,140,0x16402C);
        center(130,"BOLUM TAMAMLANDI",3,0xFFFFFF);

        if(mode){
            center(180,"TAKIM KAZANDI",3,0xEAC06A);
        }else{
            text(175,180,"OYUNCU",3,0xFFFFFF);
            text(310,180,num,3,0xEAC06A);
            text(340,180,"KAZANDI",2,0xFFFFFF);
        }

        center(225,"START YENIDEN",2,0xFFFFFF);
    }
}

static int initVideo(void){
    void *host=memalign(1024*1024,32*1024*1024);
    videoState st;
    videoResolution rs;
    videoConfiguration cfg;
    int i;

    if(!host||rsxInit(&ctx,1024*1024,
        32*1024*1024,host)!=0)return 0;

    if(videoGetState(0,0,&st)!=0)return 0;

    if(videoGetResolution(st.displayMode.resolution,
        &rs)!=0)return 0;

    sw=rs.width;
    sh=rs.height;

    memset(&cfg,0,sizeof(cfg));
    cfg.resolution=st.displayMode.resolution;
    cfg.format=VIDEO_BUFFER_FORMAT_XRGB;
    cfg.pitch=sw*4;
    cfg.aspect=st.displayMode.aspect;

    if(videoConfigure(0,&cfg,NULL,1)!=0)return 0;

    gcmSetFlipMode(GCM_FLIP_VSYNC);

    for(i=0;i<2;i++){
        u32 off;
        fb[i]=rsxMemalign(64,sw*sh*4);

        if(!fb[i])return 0;

        if(rsxAddressToOffset(fb[i],&off)!=0)
            return 0;

        if(gcmSetDisplayBuffer(i,off,
            sw*4,sw,sh)!=0)return 0;
    }

    return 1;
}

static void blit(u32 *dst){
    int x,y;
    for(y=0;y<sh;y++){
        int sy=y*H/sh;
        for(x=0;x<sw;x++)
            dst[y*sw+x]=pixels[sy*W+x*W/sw];
    }
}

static int edge(int b,int *old){
    int e=b&&!*old;
    *old=b;
    return e;
}

static float axis(int v){
    float d=(float)(v-128);
    if(fabsf(d)<30)return 0;
    return d/128.f;
}

static void interact(int p){
    float dx=cosf(angle[p]);
    float dy=sinf(angle[p]);
    float d;

    for(d=.2f;d<1.7f;d+=.1f){
        int x=(int)(px[p]+dx*d);
        int y=(int)(py[p]+dy*d);
        char t=tile(x,y);

        if(t=='#'||t=='I')return;

        if(t=='E'){
            if(inventory(p)==31){
                int i;
                opened[p]=1;
                if(mode)
                    for(i=0;i<P;i++)opened[i]=1;
            }
            return;
        }
    }
}

static void playMove(int p,padData *pad,float dt){
    float f=-axis(pad->ANA_L_V);
    float s=axis(pad->ANA_L_H);
    float r=axis(pad->ANA_R_H);
    float speed=pad->BTN_L1?5.5f:3.0f;
    float dx,dy,mx,my,len;
    int i,steps;

    if(pad->BTN_UP)f=1;
    if(pad->BTN_DOWN)f=-1;
    if(pad->BTN_LEFT)r=-1;
    if(pad->BTN_RIGHT)r=1;

    angle[p]+=r*2.4f*dt;

    len=sqrtf(f*f+s*s);
    if(len>1){
        f/=len;
        s/=len;
    }

    dx=cosf(angle[p]);
    dy=sinf(angle[p]);

    mx=(dx*f-dy*s)*speed*dt;
    my=(dy*f+dx*s)*speed*dt;

    steps=(int)(sqrtf(mx*mx+my*my)/.08f)+1;
    mx/=steps;
    my/=steps;

    for(i=0;i<steps;i++){
        if(freeAt(p,px[p]+mx,py[p]))px[p]+=mx;
        if(freeAt(p,px[p],py[p]+my))py[p]+=my;
    }

    if(fabsf(f)+fabsf(s)>.1f)
        phase[p]+=dt*(pad->BTN_L1?15.f:8.f);

    for(i=0;i<5;i++){
        if(!(inventory(p)&(1<<i))
            &&fabsf(px[p]-(kx[i]+.5f))<.45f
            &&fabsf(py[p]-(ky[i]+.5f))<.45f){
            if(mode)keys[0]|=1<<i;
            else keys[p]|=1<<i;
        }
    }

    if(tile((int)px[p],(int)py[p])=='E'
        &&opened[p]&&inventory(p)==31)
        winner=p;
}

static void input(float dt){
    static padData cached[P];
    padInfo info;
    int p;

    memset(&info,0,sizeof(info));
    ioPadGetInfo(&info);

    for(p=0;p<P;p++){
        padData pad;
        int up,down,left,right,x,o,start,tri;

        if(!info.status[p]){
            memset(&cached[p],0,sizeof(padData));
            continue;
        }

        memset(&pad,0,sizeof(pad));

        if(ioPadGetData(p,&pad)!=0)continue;

        /* Yeni veri yoksa son gecerli kumanda
           verisini kullan. Analogun sifira
           duserek surekli donmesini engeller. */
        if(pad.len>0){
            cached[p]=pad;
        }else{
            if(cached[p].len<=0)continue;
            pad=cached[p];
        }

        up=edge(!!pad.BTN_UP,&oldUp[p]);
        down=edge(!!pad.BTN_DOWN,&oldDown[p]);
        left=edge(!!pad.BTN_LEFT,&oldLeft[p]);
        right=edge(!!pad.BTN_RIGHT,&oldRight[p]);
        x=edge(!!pad.BTN_CROSS,&oldX[p]);
        o=edge(!!pad.BTN_CIRCLE,&oldO[p]);
        start=edge(!!pad.BTN_START,&oldStart[p]);
        tri=edge(!!pad.BTN_TRIANGLE,&oldTri[p]);

        if(state==0&&p==0){
            if(up)menu=(menu+5)%6;
            if(down)menu=(menu+1)%6;

            if(x){
                if(menu==0){
                    newMaze();
                    state=5;
                }else if(menu==1){
                    state=1;
                }else if(menu==2){
                    state=2;
                }else if(menu==3){
                    memset(ready,0,sizeof(ready));
                    state=3;
                }else if(menu==4){
                    state=4;
                }else{
                    running=0;
                }
            }
        }else if(state==1&&p==0){
            if(left)players=players==1?4:players-1;
            if(right)players=players==4?1:players+1;
            if(x||o)state=0;

        }else if(state==2&&p==0){
            if(left||right)mode=!mode;
            if(x||o)state=0;

        }else if(state==3){
            if(p<players){
                if(left){
                    selected[p]=(selected[p]+5)%6;
                    ready[p]=0;
                }
                if(right){
                    selected[p]=(selected[p]+1)%6;
                    ready[p]=0;
                }
                if(x)ready[p]=!ready[p];
            }

            if(p==0&&o)state=0;

            if(p==0&&start){
                int i,ok=1;
                for(i=0;i<players;i++)
                    if(!ready[i])ok=0;

                if(ok){
                    newMaze();
                    state=5;
                }
            }

        }else if(state==4&&p==0){
            if(o||x)state=0;

        }else if(state==5){
            if(p==0&&tri)showMap=!showMap;

            if(p==0&&o){
                state=0;
                continue;
            }

            if(p==0&&start){
                if(winner>=0)newMaze();
                else state=6;
                continue;
            }

            if(p<players&&winner<0){
                playMove(p,&pad,dt);
                if(x)interact(p);
            }

        }else if(state==6&&p==0){
            if(start||x)state=5;
            if(o)state=0;
        }
    }
}

int main(void){
    int frame=0,first=1;
    unsigned ticks=0;
    struct timespec now,last;
    float dt;

    if(!initVideo())return 1;

    srand((unsigned)time(NULL));

    newMaze();

    sysUtilRegisterCallback(0,callback,NULL);
    ioPadInit(7);

    clock_gettime(CLOCK_MONOTONIC,&last);

    while(running){
        sysUtilCheckCallback();

        clock_gettime(CLOCK_MONOTONIC,&now);

        dt=(float)(now.tv_sec-last.tv_sec)
            +(float)(now.tv_nsec-last.tv_nsec)/1000000000.f;

        last=now;

        if(dt<0)dt=0;
        if(dt>.15f)dt=.15f;

        input(dt);

        if(state==0){
            menuDraw(ticks);
        }else if(state==5){
            gameDraw(ticks);
        }else if(state==6){
            gameDraw(ticks);
            box(120,120,400,120,0x251D16);
            center(145,"OYUN DURAKLATILDI",3,0xEAC06A);
            center(195,"X DEVAM   O ANA MENU",2,0xFFFFFF);
        }else{
            settingsDraw();
        }

        if(!first){
            while(gcmGetFlipStatus()!=0){
                sysUtilCheckCallback();
                if(!running)break;
                usleep(200);
            }
        }

        if(!running)break;

        first=0;
        gcmResetFlipStatus();

        blit(fb[frame]);

        if(gcmSetFlip(ctx,frame)!=0)break;

        rsxFlushBuffer(ctx);
        gcmSetWaitFlip(ctx);

        frame^=1;
        ticks++;
    }

    ioPadEnd();
    sysUtilUnregisterCallback(0);

    return 0;
}
