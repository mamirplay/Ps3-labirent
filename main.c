#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <unistd.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>
#include <io/pad.h>

static gcmContextData *ctx;
static u32 *screen[2];
static int width, height;
static int running = 1;
static int playerX = 1;
static int playerY = 1;
static int key = 0;
static int won = 0;

static const char maze[7][11] = {
    "##########",
    "#S.......#",
    "#.####.#.#",
    "#....#.#K#",
    "####.#.###",
    "#......DE#",
    "##########"
};

static void callback(u64 status, u64 param, void *data)
{
    if (status == SYSUTIL_EXIT_GAME)
        running = 0;
}

static int initScreen(void)
{
    void *host = memalign(1024*1024, 32*1024*1024);

    if (!host) return 0;

    if (rsxInit(&ctx, 1024*1024,
                32*1024*1024, host) != 0)
        return 0;

    videoState state;
    videoResolution res;
    videoConfiguration config;

    if (videoGetState(0, 0, &state) != 0)
        return 0;

    if (videoGetResolution(
        state.displayMode.resolution, &res) != 0)
        return 0;

    width = res.width;
    height = res.height;

    memset(&config, 0, sizeof(config));
    config.resolution = state.displayMode.resolution;
    config.format = VIDEO_BUFFER_FORMAT_XRGB;
    config.pitch = width * 4;
    config.aspect = state.displayMode.aspect;

    if (videoConfigure(0, &config, NULL, 1) != 0)
        return 0;

    gcmSetFlipMode(GCM_FLIP_VSYNC);

    for (int i = 0; i < 2; i++) {
        u32 offset;

        screen[i] = rsxMemalign(
            64, width * height * 4);

        if (!screen[i]) return 0;

        if (rsxAddressToOffset(
            screen[i], &offset) != 0)
            return 0;

        if (gcmSetDisplayBuffer(
            i, offset, width * 4,
            width, height) != 0)
            return 0;
    }

    return 1;
}

static void rect(u32 *buf, int x, int y,
                 int w, int h, u32 color)
{
    for (int j = y; j < y+h; j++) {
        if (j < 0 || j >= height) continue;

        for (int i = x; i < x+w; i++) {
            if (i >= 0 && i < width)
                buf[j*width+i] = color;
        }
    }
}

static void draw(u32 *buf)
{
    int s = height / 9;

    if (s > width / 12)
        s = width / 12;

    int ox = (width - 10*s) / 2;
    int oy = (height - 7*s) / 2;

    rect(buf, 0, 0, width, height, 0x10151C);

    for (int y = 0; y < 7; y++) {
        for (int x = 0; x < 10; x++) {
            int a = ox + x*s;
            int b = oy + y*s;
            char t = maze[y][x];

            rect(buf,a,b,s-2,s-2,0x26313A);

            if (t == '#') {
                rect(buf,a,b,s-2,s-2,0x687684);
                rect(buf,a,b,s-2,4,0xA4B3BF);
                rect(buf,a,b+s-7,s-2,5,0x394550);
            }

            if (t == 'K' && !key) {
                rect(buf,a+s/5,b+s/4,
                     s/3,s/3,0xFFD700);
                rect(buf,a+s/3,b+s/2,
                     s/2,s/9,0xFFD700);
                rect(buf,a+2*s/3,b+s/2,
                     s/9,s/4,0xFFD700);
            }

            if (t == 'D') {
                rect(buf,a+s/5,b+3,
                     3*s/5,s-8,
                     key ? 0x26B96A : 0xCA3939);
            }

            if (t == 'E') {
                rect(buf,a+5,b+5,
                     s-12,s-12,0x00C989);
            }
        }
    }

    rect(buf,ox+playerX*s+s/5,
         oy+playerY*s+s/5,
         3*s/5,3*s/5,0x25C9FF);

    rect(buf,ox+playerX*s+s/3,
         oy+playerY*s+s/3,
         s/3,s/3,0xFFFFFF);

    rect(buf,ox,oy-s/2,10*s-2,s/5,
         key ? 0xFFD700 : 0x56616B);

    if (won) {
        rect(buf,ox,oy,10*s,7*s,0x087443);

        for (int i=0; i<2*s; i++)
            rect(buf,ox+2*s+i,
                 oy+3*s+i,s/3,s/3,0xFFFFFF);

        for (int i=0; i<4*s; i++)
            rect(buf,ox+4*s+i,
                 oy+5*s-i,s/3,s/3,0xFFFFFF);
    }
}

static void movePlayer(int dx, int dy)
{
    int nx = playerX + dx;
    int ny = playerY + dy;

    if (nx < 0 || nx >= 10 ||
        ny < 0 || ny >= 7)
        return;

    char tile = maze[ny][nx];

    if (tile == '#') return;
    if (tile == 'D' && !key) return;

    playerX = nx;
    playerY = ny;

    if (tile == 'K') key = 1;
    if (tile == 'E' && key) won = 1;
}

int main(void)
{
    if (!initScreen()) return 1;

    sysUtilRegisterCallback(0, callback, NULL);
    ioPadInit(7);

    int frame = 0;
    int first = 1;
    int delay = 0;
    padData pad;

    memset(&pad, 0, sizeof(pad));

    while (running) {
        sysUtilCheckCallback();

        padInfo info;
        memset(&info, 0, sizeof(info));
        ioPadGetInfo(&info);

        if (info.status[0]) {
            ioPadGetData(0, &pad);

            if (pad.BTN_SELECT)
                running = 0;

            if (pad.BTN_START) {
                playerX = 1;
                playerY = 1;
                key = 0;
                won = 0;
            }

            if (delay > 0) delay--;

            if (!won && delay == 0) {
                if (pad.BTN_UP) {
                    movePlayer(0,-1);
                    delay = 9;
                }
                else if (pad.BTN_DOWN) {
                    movePlayer(0,1);
                    delay = 9;
                }
                else if (pad.BTN_LEFT) {
                    movePlayer(-1,0);
                    delay = 9;
                }
                else if (pad.BTN_RIGHT) {
                    movePlayer(1,0);
                    delay = 9;
                }
            }
        }

        if (!first) {
            while (gcmGetFlipStatus() != 0) {
                sysUtilCheckCallback();
                if (!running) break;
                usleep(200);
            }
        }

        if (!running) break;

        first = 0;
        gcmResetFlipStatus();

        draw(screen[frame]);

        if (gcmSetFlip(ctx, frame) != 0)
            break;

        rsxFlushBuffer(ctx);
        gcmSetWaitFlip(ctx);

        frame ^= 1;
    }

    ioPadEnd();
    sysUtilUnregisterCallback(0);

    return 0;
}
