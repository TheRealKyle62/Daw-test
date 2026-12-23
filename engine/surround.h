// Buses wider than stereo, surround panning, instrument part outputs and the monitor path. Included by engine.cpp.
// Stereo strips never come through here: a strip gets a Wide only when it plays from or into a bus with more than two channels.
#pragma once
enum{MAXCH=12,NGRP=6,NSPK=14}; enum{SL,SR_,SC,SLFE,SLs,SRs,SLss,SRss,SLrs,SRrs,STfl,STfr,STbl,STbr}; // must match SPK in src/audio/surround.ts
static const int fmtN[7]={2,3,4,6,8,10,12}; static const signed char fmtS[7][MAXCH]={{0,1},{0,1,2},{0,1,4,5},{0,1,2,3,4,5},{0,1,2,3,8,9,6,7},{0,1,2,3,4,5,10,11,12,13},{0,1,2,3,8,9,6,7,10,11,12,13}};
static double*busX[MAXBUS]; static int busCh[MAXBUS],busFm[MAXBUS],nWide=0; INL double*busC(int b,int k){return k==0?busL[b]:k==1?busR[b]:busX[b]+(k-2)*MAXB;} INL int busN(int b){return busCh[b]>2?busCh[b]:2;}
static float lawE=1; INL float pansin(float cyc); static float lawG(float cyc){double v=dsin((double)cyc*2*PI);return v<1e-9?0:lawE==2?(float)(v*v):(float)dpow(v,lawE);}
static void dclr(Dly&d){if(d.l){memset(d.l,0,(d.m+1)*4);memset(d.r,0,(d.m+1)*4);}} static void dfree(Dly&d){xfree(d.l);xfree(d.r);d=Dly();}
struct Wide{ int ifm=0,ofm=0; bool pan=false,init=false,dirty=true; Fx*fx[NINS][NGRP-1]={}; Dly bd[NINS][NGRP-1],in[5],rd[NSEND+1+NXO][6]; float mx[NSEND+1+NXO][MAXCH*MAXCH]={},lm[2*MAXCH]={},g[2][MAXCH]={},P[2][MAXCH]={},mtr[2*MAXCH]={},x[MAXCH-2][MAXB]={};
  template<class T> void each(T f){for(auto&a:bd)for(Dly&d:a)f(d);for(Dly&d:in)f(d);for(auto&a:rd)for(Dly&d:a)f(d);} void clear(){init=false;each(dclr);} ~Wide(){each(dfree);} };
// ---- surround panner. Same maths as panGains() in src/audio/surround.ts.
INL void split(double u,double&a,double&b){ if(u<=0){a=1;b=0;}else if(u>=1){a=0;b=1;}else{a=dcos(u*PI/2);b=dsin(u*PI/2);a*=a;b*=b;} }
static void panCalc(int fm,const float*sp,double x,float*out){ double w[NSPK]={},pb=1,pt=0,a,b; bool top=fm>=5,ctr=fm!=0&&fm!=2,side=fm==4||fm==6,rear=fm!=0&&fm!=1; x=clampv(x,-1.,1.); double y=clampv((double)sp[1],-1.,1.),kc=ctr?clampv((double)sp[4],0.,1.):0,dv=clampv((double)sp[3],0.,1.); if(top)split(clampv((double)sp[2],0.,1.),pb,pt);
  auto row=[&](int l,int r,double g,bool front){ if(g==0)return; double p,q,k=front?kc:0; split((x+1)/2,p,q); w[l]+=g*p*(1-k);w[r]+=g*q*(1-k); if(k>0){ split(x<0?x+1:x,p,q); if(x<0){w[l]+=g*k*p;w[SC]+=g*k*q;}else{w[SC]+=g*k*p;w[r]+=g*k*q;} } };
  if(side){ if(y>=0){split(1-y,a,b);row(SL,SR_,pb*a,true);row(SLss,SRss,pb*b,false);}else{split(-y,a,b);row(SLss,SRss,pb*a,false);row(SLrs,SRrs,pb*b,false);} } else if(rear){split((1-y)/2,a,b);row(SL,SR_,pb*a,true);row(SLs,SRs,pb*b,false);} else row(SL,SR_,pb,true);
  if(pt>0){split(.5-y,a,b);row(STfl,STfr,pt*a,false);row(STbl,STbr,pt*b,false);} int n=fmtN[fm],bed=0; for(int i=0;i<n;i++)if(fmtS[fm][i]<STfl&&fmtS[fm][i]!=SLFE)bed++;
  for(int i=0;i<n;i++){int s=fmtS[fm][i];double v=w[s];if(dv>0)v=v*(1-dv)+dv*(s>=STfl?pt/4:pb/bed);out[i]=s==SLFE?db2lin(sp[5]):(float)dsqrt(v);} }
// ---- routing out of a wide strip through a channel matrix. r = 0-9 sends, 10 main output, 11+ extra outputs
static void routeW(Wide&w,int r,float**c,int nc,int bus,float gl0,float gl1,float gr0,float gr1,int n){ int nd=busN(bus); static float o[MAXCH][MAXB]; const float*m=w.mx[r];
  for(int k=0;k<nd;k++){ bool any=false; for(int j=0;j<nc;j++){float g=m[k*nc+j];if(g==0)continue;if(!any){for(int i=0;i<n;i++)o[k][i]=c[j][i]*g;any=true;}else for(int i=0;i<n;i++)o[k][i]+=c[j][i]*g;} if(!any)memset(o[k],0,n*4); }
  if(nd&1)memset(o[nd],0,n*4); for(int k=0;k<nd;k+=2)if(w.rd[r][k/2].d)w.rd[r][k/2].run(o[k],o[k+1],o[k],o[k+1],n);
  for(int k=0;k<nd;k++){ int s=fmtS[busCh[bus]>2?busFm[bus]:0][k]; bool mid=s==SC||s==SLFE; float a,b; if(mid){a=tmax(gl0,gr0);b=tmax(gl1,gr1);}else if(s&1){a=gr0;b=gr1;}else{a=gl0;b=gl1;} if(a==0&&b==0)continue; double*d=busC(bus,k); if(a==1&&b==1){for(int i=0;i<n;i++)d[i]+=o[k][i];continue;} float da=(b-a)/n; for(int i=0;i<n;i++){a+=da;d[i]+=o[k][i]*a;} } }
static void sendW(Strip&t,int i,float**c,int nc,int n){ Send&x=t.s[i]; float g=x.mute>.5f?0:db2lin(x.lev),gl=g*(x.pan>0?1-x.pan:1),gr=g*(x.pan<0?1+x.pan:1); if(!x.init){x.gl.a=gl;x.gr.a=gr;x.init=true;} routeW(*t.w,i,c,nc,x.bus,x.gl.a,gl,x.gr.a,gr,n); x.gl.a=gl;x.gr.a=gr; }
// ---- parts of an instrument (drum pads) with their own bus
struct Pads{int bus[NPAD];Dly d[NPAD]; Pads(){for(int&b:bus)b=-1;} ~Pads(){for(Dly&q:d)dfree(q);}};
static void padOut(Fx*f,int n){ Pads&p=*(Pads*)f->pads; for(int k=0;k<NPAD;k++){ if(p.bus[k]<0)continue; float*l=f->padBuf(k);if(!l)continue;float*r=l+MAXB; float q=0;for(int i=0;i<n;i++)q+=l[i]*0.f+r[i]*0.f;if(q!=0||q!=q)continue; if(p.d[k].d)p.d[k].run(l,r,l,r,n); double*bl=busL[p.bus[k]],*br=busR[p.bus[k]];for(int i=0;i<n;i++){bl[i]+=l[i];br[i]+=r[i];} } }
static void addOut(XOut&x,const float*L,const float*R,int n){ static float a[MAXB],b[MAXB]; const float*l=L,*r=R; if(x.dl.d){x.dl.run(L,R,a,b,n);l=a;r=b;} double*bl=busL[x.bus],*br=busR[x.bus];for(int i=0;i<n;i++){bl[i]+=l[i];br[i]+=r[i];} }
// ---- monitor path: listen (AFL/PFL), another bus on the speakers, and binaural. Off unless the live player turns it on, so renders never contain it.
static bool monOn=false; static int monMode=0,monSrc=0,monCur=0,nListen=0; static float monG=1,foldM[2*MAXCH],srcM[2*MAXCH],lstL[MAXB],lstR[MAXB]; static Dly monD;
static void listenTap(Strip&t,const float*L,const float*R,int n,int point){ float&g=point==1?t.lgA:t.lgP,to=t.listen==point?1:0; if(g==0&&to==0){if(!t.listen&&t.lgA==0&&t.lgP==0)t.lOn=false;return;} static float a[MAXB],b[MAXB]; if(t.ld.d){t.ld.run(L,R,a,b,n);L=a;R=b;} float d=(to-g)/n,q=g;for(int i=0;i<n;i++){q+=d;lstL[i]+=L[i]*q;lstR[i]+=R[i]*q;} g=to; }
static void foldBus(int b,const float*m,int n){ int nc=busN(b); memset(outL,0,n*4);memset(outR,0,n*4); for(int k=0;k<nc;k++){const double*d=busC(b,k);float gl=m[k],gr=m[MAXCH+k];if(gl!=0)for(int i=0;i<n;i++)outL[i]+=(float)d[i]*gl;if(gr!=0)for(int i=0;i<n;i++)outR[i]+=(float)d[i]*gr;} }
// Generic head: a rigid sphere for time and level between the ears (Woodworth delay, Brown and Duda's one-pole head shadow),
// a few short echoes for the outer ear, and a gentle treble loss for sound from behind. Calculated here, no measured data.
struct Bin{ struct Ear{int d=0,e[5]={};float b0=1,b1=0,a1=0,x1=0,y1=0,rl=0,rz=0,ra=1;}; struct Sp{Ear e[2];}; Sp s[NSPK]; float*line[NSPK]={};int w=0; bool ready=false;
  void init(){ if(ready)return; ready=true; static const float az[NSPK]={30,-30,0,0,110,-110,90,-90,135,-135,45,-45,135,-135},el[NSPK]={0,0,0,0,0,0,0,0,0,0,45,45,45,45}; const double A=.0875,C=343,A5[5]={1,5,5,5,5},B5[5]={2,4,7,11,13},D5[5]={1,.5,.5,.5,.5};
    for(int k=0;k<NSPK;k++){ line[k]=arr<float>(1024); double a=az[k]*PI/180,e=el[k]*PI/180,front=dcos(a)*dcos(e),left=dsin(a)*dcos(e); for(int q=0;q<2;q++){ Ear&r=s[k].e[q]; double c=q?-left:left,th=PI/2-datan(c/dsqrt(tmax(1e-12,1-c*c))),T=(th<PI/2?-A/C*c:A/C*(th-PI/2))+A/C; r.d=(int)(T*SR+.5);
        double al=1.05+.95*dcos(th/(150*PI/180)*PI),K=2*SR*A/(2*C); r.b0=(float)((1+al*K)/(1+K));r.b1=(float)((1-al*K)/(1+K));r.a1=(float)((1-K)/(1+K)); double lat=PI/2-th,pol=e+(front<0?PI/2:0); for(int j=0;j<5;j++)r.e[j]=(int)((A5[j]*dcos(lat/2)*dsin(D5[j]*(PI/2-pol))+B5[j])*SR/44100+.5);
        r.rl=front<0?(float)(-.45*-front*1):0;r.ra=(float)(1-dexp(-2*PI*4500/SR)); } } }
  void clear(){for(int k=0;k<NSPK;k++){if(line[k])memset(line[k],0,4096);for(Ear&r:s[k].e)r.x1=r.y1=r.rz=0;}}
  void run(int b,float lfe,int n){ static const float rho[5]={.25f,-.5f,.25f,-.125f,.125f}; int nc=busN(b); memset(outL,0,n*4);memset(outR,0,n*4); for(int k=0;k<nc;k++){ int sp=fmtS[busFm[b]][k]; const double*in=busC(b,k); if(sp==SLFE){ if(lfe!=0)for(int i=0;i<n;i++){outL[i]+=(float)in[i]*lfe;outR[i]+=(float)in[i]*lfe;} continue; } float*l=line[sp]; for(int i=0;i<n;i++)l[(w+i)&1023]=(float)in[i];
      for(int q=0;q<2;q++){ Ear&r=s[sp].e[q]; float*o=q?outR:outL; for(int i=0;i<n;i++){ int p=w+i-r.d; float x=l[p&1023];for(int j=0;j<5;j++)x+=rho[j]*l[(p-r.e[j])&1023]; float y=r.b0*x+r.b1*r.x1-r.a1*r.y1; r.x1=x;r.y1=y; r.rz+=(y-r.rz)*r.ra; o[i]+=(y+(y-r.rz)*r.rl)*.70710678f; } } } w=(w+n)&1023; } };
static Bin bin;
static void monitor(int n){ int want=nListen?3:monSrc>0?2:monMode==1&&busCh[0]>2?1:0; // each change dips for one block so nothing clicks
  if(monCur==3){memcpy(outL,lstL,n*4);memcpy(outR,lstR,n*4);} else if(monCur==2){foldBus(monSrc,srcM,n);if(monD.d)monD.run(outL,outR,outL,outR,n);} else if(monCur==1)bin.run(0,foldM[3],n);
  float to=want==monCur?1:0,g=monG; if(g!=1||to!=1){float d=(to-g)/n;for(int i=0;i<n;i++){g+=d;outL[i]*=g;outR[i]*=g;}monG=to;if(to==0)monCur=want;} if(!want&&!monCur&&monG==1){monOn=false;for(int s=0;s<MAXS;s++)if(S[s].lOn)monOn=true;} }
// ---- a strip that plays from or into a wide bus
static float laneAt(Lane*l,double t); static void setB(Strip&t,int k,float v); static void modsRun(Strip&t,double tm,int lo,int hi); static void modsListen(Strip&t,int si,int n); static double modT=0;
static void wideStrip(Strip&t,int si,double tp,int n,bool ap){ Wide&w=*t.w; int ni=fmtN[w.ifm],no=fmtN[w.ofm]; float*c[MAXCH]={inL[si],inR[si]}; for(int k=2;k<MAXCH;k++)c[k]=w.x[k-2]; auto pos=[](int k){return k>=40&&k<47;};
  if(ap)for(Lane*l=t.lanes;l;l=l->next)if(l->target>=6&&!pos(l->target))setB(t,l->target,laneAt(l,tp+n)); if(t.mods){modsListen(t,si,n);modsRun(t,modT-t.lat+n,6,40);modsRun(t,modT-t.lat+n,47,1<<30);}
  if(t.src==SRC_BUS||t.src==SRC_MASTER){for(int k=0;k<ni;k++){const double*b=busC(t.idx,k);for(int i=0;i<n;i++)c[k][i]=(float)b[i];}} else if(t.src==SRC_NONE){memset(c[0],0,n*4);memset(c[1],0,n*4);} else if(t.mono)memcpy(c[1],c[0],n*4); if(ni&1)memset(c[ni],0,n*4);
  if(t.in.d)t.in.run(c[0],c[1],c[0],c[1],n); for(int k=2;k<ni;k+=2)if(w.in[k/2-1].d)w.in[k/2-1].run(c[k],c[k+1],c[k],c[k+1],n); if(t.trim!=0){float g=db2lin(t.trim);for(int k=0;k<ni;k++)for(int i=0;i<n;i++)c[k][i]*=g;}
  static float tm[MAXB];
  for(int i=0;i<NINS;i++){ Fx*f=t.fx[i]; if(!f)continue; const float*a=0,*b=0; if(t.sc[i]>=0){double*bl=busL[t.sc[i]],*br=busR[t.sc[i]];for(int j=0;j<n;j++){kL[j]=(float)bl[j];kR[j]=(float)br[j];}a=kL;b=kR;}
    for(int k=0,g=0;k<ni;g++){ int s=fmtS[w.ifm][k]; bool one=s==SC||s==SLFE; float*l=c[k],*r=one?tm:c[k+1]; k+=one?1:2; if(one)memcpy(tm,l,n*4); Fx*q=g?w.fx[i][g-1]:f; Dly&d=g?w.bd[i][g-1]:t.bd[i]; if(t.byp[i]||!q){if(d.d)d.run(l,r,l,r,n);continue;}
      q->process(l,r,a,b,n); if(!g&&q->pads)padOut(q,n); float sum=0;for(int j=0;j<n;j++)sum+=l[j]*0.f+r[j]*0.f; if(sum!=0||sum!=sum){memset(l,0,n*4);memset(r,0,n*4);q->reset();for(int h=1;h<MAXFX;h++)if(F[h]==f){badFx=h;break;}} } }
  for(int i=0;i<NSEND;i++)if(t.s[i].bus>=0&&t.s[i].pre)sendW(t,i,c,ni,n);
  static float la[MAXB],lb[MAXB]; auto tap=[&](int nc,int point){memset(la,0,n*4);memset(lb,0,n*4);for(int k=0;k<nc;k++){float p=w.lm[k],q=w.lm[MAXCH+k];if(p!=0)for(int i=0;i<n;i++)la[i]+=c[k][i]*p;if(q!=0)for(int i=0;i<n;i++)lb[i]+=c[k][i]*q;}listenTap(t,la,lb,n,point);}; if(t.lOn)tap(ni,2);
  float vd=t.vca>=0?S[t.vca].vcaDb:0; bool vm=t.vca>=0&&S[t.vca].vcaMute; static float s0[MAXB],s1[MAXB]; int ns=t.mono?1:2; if(w.pan){ if(ns==1)for(int i=0;i<n;i++)s0[i]=(c[0][i]+c[1][i])*.5f;/* a mono track is one point, even after a stereo effect */ else{memcpy(s0,c[0],n*4);memcpy(s1,c[1],n*4);} }
  for(int q=0;q<n;q+=STEP){ int m=tmin((int)STEP,n-q); if(ap)for(Lane*l=t.lanes;l;l=l->next)if(l->target<6||pos(l->target))setB(t,l->target,laneAt(l,tp+q+m)); if(t.mods){modsRun(t,modT-t.lat+q+m,0,6);modsRun(t,modT-t.lat+q+m,40,47);} bool mu=t.mute>.5f||t.smute>.5f||vm; float g=mu?0:db2lin(t.vol+vd),kk=1.f/m;
    if(w.pan){ if(w.dirty){w.dirty=false; if(ns==1)panCalc(w.ofm,t.sp,t.sp[0],w.P[0]);else{panCalc(w.ofm,t.sp,t.sp[0]-t.sp[6],w.P[0]);panCalc(w.ofm,t.sp,t.sp[0]+t.sp[6],w.P[1]);for(int k=0;k<no;k++)if(fmtS[w.ofm][k]==SLFE){w.P[0][k]*=.5f;w.P[1][k]*=.5f;}} }
      for(int k=0;k<no;k++){ float a1=g*w.P[0][k],b1=ns>1?g*w.P[1][k]:0; if(!w.init){w.g[0][k]=a1;w.g[1][k]=b1;} float a=w.g[0][k],b=w.g[1][k],da=(a1-a)*kk,db=(b1-b)*kk; float*o=c[k]; if(ns>1)for(int i=q;i<q+m;i++){a+=da;b+=db;o[i]=s0[i]*a+s1[i]*b;}else for(int i=q;i<q+m;i++){a+=da;o[i]=s0[i]*a;} w.g[0][k]=a1;w.g[1][k]=b1; } }
    else { if(!w.init)w.g[0][0]=g; float a0=w.g[0][0],da=(g-a0)*kk; for(int k=0;k<no;k++){float a=a0;for(int i=q;i<q+m;i++){a+=da;c[k][i]*=a;}} w.g[0][0]=g; }
    w.init=true; }
  float k1=fexp2(-n/(SR*0.05f)),k2=1-fexp2(-n/(SR*0.2f)); for(int k=0;k<no;k++){float a=0,b=0;for(int i=0;i<n;i++){float x=fabs_(c[k][i]);a=x>a?x:a;b+=x*x;}w.mtr[k]=tmax(a,w.mtr[k]*k1);float r=w.mtr[MAXCH+k];r*=r;r+=(b/n-r)*k2;w.mtr[MAXCH+k]=fsqrt(r);} for(int i=0;i<2;i++){mtrs[si*4+i]=w.mtr[i];mtrs[si*4+2+i]=w.mtr[MAXCH+i];}
  for(int i=0;i<NSEND;i++)if(t.s[i].bus>=0&&!t.s[i].pre)sendW(t,i,c,no,n); if(t.lOn)tap(no,1);
  if(t.src==SRC_MASTER){for(int k=0;k<no;k++){double*b=busC(t.idx,k);for(int i=0;i<n;i++)b[i]=c[k][i];}} else { if(t.out>=0)routeW(w,NSEND,c,no,t.out,1,1,1,1,n); for(int i=0;i<t.nx;i++)routeW(w,NSEND+1+i,c,no,t.xo[i].bus,1,1,1,1,n); } }
// ---- setup calls
EX(bus_fmt) void bus_fmt(int b,int fm){ if(!okB(b))return; if((unsigned)fm>=sizeof(fmtN)/sizeof(fmtN[0]))fm=0; int n=fmtN[fm]; busFm[b]=fm; if(n>2&&!busX[b])busX[b]=arr<double>((MAXCH-2)*MAXB); if(n<=2){xfree(busX[b]);busX[b]=0;} busCh[b]=n; nWide=0;for(int i=0;i<MAXBUS;i++)if(busCh[i]>2)nWide++; } EX(bus_c) double* bus_c(int b,int k){return busC(b,k);}
EX(strip_wide) void strip_wide(int s,int on,int ifm,int ofm,int pan,int inDelay){ if(!okS(s))return; Strip&t=S[s]; if(!on){delete t.w;t.w=0;return;} if(!t.w)t.w=new Wide(); Wide&w=*t.w; if(w.ifm!=ifm||w.ofm!=ofm||w.pan!=(bool)pan){w.init=false;w.dirty=true;} w.ifm=ifm;w.ofm=ofm;w.pan=pan; for(int k=0;k<5;k++)w.in[k].set(k*2+2<fmtN[ifm]?inDelay:0); }
EX(strip_x) float* strip_x(int s,int k){ if(!okS(s)||(unsigned)k>=MAXCH)return 0; return k==0?inL[s]:k==1?inR[s]:S[s].w?S[s].w->x[k-2]:0; } EX(wmeters) float* wmeters(int s){return okS(s)&&S[s].w?S[s].w->mtr:0;}
EX(strip_wfx) void strip_wfx(int s,int i,int g,int h){ if(!okS(s)||(unsigned)i>=NINS||(unsigned)g>=6)return; if(h>0&&!okF(h))h=0; Strip&t=S[s]; if(!t.w)return; Wide&w=*t.w; w.fx[i][g]=h>0?F[h]:0; w.bd[i][g].set(t.fx[i]&&(t.byp[i]||h<=0)?t.fx[i]->latency():0); }
EX(strip_route) float* strip_route(int s,int r,int delay,int nd){ if(!okS(s)||r<0)return 0; Wide*w=S[s].w; if(!w)return 0; for(int k=0;k<6;k++)w->rd[r][k].set(k*2<nd?delay:0); return w->mx[r]; }
EX(strip_outs) void strip_outs(int s,int i,int bus,int delay,int n){ if(!okS(s))return; bus=inB(bus); n=clampv(n,0,(int)NXO); Strip&t=S[s]; t.nx=n; if(i<n){t.xo[i].bus=bus;t.xo[i].dl.set(delay);} }
EX(pad_out) void pad_out(int h,int k,int bus,int delay){ Fx*f=okF(h)?F[h]:0; if(!f||(unsigned)k>=NPAD)return; bus=inB(bus); Pads*p=(Pads*)f->pads; if(!p){if(bus<0)return;f->pads=p=new Pads();} p->bus[k]=bus;p->d[k].set(bus<0?0:delay);f->padOn(k,bus>=0); bool any=false;for(int b:p->bus)any|=b>=0;if(!any){delete p;f->pads=0;} }
EX(pan_law) void pan_law(float e){lawE=e;}
EX(fold_ptr) float* fold_ptr(int src){return src?srcM:foldM;}
EX(mon_set) void mon_set(int mode,int src,int delay){ monMode=mode;monSrc=src;monD.set(delay); if(mode==1)bin.init(); monOn=true; }
EX(mon_listen) float* mon_listen(int s,int mode,int delay){ if(!okS(s))return 0; Strip&t=S[s]; t.listen=mode; if(mode){t.lOn=true;t.ld.set(delay);monOn=true;} nListen=0;for(int i=0;i<MAXS;i++)if(S[i].used&&S[i].listen)nListen++; return t.w?t.w->lm:0; }
