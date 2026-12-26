#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

PSP_MODULE_INFO("HillClimb PSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define W 480
#define H 272
#define STRIDE 512
#define PI 3.14159265358979323846f

static unsigned int __attribute__((aligned(16))) list[262144];
static unsigned int *fb;
static float carX = 80.0f, carY = 100.0f, vx = 0.0f, vy = 0.0f;
static float angle = 0.0f, angularV = 0.0f;
static float cameraX = 0.0f;
static float fuel = 100.0f;
static int coins = 0, gameOver = 0;
static unsigned int frameNo = 0;

static unsigned int rgb(int r, int g, int b) {
    return 0xFF000000u | ((unsigned int)r << 16) | ((unsigned int)g << 8) | (unsigned int)b;
}
static void pixel(int x, int y, unsigned int c) {
    if (x >= 0 && x < W && y >= 0 && y < H) fb[y * STRIDE + x] = c;
}
static void rect(int x, int y, int w, int h, unsigned int c) {
    int x2=x+w, y2=y+h;
    if (x<0) x=0; if (y<0) y=0; if (x2>W) x2=W; if (y2>H) y2=H;
    for (int j=y; j<y2; ++j) for (int i=x; i<x2; ++i) fb[j*STRIDE+i]=c;
}
static void circle(int cx, int cy, int r, unsigned int c) {
    for (int y=-r; y<=r; ++y)
        for (int x=-r; x<=r; ++x)
            if (x*x+y*y <= r*r) pixel(cx+x,cy+y,c);
}
static void line(int x0,int y0,int x1,int y1,unsigned int c) {
    int dx=abs(x1-x0), sx=x0<x1?1:-1, dy=-abs(y1-y0), sy=y0<y1?1:-1, err=dx+dy;
    for (;;) {
        pixel(x0,y0,c);
        if (x0==x1 && y0==y1) break;
        int e2=2*err;
        if (e2>=dy) { err+=dy; x0+=sx; }
        if (e2<=dx) { err+=dx; y0+=sy; }
    }
}
static float terrain(float x) {
    return 202.0f + 30.0f*sinf(x*0.010f) + 17.0f*sinf(x*0.023f+1.4f)
           + 8.0f*sinf(x*0.047f+0.7f);
}
static void fillTriangle(float x1,float y1,float x2,float y2,float x3,float y3,unsigned int c) {
    float minx=fminf(x1,fminf(x2,x3)), maxx=fmaxf(x1,fmaxf(x2,x3));
    float miny=fminf(y1,fminf(y2,y3)), maxy=fmaxf(y1,fmaxf(y2,y3));
    int ax=(int)fmaxf(0,minx), bx=(int)fminf(W-1,maxx);
    int ay=(int)fmaxf(0,miny), by=(int)fminf(H-1,maxy);
    float d=(y2-y3)*(x1-x3)+(x3-x2)*(y1-y3);
    if (fabsf(d)<0.001f) return;
    for(int y=ay;y<=by;y++) for(int x=ax;x<=bx;x++) {
        float a=((y2-y3)*(x-x3)+(x3-x2)*(y-y3))/d;
        float b=((y3-y1)*(x-x3)+(x1-x3)*(y-y3))/d;
        float cc=1.0f-a-b;
        if(a>=0 && b>=0 && cc>=0) pixel(x,y,c);
    }
}
static void drawTerrain(void) {
    unsigned int grass=rgb(88,174,62), dirt=rgb(139,91,49), dark=rgb(89,58,35);
    int prevY=(int)terrain(cameraX);
    for(int sx=0;sx<W;sx+=2) {
        float wx=cameraX+sx;
        int yy=(int)terrain(wx);
        line(sx,yy,sx+1,yy,grass);
        line(sx,yy,sx+1,H,dirt);
        if(sx>0) line(sx-2,prevY,sx,yy,grass);
        prevY=yy;
    }
    for(int i=0;i<30;i++) {
        int sx=(int)((i*83-cameraX*0.45f));
        sx=((sx%560)+560)%560-40;
        int sy=24+(i*37)%85;
        circle(sx,sy,1+(i%2),rgb(235,244,218));
    }
    (void)dark;
}
static void drawCar(void) {
    float wx=carX-cameraX, wy=carY;
    float ca=cosf(angle), sa=sinf(angle);
    float px[4]={-25,22,18,-20}, py[4]={-10,-10,5,5};
    float x[4],y[4];
    for(int i=0;i<4;i++){ x[i]=wx+px[i]*ca-py[i]*sa; y[i]=wy+px[i]*sa+py[i]*ca; }
    fillTriangle(x[0],y[0],x[1],y[1],x[2],y[2],rgb(210,52,43));
    fillTriangle(x[0],y[0],x[2],y[2],x[3],y[3],rgb(210,52,43));
    fillTriangle(wx-10,wy-20,wx+12,wy-20,wx+18,wy-8,rgb(64,145,190));
    circle((int)(wx-15*ca+8*sa),(int)(wy-15*sa-8*ca),9,rgb(35,35,38));
    circle((int)(wx+15*ca+8*sa),(int)(wy+15*sa-8*ca),9,rgb(35,35,38));
    circle((int)(wx-15*ca+8*sa),(int)(wy-15*sa-8*ca),4,rgb(180,180,180));
    circle((int)(wx+15*ca+8*sa),(int)(wy+15*sa-8*ca),4,rgb(180,180,180));
}
static void drawHUD(void) {
    rect(8,8,118,9,rgb(30,35,35)); rect(10,10,(int)(fuel*1.12f),5,rgb(226,177,48));
    rect(8,23,80,3,rgb(30,35,35));
    int progress=(int)(carX/12.0f); if(progress>78) progress=78;
    rect(9,24,progress,1,rgb(90,210,100));
    // Coin icon and simple numeric counter rendered as coin marks.
    circle(148,15,7,rgb(255,194,35)); circle(148,15,3,rgb(255,230,110));
    for(int i=0;i<coins && i<12;i++) circle(163+i*7,15,2,rgb(255,205,40));
    // Touch-free control hints.
    rect(350,235,54,27,rgb(44,55,62)); rect(410,235,60,27,rgb(44,55,62));
    line(363,248,390,248,rgb(225,225,225)); line(376,241,376,255,rgb(225,225,225));
    line(423,250,457,250,rgb(225,225,225)); line(423,250,432,242,rgb(225,225,225));
    line(423,250,432,258,rgb(225,225,225));
}
static void resetGame(void) {
    carX=80; carY=terrain(carX)-24; vx=0; vy=0; angle=0; angularV=0;
    cameraX=0; fuel=100; coins=0; gameOver=0;
}
int main(void) {
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    sceDisplaySetMode(0,W,H);
    sceDisplaySetFrameBuf((void*)0x44000000,STRIDE,PSP_DISPLAY_PIXEL_FORMAT_8888,PSP_DISPLAY_SETBUF_IMMEDIATE);
    fb=(unsigned int*)0x44000000;
    resetGame();
    SceCtrlData pad;
    while(1) {
        sceCtrlReadBufferPositive(&pad,1);
        if(pad.Buttons & PSP_CTRL_START) { sceKernelDelayThread(180000); resetGame(); }
        if(pad.Buttons & PSP_CTRL_HOME) break;
        if(!gameOver) {
            float throttle=(pad.Buttons & PSP_CTRL_CROSS)?1.0f:0.0f;
            float brake=(pad.Buttons & PSP_CTRL_SQUARE)?1.0f:0.0f;
            float tilt=0;
            if(pad.Buttons & PSP_CTRL_LEFT) tilt=-1;
            if(pad.Buttons & PSP_CTRL_RIGHT) tilt=1;
            if(pad.Lx < 105) tilt=-1;
            if(pad.Lx > 150) tilt=1;
            vx += throttle*0.105f - brake*0.14f;
            vx *= 0.994f;
            if(vx>5.5f) vx=5.5f; if(vx< -2.0f) vx=-2.0f;
            fuel -= throttle*0.012f;
            angularV += tilt*0.0025f;
            angularV *= 0.985f;
            angle += angularV;
            vy += 0.19f;
            carX += vx;
            carY += vy;
            float ground=terrain(carX)-22.0f;
            if(carY>ground) {
                carY=ground;
                if(vy>1.8f) angularV += (sinf(angle)*0.004f);
                vy=0;
                float slope=(terrain(carX+4)-terrain(carX-4))/8.0f;
                angle += (atanf(slope)-angle)*0.035f;
                angularV *= 0.8f;
            }
            cameraX += ((carX-125)-cameraX)*0.08f;
            if(carX>0 && ((int)carX%420)<(int)(vx+1) && (frameNo%4)==0) coins++;
            if(fuel<=0 || carY>H+30 || fabsf(angle)>2.8f) gameOver=1;
        }
        for(int i=0;i<W*H;i++) fb[(i/W)*STRIDE+(i%W)]=rgb(119,190,230);
        drawTerrain();
        // occasional collectible fuel canisters
        for(int k=0;k<4;k++) {
            float cx=(float)(k*520+250)-cameraX;
            if(cx>-20 && cx<W+20) {
                float cy=terrain(k*520+250)-18;
                rect((int)cx-5,(int)cy-7,10,12,rgb(214,55,42));
                rect((int)cx-2,(int)cy-10,4,3,rgb(225,225,225));
                if(fabsf(carX-(k*520+250))<12 && fabsf(carY-cy)<25) fuel=fminf(100,fuel+28);
            }
        }
        drawCar();
        drawHUD();
        if(gameOver) {
            rect(112,91,256,92,rgb(35,43,48));
            rect(120,99,240,76,rgb(190,60,48));
            // restart prompt represented by a bright bar; press START.
            rect(156,139,168,8,rgb(245,220,150));
        }
        sceDisplayWaitVblankStart();
        sceKernelDcacheWritebackAll();
        frameNo++;
    }
    sceKernelExitGame();
    return 0;
}
