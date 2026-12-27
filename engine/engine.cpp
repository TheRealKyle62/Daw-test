// Mixer engine. One instance runs in the audio worklet, another in the bounce worker.
#include "registry.h"
#include "tap.h"
float SR=48000;
extern "C" {
void* memcpy(void*d,const void*s,usize n){ asm volatile("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.copy 0, 0"::"r"(d),"r"(s),"r"(n):"memory"); return d; }
void* memmove(void*d,const void*s,usize n){ asm volatile("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.copy 0, 0"::"r"(d),"r"(s),"r"(n):"memory"); return d; }
void* memset(void*d,int c,usize n){ asm volatile("local.get %0\nlocal.get %1\nlocal.get %2\nmemory.fill 0"::"r"(d),"r"(c),"r"(n):"memory"); return d; }
}
#define EX(n) extern "C" __attribute__((export_name(#n)))
enum{MAXS=320,MAXBUS=160,MAXFX=4096,NINS=10,NSEND=10,STEP=32,NXO=6,NPAD=16};
enum{SRC_NONE,SRC_STREAM,SRC_BUS,SRC_MASTER,SRC_VCA};
struct Pt{double t;float v;int c;}; // c: 0 linear 1 hold 2 s-curve 3 exp-ish
struct Lane{int target;Pt*p;int n,cur;Lane*next;};
struct Ramp{float a=0,b=0;};
struct Dly{float*l=0,*r=0;int m=0,w=0,d=0; void set(int nd){ if(nd==d&&(l||!nd))return; if(nd>0){int s=256;while(s<nd+MAXB*2)s<<=1; if(s-1!=m){xfree(l);xfree(r);l=arr<float>(s);r=arr<float>(s);m=s-1;w=0;} else {memset(l,0,s*4);memset(r,0,s*4);} } d=nd; }
  void run(const float*L,const float*R,float*oL,float*oR,int n){ if(!d){ if(L!=oL){memcpy(oL,L,n*4);memcpy(oR,R,n*4);} return; } for(int i=0;i<n;i++){l[w&m]=L[i];r[w&m]=R[i];float a=l[(w-d)&m],b=r[(w-d)&m];w++;oL[i]=a;oR[i]=b;} } };
struct Send{int bus=-1;bool pre=false;Dly dl;float lev=-144,pan=0,mute=0;Ramp gl,gr;bool init=false;};
struct Wide; struct XOut{int bus=-1;Dly dl;}; // extra destinations besides the main output
struct Mod;
struct Strip{ Mod*mods=0; int src=0,idx=0,out=-1,vca=-1,lat=0; bool mono=false,used=false; Fx*fx[NINS]={}; bool byp[NINS]={}; int sc[NINS]; Dly bd[NINS]; Dly in,od; Send s[NSEND];
  float vol=0,pan=-1,panR=1,mute=0,smute=0,width=1,trim=0; Ramp gL,gR; bool init=false; Lane*lanes=0; float vcaDb=0;bool vcaMute=false; float mtr[4]={}; int nx=0,listen=0;bool lOn=false;float lgA=0,lgP=0; XOut xo[NXO]; Dly ld; Wide*w=0; float sp[7]={0,1,0,0,1,-144,1}; };
static Strip S[MAXS]; static Fx* F[MAXFX]; static double busL[MAXBUS][MAXB],busR[MAXBUS][MAXB]; static int order[MAXS],nOrder=0;
// Every index from outside is checked: a bad one is ignored instead of writing over memory
INL bool okF(int h){return h>0&&h<MAXFX&&F[h];} INL bool okS(int s){return (unsigned)s<MAXS;} INL bool okB(int b){return (unsigned)b<MAXBUS;} INL int inB(int b){return okB(b)?b:-1;}
static float inL[MAXS][MAXB],inR[MAXS][MAXB],outL[MAXB],outR[MAXB],kL[MAXB],kR[MAXB],tL[MAXB],tR[MAXB]; static float mtrs[MAXS*4]; static int badFx=-1; static bool autoOn=true;
#include "surround.h"
extern "C" void __wasm_call_ctors();
EX(init) void init(float sr){ __wasm_call_ctors(); SR=sr; }
EX(xmalloc) void* e_malloc(int n){return n<0?0:xalloc(n);} EX(xmfree) void e_free(void*p){xfree(p);}
EX(in_l) float* in_l(int s){return inL[okS(s)?s:0];} EX(in_r) float* in_r(int s){return inR[okS(s)?s:0];} EX(out_l) float* out_l(){return outL;} EX(out_r) float* out_r(){return outR;} EX(meters) float* meters(){return mtrs;}
EX(bus_l) double* bus_l(int b){return busL[okB(b)?b:0];} EX(bus_r) double* bus_r(int b){return busR[okB(b)?b:0];}
// effects
EX(fx_new) int fx_new(int type){ for(int i=1;i<MAXFX;i++) if(!F[i]){ F[i]=makeFx(type); return F[i]?i:0; } return 0; }
EX(fx_free) void fx_free(int h){ if(h<=0||h>=MAXFX||!F[h])return; for(int s=0;s<MAXS;s++)for(int i=0;i<NINS;i++){if(S[s].fx[i]==F[h])S[s].fx[i]=0; if(S[s].w)for(auto&f:S[s].w->fx[i])if(f==F[h])f=0;} delete (Pads*)F[h]->pads; delete F[h]->tap; delete F[h];F[h]=0; }
EX(fx_param) void fx_param(int h,int i,float v){ if(okF(h))F[h]->param(i,v); }
EX(fx_latency) int fx_latency(int h){ return okF(h)?F[h]->latency():0; }
EX(fx_reset) void fx_reset(int h){ if(okF(h))F[h]->reset(); }
EX(fx_event) void fx_event(int h,int t,int a,float b,int off){ if(okF(h))F[h]->event(t,a,b,off); }
EX(fx_data) void fx_data(int h,int slot,const float*p,int len,int ch){ if(okF(h))F[h]->data(slot,p,len,ch); }
EX(fx_gr) float fx_gr(int h){ return okF(h)?F[h]->gr:0; }
static int vlen; EX(fx_viz) float* fx_viz(int h){ vlen=0; return okF(h)?F[h]->viz(&vlen):0; } EX(fx_viz_len) int fx_viz_len(){return vlen;}
EX(fx_tap) void fx_tap(int h,int on){ if(!okF(h))return; if(on&&!F[h]->tap)F[h]->tap=new Tap(); else if(!on&&F[h]->tap){delete F[h]->tap;F[h]->tap=0;} }
EX(fx_tap_data) float* fx_tap_data(int h){ return okF(h)&&F[h]->tap?F[h]->tap->calc():0; }
EX(fx_process) void fx_process(int h,float*L,float*R,float*a,float*b,int n){ if(okF(h)&&n>0)F[h]->process(L,R,a,b,n); } // direct access for offline clip processing and tests
// graph
EX(strip_set) void strip_set(int s,int src,int idx,int out,int vca,int mono,int lat,int inDelay,int outDelay){ if(!okS(s))return; if((src==SRC_BUS||src==SRC_MASTER)&&!okB(idx))src=SRC_NONE; out=inB(out); if(!okS(vca))vca=-1; Strip&t=S[s]; if(!t.used){t.init=false;} t.used=true;t.src=src;t.idx=idx;t.out=out;t.vca=vca;t.mono=mono;t.lat=lat;t.in.set(inDelay);t.od.set(outDelay); }
EX(strip_fx) void strip_fx(int s,int i,int h,int byp,int sc){ if(!okS(s)||(unsigned)i>=NINS)return; sc=inB(sc); if(h>0&&!okF(h))h=0; S[s].fx[i]=h>0?F[h]:0; S[s].byp[i]=byp; S[s].sc[i]=sc; S[s].bd[i].set(h>0&&byp&&F[h]?F[h]->latency():0); }
EX(strip_send) void strip_send(int s,int i,int bus,int pre,int delay){ if(!okS(s)||(unsigned)i>=NSEND)return; bus=inB(bus); Send&x=S[s].s[i]; if(x.bus!=bus)x.init=false; x.bus=bus;x.pre=pre;x.dl.set(delay); }
static void lanesFree(Strip&t){ while(t.lanes){Lane*n=t.lanes->next;xfree(t.lanes->p);xfree(t.lanes);t.lanes=n;} }
static void modsFree(Strip&t);
EX(strip_free) void strip_free(int s){ if(!okS(s))return; Strip&t=S[s]; lanesFree(t); modsFree(t); t.used=false;t.init=false;t.vcaDb=0;t.vcaMute=false; for(int i=0;i<NINS;i++)t.fx[i]=0; for(int i=0;i<NSEND;i++){t.s[i].bus=-1;} t.nx=0;t.listen=0;t.lOn=false;t.lgA=t.lgP=0;delete t.w;t.w=0; for(int i=0;i<4;i++)t.mtr[i]=mtrs[s*4+i]=0; }
EX(order_set) void order_set(int*p,int n){ nOrder=0; for(int i=0;i<n&&nOrder<MAXS;i++)if(okS(p[i]))order[nOrder++]=p[i]; }
// targets: 0 vol dB,1 pan,2 mute,3 panR,4 solo-mute,5 width,6 trim dB,10+i send dB,20+i send mute,30+i send pan,40-46 surround x,y,z,divergence,centre,LFE dB,spread,1000+insert*100+param
static void setT(Strip&t,int k,float v){ if(k>=1000){int i=(k-1000)/100;if(i<NINS&&t.fx[i]){t.fx[i]->param((k-1000)%100,v);if(t.w)for(Fx*f:t.w->fx[i])if(f)f->param((k-1000)%100,v);}} else if(k>=30){if(k<40)t.s[k-30].pan=v;else if(k<47){t.sp[k-40]=v;if(t.w)t.w->dirty=true;}} else if(k>=20)t.s[k-20].mute=v; else if(k>=10)t.s[k-10].lev=v; else switch(k){case 0:t.vol=v;break;case 1:t.pan=v;break;case 2:t.mute=v;break;case 3:t.panR=v;break;case 4:t.smute=v;break;case 5:t.width=v;break;case 6:t.trim=v;} }
#include "mods.h"
EX(strip_param) void strip_param(int s,int k,float v){ if(okS(s)&&v==v)setB(S[s],k,v); }
EX(lanes_clear) void lanes_clear(int s){ if(okS(s))lanesFree(S[s]); }
// data: n pairs of (time,value,curve) doubles
EX(lane_add) void lane_add(int s,int target,double*d,int n){ if(n<=0||!okS(s))return; Lane*l=(Lane*)xalloc(sizeof(Lane)); if(!l)return; l->p=arr<Pt>(n); if(!l->p){xfree(l);return;}l->n=n;l->target=target; for(int i=0;i<n;i++){l->p[i].t=d[i*3];l->p[i].v=(float)d[i*3+1];l->p[i].c=(int)d[i*3+2];} l->next=S[s].lanes;S[s].lanes=l; }
EX(auto_enable) void auto_enable(int on){autoOn=on;}
static float laneAt(Lane*l,double t){ Pt*p=l->p;int n=l->n; if(t<p[0].t)return p[0].v; if(t>=p[n-1].t)return p[n-1].v; int c=l->cur; if(c>=n-1||p[c].t>t||t-p[c].t>1e6){int a=0,b=n-1;while(b-a>1){int m=(a+b)/2;if(p[m].t<=t)a=m;else b=m;}c=a;} while(c<n-2&&p[c+1].t<=t)c++; l->cur=c; Pt&A=p[c],&B=p[c+1]; if(A.c==1)return A.v; double x=B.t>A.t?(t-A.t)/(B.t-A.t):1; if(A.c==2)x=x*x*(3-2*x); else if(A.c==3)x=x*x; return A.v+(B.v-A.v)*(float)x; }
INL float pansin(float cyc){return (float)dsin((double)cyc*2*PI);}
INL void meter(Strip&t,const float*L,const float*R,int n){ float a=0,b=0,c=0,d=0; for(int i=0;i<n;i++){float x=fabs_(L[i]),y=fabs_(R[i]);a=x>a?x:a;b=y>b?y:b;c+=x*x;d+=y*y;} float k=fexp2(-n/(SR*0.05f)); float q=1-fexp2(-n/(SR*0.2f)); t.mtr[0]=tmax(a,t.mtr[0]*k);t.mtr[1]=tmax(b,t.mtr[1]*k);t.mtr[2]+=(c/n-t.mtr[2])*q;t.mtr[3]+=(d/n-t.mtr[3])*q; }
INL void doSend(Send&x,const float*L,const float*R,int n){ float g=x.mute>.5f?0:db2lin(x.lev),gl=g*(x.pan>0?1-x.pan:1),gr=g*(x.pan<0?1+x.pan:1); if(!x.init){x.gl.a=gl;x.gr.a=gr;x.init=true;} const float*l=L,*r=R; if(x.dl.d){x.dl.run(L,R,tL,tR,n);l=tL;r=tR;} float a=x.gl.a,b=x.gr.a,da=(gl-a)/n,db=(gr-b)/n; double*bl=busL[x.bus],*br=busR[x.bus]; if(a!=0||b!=0||gl!=0||gr!=0)for(int i=0;i<n;i++){a+=da;b+=db;bl[i]+=l[i]*a;br[i]+=r[i]*b;} x.gl.a=gl;x.gr.a=gr; }
EX(process) void process(double pos,int n,int playing){
  if(n<=0)return;
  if(n>MAXB)n=MAXB; for(int b=0;b<MAXBUS;b++){memset(busL[b],0,n*8);memset(busR[b],0,n*8);} if(nWide)for(int b=0;b<MAXBUS;b++)for(int k=2;k<busCh[b];k++)memset(busC(b,k),0,n*8); if(monOn){memset(lstL,0,n*4);memset(lstR,0,n*4);}
  double mt=playing?pos:freeT; freeT=mt+n; modT=mt;
  for(int o=0;o<nOrder;o++){ int si=order[o]; Strip&t=S[si]; if(!t.used)continue; double tp=pos-t.lat; float*L=inL[si],*R=inR[si]; if(t.w){wideStrip(t,si,tp,n,autoOn&&playing);continue;}
    // block-rate automation for inserts and sends
    bool ap=autoOn&&playing; if(ap)for(Lane*l=t.lanes;l;l=l->next)if(l->target>=6)setB(t,l->target,laneAt(l,tp+n)); if(t.mods){modsListen(t,si,n);modsRun(t,mt-t.lat+n,t.src==SRC_VCA?0:6,1<<30);}
    if(t.src==SRC_VCA){ if(ap)for(Lane*l=t.lanes;l;l=l->next)if(l->target<6)setB(t,l->target,laneAt(l,tp+n)); t.vcaDb=t.vol+(t.vca>=0?S[t.vca].vcaDb:0); t.vcaMute=t.mute>.5f||(t.vca>=0&&S[t.vca].vcaMute); continue; }
    if(t.src==SRC_BUS||t.src==SRC_MASTER){double*bl=busL[t.idx],*br=busR[t.idx];for(int i=0;i<n;i++){L[i]=(float)bl[i];R[i]=(float)br[i];}} else if(t.src==SRC_NONE){memset(L,0,n*4);memset(R,0,n*4);} else if(t.mono)memcpy(R,L,n*4);
    if(t.in.d)t.in.run(L,R,L,R,n); if(t.trim!=0){float g=db2lin(t.trim);for(int i=0;i<n;i++){L[i]*=g;R[i]*=g;}}
    for(int i=0;i<NINS;i++){ Fx*f=t.fx[i]; if(!f)continue; if(t.byp[i]){ if(t.bd[i].d)t.bd[i].run(L,R,L,R,n); continue; }
      const float*a=0,*b=0; if(t.sc[i]>=0){double*bl=busL[t.sc[i]],*br=busR[t.sc[i]];for(int j=0;j<n;j++){kL[j]=(float)bl[j];kR[j]=(float)br[j];}a=kL;b=kR;}
      if(f->tap)f->tap->in(L,R,n); f->process(L,R,a,b,n); if(f->tap)f->tap->out(L,R,n); if(f->pads)padOut(f,n);
      float sum=0;for(int j=0;j<n;j++)sum+=L[j]*0.f+R[j]*0.f; if(sum!=0||sum!=sum){memset(L,0,n*4);memset(R,0,n*4);f->reset();for(int h=1;h<MAXFX;h++)if(F[h]==f){badFx=h;break;}} }
    for(int i=0;i<NSEND;i++)if(t.s[i].bus>=0&&t.s[i].pre)doSend(t.s[i],L,R,n); if(t.lOn)listenTap(t,L,R,n,2);
    // fader, mute and pan in 32-sample ramps
    float vd=t.vca>=0?S[t.vca].vcaDb:0; bool vm=t.vca>=0&&S[t.vca].vcaMute;
    static float cll,clr,crl,crr; struct G4{float a,b,c,d;}; static G4 last[MAXS]; G4&pv=last[si];
    for(int q=0;q<n;q+=STEP){ int m=tmin((int)STEP,n-q); if(ap)for(Lane*l=t.lanes;l;l=l->next)if(l->target<6)setB(t,l->target,laneAt(l,tp+q+m)); if(t.mods)modsRun(t,mt-t.lat+q+m,0,6);
      bool mu=t.mute>.5f||t.smute>.5f||vm; float g=mu?0:db2lin(t.vol+vd);
      if(t.mono){float a=(clampv(t.pan,-1.f,1.f)+1)*.125f;cll=g*pansin(.25f-a);clr=0;crl=0;crr=g*pansin(a);if(lawE!=1){cll=g*lawG(.25f-a);crr=g*lawG(a);}} else {float a=(clampv(t.pan,-1.f,1.f)+1)*.125f,b=(clampv(t.panR,-1.f,1.f)+1)*.125f;cll=g*pansin(.25f-a);clr=g*pansin(a);crl=g*pansin(.25f-b);crr=g*pansin(b);if(lawE!=1){cll=g*lawG(.25f-a);clr=g*lawG(a);crl=g*lawG(.25f-b);crr=g*lawG(b);}}
      if(!t.init){pv={cll,clr,crl,crr};t.init=true;} float k=1.f/m,da=(cll-pv.a)*k,db=(clr-pv.b)*k,dc=(crl-pv.c)*k,dd=(crr-pv.d)*k; float a=pv.a,b=pv.b,c=pv.c,d=pv.d;
      for(int i=q;i<q+m;i++){a+=da;b+=db;c+=dc;d+=dd;float x=L[i],y=R[i];L[i]=x*a+y*c;R[i]=x*b+y*d;} pv={cll,clr,crl,crr}; }
    meter(t,L,R,n); for(int i=0;i<4;i++)mtrs[si*4+i]=i<2?t.mtr[i]:fsqrt(t.mtr[i]);
    for(int i=0;i<NSEND;i++)if(t.s[i].bus>=0&&!t.s[i].pre)doSend(t.s[i],L,R,n); if(t.lOn)listenTap(t,L,R,n,1); for(int i=0;i<t.nx;i++)addOut(t.xo[i],L,R,n);
    if(t.src==SRC_MASTER){double*bl=busL[t.idx],*br=busR[t.idx];for(int i=0;i<n;i++){bl[i]=L[i];br[i]=R[i];}}
    else if(t.out>=0){ if(t.od.d)t.od.run(L,R,L,R,n); double*bl=busL[t.out],*br=busR[t.out]; for(int i=0;i<n;i++){bl[i]+=L[i];br[i]+=R[i];} } }
  for(int i=0;i<n;i++){outL[i]=(float)busL[0][i];outR[i]=(float)busR[0][i];} if(busCh[0]>2)foldBus(0,foldM,n); if(monOn)monitor(n); }
EX(bad_fx) int bad_fx(){int b=badFx;badFx=-1;return b;}
EX(reset_all) void reset_all(){ for(auto&t:S)for(Mod*m=t.mods;m;m=m->next)m->y=0; for(int h=1;h<MAXFX;h++)if(F[h])F[h]->reset(); for(int s=0;s<MAXS;s++){Strip&t=S[s];t.init=false; if(t.w)t.w->clear(); Dly*ds[3]={&t.in,&t.od,&t.ld}; for(int i=0;i<t.nx;i++)dclr(t.xo[i].dl); for(Dly*d:ds)if(d->l){memset(d->l,0,(d->m+1)*4);memset(d->r,0,(d->m+1)*4);} for(int i=0;i<NSEND;i++){Dly&d=t.s[i].dl;t.s[i].init=false;if(d.l){memset(d.l,0,(d.m+1)*4);memset(d.r,0,(d.m+1)*4);}} for(Lane*a=t.lanes;a;a=a->next)a->cur=0;} for(int h=1;h<MAXFX;h++)if(F[h]&&F[h]->pads)for(Dly&d:((Pads*)F[h]->pads)->d)dclr(d); dclr(monD); bin.clear(); }
