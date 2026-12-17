const {chromium}=require('playwright');const fs=require('fs');const http=require('http');const path=require('path');
const root=__dirname;
const srv=http.createServer((q,s)=>{const f=path.join(root,decodeURIComponent(q.url.split('?')[0].split('#')[0]));
 fs.readFile(f,(e,d)=>{if(e){s.writeHead(404);s.end();return;}const t=f.endsWith('.js')?'text/javascript':f.endsWith('.html')?'text/html':'application/octet-stream';s.writeHead(200,{'Content-Type':t});s.end(d);});}).listen(8765);
(async()=>{const b=await chromium.launch({args:['--use-gl=swiftshader','--enable-unsafe-swiftshader']});
 const shots=JSON.parse(fs.readFileSync(process.argv[2]));
 for(const [name,P] of Object.entries(shots)){
  const p=await b.newPage({viewport:{width:P.w||1600,height:P.h||1000}});
  p.on('console',m=>{if(m.type()==='error')console.log(name,m.text())});
  await p.goto('http://127.0.0.1:8765/index.html#'+encodeURIComponent(JSON.stringify(P)));
  await p.waitForFunction('window.DONE===true',{timeout:120000});
  await p.screenshot({path:process.argv[3]+'/'+name+'.png'}); await p.close(); console.log('shot',name);}
 await b.close(); srv.close();})();
