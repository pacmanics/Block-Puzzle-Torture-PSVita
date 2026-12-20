// Build-time oracle. Only binary data, never script code, goes to the device.
'use strict';
const fs=require('fs'),vm=require('vm');
const host=fs.readFileSync('index.html','utf8'), bin=fs.readFileSync('bin.js','utf8');
function section(s,a,b) {
 const i=s.indexOf(a), j=s.indexOf(b,i);
 if(i<0||j<i)throw Error(a);return s.slice(i,j);
}
const src=[section(host,'const clamp = (v','/* ---------- 0b.'),
 section(host,'const PALETTE = [','];')+'];',
 section(host,'function createLevelCast(', '// The lift lasts'),
 section(host,'function faceRect(', 'const MOODS ='),
 section(host,'function fpx(', '\n'),
 section(host,'const FACE_PTS =', 'function recFaceOpts('),
 section(bin,'const BIN_ROUNDS_RAW','function rescueAnswer('),
 '({createLevelCast,rescuePuzzle,dataPuzzle,partsFor,recFace})'].join('\n');
const api=vm.runInNewContext(src,{window:{__PUZZLES__:JSON.parse(section(host,'window.__PUZZLES__=', ';').split('=')[1])},newPiece:p=>({...p,id:++id})});
let id=0;
function encodeFragment(arr, b, face) {
 const point = q => {
  const u = Math.round(q * 256);
  if (u < -32768 || u > 32767) throw Error('Fragment coordinate out of range');
  arr.push(u & 255, (u >> 8) & 255);
 };
 point(face.cx + b.w / 2);
 point(face.cz + b.h / 2);
 point(face.w);
 arr.push(face.arms.reduce((mask, arm) => mask | (arm.s < 0 ? 1 : 2), 0));
 for (const dir of [-1, 1]) {
  const arm = face.arms.find(arm => arm.s === dir);
  if (!arm) continue;
  point(arm.x + b.w / 2);
  point(arm.z + b.h / 2);
 }
}
function encode(p,main=false){
 const blocks=p.pieces||p.bodies;
 const arr=[p.n,p.cuts,p.K||0,blocks.length];
 for(let i=0;i<p.n*p.n;i++)arr.push(p.outside?.includes(i)?1:p.defects?.includes(i)?({hole:2,nail:3,sog:4}[p.kinds[p.defects.indexOf(i)]]||2):0);
 for(const b of blocks){
 const plan=main?p.plan[b.id]:b.plan;
 const sm=plan?.seam,keep=plan?.keep;
 const coords=q=>q?[q.x,q.y]:[255,255];
 const idx=keep?Object.keys(keep):[];
 const indices=idx.map(Number);
 const src = b.isPart && b.src;
 const fragment = src && api.recFace({ ...src, face: !!b.hasFace }, api.partsFor(src.cells, src.axis, src.k));
 const face = fragment ? fragment.alive : b.isPart || main ? (b.hasFace ?? true) : true;
 const decal = fragment?.alive ? fragment.spec : null;
 arr.push(b.color??0,+!!b.canCut,+!!face,b.isPart ? (decal ? 3 : 1) : 0,sm?(sm.axis==='v'?1:2):0,sm?.k||0,
 ...coords(plan?.pos||(plan?.type==="parts"&&keep[0])||b.sols?.[0]),indices.length);
 for(const i of indices)arr.push(i,...coords(keep[i]));
 arr.push(b.cells.length,...b.cells.flat());
 if (decal) encodeFragment(arr, b, decal);
 }
 return Buffer.from(arr);
}
let list=[];
for(let i=1;i<=128;i++)list.push(encode(api.createLevelCast(i),true));
for(let i=1;i<=1572;i++)list.push(encode(api.rescuePuzzle(i)));
for(let tier=0;tier<6;tier++)for(let set=0;set<8;set++)for(let t=0;t<8;t++)list.push(encode(api.dataPuzzle({tier,set,t})));
const table=Buffer.alloc((list.length+1)*4);
let offset=table.length;
for(const [i,b] of list.entries()){table.writeUInt32LE(offset,i*4);offset+=b.length;}
table.writeUInt32LE(offset,list.length*4);
fs.writeFileSync('build/assets/levels.dat',Buffer.concat([table,...list]));
console.log('Packed',list.length,'level records');
