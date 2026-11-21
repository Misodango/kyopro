#!/usr/bin/env node
// Run the unmodified official WebAssembly generator on precommitted system seeds.
import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import {fileURLToPath, pathToFileURL} from 'node:url';

const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'..');
const sourceDir=path.join(root,'.research/random_holdout');
const modulePath=path.join(sourceDir,'jdd9gfQC.mjs');
const wasmPath=path.join(sourceDir,'jdd9gfQC_bg.wasm');
const {initSync,gen,GenOption}=await import(pathToFileURL(modulePath));
initSync({module:fs.readFileSync(wasmPath)});
const hash=b=>crypto.createHash('sha256').update(b).digest('hex');
const sourceChecks=[];
for(let i=0;i<3;i++){
  const o=new GenOption();const generated=gen(String(i),o);o.free();
  const original=fs.readFileSync(path.join(root,`data/ahc051/${String(i).padStart(4,'0')}.txt`),'utf8');
  if(generated!==original)throw new Error(`Official generator differs from bundled case ${i}`);
  sourceChecks.push({seed:String(i),byte_identical:true,sha256:hash(generated)});
}
const plan=JSON.parse(fs.readFileSync(path.join(root,'results/random_holdout/system_sample.json')));
const destination=path.join(root,'data/ahc051-system');fs.mkdirSync(destination,{recursive:true});
const cases=[];
for(const row of plan.cases){
  const o=new GenOption();const input=gen(row.seed,o);o.free();
  const dims=input.split('\n',1)[0].trim().split(/\s+/).map(Number);
  if(dims.some((x,i)=>x!==Number(row[['N','M','K'][i]])))throw new Error(`Metadata mismatch ${row.file}`);
  const file=path.join(destination,`${row.file}.txt`);
  if(fs.existsSync(file)&&fs.readFileSync(file,'utf8')!==input)throw new Error(`Refusing changed input ${file}`);
  fs.writeFileSync(file,input);
  cases.push({...row,path:path.relative(root,file),sha256:hash(input),bytes:Buffer.byteLength(input)});
}
const manifest={created_utc:new Date().toISOString(),generator_url:'https://img.atcoder.jp/ahc051/jdd9gfQC.js',wasm_url:'https://img.atcoder.jp/ahc051/jdd9gfQC_bg.wasm',generator_sha256:hash(fs.readFileSync(modulePath)),wasm_sha256:hash(fs.readFileSync(wasmPath)),sampling_plan_sha256:hash(fs.readFileSync(path.join(root,'results/random_holdout/system_sample.json'))),bundled_case_verification:sourceChecks,cases};
fs.writeFileSync(path.join(destination,'provenance.json'),JSON.stringify(manifest,null,2)+'\n');
console.log(JSON.stringify({generated:cases.length,destination,verified_bundled_cases:sourceChecks.length,verified_system_metadata:true}));
