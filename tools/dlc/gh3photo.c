#include <math.h>
typedef unsigned char u8;
/* tri: 3*(x y z u v r g b a) in view space (z forward); near-clipped; tex rgba8 (a 255 = solid) */
static void tri(float *im,float *zb,int W,int H,float f,const float *q,const u8 *tx,int tw,int th,int mode,float cut){
  float s[3][9]; for(int i=0;i<3;i++){ const float*p=q+9*i; float w=1/p[2]; s[i][0]=W/2+p[0]*w*f; s[i][1]=H/2-p[1]*w*f; s[i][2]=w; for(int k=3;k<9;k++) s[i][k]=p[k]*w; }
  float D=(s[1][1]-s[2][1])*(s[0][0]-s[2][0])+(s[2][0]-s[1][0])*(s[0][1]-s[2][1]); if(fabsf(D)<1e-6f) return;
  float x0=fminf(s[0][0],fminf(s[1][0],s[2][0])),x1=fmaxf(s[0][0],fmaxf(s[1][0],s[2][0])),y0=fminf(s[0][1],fminf(s[1][1],s[2][1])),y1=fmaxf(s[0][1],fmaxf(s[1][1],s[2][1]));
  if(x1<0||y1<0||x0>W-1||y0>H-1) return;
  for(int y=(int)fmaxf(y0,0);y<=(int)fminf(y1+1,H-1);y++) for(int x=(int)fmaxf(x0,0);x<=(int)fminf(x1+1,W-1);x++){
    float a=((s[1][1]-s[2][1])*(x-s[2][0])+(s[2][0]-s[1][0])*(y-s[2][1]))/D,b=((s[2][1]-s[0][1])*(x-s[2][0])+(s[0][0]-s[2][0])*(y-s[2][1]))/D,c=1-a-b; if(a<-1e-4f||b<-1e-4f||c<-1e-4f) continue;
    float w=a*s[0][2]+b*s[1][2]+c*s[2][2]; int o=y*W+x; if(w<=zb[o]*(mode?0.9995f:1)) continue; float v[6]; for(int k=0;k<6;k++) v[k]=(a*s[0][3+k]+b*s[1][3+k]+c*s[2][3+k])/w;
    float t[4]={255,255,255,255}; if(tx){ float U=v[0]*tw-.5f,V=v[1]*th-.5f; int iu=(int)floorf(U),iv=(int)floorf(V); float fu=U-iu,fv=V-iv; for(int k=0;k<4;k++){ t[k]=0; for(int j=0;j<4;j++){ int uu=((iu+(j&1))%tw+tw)%tw,vv=((iv+(j>>1))%th+th)%th; t[k]+=tx[(vv*tw+uu)*4+k]*((j&1)?fu:1-fu)*((j>>1)?fv:1-fv); } } }
    float al=t[3]/255*v[5]; if(al>1) al=1; if(al<cut) continue;
    for(int k=0;k<3;k++){ float col=t[k]/255*v[2+k]; if(mode==2) im[3*o+k]+=col*al; else if(mode==3) im[3*o+k]-=col*al; else if(mode==1) im[3*o+k]=im[3*o+k]*(1-al)+col*al; else im[3*o+k]=col; }
    if(mode==0) zb[o]=w; } }
__declspec(dllexport) void mesh(float *im,float *zb,int W,int H,float f,const float *v,const int *t,int n,const u8 *tx,int tw,int th,int mode,float cut){
  for(int i=0;i<n;i++){ const float *p[3]={v+9*t[3*i],v+9*t[3*i+1],v+9*t[3*i+2]}; float poly[4][9]; int m=0; const float N=.05f;
    for(int k=0;k<3;k++){ const float*a=p[k],*b=p[(k+1)%3]; if(a[2]>=N){ for(int j=0;j<9;j++) poly[m][j]=a[j]; m++; } if((a[2]>=N)!=(b[2]>=N)){ float s=(N-a[2])/(b[2]-a[2]); for(int j=0;j<9;j++) poly[m][j]=a[j]+(b[j]-a[j])*s; m++; } }
    for(int k=2;k<m;k++){ float q[27]; for(int j=0;j<9;j++){ q[j]=poly[0][j]; q[9+j]=poly[k-1][j]; q[18+j]=poly[k][j]; } tri(im,zb,W,H,f,q,tx,tw,th,mode,cut); } } }
