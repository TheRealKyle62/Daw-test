// Two-stage partitioned convolution: 128-sample blocks for the start, 1024 for the tail with its work spread out.
#pragma once
#include "common.h"
struct Part{int B=0,M=0,np=0,cap=0,pos=0;Buf<float>HlR,HlI,HrR,HrI,XlR,XlI,XrR,XrI,aR,aI,bR,bI,re,im,pl,pr;
  void alloc(int b,int n){np=n;if(b==B&&n<=cap)return;B=b;M=B+1;cap=n;int s=M*tmax(n,1);for(Buf<float>*q:{&HlR,&HlI,&HrR,&HrI,&XlR,&XlI,&XrR,&XrI})q->init(s);for(Buf<float>*q:{&aR,&aI,&bR,&bI})q->init(M);re.init(2*B);im.init(2*B);pl.init(B);pr.init(B);pos=0;}
  void split(float*lr,float*li,float*rr,float*ri){int N=2*B;for(int k=0;k<=B;k++){int j=(N-k)&(N-1);lr[k]=.5f*(re[k]+re[j]);li[k]=.5f*(im[k]-im[j]);rr[k]=.5f*(im[k]+im[j]);ri[k]=.5f*(re[j]-re[k]);}}
  void loadPart(int p,const float*l,const float*r,int len){int o=p*B;for(int i=0;i<B;i++){re[i]=o+i<len?l[o+i]:0;im[i]=o+i<len?r[o+i]:0;}memset(re.p+B,0,B*4);memset(im.p+B,0,B*4);fftOf(2*B).run(re.p,im.p);int q=p*M;split(HlR.p+q,HlI.p+q,HrR.p+q,HrI.p+q);}
  void clear(){for(Buf<float>*q:{&XlR,&XlI,&XrR,&XrI,&pl,&pr})q->clear();pos=0;}
  void copyState(const Part&o){if(!np||!o.np)return;int k=tmin(np,o.np);for(int i=0;i<k;i++){int a=((o.pos-i)%o.np+o.np)%o.np,b=((np-1-i)%np+np)%np;memcpy(XlR.p+b*M,o.XlR.p+a*M,M*4);memcpy(XlI.p+b*M,o.XlI.p+a*M,M*4);memcpy(XrR.p+b*M,o.XrR.p+a*M,M*4);memcpy(XrI.p+b*M,o.XrI.p+a*M,M*4);}pos=np-1;memcpy(pl.p,o.pl.p,B*4);memcpy(pr.p,o.pr.p,B*4);}
  void push(const float*l,const float*r){if(!np)return;memcpy(re.p,pl.p,B*4);memcpy(im.p,pr.p,B*4);memcpy(re.p+B,l,B*4);memcpy(im.p+B,r,B*4);memcpy(pl.p,l,B*4);memcpy(pr.p,r,B*4);fftOf(2*B).run(re.p,im.p);pos=(pos+1)%np;int q=pos*M;split(XlR.p+q,XlI.p+q,XrR.p+q,XrI.p+q);aR.clear();aI.clear();bR.clear();bI.clear();}
  static void mac(int m,float*__restrict r,float*__restrict i,const float*__restrict a,const float*__restrict b,const float*__restrict c,const float*__restrict d){for(int k=0;k<m;k++){r[k]+=a[k]*c[k]-b[k]*d[k];i[k]+=a[k]*d[k]+b[k]*c[k];}}
  void acc(int p0,int p1){for(int p=p0;p<p1&&p<np;p++){int x=(pos-p+np)%np*M,h=p*M;mac(M,aR.p,aI.p,XlR.p+x,XlI.p+x,HlR.p+h,HlI.p+h);mac(M,bR.p,bI.p,XrR.p+x,XrI.p+x,HrR.p+h,HrI.p+h);}}
  void finish(float*l,float*r){int N=2*B;if(!np){memset(l,0,B*4);memset(r,0,B*4);return;}for(int k=0;k<=B;k++){re[k]=aR[k]-bI[k];im[k]=aI[k]+bR[k];}for(int k=1;k<B;k++){re[N-k]=aR[k]+bI[k];im[N-k]=bR[k]-aI[k];}fftOf(N).inv(re.p,im.p);float s=1.f/N;for(int i=0;i<B;i++){l[i]=re[B+i]*s;r[i]=im[B+i]*s;}}};
struct Conv{enum{B=128,P=1024,HP=15};Part h,t;float iL[B]={},iR[B]={},oL[B]={},oR[B]={};Buf<float>tiL,tiR,toL,toR,trL,trR;int c=0,st=0;bool ready=false;const float*sl=0,*sr=0;int slen=0,lp=0;
  void begin(int len){tiL.init(P);tiR.init(P);toL.init(P);toR.init(P);trL.init(P);trR.init(P);h.alloc(B,tmin((int)HP,(len+B-1)/B));t.alloc(P,len>HP*B?(len-HP*B+P-1)/P:0);h.clear();if(t.np)t.clear();c=st=0;lp=0;slen=len;ready=false;}
  int parts()const{return h.np+t.np;} // load one partition; true when finished
  bool loadStep(const float*l,const float*r){if(lp<h.np)h.loadPart(lp,l,r,slen);else if(lp<parts())t.loadPart(lp-h.np,l+HP*B,r+HP*B,slen-HP*B);lp++;return ready=lp>=parts();}
  void load(const float*l,const float*r,int len){begin(len);while(!loadStep(l,r));}
  void clear(){if(!ready)return;h.clear();if(t.np)t.clear();memset(iL,0,sizeof iL);memset(iR,0,sizeof iR);memset(oL,0,sizeof oL);memset(oR,0,sizeof oR);for(Buf<float>*q:{&tiL,&tiR,&toL,&toR,&trL,&trR})q->clear();c=st=0;}
  // take over another convolver's input history so a new response can be faded in
  void copyState(const Conv&o){h.copyState(o.h);if(t.np)t.copyState(o.t);memcpy(iL,o.iL,sizeof iL);memcpy(iR,o.iR,sizeof iR);memset(oL,0,sizeof oL);memset(oR,0,sizeof oR);if(o.tiL.p){memcpy(tiL.p,o.tiL.p,P*4);memcpy(tiR.p,o.tiR.p,P*4);}toL.clear();toR.clear();trL.clear();trR.clear();c=o.c;st=o.st;}
  void block(){h.push(iL,iR);h.acc(0,h.np);h.finish(oL,oR);if(!t.np)return;memcpy(tiL.p+st*B,iL,B*4);memcpy(tiR.p+st*B,iR,B*4);st++;
    if(st==8){st=0;float*x=toL.p;toL.p=trL.p;trL.p=x;x=toR.p;toR.p=trR.p;trR.p=x;t.push(tiL.p,tiR.p);}
    int q=(t.np+6)/7;if(st<7)t.acc(st*q,(st+1)*q);else t.finish(trL.p,trR.p);for(int i=0;i<B;i++){oL[i]+=toL[st*B+i];oR[i]+=toR[st*B+i];}}
  void run(float a,float b,float&x,float&y){x=oL[c];y=oR[c];iL[c]=a;iR[c]=b;if(++c==B){c=0;block();}}};
// Convolution reverb. 0 predelay,1 low cut,2 high cut,3 width,4 dry dB,5 wet dB. data slot 0 = impulse response
struct ConvRev:Fx{Conv*cur=0,*nxt=0;Buf<float>l,r;int len=0,xf=0;bool played=false;DelayLine pd[2],dd[2];Smooth w,d,wd,pr;Svf lc[2],hc[2];float fl=20,fh=20000;enum{XF=2048};int t=0;
  ConvRev(){for(auto&x:pd)x.init((int)(SR*.51));for(auto&x:dd)x.init(256);w.time(20);d.time(20);wd.time(20);pr.time(60);}~ConvRev(){delete cur;delete nxt;}
  void param(int i,float v)override{if(i==0)pr.set(v*.001f*SR);else if(i==1){fl=v;for(auto&q:lc)q.set(v,.707);}else if(i==2){fh=v;for(auto&q:hc)q.set(v,.707);}else if(i==3)wd.set(v*.01f);else if(i==4)d.set(v<=-59.5f?0:db2lin(v));else w.set(v<=-59.5f?0:db2lin(v));}
  void data(int s,const float*p,int n,int ch)override{if(s)return;n=tmin(n,(int)(SR*12));if(n<1){delete cur;cur=0;delete nxt;nxt=0;return;}l.init(n);r.init(n);for(int i=0;i<n;i++){l[i]=p[i*ch];r[i]=p[i*ch+(ch>1)];}delete nxt;nxt=new Conv();nxt->begin(n);xf=0;if(!played){while(!nxt->loadStep(l.p,r.p));delete cur;cur=nxt;nxt=0;}}
  int latency()override{return Conv::B;} void reset()override{if(cur)cur->clear();for(auto&x:pd)x.clear();for(auto&x:dd)x.clear();for(auto&q:lc)q.clear();for(auto&q:hc)q.clear();}
  void process(float*L,float*R,const float*,const float*,int n)override{played=true;for(int i=0;i<n;i++,t++){if(nxt&&!nxt->ready&&!(t&127)){for(int k=0;k<2&&!nxt->loadStep(l.p,r.p);k++);if(nxt->ready)xf=XF;}pd[0].push(L[i]);pd[1].push(R[i]);dd[0].push(L[i]);dd[1].push(R[i]);float p=pr.next(),a=pd[0].frac(p),b=pd[1].frac(p),x=0,y=0;if(cur)cur->run(a,b,x,y);if(nxt&&nxt->ready){float u,v;nxt->run(a,b,u,v);float f=1-(float)xf/XF;x+=(u-x)*f;y+=(v-y)*f;if(--xf<=0){delete cur;cur=nxt;nxt=0;}}
      if(fl>21){lc[0].run(x);lc[1].run(y);x=lc[0].hp;y=lc[1].hp;}if(fh<19900){hc[0].run(x);hc[1].run(y);x=hc[0].lp;y=hc[1].lp;}float z=wd.next(),m=(x+y)*.5f,s=(x-y)*.5f*z,e=w.next(),q=d.next();L[i]=dd[0].at(Conv::B)*q+(m+s)*e;R[i]=dd[1].at(Conv::B)*q+(m-s)*e;}}};
