// SPDX-License-Identifier: GPL-3.0-only
const assert=require("node:assert/strict"),fs=require("node:fs"),path=require("node:path"),C=require("../../studio/core.js");
const dir=process.argv[2],existing=fs.readFileSync(path.join(dir,"reference.MXT"));
assert.deepEqual(Buffer.from(C.encode(C.decode(existing))),existing);
for(const [w,h] of [[2,2],[8,8],[3,7]]) {
  const bank=C.fill(w,h,"fm"),bytes=C.encode(bank);assert.equal(bytes.length,16+w*h*1536);
  assert.deepEqual(C.decode(bytes).pcm,bank.pcm);
  const damaged=bytes.slice();damaged[20]^=1;assert.throws(()=>C.decode(damaged),/CRC/);
  assert.throws(()=>C.decode(bytes.subarray(0,-1)));
  for(let l=0;l<6;l++)for(let i=0;i<w*h;i++){
    const t=C.frame(bank,l,i),s=C.spectrum(t);
    assert.ok(Math.abs(t.reduce((a,b)=>a+b,0)/128)<1);
    for(let k=C.CAPS[l];k<32;k++)assert.ok(Math.hypot(s.re[k],s.im[k])<1,"harmonic cap");
  }
  fs.writeFileSync(path.join(dir,"studio-"+w+"x"+h+".MXT"),bytes);
}
const bank=C.fill(2,2,"sine"),orig=C.frame(bank,0,1).slice();
const rate=48000,hz=200,pcm=Float32Array.from({length:rate/10},(_,i)=>.25+Math.sin(2*Math.PI*i*hz/rate)*.4+.2*Math.sin(2*Math.PI*3*i*hz/rate));
assert.ok(Math.abs(C.estimatePitch([pcm],rate,0)-hz)<1);
const spec=C.extract([pcm],rate,0,hz);
assert.ok(Math.abs(spec.im[0]-.4)<.002);assert.ok(Math.abs(spec.im[2]-.2)<.002);
assert.throws(()=>C.extract([pcm],rate,99,hz));
C.setSpectrum(bank,0,spec);assert.deepEqual(C.frame(bank,0,1),orig);
assert.ok(Math.abs(C.frame(bank,0,0).reduce((a,b)=>a+b,0))<128);
const resized=C.resize(bank,8,8);assert.deepEqual(C.frame(resized,0,1),orig);
const center=C.mixFrame(bank,0,.5,.5);
for(let i=0;i<128;i++)assert.equal(center[i],[0,1,2,3].reduce((s,j)=>s+C.frame(bank,0,j)[i],0)/4);
assert.equal(C.preview(bank,0,0,440,48000).level,0);
assert.ok(C.preview(bank,0,0,4000,48000).level>0);
fs.writeFileSync(path.join(dir,"studio-sample.MXT"),C.encode(bank));
console.log("Studio MTR1 byte-identical round trip, dimensions, CRC, spectral bands, sample extraction, cell preservation and XY PASS");
