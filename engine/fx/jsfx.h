#pragma once
#include "../fx.h"
// Insert whose audio is computed outside WebAssembly: user scripts (type 5) and Web Audio Module bridges (type 6).
// The host supplies env.js_fx. Parameter 99 sets the reported latency.
extern "C" __attribute__((import_module("env"),import_name("js_fx"))) void js_fx(int id,float*L,float*R,const float*kL,const float*kR,int n);
extern "C" __attribute__((import_module("env"),import_name("js_fx_param"))) void js_fx_param(int id,int i,float v);
static int jsNext=1;
struct JsFx:Fx{ int id=jsNext++,lat=0; int latency()override{return lat;}
  void param(int i,float v)override{ if(i==99)lat=(int)v; else js_fx_param(id,i,v); }
  void process(float*L,float*R,const float*a,const float*b,int n)override{ js_fx(id,L,R,a,b,n); }
  float* viz(int*len)override{ static float v; v=(float)id; *len=1; return &v; } };
