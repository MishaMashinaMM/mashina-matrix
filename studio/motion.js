/* SPDX-License-Identifier: GPL-3.0-only
 * MXM1 preset codec and firmware-matched XY path evaluator.
 */
(function(root){
  "use strict";
  const names=["OFF","ORBIT","FIG 8","SPIRAL","TRIANGLE","ZIGZAG","WANDER"];
  const divisions=["4 BAR","2 BAR","1 BAR","1/2","1/4","1/8 D","1/4 T","1/8","1/8 T","1/16","1/16 T","1/32"];
  const units=[384,192,96,48,24,18,16,12,8,6,4,3],Q=32768,TURN=4294967296;
  const keys=["path","rate","dx","dy","mode","phase","rotation","seed"];
  const min=[0,-12,0,0,0,0,0,0],max=[6,127,127,127,1,127,127,127];
  const clamp=(v,a,b)=>Math.max(a,Math.min(b,v));
  const table=Int16Array.from({length:1024},(_,i)=>Math.round(32767*Math.sin(2*Math.PI*i/1024)));
  const mul=(a,b)=>Math.floor(a*b/Q)||0;
  const lerp=(a,b,f)=>a+Math.trunc((b-a)*f/Q);
  const sine=p=>{p>>>=0;const i=p>>>22,a=table[i],b=table[(i+1)&1023];return a+mul(b-a,(p>>>7)&32767);};
  function defaults(){return {name:"ORBIT",path:1,rate:40,dx:100,dy:100,mode:0,phase:0,rotation:0,seed:0};}
  function check(p){
    if(!p||typeof p.name!=="string"||!/^\x20*[\x20-\x7e]{1,12}$/.test(p.name)||p.name.length>12)throw Error("Motion name must be 1–12 printable ASCII characters.");
    keys.forEach((k,i)=>{if(!Number.isInteger(p[k])||p[k]<min[i]||p[k]>max[i])throw Error("Invalid motion "+k+".");});
  }
  function crc(b){
    let c=0xffffffff;for(let i=0;i<28;i++){c^=b[i];for(let j=0;j<8;j++)c=(c>>>1)^((c&1)?0xedb88320:0);}
    return (~c)>>>0;
  }
  function encode(p){
    check(p);const b=new Uint8Array(32),v=new DataView(b.buffer);
    b.set([77,88,77,49]);v.setUint32(4,32,true);
    for(let i=0;i<p.name.length;i++)b[8+i]=p.name.charCodeAt(i);
    keys.forEach((k,i)=>b[20+i]=p[k]-min[i]);v.setUint32(28,crc(b),true);return b;
  }
  function decode(input){
    const b=input instanceof Uint8Array?input:new Uint8Array(input);
    if(b.length!==32||String.fromCharCode(...b.subarray(0,4))!=="MXM1")throw Error("Not a 32-byte MXM1 motion.");
    const v=new DataView(b.buffer,b.byteOffset,b.byteLength);
    if(v.getUint32(4,true)!==32||v.getUint32(28,true)!==crc(b))throw Error("Invalid MXM1 size or CRC.");
    let name="",ended=false;
    for(let i=8;i<20;i++){const c=b[i];if(!c)ended=true;else{if(ended||c<32||c>126)throw Error("Invalid motion name.");name+=String.fromCharCode(c);}}
    const p={name};keys.forEach((k,i)=>p[k]=b[20+i]+min[i]);check(p);return p;
  }
  function hash(x){
    x=(x^(x>>>16))>>>0;x=Math.imul(x,0x7feb352d)>>>0;
    x=(x^(x>>>15))>>>0;x=Math.imul(x,0x846ca68b)>>>0;return (x^(x>>>16))>>>0;
  }
  const tri=[[0,32767],[-28377,-16384],[28377,-16384]],zig=[[-32767,-32767],[32767,-19660],[-32767,-6553],[32767,6553],[-32767,19660],[32767,32767]];
  function point(path,seed,ph){
    ph>>>=0;
    if(path>=1&&path<=3){
      let x=sine((ph+0x40000000)>>>0),y=sine(path===2?(ph*2)>>>0:ph);
      if(path===3){const r=(ph<0x80000000?ph:0xffffffff-ph)>>>16;x=mul(x,r);y=mul(y,r);}
      return [x,y];
    }
    if(path>=4&&path<=6){
      const n=path===4?3:path===5?6:8,pos=ph*n,i=Math.floor(pos/TURN),j=(i+1)%n;
      let f=(pos>>>0)>>>17;
      if(path===6){const a=hash(seed*8+i+1),b=hash(seed*8+j+1);f=mul(mul(f,f),3*Q-2*f);
        return [lerp((a&65535)-Q,(b&65535)-Q,f),lerp((a>>>16)-Q,(b>>>16)-Q,f)];}
      const p=path===4?tri:zig;return [lerp(p[i][0],p[j][0],f),lerp(p[i][1],p[j][1],f)];
    }
    return [0,0];
  }
  function offset(p,ph){
    if(!p.path||(!p.dx&&!p.dy))return [0,0];
    let [x,y]=point(p.path,p.seed,(ph+p.phase*33554432)>>>0);
    if(p.rotation){const r=p.rotation*33554432,si=sine(r),co=sine(r+0x40000000);
      [x,y]=[mul(x,co)-mul(y,si),mul(x,si)+mul(y,co)];}
    return [mul(clamp(x,-Q,Q-1),p.dx*128),mul(clamp(y,-Q,Q-1),p.dy*128)];
  }
  function position(p,phase,x,y){
    const [dx,dy]=offset(p,Math.floor(((phase%1+1)%1)*TURN)>>>0);
    return [x,y].map((a,i)=>Math.floor(clamp(Math.round(clamp(a,0,1)*127)*256+(i?dy:dx),0,127*256)*128/127)/Q);
  }
  function hz(rate,bpm=120){
    if(rate>=0)return .05*800**(rate/127);
    return clamp(bpm,20,300)*24/(60*units[-rate-1]);
  }
  const api={names,divisions,keys,defaults,encode,decode,offset,position,hz};
  if(typeof module!=="undefined"&&module.exports)module.exports=api;else root.MatrixMotion=api;
})(globalThis);
