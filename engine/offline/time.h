// Onsets, time stretching and pitch shifting.
#pragma once
#include "util.h"
// Onset positions in samples. Spectral flux finds them, a 0.5 ms energy envelope places them.
static int findOnsets(const float*x,int n,float sr,float sens,int*out,int max,float*strength){
  const int N=1024,H=256; int F=n/H+1; if(n<64)return 0; FFT f;f.init(N);float*w=hann(N),*re=arr<float>(N),*im=arr<float>(N),*pm=arr<float>(N/2),*fx=arr<float>(F+1);
  for(int k=0;k<F;k++){ int c=k*H; for(int i=0;i<N;i++){int j=c-N/2+i;if(j>=n)j=2*n-2-j;re[i]=at(x,n,j)*w[i];im[i]=0;} f.run(re,im); float s=0; for(int b=2;b<N/2;b++){float m=lin2db(fsqrt(re[b]*re[b]+im[b]*im[b])+3e-3f)+50; float d=m-pm[b]; if(k&&d>0)s+=d; pm[b]=m;} fx[k]=s/(N/2); }
  int cnt=0,last=-1000000; float lo=(1.02f-sens)*3.2f; int mind=(int)(0.045f*sr);
  // sound starting straight away counts as an onset at 0
  float*sorted=arr<float>(64);
  for(int k=1;k<F&&cnt<max;k++){ int a=tmax(0,k-24),b=tmin(F,k+24),m=0; bool pk=true; for(int j=tmax(0,k-3);j<=tmin(F-1,k+3);j++)if(fx[j]>fx[k]||(fx[j]==fx[k]&&j<k))pk=false; if(!pk)continue; for(int j=a;j<b;j++)sorted[m++]=fx[j]; sortv(sorted,m); float med=sorted[m/2]; if(fx[k]<med*1.6f+lo)continue;
    int c=k*H,A=tmax(0,c-N/2-128),B=tmin(n,c+N/2+128),q=tmax(8,(int)(sr*0.0005f)); if(B-A<4*q)continue; float best=0;int bi=c;
    for(int i=A+q*4;i+q*2<B;i+=q/2){ float e0=0,e1=0; for(int j=0;j<q*4;j++)e0+=x[i-1-j]*x[i-1-j]; for(int j=0;j<q*2;j++)e1+=x[i+j]*x[i+j]; e0/=q*4;e1/=q*2; float r=e1/(e0+1e-7f)*fsqrt(e1); if(e1>best*0+1e-9f&&r>best){best=r;bi=i;} }
    float pk1=0; for(int j=bi;j<tmin(n,bi+q*4);j++)pk1=tmax(pk1,fabs_(x[j])); float bg=0; for(int j=tmax(0,bi-q*5);j<bi-q;j++)bg=tmax(bg,fabs_(x[j])); float th=tmax(pk1*0.08f,bg*1.15f); int o=tmax(0,bi-q); while(o<bi+q*3&&o<n-1&&fabs_(x[o])<th)o++;
    { int W=(int)(sr*0.022f); float e0=1e-7f,e1=1e-7f; for(int j=1;j<=W;j++)if(o-j>=0)e0+=x[o-j]*x[o-j]; for(int j=0;j<W&&o+j<n;j++)e1+=x[o+j]*x[o+j]; if(e1<e0*1.35f&&fx[k]<med*2.5f+lo*2.2f)continue; } // steady buzz isn't an attack
    if(n-o<(int)(sr*.02f))continue; if(o-last<mind){continue;} last=o; if(strength)strength[cnt]=fx[k]; out[cnt++]=o; }
  xfree(w);xfree(re);xfree(im);xfree(pm);xfree(fx);xfree(sorted); return cnt; }
// True-envelope estimate of a magnitude spectrum in natural log, by repeated cepstral smoothing.
struct Env{ FFT f;int n=0,ord=0,use=0; float*a=0,*b=0,*t=0; void init(int N,int o){f.init(N);n=N;ord=o;a=arr<float>(N);b=arr<float>(N);t=arr<float>(N/2+1);} ~Env(){xfree(a);xfree(b);xfree(t);}
  void run(const float*mag,float*env){ int h=n/2; float pk=1e-9f; for(int i=0;i<=h;i++)pk=tmax(pk,mag[i]); float fl=pk*1e-4f; for(int i=0;i<=h;i++){t[i]=(float)(0.69314718f*flog2(tmax(mag[i],fl)));env[i]=-100;} for(int it=0;it<8;it++){ for(int i=0;i<=h;i++){a[i]=tmax(t[i],env[i]);if(i&&i<h)a[n-i]=a[i];} memset(b,0,n*4); f.run(a,b); if(!it){ // smoothing follows the pitch: half the period found in the cepstrum
    int lo=(int)(ord*.6f),hi=tmin(h-1,ord*8),b0=lo;float m=0;for(int i=lo;i<=hi;i++){m+=fabs_(a[i]);if(a[i]>a[b0])b0=i;}m/=hi-lo+1; use=a[b0]>m*4?clampv(b0/2,(int)(ord*.6f),(int)(ord*3.5f)):ord; } int ord=use; for(int i=0;i<n;i++){int q=i<=h?i:n-i; float w=q>ord?0:0.5f+0.5f*(float)dcos(PI*q/(ord+1)); a[i]*=w;b[i]*=w;} f.inv(a,b); for(int i=0;i<=h;i++)env[i]=a[i]; } } };
struct PV{ int N,H,ch; FFT f; float*w; float*re[2],*im[2],*xr[2],*xi[2],*br[2],*bi[2],*pr[2],*pi_[2],*mag,*rr,*ri,*qr,*qi; Env env; float fr=0,*ev=0,*g=0; bool form=false;
  void init(int n,int c,float ratio,float formant,bool keep,float sr){ N=n;H=n/8;ch=c;f.init(n);w=hann(n);for(int k=0;k<c;k++){re[k]=arr<float>(n);im[k]=arr<float>(n);xr[k]=arr<float>(n);xi[k]=arr<float>(n);br[k]=arr<float>(n);bi[k]=arr<float>(n);pr[k]=arr<float>(n);pi_[k]=arr<float>(n);} mag=arr<float>(n);rr=arr<float>(n);ri=arr<float>(n);qr=arr<float>(n);qi=arr<float>(n); form=keep||formant!=1; fr=(keep?ratio:1.f)/formant; if(form){env.init(n,(int)(sr*0.0017f));ev=arr<float>(n);g=arr<float>(n);} }
  void end(){xfree(w);for(int k=0;k<ch;k++){xfree(re[k]);xfree(im[k]);xfree(xr[k]);xfree(xi[k]);xfree(br[k]);xfree(bi[k]);xfree(pr[k]);xfree(pi_[k]);}xfree(mag);xfree(rr);xfree(ri);xfree(qr);xfree(qi);xfree(ev);xfree(g);} };
// source read that reflects at hard edges, so a frame never sees across an attack
INL float rd(const float*x,int n,int i,int lo,int hi){ if(i<lo)i=2*lo-i; if(i>=hi)i=2*hi-1-i; if(i<lo)return 0; return i>=0&&i<n?x[i]:0; }
// one stretch between two attacks. dst range [d0,d1), attack copied for c samples
static void pvSeg(PV&p,const float*in,int len,const Map&m,double o0,double o1,double d0,double d1,int lo,int hi,int c,float*acc,float*nrm,int base,int alen){
  int N=p.N,H=p.H,h=N/2; double corr=(o0+c)-m.src(d0+c),span=tmax(1.0,d1-(d0+c)); bool first=true; int A=(int)dfloor(d0)+c;
  for(int k=-4;;k++){ int d=A+k*H; if(d-h>=d1+2)break; double sp=k<=0?o0+c+k*H:m.src(d)+corr*tmax(0.0,1-(d-(d0+c))/span); int a=(int)dfloor(sp+0.5);
    for(int q=0;q<p.ch;q++){ const float*x=in+(usize)q*len; float*R=p.re[q],*I=p.im[q]; for(int i=0;i<N;i++){R[i]=rd(x,len,a-h+i,lo,hi)*p.w[i];I[i]=rd(x,len,a-h-H+i,lo,hi)*p.w[i];} p.f.run(R,I); for(int b=0;b<=h;b++){int j=(N-b)&(N-1); p.xr[q][b]=.5f*(R[b]+R[j]);p.xi[q][b]=.5f*(I[b]-I[j]);p.br[q][b]=.5f*(I[b]+I[j]);p.bi[q][b]=-.5f*(R[b]-R[j]);} }
    if(k<=0||first){ for(int b=0;b<=h;b++){p.rr[b]=1;p.ri[b]=0;} first=false; }
    else { for(int b=0;b<=h;b++){float s=0;for(int q=0;q<p.ch;q++)s+=p.xr[q][b]*p.xr[q][b]+p.xi[q][b]*p.xi[q][b];p.mag[b]=s;}
      int prev=-1; int start=0; float*M=p.mag; auto rot=[&](int b,float&r,float&i){ float cr=0,ci=0; for(int q=0;q<p.ch;q++){cr+=p.pr[q][b]*p.br[q][b]+p.pi_[q][b]*p.bi[q][b];ci+=p.pi_[q][b]*p.br[q][b]-p.pr[q][b]*p.bi[q][b];} float x=cr*p.rr[b]-ci*p.ri[b],y=cr*p.ri[b]+ci*p.rr[b],z=fsqrt(x*x+y*y); if(z<1e-20f){r=p.rr[b];i=p.ri[b];}else{r=x/z;i=y/z;} };
      float r=1,i=0; for(int b=0;b<=h;b++){ bool pk=M[b]>=(b>0?M[b-1]:0)&&M[b]>(b<h?M[b+1]:0)&&M[b]>=(b>1?M[b-2]:0)&&M[b]>(b<h-1?M[b+2]:0); if(!pk)continue; if(prev>=0){int v=prev;for(int j=prev;j<=b;j++)if(M[j]<M[v])v=j; for(int j=start;j<v;j++){p.qr[j]=r;p.qi[j]=i;} start=v;} rot(b,r,i); prev=b; }
      if(prev<0){for(int b=0;b<=h;b++){p.qr[b]=p.rr[b];p.qi[b]=p.ri[b];}} else for(int j=start;j<=h;j++){p.qr[j]=r;p.qi[j]=i;} memcpy(p.rr,p.qr,(h+1)*4);memcpy(p.ri,p.qi,(h+1)*4); }
    for(int q=0;q<p.ch;q++){memcpy(p.pr[q],p.xr[q],(h+1)*4);memcpy(p.pi_[q],p.xi[q],(h+1)*4);}
    if(p.form){ for(int b=0;b<=h;b++){float s=0;for(int q=0;q<p.ch;q++)s+=p.xr[q][b]*p.xr[q][b]+p.xi[q][b]*p.xi[q][b];p.mag[b]=fsqrt(s);} p.env.run(p.mag,p.ev); for(int b=0;b<=h;b++){float t=b*p.fr;int j=(int)t; float e=j>=h?p.ev[h]:p.ev[j]+(p.ev[j+1]-p.ev[j])*(t-j); p.g[b]=fexp2(clampv((e-p.ev[b])*1.442695f,-8.f,6.f));} }
    float*R=p.re[0],*I=p.im[0]; for(int b=0;b<=h;b++){ float g=p.form?p.g[b]:1,ar=(p.xr[0][b]*p.rr[b]-p.xi[0][b]*p.ri[b])*g,ai=(p.xr[0][b]*p.ri[b]+p.xi[0][b]*p.rr[b])*g,cr=0,ci=0; if(p.ch>1){cr=(p.xr[1][b]*p.rr[b]-p.xi[1][b]*p.ri[b])*g;ci=(p.xr[1][b]*p.ri[b]+p.xi[1][b]*p.rr[b])*g;} if(b==0||b==h){ai=0;ci=0;} R[b]=ar-ci;I[b]=ai+cr; if(b&&b<h){R[N-b]=ar+ci;I[N-b]=cr-ai;} } p.f.inv(R,I);
    for(int i=0;i<N;i++){int j=d-h+i-base;if(j<0||j>=alen)continue;float w=p.w[i];acc[j]+=R[i]*w;if(p.ch>1)acc[alen+j]+=I[i]*w;nrm[j]+=w*w;} } }
static float* mono(const float*in,int ch,int len){ float*m=arr<float>(len+1); for(int c=0;c<ch;c++)for(int i=0;i<len;i++)m[i]+=in[(usize)c*len+i]/ch; return m; }
// mode 0 polyphonic, 1 rhythmic. ons = attack positions in source samples
static void stretchSegs(const float*in,int ch,int len,const Map&m,float*out,int olen,float sr,const int*ons,int no,int mode,float ratio,float formant,bool keep){
  PV p; int N=sr>60000?8192:4096; if(mode==1)N/=2; p.init(N,ch,ratio,formant,keep,sr); int pre=(int)(sr*0.002f);
  double*O=arr<double>(no+2),*D=arr<double>(no+2); int k=0; O[0]=m.src(0);D[0]=0;k=1; for(int i=0;i<no;i++){double d=m.dst(ons[i]); if(d<=D[k-1]+pre*3||d>=olen-pre)continue; if(k==1&&d<pre*4){continue;} O[k]=ons[i];D[k]=d;k++;}
  // an attack right at the start is still copied
  bool a0=false; for(int i=0;i<no;i++)if(dabs(m.dst(ons[i]))<pre*4)a0=true;
  for(int s=0;s<k;s++){ bool hard=s>0||a0; double d0=D[s],d1=s+1<k?D[s+1]:olen,o0=O[s],o1=s+1<k?O[s+1]:m.src(olen); int base=(int)dfloor(d0)-(s?pre:0),al=(int)dfloor(d1)-base; if(al<=0)continue; int src0=(int)dfloor(o0+0.5)-(s?pre:0);
    int c=hard?(int)tmin((double)sr*(mode==1?0.06:0.025),tmin((d1-d0)*0.45,(o1-o0)*0.45)):0; if(c<0)c=0; float*acc=arr<float>((usize)al*ch),*nr=arr<float>(al); int lo=s?(int)o0-pre:-1000000000,hi=s+1<k?(int)o1-pre/2:1000000000;
    pvSeg(p,in,len,m,o0,o1,d0,d1,lo,hi,c,acc,nr,base,al); int cc=c+(s?pre:0);
    for(int q=0;q<ch;q++)for(int i=0;i<al;i++){ float y=nr[i]>1e-3f?acc[(usize)q*al+i]/nr[i]:0; if(i<cc){float x=at(in+(usize)q*len,len,src0+i),t=clampv((i-cc*0.5f)/(cc*0.5f),0.f,1.f);y=x*(1-t)+y*t;} int j=base+i; if(j<0||j>=olen)continue; float g=1; if(s&&i<pre)g=(i+1.f)/(pre+1); if(s+1<k&&i>=al-pre)g*=1-(i-(al-pre)+1.f)/(pre+1); out[(usize)q*olen+j]+=y*g; }
    xfree(acc);xfree(nr); }
  p.end();xfree(O);xfree(D); }
static void wsola(const float*in,int ch,int len,const Map&m,float*out,int olen,float sr){ int W=((int)(sr*0.03f)/2)*2,H=W/2,T=(int)(sr*0.0085f); float*w=hann(W),*mo=mono(in,ch,len); int pos=(int)dfloor(m.src(0)+0.5); for(int d=0;d<olen+H;d+=H){ if(d){ int id=(int)dfloor(m.src(d)+0.5),want=pos+H; int best=id; double bs=-1e30; int lo=id-T,hi=id+T; if(want>=lo&&want<=hi&&dabs(m.src(d)-m.src(d-H)-H)<1e-6)best=want; else { for(int st=4;st>=1;st=st==4?1:0){ int a=st==4?lo:best-4,b=st==4?hi:best+4; bs=-1e30; int bb=best; for(int c=a;c<=b;c+=st){double s=0,e=1e-9;for(int i=-H;i<H;i+=st==4?4:2){float x=at(mo,len,want+i),y=at(mo,len,c+i);s+=x*y;e+=y*y;} s/=dsqrt(e); if(s>bs){bs=s;bb=c;}} best=bb; } } pos=best; } for(int q=0;q<ch;q++)for(int i=0;i<W;i++){int j=d-H+i;if(j>=0&&j<olen)out[(usize)q*olen+j]+=at(in+(usize)q*len,len,pos-H+i)*w[i];} } xfree(w);xfree(mo); }
static void varispeed(const float*in,int ch,int len,const Map&m,float*out,int olen){ double mx=1; for(int i=1;i<m.n;i++){double d=m.m[2*i+1]-m.m[2*i-1];if(d>0)mx=tmax(mx,(m.m[2*i]-m.m[2*i-2])/d);} Sinc s(1/mx); for(int q=0;q<ch;q++)for(int i=0;i<olen;i++)out[(usize)q*olen+i]=s.read(in+(usize)q*len,len,m.src(i)); }
// mode 0 polyphonic, 1 rhythmic, 2 solo, 3 varispeed. ratio = pitch, independent of time (ignored by varispeed)
EX(warp) void warp(const float*in,int ch,int len,const double*map,int nm,float*out,int olen,float sr,int mode,float ratio,float formant,int keep,float sens){
  Map m{map,nm}; if(mode==3){varispeed(in,ch,len,m,out,olen);return;} bool ps=dabs(ratio-1)>1e-6; const Map*mm=&m; double*m2=0; Map t; float*o=out; int ol=olen; if(ps){ m2=arr<double>(nm*2+4); int k=0; if(nm<1){m2[0]=0;m2[1]=0;m2[2]=len;m2[3]=len*(double)ratio;k=2;} else for(int i=0;i<nm;i++){m2[2*i]=map[2*i];m2[2*i+1]=map[2*i+1]*ratio;k++;} t={m2,k};mm=&t;ol=(int)(olen*(double)ratio)+64;o=arr<float>((usize)ol*ch); }
  if(mode==2&&formant==1&&!keep)wsola(in,ch,len,*mm,o,ol,sr); else { float*mo=mono(in,ch,len); int mx=len/1000+16;int*on=arr<int>(mx); int no=mode==2?0:findOnsets(mo,len,sr,sens,on,mx,0); stretchSegs(in,ch,len,*mm,o,ol,sr,on,no,mode==1?1:0,ratio,formant,keep); xfree(mo);xfree(on); }
  if(ps){ double r[4]={0,0,(double)ratio*olen,(double)olen}; varispeed(o,ch,ol,Map{r,2},out,olen); xfree(o);xfree(m2); } }
EX(onsets) int onsets(const float*x,int n,float sr,float sens,int*out,int max,float*st){return findOnsets(x,n,sr,sens,out,max,st);}
