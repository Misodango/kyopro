#!/usr/bin/env node
// Reconstruct every original AHC051 system input; retain seeds as decimal strings.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {fileURLToPath,pathToFileURL} from 'node:url';
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..');
const dir=path.join(root,'.research/random_holdout');
const js=path.join(dir,'jdd9gfQC.mjs'), wasm=path.join(dir,'jdd9gfQC_bg.wasm');
const m=await import(pathToFileURL(js));m.initSync({module:fs.readFileSync(wasm)});
const hash=x=>crypto.createHash('sha256').update(x).digest('hex');
for(let i=0;i<3;i++){
  const o=new m.GenOption();const s=m.gen(String(i),o);o.free();
  if(s!==fs.readFileSync(path.join(root,`data/ahc051/${String(i).padStart(4,'0')}.txt`),'utf8'))throw new Error('Bundled input differs');
}
const csv=path.join(root,'results/random_holdout/standings/ahc051-input.csv');
const lines=fs.readFileSync(csv,'utf8').trim().split(/\r?\n/);
if(lines.shift()!=='file,seed,N,M,K'||lines.length!==2000)throw new Error('Unexpected system input metadata');
const dest=path.join(root,'data/ahc051-system-all');fs.mkdirSync(dest,{recursive:true});
const cases=[];
for(const line of lines){
  const [file,seed,N,M,K]=line.split(',');
  const o=new m.GenOption();const input=m.gen(seed,o);o.free();
  const dims=input.split('\n',1)[0].trim().split(/\s+/).map(Number);
  if(dims.some((x,i)=>x!==Number([N,M,K][i])))throw new Error(`Metadata mismatch ${file}`);
  const p=path.join(dest,`${file}.txt`);
  if(fs.existsSync(p)&&fs.readFileSync(p,'utf8')!==input)throw new Error('Existing input changed');
  fs.writeFileSync(p,input);
  cases.push({file,seed,N:Number(N),M:Number(M),K:Number(K),path:path.relative(root,p),sha256:hash(input)});
}
fs.writeFileSync(path.join(dest,'provenance.json'),JSON.stringify({
  created_utc:new Date().toISOString(),source_url:'https://img.atcoder.jp/ahc_standings/ahc051/input.csv',
  metadata_sha256:hash(fs.readFileSync(csv)),generator_sha256:hash(fs.readFileSync(js)),
  wasm_sha256:hash(fs.readFileSync(wasm)),cases
},null,2)+'\n');
console.log(JSON.stringify({generated:cases.length,destination:dest,official_metadata_verified:true}));
