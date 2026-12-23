// видимость треугольников машины снаружи. вход: n, затем n × (9 float + uint8 класс: 0 непрозрачный, 1 стекло)
// выход: n байт: 0 — видно снаружи, 1 — видно только сквозь стекло (салон), 2 — не видно ниоткуда
#include <cstdio>
#include <cstdint>
#include <vector>
#include <cmath>
#include <algorithm>
struct V{float x,y,z;}; static V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};} static V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};} static V operator*(V a,float s){return {a.x*s,a.y*s,a.z*s};}
static V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};} static float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
struct T{V a,b,c;int glass;}; struct Nd{V lo,hi;int l,r,first,count;};
std::vector<T> tr; std::vector<uint8_t> own; std::vector<int> idx; std::vector<Nd> nd;
static float comp(V v,int k){return k==0?v.x:k==1?v.y:v.z;}
static int build(int f,int n){ Nd N; N.lo={1e9,1e9,1e9}; N.hi={-1e9,-1e9,-1e9};
  for(int i=f;i<f+n;i++){const T&t=tr[idx[i]]; for(V p:{t.a,t.b,t.c}){N.lo={std::min(N.lo.x,p.x),std::min(N.lo.y,p.y),std::min(N.lo.z,p.z)};N.hi={std::max(N.hi.x,p.x),std::max(N.hi.y,p.y),std::max(N.hi.z,p.z)};}}
  int me=nd.size(); N.l=N.r=-1; N.first=f; N.count=n; nd.push_back(N);
  if(n>4){ V e=N.hi-N.lo; int ax=e.x>e.y?(e.x>e.z?0:2):(e.y>e.z?1:2); int m=n/2;
    std::nth_element(idx.begin()+f,idx.begin()+f+m,idx.begin()+f+n,[&](int i,int j){return comp(tr[i].a,ax)+comp(tr[i].b,ax)+comp(tr[i].c,ax)<comp(tr[j].a,ax)+comp(tr[j].b,ax)+comp(tr[j].c,ax);});
    int l=build(f,m), r=build(f+m,n-m); nd[me].l=l; nd[me].r=r; }
  return me; }
static bool blocked(V o,V d,int self,bool glassOpaque){ V inv={1/d.x,1/d.y,1/d.z}; int st[64],sp=0; st[sp++]=0;
  while(sp){ const Nd&N=nd[st[--sp]]; float t0=0,t1=1e9;
    for(int k=0;k<3;k++){float a=(comp(N.lo,k)-comp(o,k))*comp(inv,k), b=(comp(N.hi,k)-comp(o,k))*comp(inv,k); if(a>b)std::swap(a,b); t0=std::max(t0,a); t1=std::min(t1,b);} if(t0>t1) continue;
    if(N.l>=0){st[sp++]=N.l; st[sp++]=N.r; continue;}
    for(int i=N.first;i<N.first+N.count;i++){ int j=idx[i]; if(j==self) continue; const T&t=tr[j]; if(t.glass&&!glassOpaque) continue;
      V e1=t.b-t.a,e2=t.c-t.a,p=cross(d,e2); float det=dot(e1,p); if(std::fabs(det)<1e-12f) continue; float iv=1/det; V s=o-t.a; float u=dot(s,p)*iv; if(u<-1e-4f||u>1.0001f) continue;
      V q=cross(s,e1); float v=dot(d,q)*iv; if(v<-1e-4f||u+v>1.0001f) continue; if(dot(e2,q)*iv>0.004f) return true; } }
  return false; }
int main(int argc,char**argv){ FILE*f=fopen(argv[1],"rb"); uint32_t n; if(fread(&n,4,1,f)!=1) return 1; tr.resize(n);
  for(auto&t:tr){ float p[9]; uint8_t g; if(fread(p,4,9,f)!=9||fread(&g,1,1,f)!=1) return 1; t={{p[0],p[1],p[2]},{p[3],p[4],p[5]},{p[6],p[7],p[8]},g&1}; own.push_back(g>>1); }
  fclose(f); idx.resize(n); for(uint32_t i=0;i<n;i++) idx[i]=i; build(0,n);
  std::vector<V> dirs; int N=80; for(int k=0;k<N;k++){ int i=(k*31)%N; float y=1-2*(i+.5f)/N, r=std::sqrt(1-y*y), a=i*2.399963f; dirs.push_back({r*std::cos(a),y,r*std::sin(a)}); }
  std::vector<uint8_t> out(n,2);
  #pragma omp parallel for schedule(dynamic,64)
  for(int i=0;i<(int)n;i++){ if(!own[i]){out[i]=0;continue;} const T&t=tr[i]; V c=(t.a+t.b+t.c)*(1/3.f); V s[3]={c*.3f+t.a*.7f,c*.3f+t.b*.7f,c*.3f+t.c*.7f};
    int res=2;
    for(const V&d:dirs){ if(d.y<-0.3f) continue; for(int k=0;k<3;k++) if(!blocked(s[k],d,i,true)){res=0;break;} if(!res) break; }
    if(res){ for(const V&d:dirs){ if(d.y<-0.75f) continue; for(int k=0;k<3;k+=1) if(!blocked(s[k],d,i,false)){res=1;break;} if(res==1) break; } }
    out[i]=res; }
  FILE*o=fopen(argv[2],"wb"); fwrite(out.data(),1,n,o); fclose(o); return 0; }
