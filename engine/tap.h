// What goes into and comes out of an effect, measured only while its window is open.
// calc(): 0-3 peak dB since the last call (in L, in R, out L, out R), 4-7 rms dB, 8-247 input spectrum, 248-487 output spectrum
// (240 log-spaced bins from 20 Hz to 20 kHz, dB), 488-999 the last 256 output samples as L,R pairs taken every 4th sample
#pragma once
#include "registry.h"
struct Tap{ enum{LEN=1000}; fxs::SpecTap a,z; float pk[4]={}; double sq[4]={}; int cnt[2]={}; float wv[512]={}; int w=0,sk=0; float o[LEN];
  void lev(const float*L,const float*R,int n,int k){ for(int i=0;i<n;i++){float x=fabsf_(L[i]),y=fabsf_(R[i]); if(x>pk[k])pk[k]=x; if(y>pk[k+1])pk[k+1]=y; sq[k]+=x*x; sq[k+1]+=y*y;} cnt[k/2]+=n; }
  static inline float fabsf_(float x){return x<0?-x:x;}
  void in(const float*L,const float*R,int n){ lev(L,R,n,0); for(int i=0;i<n;i++)a.push((L[i]+R[i])*.5f); }
  void out(const float*L,const float*R,int n){ lev(L,R,n,2); for(int i=0;i<n;i++){z.push((L[i]+R[i])*.5f); if(!(sk++&3)){wv[w]=L[i];wv[w+1]=R[i];w=(w+2)&511;}} }
  float*calc(){ for(int i=0;i<4;i++){o[i]=lin2db(pk[i]);o[4+i]=10*.30103f*flog2((float)(sq[i]/(cnt[i/2]?cnt[i/2]:1))+1e-16f);pk[i]=0;sq[i]=0;} cnt[0]=cnt[1]=0; a.calc(o+8); z.calc(o+248); for(int i=0;i<512;i++)o[488+i]=wv[(w+i)&511]; return o; } };
