// Modulators: LFOs and envelope followers that move a parameter around its set or automated value. Included by engine.cpp after setT.
#pragma once
struct ModPt{double t,c;}; enum{MAXMOD=512};
struct Mod{ int target=0,env=0,wave=0,scale=0,src=-1,id=0; float depth=0,lo=0,hi=1,base=0,sens=1,att=0,rel=0,y=0,seed=0; ModPt*p=0;int n=0,cur=0; Mod*next=0; ~Mod(){xfree(p);}
  // LFO position in cycles. Straight lines between points, carried on past the last one.
  double cyc(double t){ if(n<2)return 0; int c=cur; if(c>n-2||p[c].t>t||(c<n-2&&p[c+1].t<=t&&(c+2>n-2||p[c+2].t<=t))){int a=0,b=n-1;while(b-a>1){int m=(a+b)/2;if(p[m].t<=t)a=m;else b=m;}c=a;} else if(c<n-2&&p[c+1].t<=t)c++; cur=c; return p[c].c+(p[c+1].c-p[c].c)*(t-p[c].t)/(p[c+1].t-p[c].t); }
  float sig(double t){ if(env)return tmin(1.f,y*sens); double c=cyc(t),w=dfloor(c); float f=(float)(c-w); switch(wave){case 0:return (float)dsin(f*2*PI);case 1:return f<.25f?4*f:f<.75f?2-4*f:4*f-4;case 2:return 2*f-1;case 3:return 1-2*f;case 4:return f<.5f?1.f:-1.f;default:{double h=dsin(w*12.9898+seed)*43758.5453;h-=dfloor(h);return (float)(2*h-1);}} } };
static float modOut[MAXMOD]; EX(mod_out) float* mod_out(){return modOut;} static double freeT=0;
// The value a modulated parameter should have when nothing moves it. Faders, knobs and automation all arrive here.
static void setB(Strip&t,int k,float v){ bool h=false; for(Mod*m=t.mods;m;m=m->next)if(m->target==k){m->base=v;h=true;} if(!h)setT(t,k,v); }
static void modsFree(Strip&t){ while(t.mods){Mod*n=t.mods->next;delete t.mods;t.mods=n;} }
EX(mods_clear) void mods_clear(int s){ if(okS(s))modsFree(S[s]); }
// d: target env wave scale src id depth lo hi base sens att rel seed y, then (time, cycles) pairs. scale 0 linear, 1 logarithmic, 2 decibels.
EX(mod_add) void mod_add(int s,double*d,int n){ if(!okS(s))return; Mod*m=new Mod(); m->target=(int)d[0];m->env=(int)d[1];m->wave=(int)d[2];m->scale=(int)d[3];m->src=(int)d[4];m->id=(int)d[5];m->depth=d[6];m->lo=d[7];m->hi=d[8];m->base=d[9];m->sens=d[10];m->att=1-(float)dexp(-1./(tmax(.05,d[11])*.001*SR));m->rel=1-(float)dexp(-1./(tmax(1.,d[12])*.001*SR));m->seed=d[13];m->y=d[14]; m->n=n;if(n){m->p=(ModPt*)xalloc(n*sizeof(ModPt));for(int i=0;i<n;i++)m->p[i]={d[15+i*2],d[16+i*2]};} Mod**q=&S[s].mods;while(*q)q=&(*q)->next;*q=m; }
EX(mod_level) float mod_level(int s,int i){ if(!okS(s))return 0; Mod*m=S[s].mods; while(m&&i--)m=m->next; return m?m->y:0; }
// Followers listen to the track before its effects, or to a bus.
static void modsListen(Strip&t,int si,int n){ for(Mod*m=t.mods;m;m=m->next)if(m->env){ float y=m->y,a=m->att,r=m->rel; double*bl=0,*br=0; if(m->src>=0){bl=busL[m->src];br=busR[m->src];} else if(t.src==SRC_BUS||t.src==SRC_MASTER){bl=busL[t.idx];br=busR[t.idx];} float*L=inL[si],*R=t.mono?inL[si]:inR[si]; bool none=!bl&&t.src!=SRC_STREAM; for(int i=0;i<n;i++){float x=none?0:bl?tmax(fabs_((float)bl[i]),fabs_((float)br[i])):tmax(fabs_(L[i]),fabs_(R[i]));y+=(x-y)*(x>y?a:r);} m->y=y<1e-9f?0:y; } }
// lo/hi: which targets to move now
static void modsRun(Strip&t,double tm,int lo,int hi){ for(Mod*m=t.mods;m;m=m->next){ int k=m->target; if(k<lo||k>=hi)continue; bool seen=false; for(Mod*q=t.mods;q!=m;q=q->next)if(q->target==k)seen=true; if(seen)continue; float s=0; for(Mod*q=m;q;q=q->next)if(q->target==k)s+=q->depth*q->sig(tm); float v; if(m->scale==2)v=m->base<=-100?m->base:clampv(m->base+s*24,m->lo,m->hi); else if(m->scale==1){float r=flog2(m->hi/m->lo);v=m->lo*fexp2(clampv(flog2(tmax(m->base,m->lo)/m->lo)/r+s,0.f,1.f)*r);} else v=clampv(m->base+s*(m->hi-m->lo),m->lo,m->hi); setT(t,k,v); if(m->id<MAXMOD)modOut[m->id]=v; } }
