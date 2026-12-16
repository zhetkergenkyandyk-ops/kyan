/* Volnorez .vzm decoder (VZM3 own container, VZM2 zip). Node 18+: node model.vzm → model.glb ; browser: await vzmDecode(uint8array) → ArrayBuffer(GLB) */
async function vzmInflateRaw(u){const s=new Blob([u]).stream().pipeThrough(new DecompressionStream('deflate-raw'));return new Uint8Array(await new Response(s).arrayBuffer())}
async function vzmUnzip(u8){const dv=new DataView(u8.buffer,u8.byteOffset,u8.byteLength);let e=u8.length-22;while(e>=0&&dv.getUint32(e,true)!==0x06054b50)e--;if(e<0)throw new Error('not a zip');
  const n=dv.getUint16(e+10,true);let p=dv.getUint32(e+16,true);const files={},td=new TextDecoder();
  for(let i=0;i<n;i++){const method=dv.getUint16(p+10,true),cs=dv.getUint32(p+20,true),nl=dv.getUint16(p+28,true),xl=dv.getUint16(p+30,true),cl=dv.getUint16(p+32,true),lo=dv.getUint32(p+42,true),name=td.decode(u8.subarray(p+46,p+46+nl));
    const ln=dv.getUint16(lo+26,true),lx=dv.getUint16(lo+28,true),d=u8.subarray(lo+30+ln+lx,lo+30+ln+lx+cs);files[name]=method===8?await vzmInflateRaw(d):d.slice();p+=46+nl+xl+cl}return files}
/* VZM3: own ZIP-like container. File = readable note (comment) + this decoder + data block after the marker; '*' bytes are stuffed as '*',0 so the data never closes the comment */
function vzmCrc(u){let t=vzmCrc.t;if(!t){t=vzmCrc.t=new Uint32Array(256);for(let n=0;n<256;n++){let c=n;for(let k=0;k<8;k++)c=c&1?0xEDB88320^(c>>>1):c>>>1;t[n]=c>>>0}}let c=0xFFFFFFFF;for(let i=0;i<u.length;i++)c=t[(c^u[i])&255]^(c>>>8);return(c^0xFFFFFFFF)>>>0}
function vzaFind(u8){const m=new TextEncoder().encode('/*VZ'+'DATA\n');outer:for(let i=0;i<=u8.length-m.length;i++){for(let k=0;k<m.length;k++)if(u8[i+k]!==m[k])continue outer;return i+m.length}return -1}
async function vzaRead(u8,listOnly){let p=vzaFind(u8);if(p<0)throw new Error('not a .vzm (no data block)');const b=new Uint8Array(u8.length-p);let n=0;
  for(;p<u8.length;p++){const c=u8[p];if(c===0x2A){if(u8[p+1]===0x2F)break;b[n++]=0x2A;p++}else b[n++]=c}
  const dv=new DataView(b.buffer,0,n),td=new TextDecoder();if(dv.getUint32(0,true)!==0x3344415A)throw new Error('bad VZD3 header');const cnt=dv.getUint16(4,true);let o=6;const hd=[];
  for(let i=0;i<cnt;i++){const nl=dv.getUint16(o,true),name=td.decode(b.subarray(o+2,o+2+nl));o+=2+nl;hd.push({name,method:b[o],size:dv.getUint32(o+1,true),len:dv.getUint32(o+5,true),crc:dv.getUint32(o+9,true)});o+=13}
  if(listOnly)return hd;const files={};for(const h of hd){const d=b.subarray(o,o+h.len);o+=h.len;let u;if(h.method===2){const r=vzmLZD(d);u=new Uint8Array(h.size);for(let k=0;k<h.size;k++)u[k]=r.int(k?u[k-1]>>4:0)}else u=h.method===1?await vzmInflateRaw(d):d.slice();if(vzmCrc(u)!==h.crc)throw new Error('CRC mismatch: '+h.name);files[h.name]=u}return files}
/* VZM v3: adaptive binary range coder (LZMA-style) + parallelogram prediction */
function vzmRCD(G){let p=0,range=0xFFFFFFFF,code=0;for(let i=0;i<5;i++)code=(code*256+(G[p++]|0))>>>0;const T=new Uint16Array(128*32).fill(1024),H=new Uint16Array(128*32*4).fill(1024),LN=new Uint8Array(16);
  const norm=()=>{if(range<16777216){range=(range*256)>>>0;code=((code*256)+(G[p++]|0))>>>0}};
  const bit=(P,i)=>{const pr=P[i],bound=(range>>>11)*pr;let b;if(code<bound){range=bound;P[i]=pr+((2048-pr)>>5);b=0}else{code-=bound;range-=bound;P[i]=pr-(pr>>5);b=1}norm();return b};
  const dir=()=>{range=range>>>1;let b=0;if(code>=range){code-=range;b=1}norm();return b};
  return{bit,dir,LN,int(c0){const ctx=c0*8+LN[c0];let m=1;for(let i=0;i<5;i++)m=(m<<1)|bit(T,ctx*32+m);const n=m-32;LN[c0]=n>7?7:n;let x=1,t=1;const na=Math.min(n,2);for(let i=0;i<na;i++){const b=bit(H,(ctx*32+n)*4+t);t=(t<<1)|b;x=x*2+b}for(let i=na;i<n;i++)x=x*2+dir();return x-1}}}
function vzmPred(ix,nv){const A=new Int32Array(nv).fill(-1),B=new Int32Array(nv).fill(-1),D=new Int32Array(nv).fill(-1),E=new Map(),key=(a,b)=>a<b?a*nv+b:b*nv+a;let hw=0;
  for(let t=0;t+2<ix.length;t+=3){const c0=ix[t],c1=ix[t+1],c2=ix[t+2],c=[c0,c1,c2];
    for(let j=0;j<3;j++){const v=c[j];if(v!==hw)continue;hw++;const o1=c[(j+1)%3],o2=c[(j+2)%3],k1=o1<v,k2=o2<v;
      if(k1&&k2){A[v]=o1;B[v]=o2;const d=E.get(key(o1,o2));if(d!==undefined)D[v]=d}else if(k1)A[v]=o1;else if(k2)A[v]=o2}
    E.set(key(c0,c1),c2);E.set(key(c1,c2),c0);E.set(key(c2,c0),c1)}
  return{A,B,D}}
function vzmPredict(P,Q,k,nc,c,M){if(P&&P.A[k]>=0){const a=Q[P.A[k]*nc+c];if(P.B[k]<0)return a;const b=Q[P.B[k]*nc+c];if(P.D[k]<0)return(a+b)>>1;const v=a+b-Q[P.D[k]*nc+c];return v<0?0:v>M?M:v}return k?Q[(k-1)*nc+c]:0}
/* LZ поверх чисел: повтор уже встречавшейся последовательности = (длина, расстояние), остальное — адаптивным кодером */
function vzmLZD(G){const rc=vzmRCD(G),FL=new Uint16Array(32).fill(1024),RP=new Uint16Array(32).fill(1024);let S=new Float64Array(1<<16),pos=0,rem=0,dist=1,last=1;
  const put=v=>{if(pos>=S.length){const t=new Float64Array(S.length*2);t.set(S);S=t}S[pos++]=v};const ln=(c0,v)=>{const n=31-Math.clz32(v+1);rc.LN[c0]=n>7?7:n};
  return{int(c0){if(rem>0){const v=S[pos-dist];put(v);rem--;ln(c0,v);return v}
    if(rc.bit(FL,c0)){if(rc.bit(RP,c0))dist=last;else dist=rc.int(12)+1;last=dist;rem=rc.int(11)+3;const v=S[pos-dist];put(v);rem--;ln(c0,v);return v}
    const v=rc.int(c0);put(v);return v}}}
function vzmVR(G){let n=0;return{int(){let v=0,s=0,c;do{c=G[n++];v+=(c&127)*2**s;s+=7}while(c&128);return v}}}
/* нормали по геометрии (по тем же квантованным позициям, что и у распаковщика) → октаэдр, nb бит: это предсказание, хранится только поправка */
function vzmGeoN(Qp,ep,ix,nv,nb){const f=new Float64Array(nv*3),n=new Float64Array(nv*3),out=new Int32Array(nv*2).fill(-1),M=2**nb-1;
  for(let k=0;k<nv;k++)for(let c=0;c<3;c++){const m=2**ep.bits[c]-1;f[k*3+c]=ep.mn[c]+(m?Qp[k*3+c]/m:0)*(ep.mx[c]-ep.mn[c])}
  for(let t=0;t+2<ix.length;t+=3){const a=ix[t]*3,b=ix[t+1]*3,c=ix[t+2]*3,ux=f[b]-f[a],uy=f[b+1]-f[a+1],uz=f[b+2]-f[a+2],vx=f[c]-f[a],vy=f[c+1]-f[a+1],vz=f[c+2]-f[a+2],x=uy*vz-uz*vy,y=uz*vx-ux*vz,z=ux*vy-uy*vx;
    for(const o of[a,b,c]){n[o]+=x;n[o+1]+=y;n[o+2]+=z}}
  for(let k=0;k<nv;k++){const x=n[k*3],y=n[k*3+1],z=n[k*3+2],l=Math.abs(x)+Math.abs(y)+Math.abs(z);if(!(l>0))continue;let u=x/l,v=y/l;if(z<0){const a=(1-Math.abs(v))*(u>=0?1:-1),b=(1-Math.abs(u))*(v>=0?1:-1);u=a;v=b}
    out[k*2]=Math.round((u*.5+.5)*M);out[k*2+1]=Math.round((v*.5+.5)*M)}return out}
/* v3.1: нормали двух видов — «по своим треугольникам» (S) и «сваренные по одинаковым позициям» (W, гладкие через швы UV) */
function vzmGeoN2(Qp,ep,ix,nv,nb){const f=new Float64Array(nv*3),n=new Float64Array(nv*3),S=new Int32Array(nv*2).fill(-1),W=new Int32Array(nv*2).fill(-1),M=2**nb-1,grp=new Int32Array(nv),G=new Map();
  for(let k=0;k<nv;k++){for(let c=0;c<3;c++){const m=2**ep.bits[c]-1;f[k*3+c]=ep.mn[c]+(m?Qp[k*3+c]/m:0)*(ep.mx[c]-ep.mn[c])}const key=Qp[k*3]+','+Qp[k*3+1]+','+Qp[k*3+2];let g=G.get(key);if(g===undefined){g=G.size;G.set(key,g)}grp[k]=g}
  const gn=new Float64Array(G.size*3);
  for(let t=0;t+2<ix.length;t+=3){const a=ix[t]*3,b=ix[t+1]*3,c=ix[t+2]*3,ux=f[b]-f[a],uy=f[b+1]-f[a+1],uz=f[b+2]-f[a+2],vx=f[c]-f[a],vy=f[c+1]-f[a+1],vz=f[c+2]-f[a+2],x=uy*vz-uz*vy,y=uz*vx-ux*vz,z=ux*vy-uy*vx;
    for(const o of[a,b,c]){n[o]+=x;n[o+1]+=y;n[o+2]+=z;const g=grp[o/3]*3;gn[g]+=x;gn[g+1]+=y;gn[g+2]+=z}}
  const oct=(x,y,z,out,k)=>{const l=Math.abs(x)+Math.abs(y)+Math.abs(z);if(!(l>0))return;let u=x/l,v=y/l;if(z<0){const a=(1-Math.abs(v))*(u>=0?1:-1),b=(1-Math.abs(u))*(v>=0?1:-1);u=a;v=b}out[k*2]=Math.round((u*.5+.5)*M);out[k*2+1]=Math.round((v*.5+.5)*M)};
  for(let k=0;k<nv;k++){oct(n[k*3],n[k*3+1],n[k*3+2],S,k);const g=grp[k]*3;oct(gn[g],gn[g+1],gn[g+2],W,k)}return{S,W}}
function vzmAcc3(e,RD,IX,R,QP){const uz=v=>v&1?-(v+1)/2:v/2;
  if(e.kind==='idx'){const rc=RD.idx,u=new Uint32Array(e.count);let hw=0;for(let k=0;k<e.count;k++){const c=rc.int(7+k%3);u[k]=c===0?hw++:hw-c}IX[e.i]=u;return u}
  if(e.kind==='idxd'){const rc=RD.idx,u=new Uint32Array(e.count);let p=0;for(let k=0;k<e.count;k++){p+=uz(rc.int(10));u[k]=p}IX[e.i]=u;return u}
  if(e.kind==='raw')return R.slice(e.off,e.off+e.len);
  const rc=RD[e.kind],nc=e.kind==='pos'?3:2,base=e.kind==='pos'?0:e.kind==='uv'?3:5,Q=new Int32Array(e.count*nc),P=e.pred!==undefined&&IX[e.pred]?vzmPred(IX[e.pred],e.count):null;
  let GN=null;const DP=e.dup?new Int32Array(e.count):null;if(DP)for(let k=0;k<e.count;k++)DP[k]=rc.int(13);
  if(e.npos!==undefined&&QP[e.npos]&&IX[e.pred]){if(e.nw){const G2=vzmGeoN2(QP[e.npos].Q,QP[e.npos].e,IX[e.pred],e.count,e.bits[0]);GN=G2.S;
      for(let k=0;k<e.count;k++){const s0=G2.S[k*2],w0=G2.W[k*2];if(w0<0)continue;if(s0<0||((s0!==w0||G2.S[k*2+1]!==G2.W[k*2+1])&&rc.int(14))){GN[k*2]=w0;GN[k*2+1]=G2.W[k*2+1]}}}
    else GN=vzmGeoN(QP[e.npos].Q,QP[e.npos].e,IX[e.pred],e.count,e.bits[0])}
  for(let c=0;c<nc;c++){const M=2**e.bits[c]-1;for(let k=0;k<e.count;k++){if(DP&&DP[k]){Q[k*nc+c]=Q[(k-DP[k])*nc+c];continue}const g=GN&&GN[k*2]>=0?GN[k*2+c]:vzmPredict(P,Q,k,nc,c,M);Q[k*nc+c]=g+uz(rc.int(base+c))}}
  if(e.kind==='pos')QP[e.i]={Q,e};return Q}
/* поканальная текстура: полосы каналов → RGBA; у нормали синий = √(1−x²−y²) */
function vzmPlanar(P,D,W,H,CH,z){const K=CH.length;for(let y=0;y<H;y++)for(let x=0;x<W;x++){const o=(y*W+x)*4;D[o]=D[o+1]=D[o+2]=z?128:255;D[o+3]=255;for(let k=0;k<K;k++)D[o+CH[k]]=P[(y*W*K+k*W+x)*4];
  if(z){const nx=D[o]/127.5-1,ny=D[o+1]/127.5-1;D[o+2]=Math.round((Math.sqrt(Math.max(0,1-nx*nx-ny*ny))*.5+.5)*255)}}}
async function vzmUnplanar(bytes,pl){if(typeof OffscreenCanvas==='undefined'||typeof createImageBitmap==='undefined'){if(!vzmUnplanar.warned&&typeof console!=='undefined'){console.warn('note: texture stored per-channel; Node cannot rebuild it without a canvas — open the model in the engine/browser for exact textures');vzmUnplanar.warned=1}return null}
  const bm=await createImageBitmap(new Blob([bytes],{type:'image/webp'}),{premultiplyAlpha:'none',colorSpaceConversion:'none'}),K=pl.ch.length,c=new OffscreenCanvas(pl.w*K,pl.h),x=c.getContext('2d',{willReadFrequently:true});x.drawImage(bm,0,0);
  const P=x.getImageData(0,0,pl.w*K,pl.h).data,o=new OffscreenCanvas(pl.w,pl.h),y=o.getContext('2d'),D=y.createImageData(pl.w,pl.h);vzmPlanar(P,D.data,pl.w,pl.h,pl.ch,pl.z);y.putImageData(D,0,0);
  return new Uint8Array(await(await o.convertToBlob({type:'image/png'})).arrayBuffer())}
/* ===== VZI — own image codec of Volnorez: CDF 9/7 wavelet + per-band perceptual quantization + context-adaptive binary range coding ===== */
const VZI_A=-1.586134342059924,VZI_B=-0.052980118572961,VZI_C=0.882911075530934,VZI_D=0.443506852043971,VZI_K=1.149604398860241;
function vziLift(x,n,c,par){for(let i=par;i<n;i+=2){const l=i>0?x[i-1]:x[i+1],r=i+1<n?x[i+1]:x[i-1];x[i]+=c*(l+r)}}
function vziF1(x,n,t){if(n<2)return;vziLift(x,n,VZI_A,1);vziLift(x,n,VZI_B,0);vziLift(x,n,VZI_C,1);vziLift(x,n,VZI_D,0);const h=(n+1)>>1;for(let i=0;i<n;i++){if(i&1)t[h+(i>>1)]=x[i]*VZI_K;else t[i>>1]=x[i]/VZI_K}for(let i=0;i<n;i++)x[i]=t[i]}
function vziI1(x,n,t){if(n<2)return;const h=(n+1)>>1;for(let i=0;i<n;i++)t[i]=(i&1)?x[h+(i>>1)]/VZI_K:x[i>>1]*VZI_K;for(let i=0;i<n;i++)x[i]=t[i];vziLift(x,n,-VZI_D,0);vziLift(x,n,-VZI_C,1);vziLift(x,n,-VZI_B,0);vziLift(x,n,-VZI_A,1)}
function vziSizes(w,h,L){const ws=[w],hs=[h];for(let l=1;l<=L;l++){ws.push((ws[l-1]+1)>>1);hs.push((hs[l-1]+1)>>1)}return[ws,hs]}
function vziFwd(P,w,h,L){const[ws,hs]=vziSizes(w,h,L),m=Math.max(w,h),x=new Float64Array(m),t=new Float64Array(m);
  for(let l=1;l<=L;l++){const W=ws[l-1],H=hs[l-1];for(let y=0;y<H;y++){const o=y*w;for(let i=0;i<W;i++)x[i]=P[o+i];vziF1(x,W,t);for(let i=0;i<W;i++)P[o+i]=x[i]}
    for(let c=0;c<W;c++){for(let i=0;i<H;i++)x[i]=P[i*w+c];vziF1(x,H,t);for(let i=0;i<H;i++)P[i*w+c]=x[i]}}}
function vziInv(P,w,h,L){const[ws,hs]=vziSizes(w,h,L),m=Math.max(w,h),x=new Float64Array(m),t=new Float64Array(m);
  for(let l=L;l>=1;l--){const W=ws[l-1],H=hs[l-1];for(let c=0;c<W;c++){for(let i=0;i<H;i++)x[i]=P[i*w+c];vziI1(x,H,t);for(let i=0;i<H;i++)P[i*w+c]=x[i]}
    for(let y=0;y<H;y++){const o=y*w;for(let i=0;i<W;i++)x[i]=P[o+i];vziI1(x,W,t);for(let i=0;i<W;i++)P[o+i]=x[i]}}}
function vziBands(w,h,L){const[ws,hs]=vziSizes(w,h,L),B=[{o:0,l:L,x0:0,y0:0,bw:ws[L],bh:hs[L]}];
  for(let l=L;l>=1;l--){B.push({o:1,l,x0:ws[l],y0:0,bw:ws[l-1]-ws[l],bh:hs[l]});B.push({o:2,l,x0:0,y0:hs[l],bw:ws[l],bh:hs[l-1]-hs[l]});B.push({o:3,l,x0:ws[l],y0:hs[l],bw:ws[l-1]-ws[l],bh:hs[l-1]-hs[l]})}
  for(const b of B)b.par=b.o&&b.l<L?B.find(p=>p.o===b.o&&p.l===b.l+1):null;return B}
function vziLevels(w,h){let L=0,m=Math.min(w,h);while(L<6&&m>=16){m=(m+1)>>1;L++}return Math.max(1,L)}
/* context model, shared by encoder and decoder */
function vziModel(nc){nc=nc||24;return{Z:new Uint16Array(nc*12).fill(1024),U:new Uint16Array(nc*12*24).fill(1024),M:new Uint16Array(nc*12*24).fill(1024),S:new Uint16Array(nc*9).fill(1024)}}
const vziZB=m=>m<=0?0:Math.min(11,32-Math.clz32(m));
/* обход коэффициентов плоскости в порядке кодирования; f(index, cls, zctx, sctx, isLL, pred) */
function vziWalk(Q,w,B,g,f,Q0){const ab=Math.abs;
  for(const b of B){const isLL=b.o===0,lg=b.l===1?0:b.l===2?1:2,cls=isLL?18+g:(g*3+lg)*3+(b.o-1),p=b.par,o=b.o;
    for(let y=0;y<b.bh;y++)for(let x=0;x<b.bw;x++){const i=(b.y0+y)*w+b.x0+x,L=x>0?Q[i-1]:0,U=y>0?Q[i-w]:0,UL=x>0&&y>0?Q[i-w-1]:0,UR=y>0&&x+1<b.bw?Q[i-w+1]:0;
      if(isLL){let pr;if(x===0&&y===0)pr=0;else if(y===0)pr=L;else if(x===0)pr=U;else{const mx=Math.max(L,U),mn=Math.min(L,U);pr=UL>=mx?mn:UL<=mn?mx:L+U-UL}
        const gr=x>0&&y>0?ab(L-UL)+ab(U-UL):x>0?ab(L):ab(U);f(i,cls,vziZB(gr>>1),4,true,pr)}
      else{const L2=x>1?Q[i-2]:0,U2=y>1?Q[i-2*w]:0;let P=0,Pn=0;if(p){const px=Math.min(p.bw-1,x>>1),py=Math.min(p.bh-1,y>>1),pi=(p.y0+py)*w+p.x0+px;P=Q[pi];Pn=(px+1<p.bw?ab(Q[pi+1]):0)+(py+1<p.bh?ab(Q[pi+w]):0)}
        /* направление: у вертикальных деталей (HL) важнее сосед сверху, у горизонтальных (LH) — слева */
        const m=(o===1?ab(L)+3*ab(U):o===2?3*ab(L)+ab(U):2*ab(L)+2*ab(U))+ab(UL)+ab(UR)+ab(L2)+ab(U2)+2*ab(P)+Pn+(Q0?3*ab(Q0[i]):0);
        f(i,cls,vziZB(m),(Math.sign(L)+1)*3+Math.sign(U)+1,false,0)}}}}
function vziDecodeVal(rc,M,cls,z,s){if(!rc.bit(M.Z,cls*12+z))return 0;let n=0;while(n<22&&rc.bit(M.U,(cls*12+z)*24+n))n++;let x=1;if(n>0){x=2+rc.bit(M.M,(cls*12+z)*24+n);for(let i=1;i<n;i++)x=x*2+rc.dir()}return rc.bit(M.S,cls*9+s)?-x:x}
/* decode a VZI image → {w,h,d:RGBA Uint8ClampedArray} */
/* множитель шага для коэффициента: карта AQ задана блоками 8×8 пикселей; коэффициент слоя l покрывает (x·2^l, y·2^l) */
function vziAQ(map,mw,mh,b,x,y){if(!map)return 1;const bx=Math.min(mw-1,(x<<b.l)>>3),by=Math.min(mh-1,(y<<b.l)>>3);return map[by*mw+bx]}
function vziDecode(u8){const dv=new DataView(u8.buffer,u8.byteOffset,u8.byteLength);if(dv.getUint32(0,true)!==0x32495A56)throw new Error('not VZI2');
  const w=dv.getUint16(4,true),h=dv.getUint16(6,true),L=u8[8],mode=u8[9],np=u8[10],alpha=u8[11],ch=[u8[12],u8[13],u8[14],u8[15]],rb=dv.getFloat32(16,true);let o=20;
  const B=vziBands(w,h,L),pl=[];for(let p=0;p<np;p++){const g=u8[o++],st=[];for(let k=0;k<B.length;k++){st.push(dv.getFloat32(o,true));o+=4}pl.push({g,st})}
  const aq=u8[o++];let mw=0,mh=0;if(aq){mw=dv.getUint16(o,true);mh=dv.getUint16(o+2,true);o+=4}
  const rc=vzmRCD(u8.subarray(o)),N=w*h,planes=[];let map=null;
  if(aq){map=new Float32Array(mw*mh);const AM=vziModel();let prev=0;for(let k=0;k<mw*mh;k++){const v=vziDecodeVal(rc,AM,20,k%mw?Math.min(7,Math.abs(prev)):0,4)+prev;prev=v;map[k]=Math.pow(2,v/4)}}
  let Qfirst=null;for(const P of pl){const M=vziModel(),Q=new Int32Array(N);vziWalk(Q,w,B,P.g,(i,cls,z,s,isLL,pr)=>{const v=vziDecodeVal(rc,M,cls,z,s);Q[i]=isLL?pr+v:v},Qfirst);if(!Qfirst)Qfirst=Q;
    const F=new Float32Array(N);for(let bi=0;bi<B.length;bi++){const b=B[bi],st=P.st[bi];for(let y=0;y<b.bh;y++)for(let x=0;x<b.bw;x++){const i=(b.y0+y)*w+b.x0+x,q=Q[i],sq=st*vziAQ(map,mw,mh,b,x,y);F[i]=b.o===0?q*sq:q===0?0:(q>0?q+rb:q-rb)*sq}}
    vziInv(F,w,h,L);planes.push(F)}
  const d=new Uint8ClampedArray(N*4);
  for(let i=0;i<N;i++){const o4=i*4;if(mode===0){const Y=planes[0][i]+128,Co=planes[1][i],Cg=planes[2][i],t=Y-Cg;d[o4]=t+Co;d[o4+1]=Y+Cg;d[o4+2]=t-Co;d[o4+3]=alpha?planes[3][i]+128:255}
    else if(mode===1){const x=planes[0][i]+128,y=planes[1][i]+128;d[o4]=x;d[o4+1]=y;const nx=d[o4]/127.5-1,ny=d[o4+1]/127.5-1;d[o4+2]=Math.round((Math.sqrt(Math.max(0,1-nx*nx-ny*ny))*.5+.5)*255);d[o4+3]=255}
    else{d[o4]=d[o4+1]=d[o4+2]=255;d[o4+3]=255;for(let p=0;p<np-(alpha?1:0);p++)d[o4+ch[p]]=planes[p][i]+128;if(alpha)d[o4+3]=planes[np-1][i]+128}}
  return{w,h,d}}
/* ===== VZJ — own DCT-domain texture codec (for textures that come as JPEG): context-coded 8x8 coefficients ===== */
const VZJ_ZZ=new Uint8Array([0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63]);
const VZJ_KC=(()=>{const c=new Uint8Array(64),e=[1,3,6,10,15,21,28,36,45,55,64];for(let k=1;k<64;k++){let j=0;while(k>=e[j+1])j++;c[k]=j}return c})();
const VZJ_COS=(()=>{const t=new Float64Array(64);for(let x=0;x<8;x++)for(let u=0;u<8;u++)t[x*8+u]=(u?1:Math.SQRT1_2)*Math.cos((2*x+1)*u*Math.PI/16)/2;return t})();
function vzjIDCT(F,out,o,stride){const t=new Float64Array(64);for(let y=0;y<8;y++)for(let u=0;u<8;u++){let s=0;for(let v=0;v<8;v++)s+=VZJ_COS[y*8+v]*F[v*8+u];t[y*8+u]=s}
  for(let y=0;y<8;y++)for(let x=0;x<8;x++){let s=0;for(let u=0;u<8;u++)s+=VZJ_COS[x*8+u]*t[y*8+u];out[o+y*stride+x]=s+128}}
/* walk coefficients of one component in coding order (shared enc/dec): per block DC, count of nonzero AC, then AC in zigzag until count is reached */
function vzjWalkComp(C,bw,bh,g,io){const ab=Math.abs,NZ=new Uint8Array(bw*bh);
  for(let by=0;by<bh;by++)for(let bx=0;bx<bw;bx++){const b=(by*bw+bx)*64,L=bx>0?b-64:-1,U=by>0?b-bw*64:-1,UL=bx>0&&by>0?b-bw*64-64:-1;
    const dl=L>=0?C[L]:U>=0?C[U]:0,du=U>=0?C[U]:dl,dul=UL>=0?C[UL]:du;let pr;{const mx=Math.max(dl,du),mn=Math.min(dl,du);pr=L<0||U<0?dl:dul>=mx?mn:dul<=mn?mx:dl+du-dul}
    C[b]=io(20+g,vziZB(ab(dl-dul)+ab(du-dul)),4,C[b]-pr)+pr;
    let cnt=0;for(let k=1;k<64;k++)if(C[b+k])cnt++;const pn=((L>=0?NZ[b/64-1]:0)+(U>=0?NZ[b/64-bw]:0)+1)>>1,n=io(22+g,Math.min(11,pn>>1),4,cnt);NZ[b/64]=n;let rem=n;
    for(let k=1;k<64&&rem>0;k++){const lk=L>=0?C[L+k]:0,uk=U>=0?C[U+k]:0,pk=C[b+k-1],z=Math.min(5,vziZB(2*(ab(lk)+ab(uk))+ab(pk)))*2+(rem*3>64-k?1:0),v=io(24+g*40+Math.min(39,k-1),z,(Math.sign(lk)+1)*3+Math.sign(uk)+1,C[b+k]);C[b+k]=v;if(v)rem--}}}
/* decode VZJ → {w,h,d:RGBA} */
function vzjDecode(u8){const dv=new DataView(u8.buffer,u8.byteOffset,u8.byteLength);if(dv.getUint32(0,true)!==0x314A5A56)throw new Error('not VZJ');
  const w=dv.getUint16(4,true),h=dv.getUint16(6,true),nc=u8[8],Hm=u8[9],Vm=u8[10];let o=11;const comps=[];
  for(let c=0;c<nc;c++){const H=u8[o],V=u8[o+1],bw=dv.getUint16(o+2,true),bh=dv.getUint16(o+4,true);o+=6;const Q=new Uint16Array(64);for(let k=0;k<64;k++){Q[k]=dv.getUint16(o,true);o+=2}comps.push({H,V,bw,bh,Q})}
  const rc=vzmRCD(u8.subarray(o));
  for(const cp of comps){const M=vziModel(104),C=new Int32Array(cp.bw*cp.bh*64);vzjWalkComp(C,cp.bw,cp.bh,cp===comps[0]?0:1,(cls,z,s,v)=>vziDecodeVal(rc,M,cls,z,s));cp.C=C;
    /* dequantize + IDCT into plane */const pw=cp.bw*8,ph=cp.bh*8,P=new Float32Array(pw*ph),F=new Float64Array(64);
    for(let by=0;by<cp.bh;by++)for(let bx=0;bx<cp.bw;bx++){const b=(by*cp.bw+bx)*64;for(let k=0;k<64;k++)F[VZJ_ZZ[k]]=C[b+k]*cp.Q[k];vzjIDCT(F,P,by*8*pw+bx*8,pw)}cp.P=P;cp.pw=pw;cp.ph=ph}
  /* fancy upsampling (triangle filter) of subsampled components and YCbCr → RGB */
  const N=w*h,d=new Uint8ClampedArray(N*4),Y=comps[0];
  const samp=(cp,x,y)=>{const sx=cp.H/Hm,sy=cp.V/Vm;if(sx===1&&sy===1)return cp.P[y*cp.pw+x];const fx=(x+.5)*sx-.5,fy=(y+.5)*sy-.5,x0=Math.floor(fx),y0=Math.floor(fy),ax=fx-x0,ay=fy-y0,
    cx0=Math.max(0,x0),cx1=Math.min(cp.pw-1,x0+1),cy0=Math.max(0,y0),cy1=Math.min(cp.ph-1,y0+1),P=cp.P,pw=cp.pw;
    return(P[cy0*pw+cx0]*(1-ax)+P[cy0*pw+cx1]*ax)*(1-ay)+(P[cy1*pw+cx0]*(1-ax)+P[cy1*pw+cx1]*ax)*ay};
  for(let y=0;y<h;y++)for(let x=0;x<w;x++){const i=y*w+x,o4=i*4,yy=samp(Y,x,y);if(nc===1){d[o4]=d[o4+1]=d[o4+2]=yy}else{const cb=samp(comps[1],x,y)-128,cr=samp(comps[2],x,y)-128;
      d[o4]=yy+1.402*cr;d[o4+1]=yy-.344136*cb-.714136*cr;d[o4+2]=yy+1.772*cb}d[o4+3]=255}
  return{w,h,d,comps}}
/* ===== VZL — own lossless image codec: reversible YCoCg-R, MED prediction, gradient contexts, adaptive binary range coding ===== */
function vzlWalk(P,w,h,pl,io){const ab=Math.abs;let lastRun=0;
  for(let y=0;y<h;y++)for(let x=0;x<w;x++){const i=y*w+x,L=x>0?P[i-1]:y>0?P[i-w]:0,U=y>0?P[i-w]:L,UL=x>0&&y>0?P[i-w-1]:U,UR=y>0&&x+1<w?P[i-w+1]:U,LL=x>1?P[i-2]:L;
    const g=ab(L-UL)+ab(U-UL)+ab(UR-U)+ab(L-LL);
    /* режим серии: вокруг всё одинаковое — длина серии значений, равных L, одним числом */
    if(g===0&&x>0){let r=0;while(x+r<w&&P[i+r]===L)r++;const n=io(12+pl,Math.min(11,vziZB(lastRun)),4,r);lastRun=n;for(let k=0;k<n;k++)P[i+k]=L;x+=n;if(x>=w)continue;
      const i2=y*w+x,U2=y>0?P[i2-w]:L;P[i2]=io(18+pl,0,4,P[i2]-(U2!==L?U2:L))+(U2!==L?U2:L);continue}
    const mx=Math.max(L,U),mn=Math.min(L,U),pr=UL>=mx?mn:UL<=mn?mx:L+U-UL;P[i]=io(pl*2+(ab(L-U)>8?1:0),Math.min(11,vziZB(g)),4,P[i]-pr)+pr}}
function vzlCtx(P,i,x,y,w){const ab=Math.abs,L=x>0?P[i-1]:y>0?P[i-w]:0,U=y>0?P[i-w]:L,UL=x>0&&y>0?P[i-w-1]:U,UR=y>0&&x+1<w?P[i-w+1]:U,mx=Math.max(L,U),mn=Math.min(L,U),pr=UL>=mx?mn:UL<=mn?mx:L+U-UL,g=ab(L-UL)+ab(U-UL)+ab(UR-U);return[pr,g===0?0:g<4?1:g<16?2:3]}
function vzlDecode(u8){const dv=new DataView(u8.buffer,u8.byteOffset,u8.byteLength);if(dv.getUint32(0,true)!==0x314C5A56)throw new Error('not VZL');const w=dv.getUint32(4,true),h=dv.getUint32(8,true),np=u8[12],ycc=u8[13]&1,lz=u8[13]&2;
  const N=w*h,P=[];if(lz){const r=vzmLZD(u8.subarray(14));for(let p=0;p<np;p++){const A=new Int32Array(N);for(let y=0;y<h;y++)for(let x=0;x<w;x++){const i=y*w+x,[pr,c]=vzlCtx(A,i,x,y,w),z=r.int(p*4+c);A[i]=pr+(z&1?-(z+1)/2:z/2)}P.push(A)}}
  else{const rc=vzmRCD(u8.subarray(14));for(let p=0;p<np;p++){const M=vziModel(),A=new Int32Array(N);vzlWalk(A,w,h,Math.min(p,5),(c,z,s,v)=>vziDecodeVal(rc,M,c,z,s));P.push(A)}}
  const d=new Uint8ClampedArray(N*4);for(let i=0;i<N;i++){let r,g,b;if(ycc){const Y=P[0][i],Co=P[1][i],Cg=P[2][i],t=Y-(Cg>>1);g=Cg+t;b=t-(Co>>1);r=b+Co}else{r=P[0][i];g=np>1?P[1][i]:r;b=np>2?P[2][i]:r}
    d[i*4]=r;d[i*4+1]=g;d[i*4+2]=b;d[i*4+3]=np===4||(np===2&&!ycc)?P[np-1][i]:255}return{w,h,d}}
/* own PNG writer (stored zlib blocks — no third-party compression) */
function vzmPNG(d,w,h){const raw=new Uint8Array((w*4+1)*h);for(let y=0;y<h;y++){raw[y*(w*4+1)]=0;raw.set(d.subarray(y*w*4,(y+1)*w*4),y*(w*4+1)+1)}
  const nb=Math.ceil(raw.length/65535)||1,z=new Uint8Array(2+raw.length+nb*5+4);let p=0;z[p++]=0x78;z[p++]=0x01;
  for(let b=0;b<nb;b++){const s=b*65535,n=Math.min(65535,raw.length-s);z[p++]=b===nb-1?1:0;z[p++]=n&255;z[p++]=n>>8;z[p++]=(~n)&255;z[p++]=((~n)>>8)&255;z.set(raw.subarray(s,s+n),p);p+=n}
  let a=1,bb=0;for(let i=0;i<raw.length;i++){a=(a+raw[i])%65521;bb=(bb+a)%65521}z[p++]=bb>>8;z[p++]=bb&255;z[p++]=a>>8;z[p++]=a&255;
  const chunk=(t,data)=>{const c=new Uint8Array(12+data.length),v=new DataView(c.buffer);v.setUint32(0,data.length);for(let i=0;i<4;i++)c[4+i]=t.charCodeAt(i);c.set(data,8);v.setUint32(8+data.length,vzmCrc(c.subarray(4,8+data.length)));return c};
  const ih=new Uint8Array(13),iv=new DataView(ih.buffer);iv.setUint32(0,w);iv.setUint32(4,h);ih[8]=8;ih[9]=6;
  const parts=[new Uint8Array([137,80,78,71,13,10,26,10]),chunk('IHDR',ih),chunk('IDAT',z.subarray(0,p)),chunk('IEND',new Uint8Array(0))];let n=0;for(const q of parts)n+=q.length;const out=new Uint8Array(n);n=0;for(const q of parts){out.set(q,n);n+=q.length}return out}
function vzmOct(u,v){let z=1-Math.abs(u)-Math.abs(v),x=u,y=v;if(z<0){x=(1-Math.abs(v))*(u>=0?1:-1);y=(1-Math.abs(u))*(v>=0?1:-1)}const l=Math.hypot(x,y,z)||1;return[x/l,y/l,z/l]}
async function vzmDecode(u8){u8=u8 instanceof Uint8Array?u8:new Uint8Array(u8);const F=u8[0]===0x50&&u8[1]===0x4b?await vzmUnzip(u8):await vzaRead(u8),M=JSON.parse(new TextDecoder().decode(F['manifest.json'])),G=F['geometry.bin'],J=M.gltf;
  let n=0;const vu=()=>{let v=0,s=0,c;do{c=G[n++];v+=(c&127)*2**s;s+=7}while(c&128);return v},uz=v=>v&1?-(v+1)/2:v/2;
  const parts=[];let blen=0;J.bufferViews=[];const push=u=>{const pad=(4-blen%4)%4;if(pad){parts.push(new Uint8Array(pad));blen+=pad}J.bufferViews.push({buffer:0,byteOffset:blen,byteLength:u.length});parts.push(u);blen+=u.length;return J.bufferViews.length-1};
  const V3=M.v>=3,IX={},QP={},RAW=F['raw.bin'],RD={};if(V3)for(const k of['idx','pos','uv','nrm']){const st=M.streams&&M.streams[k];if(st)RD[k]=st.m==='lzb'?(()=>{const r=vzmLZD(F[st.f]),u=new Uint8Array(st.n);for(let q=0;q<st.n;q++)u[q]=r.int(q?u[q-1]>>4:0);return vzmVR(u)})():st.m==='lz'?vzmLZD(F[st.f]):st.m==='rc'?vzmRCD(F[st.f]):vzmVR(F[st.f])}
  for(const e of M.acc){n=e.off;const a=J.accessors[e.i];let out;
    if(V3){const r=vzmAcc3(e,RD,IX,RAW,QP);if(e.kind==='raw')out=r;else if(e.kind==='idx'||e.kind==='idxd'){out=new Uint8Array(r.buffer);a.componentType=5125}
      else if(e.kind==='nrm'){const M2=2**e.bits[0]-1,f=new Float32Array(e.count*3);for(let k=0;k<e.count;k++)f.set(vzmOct(r[k*2]/M2*2-1,r[k*2+1]/M2*2-1),k*3);out=new Uint8Array(f.buffer);a.componentType=5126;a.normalized=false}
      else{const nc=e.kind==='pos'?3:2,f=new Float32Array(e.count*nc);for(let k=0;k<e.count;k++)for(let c=0;c<nc;c++){const M2=2**e.bits[c]-1;f[k*nc+c]=e.mn[c]+(M2?r[k*nc+c]/M2:0)*(e.mx[c]-e.mn[c])}
        out=new Uint8Array(f.buffer);a.componentType=5126;a.normalized=false;if(e.kind==='pos'){const mn=[1e30,1e30,1e30],mx=[-1e30,-1e30,-1e30];for(let k=0;k<e.count;k++)for(let c=0;c<3;c++){mn[c]=Math.min(mn[c],f[k*3+c]);mx[c]=Math.max(mx[c],f[k*3+c])}a.min=mn;a.max=mx}}
      a.bufferView=push(out);a.byteOffset=0;continue}
    if(e.kind==='pos'||e.kind==='uv'){const nc=e.kind==='pos'?3:2,f=new Float32Array(e.count*nc);for(let c=0;c<nc;c++){const M2=2**e.bits[c]-1;let p=0;for(let k=0;k<e.count;k++){p+=uz(vu());f[k*nc+c]=e.mn[c]+(M2?p/M2:0)*(e.mx[c]-e.mn[c])}}
      out=new Uint8Array(f.buffer);a.componentType=5126;a.normalized=false;if(e.kind==='pos'){const mn=[1e30,1e30,1e30],mx=[-1e30,-1e30,-1e30];for(let k=0;k<e.count;k++)for(let c=0;c<3;c++){mn[c]=Math.min(mn[c],f[k*3+c]);mx[c]=Math.max(mx[c],f[k*3+c])}a.min=mn;a.max=mx}}
    else if(e.kind==='nrm'){const M2=2**e.bits-1,f=new Float32Array(e.count*3),Q=new Float64Array(e.count*2);for(let c=0;c<2;c++){let p=0;for(let k=0;k<e.count;k++){p+=uz(vu());Q[k*2+c]=p}}for(let k=0;k<e.count;k++)f.set(vzmOct(Q[k*2]/M2*2-1,Q[k*2+1]/M2*2-1),k*3);out=new Uint8Array(f.buffer);a.componentType=5126;a.normalized=false}
    else if(e.kind==='idx'){const u=new Uint32Array(e.count);let hw=0;for(let k=0;k<e.count;k++){const c=vu();u[k]=c===0?hw++:hw-c}out=new Uint8Array(u.buffer);a.componentType=5125}
    else if(e.kind==='idxd'){const u=new Uint32Array(e.count);let p=0;for(let k=0;k<e.count;k++){p+=uz(vu());u[k]=p}out=new Uint8Array(u.buffer);a.componentType=5125}
    else{const L=vu();out=G.slice(n,n+L)}
    a.bufferView=push(out);a.byteOffset=0}
  for(const im of M.img){const I=J.images[im.i];let b=F[im.file],mt=im.mime;if(im.planar){const u=await vzmUnplanar(b,im.planar);if(u){b=u;mt='image/png'}}if(mt==='image/x-vzi'||mt==='image/x-vzj'||mt==='image/x-vzl'){const r=mt==='image/x-vzj'?vzjDecode(b):mt==='image/x-vzl'?vzlDecode(b):vziDecode(b);b=vzmPNG(r.d,r.w,r.h);mt='image/png'}I.bufferView=push(b);I.mimeType=mt}
  if(M.img.some(im=>im.mime==='image/avif')){J.extensionsUsed=[...new Set([...(J.extensionsUsed||[]),'EXT_texture_avif'])];for(const t of J.textures||[]){const im=M.img.find(x=>x.i===t.source);if(im&&im.mime==='image/avif')t.extensions=Object.assign(t.extensions||{},{EXT_texture_avif:{source:t.source}})}}
  J.buffers=[{byteLength:blen}];const bin=new Uint8Array(blen+(4-blen%4)%4);let o=0;for(const p of parts){bin.set(p,o);o+=p.length}
  let js=new TextEncoder().encode(JSON.stringify(J));const jp=(4-js.length%4)%4;if(jp){const t=new Uint8Array(js.length+jp);t.set(js);t.fill(32,js.length);js=t}
  const total=28+js.length+bin.length,glb=new ArrayBuffer(total),gv=new DataView(glb),U=new Uint8Array(glb);gv.setUint32(0,0x46546C67,true);gv.setUint32(4,2,true);gv.setUint32(8,total,true);
  gv.setUint32(12,js.length,true);gv.setUint32(16,0x4E4F534A,true);U.set(js,20);gv.setUint32(20+js.length,bin.length,true);gv.setUint32(24+js.length,0x004E4942,true);U.set(bin,28+js.length);return glb}

/* Command line (Node.js 18+):
     node model.vzm                → model.glb   (the .vzm file unpacks itself)
     node model.vzm list           → list of the files inside
     node model.vzm extract        → folder model_files/ with manifest.json, geo_*.bin, textures/
     node vzm-decoder.js other.vzm → other.glb  (standalone decoder) */
if(typeof process!=='undefined'&&process.argv&&typeof require!=='undefined'&&typeof module!=='undefined'&&require.main===module){(async()=>{const fs=require('fs'),path=require('path'),a=process.argv.slice(2);
  const inp=/\.vzm$/i.test(a[0]||'')?a.shift():__filename,cmd=a[0]||'',u=new Uint8Array(fs.readFileSync(inp)),base=inp.replace(/\.(vzm|js)$/i,'');
  if(inp===__filename&&vzaFind(u)<0){console.log('usage: node vzm-decoder.js model.vzm [out.glb|list|extract]');return}
  if(cmd==='list'){const h=u[0]===0x50?Object.entries(await vzmUnzip(u)).map(([name,d])=>({name,size:d.length,len:d.length})):await vzaRead(u,true);for(const e of h)console.log(String(e.size).padStart(10),String(e.len).padStart(10),e.name);return}
  if(cmd==='extract'){const F=u[0]===0x50?await vzmUnzip(u):await vzaRead(u),dir=base+'_files';for(const k in F){const f=path.join(dir,k);fs.mkdirSync(path.dirname(f),{recursive:true});fs.writeFileSync(f,F[k])}console.log('готово / done:',dir);return}
  const g=await vzmDecode(u),out=cmd||base+'.glb';fs.writeFileSync(out,Buffer.from(g));console.log('готово / done:',out,g.byteLength,'bytes')})().catch(e=>{console.error(e.message);process.exit(1)})}
if(typeof module!=='undefined')module.exports={vzmDecode,vzaRead};
