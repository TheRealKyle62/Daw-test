#pragma once
#include "inst_common.h"
struct Zone{int slot,root,lo,hi,vlo,vhi,ls,le;float gain,tune,pan,rel;};
struct ZVoice:VoiceBase{ Zone z; const Pcm*s=0; double p=0; Svf f[4]; Adsr mod; float lg=0; bool fresh=true; float gn=1; };
// Sampler. data(slot<128)=sample, data(1000)=zone table, 12 numbers per zone:
// slot, root, lo, hi, vlo, vhi, loopStart(-1 none), loopEnd, gain dB, tune cents, pan, oneShot
struct Sampler:Poly<ZVoice,32>{ Pcm s[128]; Zone z[128]; int nz=0; float P[24]={}; AdsrC ae,me; Smooth vol,cut; Sampler(){vol.time(10);cut.time(8);} void reset()override{vol.snap();cut.snap();Poly::reset();}
  void param(int i,float x)override{ if(i<0||i>=24)return; P[i]=x; if(i<4)ae.set(P[0],P[1],pct(P[2]),P[3]); else if(i>=8&&i<12)me.set(P[8],P[9],pct(P[10]),P[11]); else if(i==5)cut.set(flog2(tmax(x,16.f))); else if(i==16)vol.set(db2lin(x)); }
  void data(int slot,const float*p,int len,int ch)override{ if(slot==1000){ for(auto&x:v)if(x.live())x.kill(); nz=tmin(len/12,128); for(int i=0;i<nz;i++){const float*q=p+i*12;z[i]={(int)q[0],(int)q[1],(int)q[2],(int)q[3],(int)q[4],(int)q[5],(int)q[6],(int)q[7],db2lin(q[8]),q[9],q[10],q[11]};} return; } if(slot<0||slot>=128)return; for(auto&x:v)if(x.live()&&x.s==&s[slot])x.clear(); s[slot].set(p,len,ch); }
  void on(int n,float vel)override{ int vi=(int)(vel*127+.5f); for(int i=0;i<nz;i++){ Zone&q=z[i]; if(n<q.lo||n>q.hi||vi<q.vlo||vi>q.vhi||q.slot<0||q.slot>=128||!s[q.slot].n)continue; cz=&q; Poly::on(n,vel); } } Zone*cz=0;
  void begin(ZVoice&x,int,float)override{ x.z=*cz;x.s=&s[cz->slot];x.p=pct(P[12])*x.s->n; for(auto&f:x.f)f.clear(); x.mod.clear();x.mod.on();x.fresh=true; }
  void off(int n)override{ bool any=true; while(any){any=false; for(auto&x:v)if(x.live()&&x.gate&&x.note==n&&x.z.rel<.5f){ if(ped){x.gate=false;x.held=true;}else x.release(); } } }
  void render(float*L,float*R,int n)override{ static float bl[16],br[16]; int ft=(int)P[4]; for(int at=0;at<n;){ int m=tmin(16,n-at); float mc=0;for(int i=0;i<m;i++)mc=cut.next(); memset(bl,0,64);memset(br,0,64);
      for(auto&x:v){ if(!x.live())continue; if(!x.gate&&!x.held&&x.mod.st&&x.mod.st!=4)x.mod.off(); float me1=0;for(int i=0;i<m;i++)me1=me.run(x.mod); double r=fexp2(((x.note-x.z.root)*pct(P[13])+(x.z.tune*.01f)+P[14]+P[15]*.01f+bend*P[18])/12); float g=svfG(fexp2(mc+me1*pct(P[7])*8)),k=2-1.96f*pct(P[6]); if(x.fresh){x.lg=g;x.gn=x.z.gain*(1-pct(P[17])*(1-x.vel*x.vel));x.fresh=false;} float dg=(g-x.lg)/m; PanG pg=panG(x.z.pan); bool lp=x.z.ls>=0&&x.z.le>x.z.ls+1;
        for(int i=0;i<m;i++){ if(!x.live())break; float a=rdP(*x.s,x.p,0),b=x.s->ch>1?rdP(*x.s,x.p,1):a; if(lp){ int X=tmin(256,tmin((x.z.le-x.z.ls)/2,x.z.ls)); if(X>8&&x.p>x.z.le-X){ float t=(float)(x.p-(x.z.le-X))/X; double q=x.p-(x.z.le-x.z.ls); float a2=rdP(*x.s,q,0),b2=x.s->ch>1?rdP(*x.s,q,1):a2; a+=(a2-a)*t;b+=(b2-b)*t; } } x.p+=r; if(lp&&x.p>=x.z.le)x.p-=x.z.le-x.z.ls; else if(!lp&&x.p>=x.s->n-1)x.clear(); else if(!lp&&x.p>=x.s->n-200*r&&!x.dying)x.kill();
          x.lg+=dg; if(ft){int t=ft-1>2?0:ft-1; if(ft==4)t=0; a=x.f[0].run(a,x.lg,k,t);b=x.f[1].run(b,x.lg,k,t); if(ft==4){a=x.f[2].run(a,x.lg,1.3f,0);b=x.f[3].run(b,x.lg,1.3f,0);}} float e=ae.run(x.amp)*x.gn; bl[i]+=a*e*pg.l;br[i]+=b*e*pg.r; } }
      for(int i=0;i<m;i++){float g=vol.next()*expr;L[at+i]+=bl[i]*g;R[at+i]+=br[i]*g;} at+=m; } } };
// Drum machine. Pads 0-15 answer to notes 36-51. A loaded sample replaces the synthesised sound.
struct Drums:Inst{ struct Pad{ bool on=false; float t=0,p=0,p2=0,vel=0,e=1,gain=1; double sp=0; Biquad a,b,c; float ph[6]={}; float kill=0,out=0; int fresh=0; float nl=0; }; enum{NV=32}; struct Vc:Pad{int pad=-1;u32 age=0;}; Vc v[NV]; u32 clk=0; Pcm s[16]; float P[100]={}; Rng rng; Smooth vol; Drums(){vol.time(10);}
  float*po[16]={},*pf[16]={}; const float*base=0; ~Drums(){for(float*p:pf)xfree(p);} void padOn(int k,bool on)override{ if(on&&!pf[k])pf[k]=arr<float>(2*MAXB); po[k]=on?pf[k]:0; } float* padBuf(int k)override{return po[k];} // pads with their own output
  void process(float*L,float*R,const float*a,const float*b,int n)override{ if(pads)for(float*p:po)if(p)memset(p,0,2*MAXB*4); base=L; Inst::process(L,R,a,b,n); }
  void param(int i,float x)override{ if(i<0||i>=100)return; P[i]=x; if(i==80)vol.set(db2lin(x)); }
  void data(int k,const float*p,int len,int ch)override{ if(k<0||k>15)return; for(auto&x:v)if(x.pad==k)x.on=false; s[k].set(p,len,ch); }
  void bp(Biquad&b,double f,double q){double w=2*PI*tmin(f,SR*.45)/SR,a=dsin(w)/(2*q);b.set(a,0,-a,1+a,-2*dcos(w),1-a);b.clear();} void hp(Biquad&b,double f){double w=2*PI*tmin(f,SR*.45)/SR,a=dsin(w)/1.414,c=dcos(w);b.set((1+c)/2,-(1+c),(1+c)/2,1+a,-2*c,1-a);b.clear();}
  void on(int n,float vel)override{ int k=n-36; if(k<0||k>15)return; int g=(int)P[83+k]; for(auto&x:v)if(x.on&&(x.pad==k||(g&&(int)P[83+x.pad]==g)))x.kill=1.f/(.005f*SR); Vc*q=0; for(auto&x:v)if(!x.on){q=&x;break;} if(!q){q=&v[0];for(auto&x:v)if((int)(x.age-q->age)<0)q=&x;} *q=Vc(); q->on=true;q->pad=k;q->age=clk++;q->vel=1-pct(P[82])*(1-vel*vel);q->gain=1; float tn=fexp2(P[k*5+1]/12),tone=pct(P[k*5+4]);
    switch(k){case 1:bp(q->a,1700*tn,6);break;case 2:case 4:hp(q->a,(k==2?1400:2400)*tn*(.6+tone*.8));break;case 3:bp(q->a,(900+tone*900)*tn,1.6);break;case 6:case 8:case 10:hp(q->a,(6500+tone*3000)*tn);bp(q->b,9500*tn,.8);break;case 13:case 15:hp(q->a,(k==13?3500:5200)*tn);bp(q->b,(k==13?6500:8200)*tn,.7);break;} }
  void off(int)override{} void pedalUp()override{} void allOff()override{} void reset()override{for(auto&x:v)x.on=false;nq=0;rng=Rng();vol.snap();}
  INL float metal(Vc&x,float tn){ static const float fr[6]={205.3f,304.4f,369.6f,522.7f,540.f,800.f}; float y=0; for(int i=0;i<6;i++){x.ph[i]+=fr[i]*tn*2.02f/SR;if(x.ph[i]>=1)x.ph[i]-=1;y+=fsin1(x.ph[i]+.35f*fsin1(x.ph[(i+1)%6]*3));} return y*.25f; }
  void render(float*L,float*R,int n)override{ float dr=1+pct(P[81])*8,dn=1/fsqrt(dr); static float tl[MAXB],tr[MAXB]; memset(tl,0,n*4);memset(tr,0,n*4);
    for(auto&x:v){ if(!x.on)continue; int k=x.pad; float g=db2lin(P[k*5]),tn=fexp2(P[k*5+1]/12),dc=.1f+pct(P[k*5+2])*1.8f,tone=pct(P[k*5+4]); PanG pg=panG(P[k*5+3]*.01f); const float dt=1/SR; auto D=[&](float t60){return fexp2(-9.97f*x.t/(t60*dc));}; float*ol=tl,*orr=tr; if(po[k]){ol=po[k]+(L-base);orr=ol+MAXB;}
      for(int i=0;i<n;i++){ float a=0,b=0; bool st=false; float t=x.t; if(s[k].n){ a=rdP(s[k],x.sp,0);b=s[k].ch>1?rdP(s[k],x.sp,1):a;st=true; float e=P[k*5+2]>=50?1:fexp2(-9.97f*x.t/tmax(.01f,s[k].n/SR*pct(P[k*5+2])*2));a*=e;b*=e; x.sp+=tn; if(x.sp>=s[k].n-1)x.on=false; else if(x.sp>s[k].n-100&&!x.kill)x.kill=.01f; }
        else { float nz=rng.bi(); switch(k){
          case 0:{float f=(48+190*fexp2(-t*70)+320*fexp2(-t*320)*tone)*tn;x.p+=f*dt;a=fsin1(x.p)*D(.55f)*1.15f+nz*.25f*tone*fexp2(-t*500);a=ftanh(a*1.3f)*.95f;break;}
          case 1:{x.p+=820*tn*dt;a=(fsin1(x.p)*.5f+x.a.run(nz*4)*.8f)*D(.05f);break;}
          case 2:{x.p+=(178+90*fexp2(-t*90))*tn*dt;x.p2+=(331+60*fexp2(-t*90))*tn*dt;a=(fsin1(x.p)*.6f+fsin1(x.p2)*.3f)*D(.13f)+x.a.run(nz)*D(.24f)*(.35f+tone*.55f);break;}
          case 3:{float e=t<.03f?fexp2(-(t-ffloor(t*100)*.01f)*400):D(.22f);a=x.a.run(nz*3)*e*1.1f;break;}
          case 4:{x.p+=(230+140*fexp2(-t*60))*tn*dt;a=fsin1(x.p)*D(.1f)*.6f+x.a.run(nz)*D(.16f)*(.4f+tone*.6f);break;}
          case 5:case 7:case 9:case 11:case 12:case 14:{static const float f0[15]={0,0,0,0,0,74,0,90,0,112,0,138,165,0,200};x.p+=f0[k]*(1+.55f*fexp2(-t*26))*tn*dt;a=fsin1(x.p)*D(.5f)*.95f+nz*.12f*tone*fexp2(-t*180);break;}
          case 6:a=x.b.run(x.a.run(metal(x,tn)*.7f+nz*.55f*(.4f+tone)))*D(.075f)*2.2f;break;
          case 8:a=x.b.run(x.a.run(metal(x,tn)*.7f+nz*.4f*(.4f+tone)))*D(.05f)*2.f;break;
          case 10:a=x.b.run(x.a.run(metal(x,tn)*.7f+nz*.55f*(.4f+tone)))*D(.55f)*2.2f;break;
          case 13:a=x.b.run(x.a.run(metal(x,tn*1.31f)*.5f+nz*.9f))*(.35f*fexp2(-t*20)+D(1.9f))*1.3f;break;
          case 15:x.p+=3150*tn*dt;x.p2+=4710*tn*dt;a=x.b.run(x.a.run(metal(x,tn*1.5f)*.9f+nz*.2f))*D(1.6f)+(fsin1(x.p)+fsin1(x.p2)*.6f)*.09f*D(.7f);break; }
          float at=t*SR; if(at<24)a*=at/24; b=a; }
        x.t+=dt; if(x.kill>0){x.e-=x.kill;if(x.e<=0){x.on=false;break;}} if(!st&&x.t>.02f){float q=fabs_(a);x.nl+=(q-x.nl)*.0005f;if(x.t>.1f&&x.nl<1e-5f){x.on=false;}} float w=g*x.vel*x.e; ol[i]+=a*w*pg.l;orr[i]+=b*w*pg.r; } }
    for(int i=0;i<n;i++){float a=tl[i]*.7f,b=tr[i]*.7f;if(dr>1.001f){a=ftanh(a*dr)*dn;b=ftanh(b*dr)*dn;}float g=vol.next();L[i]+=a*g;R[i]+=b*g;gv[i]=g;}
    if(pads)for(float*p:po)if(p)for(int c=0;c<2;c++){float*o=p+(L-base)+c*MAXB;for(int i=0;i<n;i++){float a=o[i]*.7f;if(dr>1.001f)a=ftanh(a*dr)*dn;o[i]=a*gv[i];}} } float gv[MAXB]; };
// Granular player. data(0) = source sound.
struct GVoice:VoiceBase{ float next=0,scan=0,pe=0; };
struct Grain{ bool on=false; double p=0,r=1; float t=0,dt=0,l=0,rr=0; GVoice*v=0; };
struct Granular:Poly<GVoice,8>{ Pcm s; float P[20]={}; AdsrC ae; Grain g[192]; Rng rng; Smooth vol,cut; Svf fl[2]; Granular(){vol.time(10);cut.time(8);}
  void param(int i,float x)override{ if(i<0||i>=20)return; P[i]=x; if(i>=10&&i<14)ae.set(P[10],P[11],pct(P[12]),P[13]); else if(i==14)cut.set(flog2(tmax(x,16.f))); else if(i==16)vol.set(db2lin(x)); }
  void data(int k,const float*p,int len,int ch)override{ if(k)return; reset(); s.set(p,len,ch); } void reset()override{for(auto&x:g)x.on=false;fl[0].clear();fl[1].clear();rng=Rng();vol.snap();cut.snap();Poly::reset();}
  void begin(GVoice&x,int,float)override{x.next=0;x.scan=0;for(auto&q:g)if(q.v==&x)q.on=false;}
  void render(float*L,float*R,int n)override{ if(!s.n)return; float k=2-1.96f*pct(P[15]); for(int i=0;i<n;i++){ float ol=0,orr=0; for(auto&x:v){ if(!x.live())continue; float e=ae.run(x.amp)*(1-pct(P[17])*(1-x.vel*x.vel)); x.scan+=P[8]*.01f/SR; x.next-=1; if(x.next<=0&&e>1e-4f){ x.next+=tmax(16.f,SR/tmax(.5f,P[3])*(1+rng.bi()*.5f*pct(P[9]))); for(auto&q:g)if(!q.on){ float sz=P[2]*.001f*SR; double pos=pct(P[0])+x.scan*SR/s.n+rng.bi()*pct(P[1])*.5f; pos-=dfloor(pos); q.r=fexp2(((x.note-60)*(P[18]>.5f?1:0)+P[4]+rng.bi()*P[5]+bend*2)/12); if(rng.uni()<pct(P[7]))q.r=-q.r; double span=sz*dabs(q.r); q.p=pos*s.n; if(q.r>0)q.p=tmin(q.p,tmax(0.,s.n-2-span)); else q.p=tmin((double)s.n-2,tmax(q.p,tmin(span,(double)s.n-2))); q.t=0;q.dt=1/sz;PanG pg=panG(rng.bi()*pct(P[6]));q.l=pg.l;q.rr=pg.r;q.v=&x;q.on=true;break; } }
        x.pe=e; }
      float norm=1/fsqrt(tmax(1.f,P[3]*P[2]*.001f)); for(auto&q:g){ if(!q.on)continue; float w=.5f-.5f*fsin1(q.t+.25f),e=q.v->pe*w*norm; float a=rdP(s,q.p,0),b=s.ch>1?rdP(s,q.p,1):a; ol+=a*e*q.l;orr+=b*e*q.rr; q.p+=q.r;q.t+=q.dt; if(q.t>=1||q.p<0||q.p>=s.n||!q.v->live())q.on=false; }
      if((i&15)==0){gg=svfG(fexp2(cut.y));} cut.next(); float o=vol.next()*expr; L[i]+=fl[0].run(ol,gg,k,0)*o;R[i]+=fl[1].run(orr,gg,k,0)*o; } } float gg=.5f; };
