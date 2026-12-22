#pragma once
#include "../fx.h"
// 0 gain dB, 1 invert L, 2 invert R, 3 swap, 4 mono
struct Trim:Fx{ Smooth g; bool iL=0,iR=0,sw=0,mono=0; Trim(){g.time(5);g.set(1);}
  void param(int i,float v)override{ if(i==0)g.set(db2lin(v)); else if(i==1)iL=v>.5f; else if(i==2)iR=v>.5f; else if(i==3)sw=v>.5f; else if(i==4)mono=v>.5f; }
  void process(float*L,float*R,const float*,const float*,int n)override{ for(int i=0;i<n;i++){ float a=L[i],b=R[i]; if(sw){float t=a;a=b;b=t;} if(iL)a=-a; if(iR)b=-b; if(mono)a=b=(a+b)*.5f; float k=g.next(); L[i]=a*k;R[i]=b*k; } } };
// 0 samples. Reports latency on purpose: used to test delay compensation.
struct TestDelay:Fx{ DelayLine a,b; int d=0; TestDelay(){a.init(8192);b.init(8192);} void param(int i,float v)override{if(i==0)d=clampv((int)v,0,8000);} int latency()override{return d;}
  void process(float*L,float*R,const float*,const float*,int n)override{ for(int i=0;i<n;i++){a.push(L[i]);b.push(R[i]);L[i]=a.at(d);R[i]=b.at(d);} } };
