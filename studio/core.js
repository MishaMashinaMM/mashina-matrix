/* SPDX-License-Identifier: GPL-3.0-only
 * MASHINA MATRIX Studio — MTR1 codec and periodic waveform tools.
 */
(function(root) {
  "use strict";
  const N = 128, CAPS = [32,16,8,4,2,1], TAU = Math.PI*2;
  const clamp = (v,a,b) => Math.max(a,Math.min(b,v));
  const sin = Array.from({length:32},(_,h)=>Float64Array.from({length:N},(_,i)=>Math.sin(TAU*(h+1)*i/N)));
  const cos = Array.from({length:32},(_,h)=>Float64Array.from({length:N},(_,i)=>Math.cos(TAU*(h+1)*i/N)));
  const shape = (w,h) => {
    if(!Number.isInteger(w)||!Number.isInteger(h)||w<2||w>8||h<2||h>8)throw Error("Matrix dimensions must be 2–8.");
  };
  const size = (w,h) => {shape(w,h);return 16+w*h*N*2*CAPS.length;};
  function crc(bytes) {
    let c=0xffffffff;
    for(let i=0;i<bytes.length;i++){
      if(i>=12&&i<16)continue;
      c^=bytes[i];for(let j=0;j<8;j++)c=(c>>>1)^((c&1)?0xedb88320:0);
    }
    return (~c)>>>0;
  }
  function create(w,h) {
    shape(w,h);
    return {w,h,pcm:new Int16Array(w*h*N*CAPS.length)};
  }
  function index(bank,level,cell) {return (level*bank.w*bank.h+cell)*N;}
  function frame(bank,level,cell) {const i=index(bank,level,cell);return bank.pcm.subarray(i,i+N);}
  function decode(input) {
    const b=input instanceof Uint8Array?input:new Uint8Array(input);
    if(b.length<16||b.length>size(8,8)||String.fromCharCode(...b.subarray(0,4))!=="MTR1")throw Error("Not an MTR1 matrix.");
    const w=b[4],h=b[5];shape(w,h);
    const v=new DataView(b.buffer,b.byteOffset,b.byteLength);
    if(b[6]!==7||b[7]!==6||b.length!==size(w,h)||v.getUint32(8,true)!==b.length-16)throw Error("Invalid MTR1 dimensions or length.");
    if(v.getUint32(12,true)!==crc(b))throw Error("MTR1 CRC mismatch.");
    const bank=create(w,h);for(let i=0;i<bank.pcm.length;i++)bank.pcm[i]=v.getInt16(16+i*2,true);
    return bank;
  }
  function encode(bank) {
    const b=new Uint8Array(size(bank.w,bank.h)),v=new DataView(b.buffer);
    if(bank.pcm.length!==(b.length-16)/2)throw Error("Invalid matrix payload.");
    b.set([77,84,82,49,bank.w,bank.h,7,6]);v.setUint32(8,b.length-16,true);
    for(let i=0;i<bank.pcm.length;i++)v.setInt16(16+i*2,bank.pcm[i],true);
    v.setUint32(12,crc(b),true);return b;
  }
  function spectrum(samples) {
    if(samples.length!==N)throw Error("Expected one 128-point cycle.");
    const re=new Float64Array(32),im=new Float64Array(32);
    for(let h=0;h<32;h++)for(let i=0;i<N;i++){re[h]+=samples[i]*cos[h][i]*2/N;im[h]+=samples[i]*sin[h][i]*2/N;}
    return {re,im};
  }
  function harmonicCycle(spec,cap) {
    return Float64Array.from({length:N},(_,i)=>{
      let v=0;for(let h=0;h<cap;h++)v+=spec.re[h]*cos[h][i]+spec.im[h]*sin[h][i];return v;
    });
  }
  function bands(spec) {return CAPS.map(c=>harmonicCycle(spec,c));}
  function peak(tables) {let p=0;for(const t of tables)for(const v of t)p=Math.max(p,Math.abs(v));return p;}
  function put(bank,cell,tables,scale) {
    if(cell<0||cell>=bank.w*bank.h||!Number.isFinite(scale))throw Error("Invalid cell or level.");
    tables.forEach((t,l)=>{const dst=frame(bank,l,cell);for(let i=0;i<N;i++)dst[i]=clamp(Math.round(t[i]*scale),-32768,32767);});
  }
  function setSpectrum(bank,cell,spec,normalize=true,gain=1) {
    const t=bands(spec), p=peak(t);
    const scale=normalize?(p?30000/p:0):Math.min(1,p?32767/p:1);
    put(bank,cell,t,scale*clamp(gain,0,1));
  }
  function synth(kind,brightness=1,shapeValue=.5) {
    const re=new Float64Array(32),im=new Float64Array(32);
    const b=clamp(brightness,0,1),s=clamp(shapeValue,0,1);
    if(kind==="fm"){
      const ratio=1+Math.round(7*s),depth=b*4;
      return spectrum(Float64Array.from({length:N},(_,i)=>{const t=TAU*i/N;return Math.sin(t+depth*Math.sin(ratio*t));}));
    }
    for(let h=1;h<=32;h++){
      let a=0;
      if(kind==="sine")a=h===1?1:0;
      else if(kind==="saw")a=1/h;
      else if(kind==="square")a=h%2?1/h:0;
      else if(kind==="triangle")a=h%2?((h%4===1?1:-1)/(h*h)):0;
      else if(kind==="pulse") {const duty=.08+.84*s; re[h-1]=2*Math.sin(Math.PI*h*duty)/(Math.PI*h)*Math.pow(b,h-1);continue;}
      else if(kind==="formant")a=(.12+Math.exp(-((h-(2+5*s))**2)/2.89)+.65*Math.exp(-((h-(8+12*b))**2)/6.76))/Math.sqrt(h);
      else if(kind==="additive")a=(h%2?1:.2+.8*s)*(1+1.2*s*Math.exp(-((h-(3+12*b))**2)/7.84))/h**(2.5-1.6*b);
      else throw Error("Unknown waveform.");
      im[h-1]=a*(kind==="additive"||kind==="formant"?1:Math.pow(b,h-1));
    }
    return {re,im};
  }
  function fill(w,h,kind) {
    const bank=create(w,h),tables=[];for(let y=0;y<h;y++)for(let x=0;x<w;x++)tables.push(bands(synth(kind,x/(w-1),y/(h-1))));
    let p=0;for(const t of tables)p=Math.max(p,peak(t));
    tables.forEach((t,i)=>put(bank,i,t,p?30000/p:0));return bank;
  }
  function resize(old,w,h) {
    const bank=fill(w,h,"sine");
    for(let l=0;l<6;l++)for(let y=0;y<Math.min(h,old.h);y++)for(let x=0;x<Math.min(w,old.w);x++)
      frame(bank,l,y*w+x).set(frame(old,l,y*old.w+x));
    return bank;
  }
  function rotate(spec,cycles) {
    for(let h=0;h<32;h++){const a=TAU*(h+1)*cycles,r=spec.re[h],j=spec.im[h];spec.re[h]=r*Math.cos(a)+j*Math.sin(a);spec.im[h]=j*Math.cos(a)-r*Math.sin(a);}
    return spec;
  }
  // Linear fractional sampling over one explicitly selected fundamental period.
  // No endpoint duplication. DFT resynthesis strips DC and limits all six bands.
  function extract(channels,rate,startMs,hz) {
    if(!channels.length||!Number.isFinite(rate)||rate<=0||!Number.isFinite(startMs)||startMs<0||!Number.isFinite(hz)||hz<20||hz>4000)throw Error("Choose a valid start and pitch (20–4000 Hz).");
    const start=startMs*rate/1000,period=rate/hz;
    if(start+period>channels[0].length-1)throw Error("One complete cycle must fit within the sample.");
    const cycle=Float64Array.from({length:N},(_,i)=>{
      // Average source sub-samples when downsampling (reduces high-frequency foldover).
      const steps=Math.max(1,Math.ceil(period/N));let sum=0;
      for(let j=0;j<steps;j++){const at=start+(i+j/steps)*period/N,k=Math.floor(at),f=at-k;
        for(const c of channels)sum+=c[k]*(1-f)+c[k+1]*f;}
      return sum/(steps*channels.length);
    });
    return spectrum(cycle);
  }
  // Advisory pitch estimate: downsample a short window, compare normalized
  // autocorrelation peaks and favor the earliest credible periodic match.
  // Manual frequency remains authoritative for complex/inharmonic samples.
  function estimatePitch(channels,rate,startMs) {
    if(!channels.length||!Number.isFinite(startMs)||startMs<0||!Number.isFinite(rate)||rate<=0)throw Error("Invalid sample selection.");
    const step=Math.max(1,Math.floor(rate/8000)),r=rate/step,start=Math.floor(startMs*rate/1000);
    const count=Math.min(Math.floor((channels[0].length-start)/step),Math.round(r*.16));
    const lo=Math.max(2,Math.floor(r/1600)),hi=Math.min(Math.ceil(r/40),Math.floor(count/3));
    if(hi<=lo+2)throw Error("Not enough audio for pitch estimation.");
    const values=Float64Array.from({length:count},(_,i)=>{let v=0;for(const c of channels)for(let j=0;j<step;j++)v+=c[start+i*step+j];return v/(channels.length*step);});
    const mean=values.reduce((a,b)=>a+b,0)/count;for(let i=0;i<count;i++)values[i]-=mean;
    const scores=new Float64Array(hi+1);
    for(let lag=lo;lag<=hi;lag++){let a=0,b=0,c=0;for(let i=0;i<count-lag;i++){a+=values[i]*values[i+lag];b+=values[i]**2;c+=values[i+lag]**2;}scores[lag]=b*c>1e-12?a/Math.sqrt(b*c):0;}
    const peaks=[];for(let i=lo+1;i<hi;i++)if(scores[i]>=scores[i-1]&&scores[i]>=scores[i+1])peaks.push(i);
    const best=Math.max(0,...peaks.map(i=>scores[i]));
    if(best<.65)throw Error("No reliable pitch detected. Enter the fundamental manually.");
    const k=peaks.find(i=>scores[i]>=Math.max(.65,best*.90)),a=scores[k-1],b=scores[k],c=scores[k+1],den=a-2*b+c;
    return r/(k+(den?clamp(.5*(a-c)/den,-.5,.5):0));
  }
  function mixFrame(bank,level,x,y) {
    x=clamp(x,0,1)*(bank.w-1);y=clamp(y,0,1)*(bank.h-1);
    const ix=Math.floor(x),iy=Math.floor(y),nx=Math.min(ix+1,bank.w-1),ny=Math.min(iy+1,bank.h-1),fx=x-ix,fy=y-iy;
    const a=frame(bank,level,iy*bank.w+ix),b=frame(bank,level,iy*bank.w+nx),c=frame(bank,level,ny*bank.w+ix),d=frame(bank,level,ny*bank.w+nx);
    return Float64Array.from({length:N},(_,i)=>((a[i]*(1-fx)+b[i]*fx)*(1-fy)+(c[i]*(1-fx)+d[i]*fx)*fy));
  }
  function preview(bank,x,y,hz,rate) {
    let l=0;while(l<5&&hz/rate>.4/CAPS[l])l++;
    const t=mixFrame(bank,l,x,y);
    if(l<5){const end=.4/CAPS[l],f=clamp((hz/rate-end*.875)/(end*.125),0,1);if(f){const b=mixFrame(bank,l+1,x,y);for(let i=0;i<N;i++)t[i]=t[i]*(1-f)+b[i]*f;}}
    const s=spectrum(t);return {level:l,spec:s};
  }
  const api={N,CAPS,size,create,frame,encode,decode,spectrum,bands,peak,setSpectrum,synth,fill,resize,rotate,extract,estimatePitch,mixFrame,preview};
  if(typeof module!=="undefined"&&module.exports)module.exports=api;else root.MatrixCore=api;
})(globalThis);
