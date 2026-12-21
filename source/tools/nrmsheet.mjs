import {NodeIO} from '@gltf-transform/core';import sharp from 'sharp';
const io=new NodeIO(); const out=process.argv[2]; const tiles=[];
for(const f of process.argv.slice(3)){const d=await io.read(f); for(const m of d.getRoot().listMaterials()){for(const [k,t] of [['N',m.getNormalTexture()],['B',m.getBaseColorTexture()]]){ if(!t) continue; const s=t.getSize(); if(!s||s[0]<256) continue; tiles.push({name:k+' '+f.split('/').slice(-2).join('/')+':'+m.getName(), img:Buffer.from(t.getImage())})}}}
const S=256, cols=6, rows=Math.ceil(tiles.length/cols);
const comp=await Promise.all(tiles.map(async (t,i)=>({input: await sharp(t.img).resize(S,S,{fit:'fill'}).removeAlpha().png().toBuffer(), left:(i%cols)*S, top:Math.floor(i/cols)*S})));
await sharp({create:{width:cols*S,height:rows*S,channels:3,background:'#000'}}).composite(comp).png().toFile(out);
tiles.forEach((t,i)=>console.log(i,t.name));
