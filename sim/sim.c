/* Model of the game's turn update as measured by Dryverpunk on 2.50, to tune and test steer.h */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/steer.h"
typedef struct { float u, ang, lock, fast, slow, out, in, mid, top; int sq; } Plant;
static float mult(const Plant*p,float v){ if(v<9.36f)return 1; if(v<14.39f)return 1+(p->mid-1)*(v-9.36f)/5.03f; if(v<38.89f)return p->mid+(p->top-p->mid)*(v-14.39f)/24.5f; return p->top; }
static void plant(Plant*p,float x,float v,float dt){
    float d=x-p->u, r=p->slow+(p->fast-p->slow)*powf(fmin(fabsf(d),1),.8f), t,da,s;
    p->u+=st_clamp(d,-r*dt,r*dt);
    t=p->lock*mult(p,v)*st_pow(p->u,p->sq?1.86f:1);
    da=t-p->ang; s=(fabsf(t)<fabsf(p->ang)||t*p->ang<0)?p->in:p->out; p->ang+=st_clamp(da,-s*dt,s*dt);
}
/* direct mode: angle = lock * c0(speed) * input, wheels turn at the rate the plugin sets (300 / 400 deg/s) */
static const Plant P[]={ {0,0,34.85,100,100,300,400,.8,.5,0},{0,0,45,100,100,300,400,.9,.35,0},{0,0,30,100,100,300,400,.6,.4,0},{0,0,52,100,100,300,400,1,1,0} };
static const char*N[]={"stock car","fast car","slow truck","no cut"};
int main(int c,char**a){
    SteerSettings set={1,1,1}; int bad=0;
    float fps[]={30,60,144}, spd[]={4,12,20,30,45};
    printf("step to half a wheel: time to 80%%, overshoot, final error; slow weave 0.5 Hz: worst error (deg of range)\n");
    for(int k=0;k<4;k++)for(int s=0;s<5;s++)for(int f=0;f<3;f++){
        Plant p=P[k]; Steer st; memset(&st,0,sizeof st); st.speed=spd[s]; float dt=1/fps[f],x=0,t80=-1,peak=0,delay=0,rough=0,prev=0; int i,n=(int)(3*fps[f]);
        float R=steer_range(spd[s],p.lock,1), cap=p.lock*mult(&p,spd[s]), goal=fmin(R*.5f,cap);
        for(i=0;i<n;i++){ SteerIn in={dt,i<fps[f]*.12f?0:0,1,0,0,spd[s],1,p.lock,p.ang}; if(i==0)in.counts=325;
            if(steer_step(&st,&in,&set,&x)){} plant(&p,delay,spd[s],dt); delay=x; if(t80<0&&p.ang>.8f*goal)t80=i*dt; if(p.ang>peak)peak=p.ang; if(i>n/2)rough=fmax(rough,fabsf(p.ang-prev)*fps[f]); prev=p.ang; }
        float over=(peak-goal)/goal*100, fin=(p.ang-goal)/goal*100;
        /* weave */
        float w=0,worst=0,ph=0; p=P[k]; memset(&st,0,sizeof st); st.speed=spd[s]; delay=0; float sum=0;int m=0;
        for(i=0;i<6*fps[f];i++){ ph=i*dt; float nw=130*sinf(6.2832f*.5f*ph); SteerIn in={dt,nw-w,1,0,0,spd[s],1,p.lock,p.ang}; w=nw; steer_step(&st,&in,&set,&x); plant(&p,delay,spd[s],dt); delay=x; if(ph>2){float e=fabsf(p.ang-R*nw/650)/(R*.2f)*100; worst=fmax(worst,e); sum+=e;m++;} }
        int b=t80<0||t80>.6||over>12||fabsf(fin)>8||rough>3; bad+=b;
        printf("%-10s %2.0f m/s %3.0f fps  range %4.1f  t80 %.2fs  over %4.0f%%  final %4.0f%%  jitter %.1f deg/s  weave avg %3.0f%% worst %3.0f%% %s\n",N[k],spd[s],fps[f],R,t80,over,fin,rough,sum/m,worst,b?"<--":"");
    }
    printf("flagged: %d\n",bad); return 0;
}
