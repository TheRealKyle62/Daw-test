#pragma once
#include "inst_common.h"
// Subtractive and wavetable synths share this voice. Parameter order: src/features/instruments/defs.ts
struct SVoice:VoiceBase{ float p1[7],p2[7],sub=0; float freq=0,tgt=0; Svf f[4]; Adsr mod; Lfo l1,l2; float fade=0,rnd=0,lg=0,lk=1,lo1=0,lo2=0,sp=1,la=0,lpl=1,lpr=1; bool fresh=true; float sb=0,spr=0,stm=0; float pos=0; };
struct Synth:Poly<SVoice,16>{ float P[64]={}; AdsrC ae,me; Rng rng; Smooth vol; float lastF=0; bool wt; Smooth cut; static Mip* bt[6][16]; Mip*user[64]={}; int nUser=0;
  Synth(bool w):wt(w){baseTables();vol.time(10);vol.set(.25f);cut.time(8);P[12]=1;} ~Synth(){for(auto m:user)delete m;}
  void envs(){ae.set(P[21],P[22],pct(P[23]),P[24]);me.set(P[25],P[26],pct(P[27]),P[28]);}
  void param(int i,float x)override{ if(i<0||i>=64)return; if(P[i]==x&&i!=39)return; P[i]=x; if(i>=21&&i<=28)envs(); else if(i==39)vol.set(db2lin(x)); else if(i==16)cut.set(flog2(tmax(x,16.f))); if(wt&&i==0&&(int)x<6)need((int)x); }
  void data(int slot,const float*p,int len,int)override{ if(!wt||slot)return; int fr=clampv(len/WT,0,64); reset(); for(int i=0;i<64;i++){delete user[i];user[i]=0;} if(!fr&&len>7){user[0]=new Mip();user[0]->fromWave(p,len);nUser=1;return;} for(int i=0;i<fr;i++){user[i]=new Mip();user[i]->fromWave(p+i*WT,WT);} nUser=fr; }
  static void need(int t){ if(bt[t][0])return; static double s[1024],c[1024]; for(int f=0;f<16;f++){ double x=f/15.; for(int h=1;h<1024;h++){ double a=0,b=0; double saw=2/(PI*h)*(h&1?1:-1),sq=h&1?4/(PI*h):0,tri=h&1?8/(PI*PI*h*h)*((h/2)&1?-1:1):0,sn=h==1; switch(t){
      case 0:{double y=x*3;a=y<1?sn+(tri-sn)*y:y<2?tri+(saw-tri)*(y-1):saw+(sq-saw)*(y-2);break;}
      case 1:{double ct=1+x*x*60;a=h<=ct?1/dpow(h,.6):(h<ct+1?(ct+1-h)/dpow(h,.6):0);a*=.7;break;}
      case 2:{double d=.5-.46*x;a=2/(PI*h)*dsin(PI*h*d)*dsin(PI*h*d)*1.4;b=2/(PI*h)*dsin(PI*h*d)*dcos(PI*h*d)*1.4;break;}
      case 3:{double F1=3+x*10,F2=9+dsin(x*PI)*18,g1=(h-F1)/2,g2=(h-F2)/3;a=(dexp(-g1*g1)+.7*dexp(-g2*g2)+.35/h)*.5;break;}
      case 4:{int m=1+(int)(x*15);a=((h*m)%7==1||h%(m+1)==1?1./dsqrt(h):0)*(h<200)*.45;break;}
      default:{double r=dsin(h*12.9898+f*.35)*43758.5453;r-=dfloor(r);a=(h==1?.8:0)+(r>.72-.25*x&&h<40+x*80?1./dpow(h,.75):0)*.6;break;} } s[h]=a;c[h]=b; } s[0]=c[0]=0; bt[t][f]=new Mip(); bt[t][f]->build(s,c); } }
  void begin(SVoice&x,int n,float)override{ float f=mtof(n); x.tgt=f; x.freq=(P[35]>0&&lastF>0)?lastF:f; lastF=f; bool free=P[12]>1.5f; for(int i=0;i<7;i++){x.p1[i]=free?rng.uni():0;x.p2[i]=free?rng.uni():0;} x.sub=0; for(auto&f2:x.f)f2.clear(); x.mod.clear();x.mod.on(); x.fade=0;x.rnd=rng.bi();x.l1.p=x.l2.p=0;x.l1.r=rng.bi();x.l2.r=rng.bi();x.fresh=true; }
  void on(int n,float vel)override{ int m=(int)P[36]; if(m==0){Poly::on(n,vel);return;} hs[nh<32?nh++:31]=n; SVoice*c=0; for(auto&x:v)if(x.live()&&!x.dying&&(x.gate||x.held))c=&x; if(c){ c->nb=c->np=c->nt=0;c->note=n;c->tgt=lastF=mtof(n);c->vel=vel;c->gate=true;c->held=false;if(P[35]<=0)c->freq=c->tgt;if(m==1){c->amp.on();c->mod.on();} } else {for(auto&x:v)if(x.live()&&!x.dying)x.kill();Poly::on(n,vel);} }
  int hs[32],nh=0; void off(int n)override{ if(P[36]<.5f){Poly::off(n);return;} int k=0;for(int i=0;i<nh;i++)if(hs[i]!=n)hs[k++]=hs[i];nh=k; for(auto&x:v)if(x.live()&&!x.dying&&x.gate){ if(nh){if(x.note==n){x.note=hs[nh-1];x.tgt=lastF=mtof(x.note);if(P[35]<=0)x.freq=x.tgt;}} else {if(ped){x.gate=false;x.held=true;}else {x.release();x.mod.off();}} } }
  void allOff()override{nh=0;Poly::allOff();} void reset()override{nh=0;lastF=0;rng=Rng();vol.snap();cut.snap();Poly::reset();}
  void render(float*L,float*R,int n)override{ static float bl[16],br[16]; int uni=clampv((int)(P[12]+.5f),1,7),ft=(int)P[15],w1=(int)P[0],w2=(int)P[5]; float un=1.f/fsqrt((float)uni),l1=pct(P[4]),l2=pct(P[9]),lsub=pct(P[10]),lnz=pct(P[11]),det=P[13],wid=pct(P[14]); float glide=P[35]>0?1-(float)dexp(-16./(P[35]*.001*SR*.35)):1; float dr=1+pct(P[18])*pct(P[18])*20,drn=1/fsqrt(dr);
    Mip**tb=0;int nf=1; if(wt){ int t=(int)P[0]; if(t>=6&&nUser){tb=user;nf=nUser;} else {t=tmin(t,5);need(t);tb=bt[t];nf=16;} }
    for(int at=0;at<n;){ int m=tmin(16,n-at); float mc=0;for(int i=0;i<m;i++)mc=cut.next(); memset(bl,0,64);memset(br,0,64);
      for(auto&x:v){ if(!x.live())continue; if(!x.gate&&!x.held&&x.mod.st!=0&&x.mod.st!=4)x.mod.off();
        x.fade+=m/SR*1000; float r1=P[30],fd1=P[31]>0?tmin(1.f,x.fade/P[31]):1,fd2=P[34]>0?tmin(1.f,x.fade/P[34]):1; float menv=0; for(int i=0;i<m;i++)menv=me.run(x.mod);
        float dP=0,dP2=0,dPW=0,dC=0,dR=0,dA=1,dPan=0,dRate=0,dMix=0,dPos=0; float ek=x.fresh?1:tmin(1.f,m/(.005f*SR)); x.sb+=(x.nb-x.sb)*ek;x.spr+=(x.np-x.spr)*ek;x.stm+=(x.nt-x.stm)*ek; float src[11]={0,x.lo1*fd1,x.lo2*fd2,menv,x.amp.y,x.vel,(x.note-60)/60.f,wheel,tmin(1.f,press+x.spr),x.rnd,x.stm};
        for(int k=0;k<6;k++){ int s=(int)P[40+k*3],d=(int)P[41+k*3]; if(!s||!d)continue; float a=src[s]*pct(P[42+k*3]); switch(d){case 1:dP+=a*24;break;case 2:dP2+=a*24;break;case 3:dPW+=a*.5f;break;case 4:dC+=a*8;break;case 5:dR+=a;break;case 6:dA*=tmax(0.f,1+a);break;case 7:dPan+=a;break;case 8:dRate+=a*4;break;case 9:dMix+=a;break;case 10:dPos+=a;break;} }
        x.lo1=x.l1.run((int)P[29],r1*fexp2(dRate)*m/SR,rng);x.lo2=x.l2.run((int)P[32],P[33]*m/SR,rng);
        x.freq+=(x.tgt-x.freq)*(glide>=1?1:1-(1-glide)); float base=x.freq*fexp2((dP+bend*P[38]+x.sb)/12)/SR; float i1=base*fexp2((P[1]+P[2]*.01f)/12),i2=base*fexp2((P[6]+P[7]*.01f+dP2)/12);
        float hz=fexp2(mc+(x.note-60)/12.f*pct(P[19])+menv*pct(P[20])*8+dC); float g=svfG(hz),k=2-1.96f*clampv(pct(P[17])+dR,0.f,1.f); if(x.fresh){x.lg=g;x.lk=k;} float dg=(g-x.lg)/m,dk=(k-x.lk)/m; float a2=clampv(l2+dMix,0.f,2.f),pw1=clampv(pct(P[3])+dPW,.02f,.98f),pw2=clampv(pct(P[8])+dPW,.02f,.98f); float velg=1-pct(P[37])*(1-x.vel*x.vel); float la=velg*dA; PanG pg=panG(dPan); if(x.fresh){x.la=la;x.lpl=pg.l;x.lpr=pg.r;x.fresh=false;} float dla=(la-x.la)/m,dpl=(pg.l-x.lpl)/m,dpr=(pg.r-x.lpr)/m;
        static float ol[16],or_[16]; memset(ol,0,64);memset(or_,0,64);
        float wp=clampv(pct(P[3])+dPos+menv*pct(P[8]),0.f,1.f)*(nf-1); int wf=tmin((int)wp,nf-1),wg=tmin(wf+1,nf-1); float wx=wp-wf;
        for(int u=0;u<uni;u++){ float o=uni>1?(2.f*u/(uni-1)-1):0,dt=fexp2(o*det*.5f/1200); PanG q=panG(o*wid); float ql=q.l*un*.5f,qr=q.r*un*.5f; float a=i1*dt,b=i2*dt; int ma=mipFor(a),mb=mipFor(b); float p=x.p1[u],s=x.p2[u];
          if(l1>0){ if(wt){const float*ta=tb[wf]->t[ma],*tc=tb[wg]->t[ma];for(int i=0;i<m;i++){float y=rdT(ta,p);y+=(rdT(tc,p)-y)*wx;y*=l1;ol[i]+=y*ql;or_[i]+=y*qr;p+=a;if(p>=1)p-=ffloor(p);}} else if(a<.49f)for(int i=0;i<m;i++){float y=osc(w1,p,pw1,ma)*l1;ol[i]+=y*ql;or_[i]+=y*qr;p+=a;if(p>=1)p-=ffloor(p);} } x.p1[u]=p;
          if(a2>0&&b<.49f){ for(int i=0;i<m;i++){float y=osc(w2,s,wt?.5f:pw2,mb)*a2;ol[i]+=y*ql;or_[i]+=y*qr;s+=b;if(s>=1)s-=ffloor(s);} } x.p2[u]=s; }
        for(int i=0;i<m;i++){ float z=0; if(lsub>0){z+=fsin1(x.sub)*lsub*.7f;x.sub+=i1*.5f;if(x.sub>=1)x.sub-=ffloor(x.sub);} if(lnz>0)z+=rng.bi()*lnz*.4f; float a=ol[i]+z*.7f,b=or_[i]+z*.7f; if(dr>1.001f){a=ftanh(a*dr)*drn;b=ftanh(b*dr)*drn;} x.lg+=dg;x.lk+=dk; int t=ft<2?0:ft<4?1:ft==4?2:3; a=x.f[0].run(a,x.lg,x.lk,t);b=x.f[1].run(b,x.lg,x.lk,t); if(ft==1||ft==3){a=x.f[2].run(a,x.lg,1.3f,t);b=x.f[3].run(b,x.lg,1.3f,t);} float e=ae.run(x.amp);x.la+=dla;x.lpl+=dpl;x.lpr+=dpr;e*=x.la; bl[i]+=a*e*x.lpl;br[i]+=b*e*x.lpr; } }
      for(int i=0;i<m;i++){float g=vol.next()*expr;L[at+i]+=bl[i]*g;R[at+i]+=br[i]*g;} at+=m; } } };
Mip* Synth::bt[6][16]={};
