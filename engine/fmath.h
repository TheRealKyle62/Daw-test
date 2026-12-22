// Freestanding maths. No libc is available in the audio engine build.
#pragma once
typedef unsigned int u32; typedef unsigned long long u64; typedef unsigned long usize;
#define PI 3.14159265358979323846
#define INL static inline __attribute__((always_inline))
extern "C" { void* memcpy(void*,const void*,usize); void* memset(void*,int,usize); void* memmove(void*,const void*,usize); }
INL double dfloor(double x){return __builtin_floor(x);} INL float ffloor(float x){return __builtin_floorf(x);}
INL double dabs(double x){return __builtin_fabs(x);} INL float fabs_(float x){return __builtin_fabsf(x);}
INL double dsqrt(double x){return __builtin_sqrt(x);} INL float fsqrt(float x){return __builtin_sqrtf(x);}
template<class T> INL T tmin(T a,T b){return a<b?a:b;} template<class T> INL T tmax(T a,T b){return a>b?a:b;}
template<class T> INL T clampv(T x,T lo,T hi){return x<lo?lo:x>hi?hi:x;}
static double dexp(double x){ if(x<-700)return 0; if(x>700)x=700; double k=dfloor(x*1.4426950408889634+0.5),r=x-k*0.6931471805599453,t=1,s=1; for(int i=1;i<13;i++){t*=r/i;s+=t;} union{u64 u;double d;}v; v.u=(u64)((long long)k+1023)<<52; return s*v.d; }
static double dlog(double x){ if(x<=1e-300)return -690.7755; union{double d;u64 u;}v; v.d=x; int e=(int)((v.u>>52)&2047)-1023; v.u=(v.u&0xFFFFFFFFFFFFFull)|(1023ull<<52); double m=v.d; if(m>1.4142135623730951){m*=0.5;e++;} double s=(m-1)/(m+1),q=s*s,t=s,r=0; for(int i=1;i<20;i+=2){r+=t/i;t*=q;} return 2*r+e*0.6931471805599453; }
static double dsin(double x){ double k=dfloor(x/PI+0.5),r=x-k*PI,q=r*r,t=r,s=r; for(int i=2;i<20;i+=2){t*=-q/(i*(i+1));s+=t;} return ((long long)k&1)?-s:s; }
INL double dcos(double x){return dsin(x+PI/2);} INL double dtan(double x){return dsin(x)/dcos(x);}
INL double dpow(double a,double b){return a<=0?0:dexp(b*dlog(a));}
INL double dtanh(double x){ if(x>20)return 1; if(x<-20)return -1; double e=dexp(2*x); return (e-1)/(e+1);}
static double datan(double x){ bool neg=x<0; if(neg)x=-x; bool inv=x>1; if(inv)x=1/x; x=x/(1+dsqrt(1+x*x)); x=x/(1+dsqrt(1+x*x)); double q=x*x,t=x,s=0; for(int i=1;i<24;i+=2){s+=((i/2)&1?-1:1)*t/i;t*=q;} s*=4; if(inv)s=PI/2-s; return neg?-s:s; }
// Fast float versions for per-sample use
INL float fexp2(float x){ x=clampv(x,-126.f,126.f); float k=ffloor(x),r=x-k; float p=1.f+r*(0.69314718f+r*(0.24022651f+r*(0.05550411f+r*(0.00961813f+r*(0.00133336f+r*0.00015404f))))); union{u32 u;float f;}v; v.u=(u32)((int)k+127)<<23; return p*v.f; }
INL float flog2(float x){ union{float f;u32 u;}v; v.f=x<1e-30f?1e-30f:x; int e=(int)(v.u>>23)-127; v.u=(v.u&0x7FFFFF)|(127u<<23); float m=v.f; if(m>1.41421356f){m*=.5f;e++;} float s=(m-1)/(m+1),q=s*s; return e+2.88539008f*s*(1+q*(0.33333333f+q*(0.2f+q*0.14285714f))); }
INL float db2lin(float d){return d<=-144.f?0.f:fexp2(d*0.16609640474f);} INL float lin2db(float x){return x<=1e-8f?-160.f:6.0205999f*flog2(x);}
// sine of a phase measured in cycles (0..1)
INL float fsin1(float p){ p-=ffloor(p+0.5f); float x=p*6.28318531f; if(x>1.57079633f)x=3.14159265f-x; else if(x<-1.57079633f)x=-3.14159265f-x; float q=x*x; return x*(1+q*(-0.16666667f+q*(0.0083333333f+q*(-0.00019841270f+q*(2.7557319e-6f-q*2.5052108e-8f))))); }
INL float ftanh(float x){ x=clampv(x,-9.f,9.f); float e=fexp2(x*2.88539008f); return (e-1)/(e+1); }
struct Rng{ u32 s=0x9E3779B9; void seed(u32 v){s=v?v:1;} u32 next(){s^=s<<13;s^=s>>17;s^=s<<5;return s;} float bi(){return (int)next()*4.6566129e-10f;} float uni(){return next()*2.3283064e-10f;} };
