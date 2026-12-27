// Base class for every effect and instrument. See docs/CONTRACTS.md.
#pragma once
#include "mem.h"
#define MAXB 128
extern float SR;
struct Tap;
struct Fx {
  Tap*tap=0;                  // set while its window is open: measures what goes in and out
  float gr=0;                 // gain reduction in dB (<=0) or any single meter value
  void*pads=0;                // set by the mixer when parts of an instrument have their own outputs
  virtual ~Fx(){}
  virtual void padOn(int k,bool on){}                                            // send part k to its own buffer from now on
  virtual float* padBuf(int k){return 0;}                                        // that buffer after process(): MAXB left, then MAXB right
  virtual void param(int i,float v)=0;                                           // plain units, called at block rate
  virtual void process(float*L,float*R,const float*kL,const float*kR,int n)=0;   // in place; kL/kR = sidechain or null
  virtual int  latency(){return 0;}                                              // samples
  virtual void reset(){}                                                         // clear tails and state
  virtual void event(int type,int a,float b,int off){}                           // 0 off,1 on,2 cc,3 bend,4 all off
  virtual void data(int slot,const float*p,int len,int ch){}                     // sample / impulse data, copied by callee
  virtual float* viz(int*len){*len=0;return 0;}                                  // meter / graph data for the UI
};
struct Smooth{ float y=0,t=0,c=0.01f; bool first=true; void time(float ms){c=1-(float)dexp(-1.0/(0.001*ms*SR));} void set(float v){t=v;if(first){y=v;first=false;}} void snap(){y=t;first=true;} float next(){y+=(t-y)*c;return y;} };
struct DelayLine{ float*b=0;int m=0,w=0; ~DelayLine(){xfree(b);} void init(int n){xfree(b);int s=16;while(s<n+4)s<<=1;b=arr<float>(s);m=s-1;w=0;} void clear(){if(b)memset(b,0,(m+1)*4);} void push(float x){b[w&m]=x;w++;} float at(int d)const{return b[(w-1-d)&m];} float frac(float d)const{int i=(int)d;float f=d-i;return at(i)+(at(i+1)-at(i))*f;} };
// Transposed direct form II biquad, double precision
struct Biquad{ double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0; float run(float x){double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return (float)y;} void clear(){z1=z2=0;}
  void set(double B0,double B1,double B2,double A0,double A1,double A2){b0=B0/A0;b1=B1/A0;b2=B2/A0;a1=A1/A0;a2=A2/A0;} };
