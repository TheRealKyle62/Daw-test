// Shared building blocks for effects.
#pragma once
#include "../fx.h"
template<class T> struct Buf{T*p=0;int n=0;Buf(){} Buf(const Buf&)=delete; ~Buf(){xfree(p);} void init(int k){if(p&&k==n){clear();return;}xfree(p);p=arr<T>(k);n=k;} void clear(){if(p)memset(p,0,n*sizeof(T));} T&operator[](int i){return p[i];} T operator[](int i)const{return p[i];}};
// Control-rate smoother, stepped every CTL samples by a sample counter so results never depend on block size
enum{CTL=16};
struct Ctl{float y=0,t=0;bool first=true,mv=true;void set(float v){if(v!=t||first){t=v;mv=true;}if(first){y=v;first=false;}} bool step(float k){if(!mv)return false;y+=(t-y)*k;if(fabs_(t-y)<=1e-5f*(1+fabs_(t))){y=t;mv=false;}return true;}};
INL float ctlK(float ms){return 1-(float)dexp(-CTL/(0.001*ms*SR));}
INL float tc(float ms){return ms<=0?1.f:1-(float)dexp(-1.0/(0.001*ms*SR));}
// Zero-delay state variable filter (trapezoidal). Safe to modulate.
struct Svf{float a1=0,a2=0,a3=0,k=1,g=0,s1=0,s2=0,lp=0,bp=0,hp=0;
  void set(double f,double Q){f=clampv(f,5.0,SR*0.49);g=(float)dtan(PI*f/SR);k=(float)(1/Q);a1=1/(1+g*(g+k));a2=g*a1;a3=g*a2;}
  void run(float x){float v3=x-s2,v1=a1*s1+a2*v3,v2=s2+a2*s1+a3*v3;s1=2*v1-s1;s2=2*v2-s2;lp=v2;bp=v1;hp=x-k*v1-v2;} void clear(){s1=s2=0;}};
struct OneP{float a=1,z=0;void lp(double f){a=(float)(1-dexp(-2*PI*clampv(f,1.0,SR*0.49)/SR));} float run(float x){z+=(x-z)*a;return z;}};
struct DcBlock{float x1=0,y1=0,r=0.999f;void init(){r=(float)dexp(-2*PI*8/SR);} float run(float x){y1=x-x1+r*y1;x1=x;return y1;}};
INL float herm(const DelayLine&d,float t){if(t<1)t=1;int i=(int)t;float f=t-i,a=d.at(i-1),b=d.at(i),c=d.at(i+1),e=d.at(i+2);float c1=.5f*(c-a),c2=a-2.5f*b+2*c-.5f*e,c3=.5f*(e-a)+1.5f*(b-c);return((c3*f+c2)*f+c1)*f+b;}
// ---- filters matched to the analogue response up to Nyquist (Vicanek's method, poles by impulse invariance)
struct Ana{double n2,n1,n0,d2,d1,d0;}; // in s/w0
INL double anaMag2(const Ana&h,double x){double a=h.n0-h.n2*x*x,b=h.n1*x,c=h.d0-h.d2*x*x,d=h.d1*x;return (a*a+b*b)/tmax(c*c+d*d,1e-30);}
static void polesZ(double wp,double Q,double&a1,double&a2){wp=tmin(wp,PI*0.999);double e=dexp(-wp/(2*Q));a2=e*e;if(Q>0.5)a1=-2*e*dcos(dsqrt(1-1/(4*Q*Q))*wp);else{double r=dsqrt(1/(4*Q*Q)-1)*wp;a1=-e*(dexp(r)+dexp(-r));}}
static void fitZ(Biquad&q,const Ana&h,double w0,double a1,double a2){
  double A0=(1+a1+a2)*(1+a1+a2),A1=(1-a1+a2)*(1-a1+a2),A2=-4*a2; double wf=tmin(w0,PI*0.8),s=dsin(wf/2),f1=s*s,f0=1-f1,f2=4*f0*f1;
  double B0=A0*anaMag2(h,0),B1=A1*anaMag2(h,PI/w0),R=(A0*f0+A1*f1+A2*f2)*anaMag2(h,wf/w0),B2=(R-B0*f0-B1*f1)/f2;
  double r0=dsqrt(B0),r1=dsqrt(B1),W=.5*(r0+r1),D=W*W+B2; if(D<0)D=0; double b0=.5*(W+dsqrt(D)); if(b0<1e-12)b0=1e-12; q.set(b0,.5*(r0-r1),-B2/(4*b0),1,a1,a2); }
INL double digMag2(const Biquad&q,double w){double c=dcos(w),d=dcos(2*w),n=q.b0*q.b0+q.b1*q.b1+q.b2*q.b2+2*(q.b0*q.b1+q.b1*q.b2)*c+2*q.b0*q.b2*d,m=1+q.a1*q.a1+q.a2*q.a2+2*(q.a1+q.a1*q.a2)*c+2*q.a2*d;return n/tmax(m,1e-30);}
static void matched(Biquad&q,const Ana&h,double w0){ double wp=w0*dsqrt(h.d0/h.d2),Q=dsqrt(h.d0*h.d2)/h.d1,a1,a2;polesZ(wp,Q,a1,a2);fitZ(q,h,w0,a1,a2);
  if(w0<PI*.2)return; // near the top, also try poles leaning towards the bilinear ones and keep the closest fit
  double K=dtan(tmin(wp,PI*.97)/2),d=1+K/Q+K*K,c1=2*(K*K-1)/d,c2=(1-K/Q+K*K)/d,best=1e30;Biquad t=q;double z1=q.z1,z2=q.z2;for(int k=0;k<=6;k++){double u=k/6.0;fitZ(t,h,w0,a1+(c1-a1)*u,a2+(c2-a2)*u);double e=0;for(double f:{.15,.3,.45,.6,.8,.9}){double w=f*PI,x=dabs(dlog(digMag2(t,w)/tmax(anaMag2(h,w/w0),1e-9)));e+=x*x;}if(e<best){best=e;q=t;}}q.z1=z1;q.z2=z2; }
static void matchedHP(Biquad&q,double w0,double Q){double a1,a2;polesZ(w0,Q,a1,a2);double A0=(1+a1+a2)*(1+a1+a2),A1=(1-a1+a2)*(1-a1+a2),A2=-4*a2,wf=tmin(w0,PI*.8),s=dsin(wf/2),f1=s*s,f0=1-f1,x=wf/w0; Ana h={1,0,0,1,1/Q,1};double b=dsqrt((A0*f0+A1*f1+A2*4*f0*f1)*anaMag2(h,x))/(4*f1);q.set(b,-2*b,b,1,a1,a2);}
static void matched1(Biquad&q,double w0,bool hp){double p=dexp(-tmin(w0,PI*.999));if(!hp){double x=PI/w0,r0=1-p,r1=(1+p)*dsqrt(1/(1+x*x));q.set(.5*(r0+r1),.5*(r0-r1),0,1,-p,0);}else{double wf=tmin(w0,PI*.8),x=wf/w0,s=dsin(wf/2),A=(1-p)*(1-p)*(1-s*s)+(1+p)*(1+p)*s*s,b=dsqrt(A*x*x/(1+x*x))/(2*s);q.set(b,-b,0,1,-p,0);}}
enum{BELL,LSH,HSH,NOTCH,BAND};
static Ana anaOf(int type,double db,double Q){double A=dpow(10,db/40),r=dsqrt(A);switch(type){case LSH:return{A,A*r/Q,A*A,A,r/Q,1};case HSH:return{A*A,A*r/Q,A,1,r/Q,A};case NOTCH:return{1,0,1,1,1/Q,1};case BAND:return{0,1/Q,0,1,1/Q,1};default:return{1,A/Q,1,1,1/(A*Q),1};}}
static void design(Biquad&q,int type,double f,double db,double Q){double w0=2*PI*clampv(f,5.0,SR*.4999)/SR;if(type==NOTCH){double a1,a2;polesZ(w0,Q,a1,a2);double c=-2*dcos(w0),g=(1+a1+a2)/(2+c);if(w0>PI/2)g=(1-a1+a2)/(2-c);q.set(g,g*c,g,1,a1,a2);}else if(db<0&&type<=HSH){/* a cut is the exact inverse of the boost, which matches better */Biquad t;matched(t,anaOf(type,-db,Q),w0);q.set(1,t.a1,t.a2,t.b0,t.b1,t.b2);}else matched(q,anaOf(type,db,Q),w0);}
// Butterworth high or low pass, 1 to 8 poles
struct Cut{Biquad b[4];int n=0;void set(bool hp,double f,int ord){double w0=2*PI*clampv(f,5.0,SR*.4999)/SR;n=0;if(ord&1)matched1(b[n++],w0,hp);for(int k=0;k<ord/2;k++){double Q=1/(2*dcos(PI*(ord&1?k+1:k+.5)/ord));if(hp)matchedHP(b[n++],w0,Q);else{Ana h={0,0,1,1,1/Q,1};matched(b[n++],h,w0);}}}
  float run(float x){for(int i=0;i<n;i++)x=b[i].run(x);return x;} void clear(){for(auto&q:b)q.clear();}};
static const int ORD[6]={1,2,3,4,6,8};
// ---- FFT, split real/imaginary, sizes 2^4..2^15, twiddles shared
struct FFT{int n=0,lg=0;Buf<float>c,s;Buf<int>rv;
  void init(int N){n=N;lg=0;while((1<<lg)<N)lg++;c.init(N);s.init(N);rv.init(N);for(int i=0;i<N;i++){int r=0;for(int b=0;b<lg;b++)if(i>>b&1)r|=1<<(lg-1-b);rv[i]=r;}for(int m=1;m<N;m<<=1)for(int j=0;j<m;j++){c[m+j]=(float)dcos(PI*j/m);s[m+j]=(float)-dsin(PI*j/m);}}
  void run(float*__restrict re,float*__restrict im)const{for(int i=0;i<n;i++){int j=rv.p[i];if(j>i){float t=re[i];re[i]=re[j];re[j]=t;t=im[i];im[i]=im[j];im[j]=t;}}
    for(int i=0;i<n;i+=2){float a=re[i],b=re[i+1];re[i]=a+b;re[i+1]=a-b;a=im[i];b=im[i+1];im[i]=a+b;im[i+1]=a-b;}
    for(int i=0;i<n;i+=4){float a=re[i],b=re[i+2],c0=im[i],d=im[i+2];re[i]=a+b;re[i+2]=a-b;im[i]=c0+d;im[i+2]=c0-d;a=re[i+1];b=im[i+3];c0=im[i+1];d=re[i+3];re[i+1]=a+b;re[i+3]=a-b;im[i+1]=c0-d;im[i+3]=c0+d;}
    for(int m=4;m<n;m<<=1){const float*__restrict C=c.p+m,*__restrict S=s.p+m;for(int k=0;k<n;k+=2*m){float*__restrict a=re+k,*__restrict b=im+k,*__restrict d=re+k+m,*__restrict e=im+k+m;
      #pragma clang loop vectorize(enable) interleave(enable)
      for(int j=0;j<m;j++){float x=d[j]*C[j]-e[j]*S[j],y=d[j]*S[j]+e[j]*C[j];d[j]=a[j]-x;e[j]=b[j]-y;a[j]+=x;b[j]+=y;}}}}
  void inv(float*re,float*im)const{run(im,re);} // unscaled
};
// longer analysis windows at high rates, so low notes are resolved as well as they are at 48 kHz
INL int rateMul(){return SR>130000?4:SR>60000?2:1;}
static FFT* fftTab[16]; static FFT& fftOf(int n){int l=0;while((1<<l)<n)l++;if(!fftTab[l]){fftTab[l]=new FFT();fftTab[l]->init(1<<l);}return*fftTab[l];}
INL float hann(int i,int n){return .5f-.5f*(float)dcos(2*PI*i/n);}
// ---- oversampling: cascaded linear-phase half-band filters, whole-sample latency
static double bessi0(double x){double s=1,t=1;for(int k=1;k<40;k++){t*=(x/(2*k))*(x/(2*k));s+=t;}return s;}
struct Half{int L=0,K=0;float h[24];float u[64],d[192];int up=0,dp=0;
  void init(int k,double beta){K=k;L=4*k+3;double c=(L-1)/2,s=0;for(int i=0;i<=k;i++){double t=2*i+1,w=bessi0(beta*dsqrt(1-(t/(c+1))*(t/(c+1))))/bessi0(beta);h[i]=(float)(dsin(PI*t/2)/(PI*t)*w);s+=h[i];}for(int i=0;i<=k;i++)h[i]*=(float)(.25/s);clear();}
  void clear(){memset(u,0,sizeof u);memset(d,0,sizeof d);up=dp=0;}
  // 1 in -> 2 out. centre tap 0.5; delay (L-1)/2 samples at the high rate
  void upS(float x,float*o){u[up&63]=x;float s=0;for(int i=0;i<=K;i++)s+=h[i]*(u[(up-K-1-i-1+1)&63]+u[(up-K+i)&63]);o[0]=2*s;o[1]=u[(up-K)&63];up++;}
  float downS(float a,float b){d[dp%192]=a;d[(dp+1)%192]=b;int e=dp;dp+=2;if(dp>=192*1000)dp-=192*999;int c=e-(L-1)/2+192*4;float s=.5f*d[c%192];for(int i=0;i<=K;i++){int t=2*i+1;s+=h[i]*(d[(c-t)%192]+d[(c+t)%192]);}return s;}};
struct Over{Half a,b,c;float ub[2],ud[4];int f=1;float z1=0,z2=0;float dl[4]={};
  void init(){a.init(19,10);b.init(6,9);c.init(4,9);} void clear(){a.clear();b.clear();c.clear();memset(dl,0,sizeof dl);}
  static int lat(int f){return f<2?0:f<4?39:f<8?39+7:39+7+3;}
  // o must hold f samples
  void up(float x,float*o){if(f<2){o[0]=x;return;}float p[2];a.upS(x,p);if(f<4){o[0]=p[0];o[1]=p[1];return;}float q[4];b.upS(p[0],q);b.upS(p[1],q+2);if(f<8){memcpy(o,q,16);return;}for(int i=0;i<4;i++)c.upS(q[i],o+2*i);}
  float down(const float*o){if(f<2)return o[0];if(f<4)return a.downS(o[0],o[1]);float q[4];if(f>=8){for(int i=0;i<4;i++)q[i]=c.downS(o[2*i],o[2*i+1]);
      float t[4]={dl[1],dl[2],dl[3],q[0]};float n1=q[1],n2=q[2],n3=q[3];memcpy(q,t,16);dl[1]=n1;dl[2]=n2;dl[3]=n3;} else memcpy(q,o,16);
    float p0=b.downS(q[0],q[1]),p1=b.downS(q[2],q[3]);float r=a.downS(z1,p0);z1=p1;return r;}};
// 4x interpolated peak, 24 taps per phase. Peak refers to the sample TPD samples ago.
template<int PH,int NT>struct TruePkN{enum{TPN=NT};float x[128]={};int w=0;static float h[PH][NT];static bool ok;static void tab(){if(ok)return;ok=true;for(int p=0;p<PH;p++){double s=0,v[TPN];for(int i=0;i<TPN;i++){double t=(i-(TPN/2-1))-p*(1.0/PH),u=t/(TPN/2+.0);double k=dabs(u)<1?bessi0((NT>24?6:7)*dsqrt(1-u*u))/bessi0(NT>24?6:7):0;v[i]=(dabs(t)<1e-9?1:dsin(PI*t)/(PI*t))*k;s+=v[i];}for(int i=0;i<TPN;i++)h[p][TPN-1-i]=(float)(v[i]/s);}}
  TruePkN(){tab();} void clear(){memset(x,0,sizeof x);}
  float run(float v){int i=w&63;x[i]=x[i+64]=v;w++;const float*b=x+i+64-TPN+1;float m=0;for(int p=0;p<PH;p++){float s;{
    #pragma clang fp reassociate(on)
    s=0;for(int k=0;k<TPN;k++)s+=h[p][k]*b[k];}s=fabs_(s);m=s>m?s:m;}return m;}};
template<int PH,int NT>float TruePkN<PH,NT>::h[PH][NT];template<int PH,int NT>bool TruePkN<PH,NT>::ok=false;typedef TruePkN<4,24> TruePk; // BS.1770 meter: 4x. The limiter uses 8x.
static const float DIVB[15]={.125f,1/6.f,.25f,1/3.f,.375f,.5f,2/3.f,.75f,1,4/3.f,1.5f,2,3,4,8}; // beats
INL float divSec(int d,float bpm){return DIVB[clampv(d,0,14)]*60/clampv(bpm,20.f,400.f);}
INL float panL(float p){return fsin1(.25f-(clampv(p,-1.f,1.f)+1)*.125f);} INL float panR(float p){return fsin1((clampv(p,-1.f,1.f)+1)*.125f);}
