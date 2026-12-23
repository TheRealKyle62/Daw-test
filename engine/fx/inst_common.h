// Shared parts for instruments: event queue, polyphony, envelopes, filters, band-limited tables.
#pragma once
#include "../fx.h"
extern "C" __attribute__((weak)) void __cxa_pure_virtual(){__builtin_trap();}
struct Ev{int type,a;float b;int off;};
INL float mtof(float n){return 440.f*fexp2((n-69.f)/12.f);}
INL float pct(float v){return v*0.01f;}
// ADSR with a linear attack and exponential decay and release. Never jumps, so retriggers and steals don't click.
struct Adsr{ int st=0; float y=0; void on(){st=1;} void off(){if(st)st=4;} void kill(){if(st)st=5;} bool live()const{return st!=0;} void clear(){st=0;y=0;}
  float next(float a,float d,float s,float r,float k){ switch(st){case 1:y+=a;if(y>=1){y=1;st=2;}break;case 2:y+=(s-y)*d;break;case 4:y-=y*r+1e-7f;if(y<1e-4f){y=0;st=0;}break;case 5:y-=k;if(y<=0){y=0;st=0;}break;} return y; } };
struct AdsrC{ float a=.01f,d=.001f,s=1,r=.001f,k=.005f; void set(float A,float D,float S,float R){a=1.f/tmax(1.f,A*.001f*SR);d=1-(float)dexp(-3./(tmax(1.f,D)*.001*SR));s=S;r=1-(float)dexp(-6.9/(tmax(2.f,R)*.001*SR));k=1.f/(.004f*SR);} float run(Adsr&e){return e.next(a,d,s,r,k);} };
// Two-pole state variable filter, stable under fast modulation
struct Svf{ float a=0,b=0; void clear(){a=b=0;} float run(float x,float g,float k,int t){ float h=1/(1+g*(g+k)),v3=x-b,v1=h*(a+g*v3),v2=b+g*v1; a=2*v1-a;b=2*v2-b; switch(t){case 0:return v2;case 1:return x-k*v1-v2;case 2:return k*v1;default:return x-k*v1;} } };
INL float svfG(float hz){ hz=clampv(hz,16.f,SR*.45f); float x=hz*3.14159265f/SR; return fsin1(x*.15915494f)/fsin1(x*.15915494f+.25f); }
// In-place complex FFT, sign +1 = inverse without scaling
static void fft(double*re,double*im,int n,int sg){ for(int i=1,j=0;i<n;i++){int b=n>>1;for(;j&b;b>>=1)j^=b;j^=b;if(i<j){double t=re[i];re[i]=re[j];re[j]=t;t=im[i];im[i]=im[j];im[j]=t;}} for(int l=2;l<=n;l<<=1){double w=sg*2*PI/l,cr=dcos(w),ci=dsin(w);for(int i=0;i<n;i+=l){double wr=1,wi=0;for(int k=0;k<l/2;k++){int a=i+k,b=a+l/2;double xr=re[b]*wr-im[b]*wi,xi=re[b]*wi+im[b]*wr;re[b]=re[a]-xr;im[b]=im[a]-xi;re[a]+=xr;im[a]+=xi;double t=wr*cr-wi*ci;wi=wr*ci+wi*cr;wr=t;}}} }
static constexpr int WT=2048,ML=19; // mip levels, two per octave
INL int mipH(int l){ int h=1024>>(l/2); return l&1?tmax(1,h*181/256):tmax(1,h); }
struct Mip{ float*t[ML]={}; ~Mip(){for(auto p:t)xfree(p);}
  // harmonics 1..1023 as sine (s) and cosine (c) amounts
  void build(const double*s,const double*c){ static double re[WT],im[WT]; for(int l=0;l<ML;l++){ if(!t[l])t[l]=arr<float>(WT+1); int H=tmin(mipH(l),1023); memset(re,0,sizeof re);memset(im,0,sizeof im); for(int h=1;h<=H;h++){re[h]=(c?c[h]:0);im[h]=-s[h];} fft(re,im,WT,1); for(int i=0;i<WT;i++)t[l][i]=(float)re[i]; t[l][WT]=t[l][0]; } }
  void fromWave(const float*w,int n){ static double re[WT],im[WT],s[1024],c[1024]; for(int i=0;i<WT;i++){double p=(double)i*n/WT;int k=(int)p;double f=p-k;re[i]=w[k%n]*(1-f)+w[(k+1)%n]*f;im[i]=0;} fft(re,im,WT,-1); for(int h=1;h<1024;h++){c[h]=re[h]*2/WT;s[h]=-im[h]*2/WT;} s[0]=c[0]=0; build(s,c); } };
INL int mipFor(float inc){ float h=.49f/tmax(inc,1e-7f); int l=0; while(l<ML-1&&mipH(l)>h)l++; return l; }
INL float rdT(const float*t,float p){ float x=p*WT; int i=(int)x; float f=x-i; return t[i]+(t[i+1]-t[i])*f; }
static Mip *mSaw=0,*mTri=0; static void baseTables(){ if(mSaw)return; mSaw=new Mip();mTri=new Mip(); static double s[1024],c[1024]; for(int h=1;h<1024;h++)s[h]=2/(PI*h)*(h&1?1:-1); mSaw->build(s,0); for(int h=1;h<1024;h++)s[h]=(h&1)?8/(PI*PI*h*h)*((h/2)&1?-1:1):0; mTri->build(s,c); }
// wave: 0 saw 1 pulse 2 triangle 3 sine. p in 0..1
INL float osc(int w,float p,float pw,int l){ if(w==3)return fsin1(p); if(w==2)return rdT(mTri->t[l],p); float a=rdT(mSaw->t[l],p); if(w==0)return a; float q=p+pw;if(q>=1)q-=1; return a-rdT(mSaw->t[l],q); }
INL float lfoW(int w,float p,float rnd){ switch(w){case 0:return fsin1(p);case 1:return p<.25f?4*p:p<.75f?2-4*p:4*p-4;case 2:return 2*p-1;case 3:return 1-2*p;case 4:return p<.5f?1.f:-1.f;default:return rnd;} }
struct Lfo{ float p=0,r=0; float run(int w,float inc,Rng&g){ p+=inc; if(p>=1){p-=ffloor(p);r=g.bi();} return lfoW(w,p,r); } };
// Splits each block at event offsets so notes land on the exact sample
struct Inst:Fx{ Ev q[1024]; int nq=0; float wheel=0,press=0,bend=0; bool ped=false; float expr=1;
  void event(int type,int a,float b,int off)override{ if(nq>=1024){ if(type==1)return; for(int i=0;i<nq;i++)apply(q[i]); nq=0; } int i=nq++; while(i>0&&q[i-1].off>off){q[i]=q[i-1];i--;} q[i]={type,a,b,off}; }
  void apply(const Ev&e){ switch(e.type){case 1:if(e.b>0){on(e.a,e.b);break;} case 0:off(e.a);break;case 2:if(e.a==1)wheel=e.b;else if(e.a==129)press=e.b;else if(e.a==11)expr=e.b;else if(e.a==64){bool d=e.b>=.5f;if(ped&&!d){ped=false;pedalUp();}ped=d;}else if(e.a==120)reset();else if(e.a==123)allOff();break;case 3:bend=e.b;break;case 4:ped=false;bend=0;wheel=0;press=0;allOff();break; case 5:case 6:case 7:expr1(e.type,e.a,e.b);break;} }
  void process(float*L,float*R,const float*,const float*,int n)override{ int at=0; for(int i=0;i<nq;i++){int o=clampv(q[i].off,at,n);if(o>at){render(L+at,R+at,o-at);at=o;}apply(q[i]);} nq=0; if(at<n)render(L+at,R+at,n-at); }
  virtual void expr1(int type,int n,float v){} /* per-note bend, pressure, timbre */ virtual void on(int n,float v)=0; virtual void off(int n)=0; virtual void pedalUp()=0; virtual void allOff()=0; virtual void render(float*L,float*R,int n)=0; };
// V needs: int note; bool gate,held; u32 age; bool live(); void start(int,float,Self&); void release(); void kill(); float level(); void clear();
struct VoiceBase{ float nb=0,np=0,nt=0; int note=-1; bool gate=false,held=false,dying=false; u32 age=0; float vel=0; Adsr amp; bool live()const{return amp.live();} float level()const{return amp.y;} void release(){gate=false;held=false;amp.off();} void kill(){gate=false;held=false;dying=true;amp.kill();} void clear(){amp.clear();gate=held=dying=false;note=-1;} };
template<class V,int N,int SPARE=6> struct Poly:Inst{ V v[N+SPARE]; u32 clock=0; int maxV=N;
  V* alloc(){ int act=0; V*old=0,*fr=0; for(auto&x:v){ if(!x.live()){fr=fr?fr:&x;continue;} if(x.dying)continue; act++; if(!old||(old->gate&&!x.gate)||(old->gate==x.gate&&(int)(x.age-old->age)<0))old=&x; } if(act>=maxV&&old)old->kill(); if(!fr){ fr=&v[0]; for(auto&x:v)if(x.level()<fr->level())fr=&x; fr->clear(); } fr->dying=false; return fr; }
  virtual void begin(V&x,int n,float vel)=0;
  void on(int n,float vel)override{ for(auto&x:v)if(x.live()&&x.note==n&&!x.dying&&x.held&&!x.gate)x.release(); V*x=alloc(); x->note=n;x->vel=vel;x->gate=true;x->held=false;x->age=clock++;x->nb=x->np=x->nt=0;begin(*x,n,vel);x->amp.on(); }
  void off(int n)override{ V*o=0; for(auto&x:v)if(x.live()&&x.gate&&x.note==n&&(!o||(int)(x.age-o->age)<0))o=&x; if(!o)return; if(ped){o->gate=false;o->held=true;}else o->release(); }
  void expr1(int t,int n,float val)override{ V*o=0; for(auto&x:v)if(x.live()&&!x.dying&&(x.gate||x.held)&&x.note==n&&(!o||(int)(x.age-o->age)>0))o=&x; if(o){if(t==5)o->nb=val;else if(t==6)o->np=val;else o->nt=val;} }
  void pedalUp()override{for(auto&x:v)if(x.live()&&x.held)x.release();} void allOff()override{for(auto&x:v)if(x.live()&&!x.dying)x.release();} void reset()override{for(auto&x:v)x.clear();nq=0;ped=false;bend=wheel=press=0;} };
struct Pcm{ float*p=0;int n=0,ch=0; ~Pcm(){xfree(p);} void set(const float*s,int len,int c){xfree(p);p=0;n=0;ch=c;if(len>0&&s){p=arr<float>(len*c);memcpy(p,s,(usize)len*c*4);n=len;}} float at(int i,int c)const{return i<0||i>=n?0:p[i*ch+(c<ch?c:0)];} };
INL float herm(float a,float b,float c,float d,float t){ float x=.5f*(c-a),y=a-2.5f*b+2*c-.5f*d,z=.5f*(d-a)+1.5f*(b-c); return ((z*t+y)*t+x)*t+b; }
INL float rdP(const Pcm&s,double p,int c){ int i=(int)p; return herm(s.at(i-1,c),s.at(i,c),s.at(i+1,c),s.at(i+2,c),(float)(p-i)); }
struct PanG{float l,r;}; INL PanG panG(float p){ float a=(clampv(p,-1.f,1.f)+1)*.125f; return {fsin1(.25f-a)*1.41421356f,fsin1(a)*1.41421356f}; }
