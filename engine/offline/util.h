// Shared pieces for the offline processors: FFT, windows, whole-buffer helpers.
#pragma once
#include "../fmath.h"
#include "../mem.h"
#define EX(n) extern "C" __attribute__((export_name(#n)))
struct C2{float r,i;};
INL float fmax_(float a,float b){return a>b?a:b;}
struct FFT{ int n=0; float*c=0,*s=0; int*rev=0;
  void init(int N){ n=N; c=arr<float>(N);s=arr<float>(N);rev=arr<int>(N); int lg=0;while((1<<lg)<N)lg++; for(int i=0;i<N;i++){int r=0;for(int b=0;b<lg;b++)if(i>>b&1)r|=1<<(lg-1-b);rev[i]=r;} for(int h=1;h<N;h<<=1)for(int k=0;k<h;k++){c[h+k]=(float)dcos(PI*k/h);s[h+k]=-(float)dsin(PI*k/h);} }
  ~FFT(){xfree(c);xfree(s);xfree(rev);}
  void run(float*__restrict re,float*__restrict im){ for(int i=0;i<n;i++){int r=rev[i];if(r>i){float t=re[i];re[i]=re[r];re[r]=t;t=im[i];im[i]=im[r];im[r]=t;}}
    for(int h=1;h<n;h<<=1){ const float*C=c+h,*S=s+h; for(int a=0;a<n;a+=2*h){ float*__restrict r0=re+a,*__restrict i0=im+a,*__restrict r1=re+a+h,*__restrict i1=im+a+h; for(int k=0;k<h;k++){float x=r1[k]*C[k]-i1[k]*S[k],y=r1[k]*S[k]+i1[k]*C[k];r1[k]=r0[k]-x;i1[k]=i0[k]-y;r0[k]+=x;i0[k]+=y;} } } }
  void inv(float*re,float*im){ run(im,re); float k=1.f/n; for(int i=0;i<n;i++){re[i]*=k;im[i]*=k;} } };
static float* hann(int n){ float*w=arr<float>(n); for(int i=0;i<n;i++)w[i]=(float)(0.5-0.5*dcos(2*PI*i/n)); return w; }
INL float at(const float*x,int n,int i){return i>=0&&i<n?x[i]:0;}
// 32-point windowed sinc read at a fractional position. cut<=1 lowpasses when reading faster than real time.
struct Sinc{ static constexpr int H=16,P=512; float*t; double cut; int hw; Sinc(double c=1){ cut=c>1?1:c; hw=(int)(H/cut)+1; int N=(hw+1)*P+2; t=arr<float>(N); for(int i=0;i<N;i++){double x=(double)i/P,w=x<hw?0.5+0.5*dcos(PI*x/hw):0; w=dpow(w,0.8); t[i]=(float)((x?dsin(PI*x*cut)/(PI*x):cut)*w);} } ~Sinc(){xfree(t);}
  float read(const float*x,int n,double p)const{ int c=(int)dfloor(p); if(p==c&&cut==1)return at(x,n,c); double s=0,g=0; for(int k=c-hw+1;k<=c+hw;k++){ double d=dabs(p-k)*P; int j=(int)d; float w=t[j]+(t[j+1]-t[j])*(float)(d-j); g+=w; if(k>=0&&k<n)s+=x[k]*w; } return (float)(g?s/g:0); } };
template<class T> static void sortv(T*a,int n){ for(int i=n/2-1;i>=0;i--){int r=i;for(;;){int c=2*r+1;if(c>=n)break;if(c+1<n&&a[c+1]>a[c])c++;if(a[r]>=a[c])break;T t=a[r];a[r]=a[c];a[c]=t;r=c;}} for(int e=n-1;e>0;e--){T t=a[0];a[0]=a[e];a[e]=t;int r=0;for(;;){int c=2*r+1;if(c>=e)break;if(c+1<e&&a[c+1]>a[c])c++;if(a[r]>=a[c])break;T u=a[r];a[r]=a[c];a[c]=u;r=c;}} }
// piecewise linear time map, pairs of (source sample, output sample), both rising. Unity rate outside the ends.
struct Map{ const double*m;int n; double src(double d)const{ if(n<1)return d; if(d<=m[1])return m[0]+(d-m[1]); if(d>=m[2*n-1])return m[2*n-2]+(d-m[2*n-1]); int a=0,b=n-1; while(b-a>1){int c=(a+b)/2;if(m[2*c+1]<=d)a=c;else b=c;} double w=m[2*b+1]-m[2*a+1]; return w>0?m[2*a]+(m[2*b]-m[2*a])*(d-m[2*a+1])/w:m[2*a]; }
  double dst(double s)const{ if(n<1)return s; if(s<=m[0])return m[1]+(s-m[0]); if(s>=m[2*n-2])return m[2*n-1]+(s-m[2*n-2]); int a=0,b=n-1; while(b-a>1){int c=(a+b)/2;if(m[2*c]<=s)a=c;else b=c;} double w=m[2*b]-m[2*a]; return w>0?m[2*a+1]+(m[2*b+1]-m[2*a+1])*(s-m[2*a])/w:m[2*a+1]; } };
