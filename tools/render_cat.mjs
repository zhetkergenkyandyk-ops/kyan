import {createRequire} from 'module';import http from 'http';import fs from 'fs';import path from 'path';
const {chromium}=createRequire(import.meta.url)('/opt/node-tools/node_modules/playwright'.replace(/.*/,()=>process.env.PWM));
const G=new URL('../game',import.meta.url).pathname;
const srv=http.createServer((q,r)=>{let u=decodeURIComponent(q.url.split('?')[0]);let f=u.startsWith('/g/')?G+u.slice(2):path.join(process.cwd(),u);try{const b=fs.readFileSync(f);r.setHeader('content-type',{'.js':'text/javascript','.html':'text/html','.png':'image/png'}[path.extname(f)]||'application/octet-stream');r.end(b)}catch{r.statusCode=404;r.end()}}).listen(8123);
const b=await chromium.launch({args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});const p=await b.newPage();p.on('console',m=>console.log(m.text().slice(0,200)));p.on('pageerror',e=>console.log('ERR',e.message));
await p.goto('http://localhost:8123/models_cat.html');await p.waitForFunction('window.ready');
const save=async(f,o)=>{const d=await p.evaluate(o=>shot(o),o);fs.writeFileSync(`${G}/assets/ui/${f}.png`,Buffer.from(d.split(',')[1],'base64'))};
for(const n of process.argv[2]?process.argv[2].split(','):['banana','ginger','caramel','coconut','box','floors','chef','coffee','milk','honey','lemon','mint','chili','choco','fish','cream','matcha','icecream','berry','star','moon','ice','hot','book','news','coin'])await save('i_'+n,{build:n,ry:n==='milk'?-.55:n==='fish'?0:-.25,el:n==='matcha'?.55:.18,w:192,h:192});
await b.close();srv.close();
