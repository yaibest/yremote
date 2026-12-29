// The film's stereo synth score, as raw 32-bit floats at 48 kHz on stdout. No samples. From ycode's launch film (the same
// author's), its clicks and cuts set to this one's.
// 120 bpm. Every two seconds a bar. Times in seconds, pitch in MIDI.
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#define RATE 48000
#define N (RATE*65)
#define tau 6.283185307179586
static float stereo[N][2],fx[N][2];
static unsigned seed=3487;
static double random01(void){seed=seed*1664525+1013904223;return seed/4294967296.;}
static double noise(void){return random01()*2-1;}
static double sat(double k){return fmin(1,fmax(0,k));}
static double hz(double note){return 440*exp2((note-69)/12);}
static void add(int n,double v,double pan,double send){
    if(n<0||n>=N)return;
    double l=v*(1-.55*pan),r=v*(1+.55*pan);
    stereo[n][0]+=l;stereo[n][1]+=r;fx[n][0]+=l*send;fx[n][1]+=r*send;
}
enum {PLUCK, PAD, BASS, CHIME, DIVE};
static void voice(int kind,double at,int note,double len,double vol,double pan){
    double f=hz(note),p0=random01()*tau,det=.997+random01()*.006;
    for(int i=0;i<len*RATE;i++){
        double t=i/(double)RATE,p=tau*f*t,q=t/len;
        double v=0,r=0;
        if(kind==PAD){
            v=(sin(p*det+p0)+.53*sin(1.004*p)+.22*sin(p*2.001+.7*sin(4*t))+.12*sin(3*p+p0));
            v*=sat(t/.46)*sat((len-t)/1.36)*(.81+.19*cos(3*t+p0));r=.31;
        }else if(kind==BASS){
            v=tanh(1.56*sin(p)+.57*sin(p*2)+.16*sin(p*3)*exp(-10*t));
            v*=sat(t/.012)*sat((len-t)*33)*exp(-1.45*q);
        }else if(kind==PLUCK){
            v=sin(p+.85*sin(p*2.002)*exp(-21*t))+.32*sin(p*2.003)*exp(-11*t)+.16*sin(p*3.005)*exp(-16*t);
            v*=sat(t*320)*exp(-6.3*q);r=.49;
        }else if(kind==CHIME){
            v=(sin(p)+.45*sin(p*2.002)*exp(-6*t)+.12*sin(p*4.008)*exp(-9*t)+.25*sin(.998*p));
            v*=sat(t*230)*exp(-5.1*q);r=.46;
        }else{
            v=sin(tau*(f*t+2.3*(1-exp(-24*t))))*sat(t*80)*exp(-4.8*q);
        }
        add(round(at*RATE)+i,v*vol*sat((len-t)*110),pan,r);
    }
}
static void kick(double at,double vol){
    for(int i=0;i<RATE*.42;i++){
        double t=i/(double)RATE;
        double p=tau*(49*t+2.1*(1-exp(-54*t))+.45*(1-exp(-380*t)));
        double v=tanh(1.5*sin(p)+.2*sin(2*p)*exp(-28*t))+.12*noise()*exp(-280*t);
        add(at*RATE+i,v*vol*exp(-12*t)*sat(t*2000)*sat((.42-t)*90),0,.01);
    }
}
enum {HAT,CLAP,KEY};
static void hit(int kind,double at,double vol,double pan){
    double old=0,lp=0,f=610+random01()*305;
    for(int i=0;i<RATE*.21;i++){
        double t=i/(double)RATE,n=noise(),h=n-old,v=0;
        old=n;lp+=.31*(n-lp);
        if(kind==HAT)v=h*(.65+.35*sin(7260*t))*exp(-58*t);
        if(kind==CLAP){
            double burst=exp(-23*t)+.65*exp(-220*fabs(t-.009))+.57*exp(-250*fabs(t-.016));
            v=(n-lp)*burst+.48*sin(tau*197*t)*exp(-28*t);
        }
        if(kind==KEY)v=(.46*sin(tau*f*t)+.22*sin(tau*f*2.96*t)+.48*n)*exp(-190*t)+.39*lp*exp(-78*fabs(t-.019));
        add(at*RATE+i,vol*v*sat(t*2800)*sat((.21-t)*140),pan,kind==CLAP?.18:.05);
    }
}
static void whoosh(double peak,double size,double vol,int direction){
    double lp=0,b=0;
    for(int i=0;i<size*RATE;i++){
        double u=i/(RATE*size),a=u<.67?pow(u/.67,2.8):pow((1-u)/.33,2);
        lp+=(noise()-lp)*(.03+.28*a);b+=(lp-b)*.021;
        add((peak-.67*size)*RATE+i,vol*a*(lp-b),direction*(2*u-1),.25);
    }
}
static void keys(double t,double duration,double vol){
    while(duration>0){
        hit(KEY,t,vol*(.65+random01()*.68),noise()*.55);
        double step=.031+.056*random01();
        t+=step;duration-=step;
    }
}
// Tuned delays in opposite channels and a short diffuse tail.
static void spaces(void){
    int dl[]={1583,1979,2221,2557,3019,3547};
    static double tap[6][4096],dark[6];
    for(int n=0;n<N;n++){
        if(n>=18000)for(int c=0;c<2;c++){
            double v=.43*fx[n-18000][1-c];fx[n][c]+=v;stereo[n][c]+=v;
        }
        for(int i=0;i<6;i++){
            int j=n%dl[i];
            double v=tap[i][j];dark[i]+=.39*(v-dark[i]);
            tap[i][j]=fx[n][i%2]+dark[i]*.78;
            stereo[n][i%2]+=.125*v;
        }
    }
}
// The phone's seven bars go in after the sixteenth: what was written for later is played as much later.
#define PHONE 14
static double late(double t){return t>=32?t+PHONE:t;}
int main(void){
    int chords[][6]={{38,50,57,61,64,66},{33,52,57,59,61,64},{40,52,56,59,64,66},{30,54,57,61,64,68}};
    int prog[]={0,1,2,3,0,1,2,3,0,2,1,3,0,1,2,3,0,1,2,2,0,2,3,0,1};
    int phone[]={0,2,1,3,0,1,2};
    for(int at=0;at<25+PHONE/2;at++){
        double t=2*at;
        int in=at>=16&&at<16+PHONE/2,bar=in?at-16+9:at<16?at:at-PHONE/2;     // (the phone's: the groove of the ninth on, an octave up)
        int *h=chords[in?phone[at-16]:prog[bar]];
        if(in&&at==16)bar=8;     // (it comes in quietly)
        double bed=bar<2?.017:bar>=20?.023:.028;
        for(int j=1;j<6;j++)voice(PAD,t-.05+.012*j,h[j],3.16,bed,(j%2?1:-1)*(.45+j*.08));
        if(bar<2||bar>=20)continue;
        double v=(bar==2||bar==8||bar==16)?.6:1;
        for(int j=0;j<4;j++){
            if(bar==19&&j>1)break;
            if(bar==16&&j<3)continue;
            if(bar!=2||j>=2)kick(t+j*.5,.32*v);
            if(j%2&&bar>2)hit(CLAP,t+j*.5,.126*v,.08);
            hit(HAT,t+j*.5+.25,.055*v,-.27);
            if(bar>=5&&bar!=8){
                hit(HAT,t+j*.5+.125,.019*v,.34);
                if(j%2)hit(HAT,t+j*.5+.375,.027*v,.28);
            }
            voice(BASS,t+.157+j*.5,h[0]+(j==3&&bar%2==1?12:0),.323,.187*v,0);
        }
        const int pat[]={1,3,2,5,3,4,2,3};
        for(int j=0;j<8;j++){
            if((bar==16&&j<6)||(bar==19&&j>=4))continue;
            if((bar<5||bar==8||bar==12)&&j%2)continue;
            int note=h[pat[(j+bar%2*2)%8]]+(bar>=17||in?12:0);
            voice(PLUCK,t+j*.25,note,.74,(j%3==0?.078:.043)*v,.54*sin(j*3.5));
        }
    }
    // Three-note ident at the reveal, paraphrases, then the same resolution on the URL.
    double hook[]={4.25,4.625,5, 8,8.375,8.75,9.5, 12,12.5,13, 15.5,15.75,16, 20,20.375,21, 22,22.75,23.5, 26,26.375,27, 28.5,28.75,29.25,30, 34,35,36,37,38.5, 40,42,44, 47.25,47.625,48};
    int melody[]={69,71,76, 73,76,78,76, 71,73,76, 73,69,66, 69,71,76, 73,71,69, 69,71,76, 71,73,76,73, 69,73,71,68,76, 66,68,73, 69,71,76};
    for(unsigned j=0;j<sizeof(hook)/sizeof(*hook);j++)
        voice(CHIME,late(hook[j]),melody[j],hook[j]>=40?2.86:1.51,hook[j]>=40?.105:.073,.29*cos(j));
    double own[]={32.5,32.875,33.5, 35.5,36,36.5, 39.5,40,40.5, 42.5,42.75,43, 44.5,45,45.5};
    int tune[]={69,73,78, 76,73,71, 73,76,80, 78,76,73, 76,80,81};
    for(unsigned j=0;j<sizeof(own)/sizeof(*own);j++)voice(CHIME,own[j],tune[j],1.6,.078,.3*sin(j));
    voice(DIVE,0,33,1.9,.15,0);voice(DIVE,2.03,30,1.2,.24,0);
    for(int i=0;i<6;i++){hit(KEY,.06+i*.294,.19,noise()*.5);whoosh(.05+i*.29,.3,.083,i%2?-1:1);}
    keys(24.03,.7,.1);
    double clicks[]={10.25,17.15,18.47,19.74,20.65,21.4,24.77,30.05,31.85,34.5,35.5,36.5};
    for(unsigned i=0;i<sizeof(clicks)/sizeof(*clicks);i++){
        hit(KEY,late(clicks[i]),.26,.19);hit(KEY,late(clicks[i])+.062,.124,.19);
    }
    double sw[]={2.01,3.62,4.28,5,9.5,12,14.6,16.6,20.4,24,26.5,29.5,32.5,34.5,35.5,36.5,37.5,38.65,40,42,44,46.06,47.36};
    for(unsigned i=0;i<sizeof(sw)/sizeof(*sw);i++){
        double p=sw[i];
        whoosh(late(p),p==4.28||p==47.36?1.53:p>=34&&p<=37?.39:.75,p>5&&p<39?.106:.152,i%2?-1:1);
    }
    double turns[]={32.5,35.5,39.2,42.3,44.5};
    for(int i=0;i<5;i++)whoosh(turns[i],i==0||i==2?1.1:.7,i==0||i==2?.15:.11,i%2?-1:1);
    hit(KEY,33.7,.26,.3);hit(KEY,33.762,.124,.3);voice(DIVE,32.5,33,1.4,.2,0);
    for(int j=0;j<3;j++){
        double at=40+PHONE+j*2;
        voice(DIVE,at,chords[prog[20+j]][0]-((j==0||j==1)?12:0),1.8,.27,0);
        kick(at,.24);hit(KEY,at+.1,.1,.09);
    }
    voice(DIVE,4.21,30,1.2,.22,0);voice(DIVE,47.29+PHONE,38,2.2,.23,0);
    voice(PAD,47.86+PHONE,45,3.2,.075,0);
    spaces();
    double lp[]={0,0};
    for(int n=0;n<N;n++)for(int c=0;c<2;c++){
        double v=stereo[n][c];lp[c]+=.0023*(v-lp[c]);
        stereo[n][c]=.88*tanh((v-lp[c])*1.87)*sat((N-n)/(RATE*.99))*sat(n/1700.);
    }
    return fwrite(stereo,1,sizeof(stereo),stdout)==sizeof(stereo)?0:1;
}
