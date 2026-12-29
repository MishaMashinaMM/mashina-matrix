// SPDX-License-Identifier: GPL-3.0-only
const assert=require("node:assert/strict"),fs=require("node:fs"),M=require("../../studio/motion.js");
const phases=[0,1,0x01234567,0x10000000,0x40000000,0x7fffffff,0x80000000,0xc0000000,0xffffffff];
const samples=[];
for(let path=0;path<7;path++)for(let variant=0;variant<4;variant++){
  const p={...M.defaults(),name:"PATH "+path, path,rate:[-12,-1,0,127][variant],
    dx:[0,127,100,73][variant],dy:[127,0,100,29][variant],mode:variant%2,
    phase:[0,16,63,127][variant],rotation:[0,32,71,127][variant],seed:[0,1,42,127][variant]};
  const record=M.encode(p);assert.deepEqual(M.decode(record),p);assert.deepEqual(M.encode(M.decode(record)),record);
  const bad=record.slice();bad[22]^=1;assert.throws(()=>M.decode(bad),/CRC/);
  const rows=Buffer.alloc(phases.length*12);
  phases.forEach((ph,i)=>{const [x,y]=M.offset(p,ph);rows.writeUInt32LE(ph,i*12);rows.writeInt32LE(x,i*12+4);rows.writeInt32LE(y,i*12+8);
    assert.ok(Math.abs(x)<=16384 && Math.abs(y)<=16384);
    if(!p.path||!p.dx)assert.equal(x,0);if(!p.path||!p.dy)assert.equal(y,0);});
  samples.push(Buffer.from(record),rows);
}
assert.throws(()=>M.encode({...M.defaults(),rate:-13}));
assert.throws(()=>M.encode({...M.defaults(),path:7}));
assert.throws(()=>M.encode({...M.defaults(),name:"été"}));
assert.throws(()=>M.decode(new Uint8Array(31)));
assert.equal(M.hz(-1,120),.125);assert.equal(M.hz(-5,120),2);assert.equal(M.hz(0),.05);assert.equal(M.hz(127),40);
const p={...M.defaults(),dx:127,dy:127};
assert.deepEqual(M.position(p,0,.5,.5),M.position(p,1,.5,.5));
assert.ok(M.position(p,0,1,1).every(x=>x>=0&&x<=1));
fs.writeFileSync(process.argv[2],Buffer.concat(samples));
console.log("Studio MXM1 codec, all motion paths, ranges, phase wrapping, tempo and clipping PASS");
