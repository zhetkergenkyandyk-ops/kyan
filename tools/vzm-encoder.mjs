// VZM3 encoder (matches vzm-decoder.js): node enc.mjs in.glb out.vzm
import fs from 'fs';import zlib from 'zlib';
import {NodeIO,VertexLayout} from '@gltf-transform/core';
import {ALL_EXTENSIONS} from '@gltf-transform/extensions';
import {dequantize,reorder,prune} from '@gltf-transform/functions';
import {MeshoptEncoder,MeshoptDecoder} from 'meshoptimizer';
const D=new Function(fs.readFileSync(new URL('./vzm-decoder.js',import.meta.url),'utf8')+';return{vzmPred,vzmPredict,vzmGeoN2,vzmCrc,vzmDecode}')();
export const DEC=D;
// ---- range encoder mirroring vzmRCD ----
function RCE(){const out=[];let low=0,range=0xFFFFFFFF,cache=0,cs=1;const T=new Uint16Array(128*32).fill(1024),H=new Uint16Array(128*32*4).fill(1024),LN=new Uint8Array(16);
 const shift=()=>{if(low<0xFF000000||low>=0x100000000){const c=low>=0x100000000?1:0;let t=cache;do{out.push((t+c)&255);t=0xFF}while(--cs!==0);cache=Math.floor((low%0x100000000)/0x1000000)}cs++;low=(low%0x1000000)*256};
 const norm=()=>{while(range<16777216){range=(range*256)>>>0;shift()}};
 const bit=(P,i,b)=>{const pr=P[i],bound=(range>>>11)*pr;if(!b){range=bound;P[i]=pr+((2048-pr)>>5)}else{low+=bound;range=(range-bound)>>>0;P[i]=pr-(pr>>5)}norm()};
 const dir=b=>{range=range>>>1;if(b)low+=range;norm()};
 return{int(c0,v){if(!(v>=0)||v!==Math.floor(v))throw new Error('bad int '+v);const ctx=c0*8+LN[c0],x=v+1,n=Math.floor(Math.log2(x));let m=1;
   for(let i=4;i>=0;i--){const b=(n>>i)&1;bit(T,ctx*32+m,b);m=(m<<1)|b}LN[c0]=n>7?7:n;const na=Math.min(n,2);let t=1;
   for(let i=0;i<n;i++){const b=Math.floor(x/2**(n-1-i))&1;if(i<na){bit(H,(ctx*32+n)*4+t,b);t=(t<<1)|b}else dir(b)}},
  finish(){for(let i=0;i<5;i++)shift();return new Uint8Array(out)}}}
const zz=v=>v>=0?2*v:-2*v-1;
function octQ(x,y,z,M){const l=Math.abs(x)+Math.abs(y)+Math.abs(z);if(!(l>0))return[M>>1,M>>1];let u=x/l,v=y/l;if(z<0){const a=(1-Math.abs(v))*(u>=0?1:-1),b=(1-Math.abs(u))*(v>=0?1:-1);u=a;v=b}return[Math.round((u*.5+.5)*M),Math.round((v*.5+.5)*M)]}
const POSB=+(process.env.POSB||14),NB=+(process.env.NB||10);
export async function encode(inp){
 await MeshoptEncoder.ready;await MeshoptDecoder.ready;
 const io=new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({'meshopt.decoder':MeshoptDecoder,'meshopt.encoder':MeshoptEncoder}).setVertexLayout(VertexLayout.SEPARATE);
 const doc=await io.readBinary(new Uint8Array(fs.readFileSync(inp)));const root=doc.getRoot();
 root.listExtensionsUsed().filter(e=>/meshopt/.test(e.extensionName)).forEach(e=>e.dispose());
 await doc.transform(dequantize());
 root.listExtensionsUsed().filter(e=>/quantization/.test(e.extensionName)).forEach(e=>e.dispose());
 for(const m of root.listMeshes())for(const p of m.listPrimitives()){const t=p.getAttribute('TANGENT');if(t)p.setAttribute('TANGENT',null)}
 await doc.transform(prune({keepAttributes:true}),reorder({encoder:MeshoptEncoder,target:'size'}));
 const glb=await io.writeBinary(doc);encode.last=glb;const dv=new DataView(glb.buffer,glb.byteOffset);const jl=dv.getUint32(12,true),J=JSON.parse(new TextDecoder().decode(glb.subarray(20,20+jl)));
 const bin=glb.subarray(28+jl,28+jl+dv.getUint32(20+jl,true));
 const CS={5120:1,5121:1,5122:2,5123:2,5125:4,5126:4},NC={SCALAR:1,VEC2:2,VEC3:3,VEC4:4,MAT2:4,MAT3:9,MAT4:16};
 const raw=i=>{const a=J.accessors[i],bv=J.bufferViews[a.bufferView],es=CS[a.componentType]*NC[a.type],st=bv.byteStride||es,o=(bv.byteOffset||0)+(a.byteOffset||0),u=new Uint8Array(a.count*es);for(let k=0;k<a.count;k++)u.set(bin.subarray(o+k*st,o+k*st+es),k*es);return u};
 const arr=i=>{const a=J.accessors[i],u=raw(i);const C={5121:Uint8Array,5123:Uint16Array,5125:Uint32Array,5126:Float32Array,5120:Int8Array,5122:Int16Array}[a.componentType];return new C(u.buffer)};
 // roles
 const role={};const setR=(i,r)=>{if(i===undefined)return;if(!role[i])role[i]=r};
 for(const m of J.meshes)for(const p of m.primitives){const A=p.attributes;if(p.indices!==undefined)setR(p.indices,{k:'idx'});
  if(A.POSITION!==undefined&&J.accessors[A.POSITION].componentType===5126)setR(A.POSITION,{k:'pos',pred:p.indices});
  for(const n in A)if(/^TEXCOORD_/.test(n)&&J.accessors[A[n]].componentType===5126)setR(A[n],{k:'uv',pred:p.indices});
  if(A.NORMAL!==undefined&&J.accessors[A.NORMAL].componentType===5126)setR(A.NORMAL,{k:'nrm',pred:p.indices,npos:A.POSITION})}
 // morph target accessors etc → raw
 const ord={idx:0,pos:1,uv:2,nrm:3,raw:4},list=J.accessors.map((a,i)=>({i,r:role[i]||{k:'raw'}}));
 list.sort((a,b)=>ord[a.r.k]-ord[b.r.k]||a.i-b.i);
 const E={idx:RCE(),pos:RCE(),uv:RCE(),nrm:RCE()},used={};const rawParts=[];let rawLen=0;const IX={},QP={},acc=[];
 for(const {i,r} of list){const a=J.accessors[i];
  if(a.sparse)throw new Error('sparse');
  if(r.k==='raw'){const u=raw(i);acc.push({i,kind:'raw',off:rawLen,len:u.length});rawParts.push(u);rawLen+=u.length;continue}
  used[r.k==='idx'?'idx':r.k]=1;
  if(r.k==='idx'){const v=arr(i),rc=E.idx;let hw=0,ok=true;for(let k=0;k<v.length;k++){if(v[k]===hw)hw++;else if(v[k]>hw){ok=false;break}}
   const U=new Uint32Array(v);hw=0;if(ok){for(let k=0;k<U.length;k++){const x=U[k];if(x===hw){rc.int(7+k%3,0);hw++}else rc.int(7+k%3,hw-x)}acc.push({i,kind:'idx',count:a.count})}
   else{let p=0;for(let k=0;k<U.length;k++){rc.int(10,zz(U[k]-p));p=U[k]}acc.push({i,kind:'idxd',count:a.count})}
   IX[i]=U;continue}
  const f=arr(i),n=a.count,nc=r.k==='pos'?3:2,base=r.k==='pos'?0:r.k==='uv'?3:5,rc=E[r.k],e={i,kind:r.k,count:n};
  const pred=r.pred!==undefined&&IX[r.pred]?r.pred:undefined;if(pred!==undefined)e.pred=pred;
  const Q=new Int32Array(n*nc);
  if(r.k==='nrm'){const M=2**NB-1;e.bits=[NB,NB];for(let k=0;k<n;k++){const q=octQ(f[k*3],f[k*3+1],f[k*3+2],M);Q[k*2]=q[0];Q[k*2+1]=q[1]}}
  else{const mn=[],mx=[],bits=[];for(let c=0;c<nc;c++){let lo=1e30,hi=-1e30;for(let k=0;k<n;k++){const v=f[k*nc+c];if(v<lo)lo=v;if(v>hi)hi=v}if(!(lo<=hi)){lo=hi=0}mn.push(lo);mx.push(hi)}
   if(r.k==='pos'){const ext=Math.max(...mx.map((v,c)=>v-mn[c]))||1,step=ext/(2**POSB-1);for(let c=0;c<3;c++)bits.push(Math.max(1,Math.min(24,Math.ceil(Math.log2((mx[c]-mn[c])/step+1)))))}
   else for(let c=0;c<2;c++)bits.push(Math.max(8,Math.min(18,Math.ceil(Math.log2((mx[c]-mn[c])*4096+1)))));
   e.mn=mn;e.mx=mx;e.bits=bits;
   for(let c=0;c<nc;c++){const M=2**bits[c]-1,d=mx[c]-mn[c];for(let k=0;k<n;k++)Q[k*nc+c]=d>0?Math.round((f[k*nc+c]-mn[c])/d*M):0}}
  // dup (positions only)
  let DP=null;if(r.k==='pos'){DP=new Int32Array(n);const seen=new Map();for(let k=0;k<n;k++){const key=Q[k*3]+','+Q[k*3+1]+','+Q[k*3+2],j=seen.get(key);if(j!==undefined)DP[k]=k-j;seen.set(key,k)}
   if(DP.some(x=>x)){e.dup=1;for(let k=0;k<n;k++)rc.int(13,DP[k])}else DP=null}
  // normals from geometry
  let GN=null;if(r.k==='nrm'&&r.npos!==undefined&&QP[r.npos]&&pred!==undefined){e.npos=r.npos;e.nw=1;const G2=D.vzmGeoN2(QP[r.npos].Q,QP[r.npos].e,IX[pred],n,NB);GN=G2.S;
   const dist=(k,A)=>Math.abs(A[k*2]-Q[k*2])+Math.abs(A[k*2+1]-Q[k*2+1]);
   for(let k=0;k<n;k++){const s0=G2.S[k*2],w0=G2.W[k*2];if(w0<0)continue;if(s0<0){GN[k*2]=w0;GN[k*2+1]=G2.W[k*2+1];continue}
    if(s0!==w0||G2.S[k*2+1]!==G2.W[k*2+1]){const useW=dist(k,G2.W)<dist(k,G2.S)?1:0;rc.int(14,useW);if(useW){GN[k*2]=w0;GN[k*2+1]=G2.W[k*2+1]}}}}
  const P=pred!==undefined?D.vzmPred(IX[pred],n):null;
  for(let c=0;c<nc;c++){const M=2**e.bits[c]-1;for(let k=0;k<n;k++){if(DP&&DP[k])continue;const g=GN&&GN[k*2]>=0?GN[k*2+c]:D.vzmPredict(P,Q,k,nc,c,M);rc.int(base+c,zz(Q[k*nc+c]-g))}}
  if(r.k==='pos')QP[i]={Q,e};acc.push(e)}
 // files
 const F={},streams={};for(const k in used){const f='s_'+k+'.bin';F[f]=E[k].finish();streams[k]={f,m:'rc'}}
 const rb=new Uint8Array(rawLen);{let o=0;for(const p of rawParts){rb.set(p,o);o+=p.length}}F['raw.bin']=rb;
 const img=[];(J.images||[]).forEach((im,i)=>{if(im.bufferView===undefined)return;const bv=J.bufferViews[im.bufferView],file='textures/img'+i+(im.mimeType==='image/png'?'.png':im.mimeType==='image/jpeg'?'.jpg':'.webp');F[file]=bin.slice(bv.byteOffset||0,(bv.byteOffset||0)+bv.byteLength);img.push({i,file,mime:im.mimeType})});
 delete J.buffers;delete J.bufferViews;for(const a of J.accessors){delete a.bufferView;delete a.byteOffset}for(const im of J.images||[])delete im.bufferView;
 F['manifest.json']=new TextEncoder().encode(JSON.stringify({v:3,gltf:J,acc,img,streams}));
 // VZD3 container
 const names=Object.keys(F),hd=[],data=[];for(const nm of names){const u=F[nm];let m=0,d=u;if(/\.(json|bin)$/.test(nm)&&!/^s_/.test(nm)){const z=zlib.deflateRawSync(u,{level:9});if(z.length<u.length){m=1;d=z}}hd.push({nm,m,size:u.length,len:d.length,crc:D.vzmCrc(u)});data.push(d)}
 const te=new TextEncoder();let hl=6;for(const h of hd)hl+=2+te.encode(h.nm).length+13;const tot=hl+data.reduce((s,d)=>s+d.length,0),B=new Uint8Array(tot),bv=new DataView(B.buffer);
 bv.setUint32(0,0x3344415A,true);bv.setUint16(4,hd.length,true);let o=6;for(const h of hd){const nb=te.encode(h.nm);bv.setUint16(o,nb.length,true);B.set(nb,o+2);o+=2+nb.length;B[o]=h.m;bv.setUint32(o+1,h.size,true);bv.setUint32(o+5,h.len,true);bv.setUint32(o+9,h.crc,true);o+=13}
 for(const d of data){B.set(d,o);o+=d.length}
 // stuff '*' and wrap
 let st=0;for(const c of B)if(c===0x2A)st++;const head=te.encode('/*VZ'+'DATA\n'),out=new Uint8Array(head.length+B.length+st+2);out.set(head);let p=head.length;for(const c of B){out[p++]=c;if(c===0x2A)out[p++]=0}out[p++]=0x2A;out[p++]=0x2F;
 return out}
if(process.argv[1]&&process.argv[1].endsWith('vzm-encoder.mjs')){const [,,i,o]=process.argv;const u=await encode(i);fs.writeFileSync(o,u);console.log(i.split('/').pop(),fs.statSync(i).size,'->',u.length)}
