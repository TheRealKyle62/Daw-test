// Pitch tracking (YIN candidates joined by a Viterbi path) and pitch-synchronous resynthesis.
#pragma once
#include "util.h"
// f0 in Hz per hop, 0 when unvoiced. conf 0..1
EX(track) void track(const float*x,int n,float sr,int hop,float fmin,float fmax,float*f0,float*conf){
  int maxL=(int)(sr/fmin)+2,minL=tmax(2,(int)(sr/fmax)),W=maxL; int N=1;while(N<W+maxL+2)N<<=1; N*=1; FFT f;f.init(N*2>8192?N*2:N*2); int M=f.n; float*a=arr<float>(M),*b=arr<float>(M),*c=arr<float>(M),*d=arr<float>(M); double*cs=arr<double>(W+maxL+2); float*df=arr<float>(maxL+2); int F=n/hop+1; enum{K=8}; float*cf=arr<float>(F*K),*cc=arr<float>(F*K),*rmsv=arr<float>(F); float pk=1e-9f;
  for(int k=0;k<F;k++){ int s=k*hop-(W+maxL)/2; memset(a,0,M*4);memset(b,0,M*4);memset(c,0,M*4);memset(d,0,M*4); cs[0]=0; for(int i=0;i<W+maxL;i++){float v=at(x,n,s+i);b[i]=v;if(i<W)a[i]=v;cs[i+1]=cs[i]+(double)v*v;} double e=cs[W+maxL]/(W+maxL); rmsv[k]=fsqrt((float)e); pk=tmax(pk,rmsv[k]); for(int q=0;q<K;q++)cc[k*K+q]=2; if(e<1e-10)continue;
    // cross-correlation through one packed FFT pair
    for(int i=0;i<M;i++){c[i]=a[i];d[i]=b[i];} f.run(c,d); for(int i=0;i<=M/2;i++){int j=(M-i)&(M-1); float ar=.5f*(c[i]+c[j]),ai=.5f*(d[i]-d[j]),br=.5f*(d[i]+d[j]),bi=-.5f*(c[i]-c[j]); float pr=ar*br+ai*bi,pi=ar*bi-ai*br; a[i]=pr;b[i]=pi;a[j]=pr;b[j]=-pi;} b[0]=0; f.inv(a,b);
    double run=0; df[0]=1; for(int t=1;t<=maxL;t++){double v=cs[W]+(cs[W+t]-cs[t])-2*a[t]; if(v<0)v=0; run+=v; df[t]=(float)(run>0?v*t/run:1);} 
    int cnt=0; for(int t=minL;t<maxL&&cnt<64;t++)if(df[t]<df[t-1]&&df[t]<=df[t+1]&&df[t]<0.6f){ float A=df[t-1],B=df[t],C=df[t+1],den=A-2*B+C,sh=den>1e-12f?.5f*(A-C)/den:0; float cost=tmax(0.f,B-.25f*(A-C)*sh)+0.02f*t/maxL; int w=0;for(int q=1;q<K;q++)if(cc[k*K+q]>cc[k*K+w])w=q; if(cost<cc[k*K+w]){cc[k*K+w]=cost;cf[k*K+w]=sr/(t+sh);} cnt++; } }
  // states: K candidates + unvoiced
  int S=K+1; float*D=arr<float>(F*S);unsigned char*B=arr<unsigned char>(F*S); for(int k=0;k<F;k++){ for(int q=0;q<S;q++){ float loc=q<K?(cc[k*K+q]>1.5f?50.f:cc[k*K+q]*4+(rmsv[k]<pk*0.004f?3.f:0.f)):0.62f; float best=1e9f;int bi=q; if(!k)best=0; else for(int p=0;p<S;p++){ float tr; if(p==K&&q==K)tr=0; else if(p==K||q==K)tr=0.35f; else {float r=fabs_(flog2(cf[k*K+q]/tmax(1.f,cf[(k-1)*K+p])))*12; tr=tmin(3.f,r*0.35f);} float v=D[(k-1)*S+p]+tr; if(v<best){best=v;bi=p;} } D[k*S+q]=best+loc;B[k*S+q]=(unsigned char)bi; } }
  int q=0; for(int i=1;i<S;i++)if(D[(F-1)*S+i]<D[(F-1)*S+q])q=i; for(int k=F-1;k>=0;k--){ f0[k]=q<K&&cc[k*K+q]<1.5f?cf[k*K+q]:0; conf[k]=q<K?clampv(1-cc[k*K+q],0.f,1.f):0; q=B[k*S+q]; }
  xfree(a);xfree(b);xfree(c);xfree(d);xfree(cs);xfree(df);xfree(cf);xfree(cc);xfree(rmsv);xfree(D);xfree(B); }
INL float hopAt(const float*a,int F,double p){ if(p<=0)return a[0]; int i=(int)p; if(i>=F-1)return a[F-1]; return a[i]+(a[i+1]-a[i])*(float)(p-i); }
INL float f0At(const float*a,int F,double p){ int i=clampv((int)p,0,F-1),j=tmin(i+1,F-1); if(a[i]<=0)return p-i>.5?a[j]:0; if(a[j]<=0)return p-i>.5?0:a[i]; return a[i]+(a[j]-a[i])*(float)(p-i); }
// Changes pitch by ratio[] and formants by form[] (both per hop, in source time) while following the time map.
EX(psola) void psola(const float*in,int ch,int len,float sr,int hop,const float*f0,const float*ratio,const float*form,int F,const double*map,int nm,float*out,int olen){
  float*mo=ch>1?0:(float*)in; if(!mo){mo=arr<float>(len+1);for(int c=0;c<ch;c++)for(int i=0;i<len;i++)mo[i]+=in[(usize)c*len+i]/ch;} int mx=(int)(len/(sr/2200))+64; double*mk=arr<double>(mx);bool*vo=arr<bool>(mx); int nk=0; double p=0; int un=(int)(sr*0.005f); bool was=false;
  while(p<len&&nk<mx-2){ float f=f0At(f0,F,p/hop); if(f<=0){mk[nk]=p;vo[nk++]=false;p+=un;was=false;continue;} double P=sr/f; if(!was){ // first mark: strongest peak in one period
      int bi=(int)p;float bv=-1;for(int i=0;i<(int)P;i++){float v=fabs_(at(mo,len,(int)p+i));if(v>bv){bv=v;bi=(int)p+i;}} p=bi; was=true; mk[nk]=p;vo[nk++]=true;p+=P;continue; }
    double last=mk[nk-1]; int R=tmax(2,(int)(P*0.12)),h=(int)(P*0.5); double bs=-1e30;int bd=0; double sm=0,sp=0,s1=0; for(int d=-R;d<=R;d++){ double s=0,e=1e-9; int st=h>120?2:1; for(int i=-h;i<h;i+=st){float a=at(mo,len,(int)last+i),b=at(mo,len,(int)(last+P)+d+i);s+=a*b;e+=b*b;} s=s/dsqrt(e)*(1-0.05*dabs((double)d)/R); if(s>bs){bs=s;bd=d;} } (void)sm;(void)sp;(void)s1; double np=(int)(last+P)+bd; if(np<=last+P*0.6)np=last+P; mk[nk]=np;vo[nk++]=true;p=np+P; { float fn=f0At(f0,F,p/hop); if(fn<=0)p=np+un; } }
  if(!nk){xfree(mk);xfree(vo);return;} Map m{map,nm}; bool ident=nm<1; if(!ident){ident=true;for(int i=0;i<nm;i++)if(dabs(map[2*i]-map[2*i+1])>0.5)ident=false;} auto act=[&](double s){return !ident||dabs(hopAt(ratio,F,s/hop)-1)>2e-4||dabs(hopAt(form,F,s/hop)-1)>1e-3;};
  float*nrm=arr<float>(olen+1); Sinc sn(1); double t=m.dst(mk[0]); int k=0; bool wasA=false; float*blend=arr<float>(olen+1); 
  while(t<olen+un){ double s=m.src(t); while(k+1<nk&&dabs(mk[k+1]-s)<=dabs(mk[k]-s))k++; while(k>0&&dabs(mk[k-1]-s)<dabs(mk[k]-s))k--; bool on=act(s); if(!on){ if(k+1>=nk)break; t=mk[k+1]<=t?mk[k+1]+1e-3:mk[k+1]; if(t<=s)t=s+un; wasA=false; continue; } if(!wasA&&ident){t=mk[k];} wasA=true;
    float f=f0At(f0,F,mk[k]/hop); bool v=vo[k]&&f>0; double P=v?sr/f:un; float r=v?clampv(hopAt(ratio,F,s/hop),0.2f,5.f):1,q=v?clampv(hopAt(form,F,s/hop),0.3f,3.f):1; double L=P/q; int a=(int)dfloor(t-L)+1,b=(int)dfloor(t+L);
    for(int i=a;i<=b;i++){ if(i<0||i>=olen)continue; double u=(i-t)/L; float w=.5f+.5f*(float)dcos(PI*u); double sp=mk[k]+(i-t)*q; for(int c=0;c<ch;c++)out[(usize)c*olen+i]+=w*sn.read(in+(usize)c*len,len,sp); nrm[i]+=w; blend[i]=1; }
    t+=P/r; }
  for(int c=0;c<ch;c++)for(int i=0;i<olen;i++){float g=nrm[i]>1?nrm[i]:1;out[(usize)c*olen+i]/=g;}
  if(ident){ // unedited stretches stay the original recording, with a short crossfade
    int X=(int)(sr*0.004f); for(int i=0;i<olen;i++)blend[i]=act(i)?1.f:0.f; float y=blend[0]; for(int i=0;i<olen;i++){float d=blend[i]-y;y+=clampv(d,-1.f/X,1.f/X);blend[i]=y;} y=blend[olen-1]; for(int i=olen-1;i>=0;i--){ if(blend[i]<y-1.f/X)blend[i]=y-1.f/X; y=blend[i]; } for(int c=0;c<ch;c++)for(int i=0;i<olen;i++){float b=tmin(blend[i],nrm[i]>0.02f||blend[i]>=1?1.f:nrm[i]*50);float&o=out[(usize)c*olen+i];o=o*b+at(in+(usize)c*len,len,i)*(1-b);} }
  xfree(nrm);xfree(blend);xfree(mk);xfree(vo);if(ch>1)xfree(mo); }
