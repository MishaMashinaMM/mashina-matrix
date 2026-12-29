/* SPDX-License-Identifier: GPL-3.0-only */
"use strict";
const C=MatrixCore,M=MatrixMotion,$=id=>document.getElementById(id);
let bank=C.fill(4,4,"additive"),cell=0,clipboard=null,dirty=false,audio=null,osc=null,gain=null,sample=null,sampleRequest=0,openRequest=0;
const x=() => Number($("x").value)/1000,y=()=>Number($("y").value)/1000;
const freq=()=>440*2**((Number($("note").value)-69)/12);
const range=id=>Number($(id).value);
let motion=M.defaults(),motionDirty=false,motionRunning=false,motionClock=0,motionLast=0,motionFrame=0,motionDrawTime=0,motionLoad=0;
let traceKey="",trace=[];
function actualXY(){return motionRunning?M.position(motion,motionClock,x(),y()):[x(),y()];}
function motionTempo(){const v=Number($("motionBpm").value);return Number.isFinite(v)?Math.max(20,Math.min(300,v)):120;}
function syncMotionControls(){
  $("motionName").value=motion.name;$("motionPath").value=motion.path;$("motionMode").value=motion.mode;$("motionSeed").value=motion.seed;
  $("motionDx").value=motion.dx;$("motionDy").value=motion.dy;$("motionPhase").value=motion.phase;$("motionRotation").value=motion.rotation;
  $("motionTiming").value=motion.rate<0?"sync":"free";
  if(motion.rate<0)$("motionDivision").value=motion.rate;else $("motionRate").value=motion.rate;
  motionLabels();
}
function motionLabels(){
  for(const [id,key] of [["motionDx","dx"],["motionDy","dy"],["motionPhase","phase"],["motionRotation","rotation"]])
    $(id+"Val").value=Math.round(motion[key]*100/127)+"%";
  $("motionRateVal").value=M.hz(Math.max(0,motion.rate)).toFixed(2)+" Hz";
  const sync=motion.rate<0;$("motionRateRow").hidden=sync;$("motionDivRow").hidden=!sync;$("motionBpmRow").hidden=!sync;
  $("motionSeed").disabled=motion.path!==6;
}
function readMotion(){
  motion={name:$("motionName").value,path:range("motionPath"),rate:$("motionTiming").value==="sync"?range("motionDivision"):range("motionRate"),
    dx:range("motionDx"),dy:range("motionDy"),mode:range("motionMode"),phase:range("motionPhase"),rotation:range("motionRotation"),seed:Math.round(Math.max(0,Math.min(127,range("motionSeed"))))};
  motionDirty=true;motionLabels();updateMorph();
}
function animateMotion(now){
  if(!motionRunning)return;
  if(motionLast)motionClock=(motionClock+Math.max(0,now-motionLast)/1000*M.hz(motion.rate,motionTempo()))%1;
  motionLast=now;
  // Avoid replacing the Web Audio periodic wave more than 30 times/second.
  if(now-motionDrawTime>=33){motionDrawTime=now;updateMorph();}
  motionFrame=requestAnimationFrame(animateMotion);
}
function resetMotion(){motionClock=0;motionLast=0;updateMorph();}
function endMotion(){
  motionRunning=false;cancelAnimationFrame(motionFrame);motionLast=0;
  $("motionRun").textContent="Preview motion";$("motionRun").setAttribute("aria-pressed","false");
  updateMorph();
}
function status(message,error=false){$("status").textContent=message;$("status").classList.toggle("error",error);}
function run(fn){try{fn();}catch(e){status(e.message,true);}}
function option(select,value,label=value){const el=document.createElement("option");el.value=value;el.textContent=label;select.append(el);}
for(let i=2;i<=8;i++){option($("width"),i);option($("height"),i);}
for(let i=1;i<=32;i++)option($("harmonic"),i);
for(let i=24;i<=96;i++)option($("note"),i,["C","C♯","D","D♯","E","F","F♯","G","G♯","A","A♯","B"][i%12]+(Math.floor(i/12)-1));
$("note").value=48;
function plot(canvas,samples,color="#71d7df"){
  const g=canvas.getContext("2d"),w=canvas.width,h=canvas.height;
  g.clearRect(0,0,w,h);g.strokeStyle="#34404d";g.beginPath();g.moveTo(0,h/2);g.lineTo(w,h/2);g.stroke();
  g.strokeStyle=color;g.lineWidth=1.5;g.beginPath();
  for(let i=0;i<=samples.length;i++){const px=i*w/samples.length,py=h/2-samples[i%samples.length]/32768*(h*.44);if(i===0)g.moveTo(px,py);else g.lineTo(px,py);}g.stroke();
}
function pad(id){
  const el=$(id),g=el.getContext("2d"),w=el.width,h=el.height,m=14;
  g.clearRect(0,0,w,h);g.strokeStyle="#34404d";g.lineWidth=1;
  for(let i=0;i<bank.w;i++){const a=m+i*(w-2*m)/(bank.w-1);g.beginPath();g.moveTo(a,m);g.lineTo(a,h-m);g.stroke();}
  for(let i=0;i<bank.h;i++){const a=m+i*(h-2*m)/(bank.h-1);g.beginPath();g.moveTo(m,a);g.lineTo(w-m,a);g.stroke();}
  const [ax,ay]=actualXY();
  if(motion.path){
    const key=[motion.path,motion.dx,motion.dy,motion.phase,motion.rotation,motion.seed,x(),y()].join("/");
    if(key!==traceKey){traceKey=key;trace=Array.from({length:129},(_,i)=>M.position(motion,i/128,x(),y()));}
    g.strokeStyle="#71d7df";g.lineWidth=1.5;g.beginPath();
    trace.forEach(([tx,ty],i)=>{const a=m+tx*(w-2*m),b=m+ty*(h-2*m);if(i===0)g.moveTo(a,b);else g.lineTo(a,b);});g.stroke();
    g.fillStyle="#9daebc";g.fillRect(m+x()*(w-2*m)-3,m+y()*(h-2*m)-3,6,6);
  }
  const px=m+ax*(w-2*m),py=m+ay*(h-2*m);g.strokeStyle="#f3bf56";g.lineWidth=2;g.beginPath();g.moveTo(px,m);g.lineTo(px,h-m);g.moveTo(m,py);g.lineTo(w-m,py);g.stroke();g.fillStyle="#f3bf56";g.beginPath();g.arc(px,py,6,0,Math.PI*2);g.fill();
}
function updateMorph(){
  $("xo").value=Math.round(x()*100)+"%";$("yo").value=Math.round(y()*100)+"%";pad("xy");pad("motionPlot");
  const [ax,ay]=actualXY();const p=C.preview(bank,ax,ay,freq(),audio?.sampleRate||48000);
  $("band").textContent="Band "+(p.level+1)+" / "+C.CAPS[p.level]+" harmonics";
  plot($("mixed"),C.mixFrame(bank,p.level,ax,ay));
  if(osc){
    const real=new Float32Array(33),imag=new Float32Array(33);
    for(let i=0;i<32;i++){real[i+1]=p.spec.re[i]/32768;imag[i+1]=p.spec.im[i]/32768;}
    osc.setPeriodicWave(audio.createPeriodicWave(real,imag,{disableNormalization:true}));
    osc.frequency.setTargetAtTime(freq(),audio.currentTime,.015);
  }
}
function refreshHarmonic(){
  const s=C.spectrum(C.frame(bank,0,cell)),i=range("harmonic")-1;
  $("amp").value=(Math.hypot(s.re[i],s.im[i])/30000*100).toFixed(2);
  $("phase").value=(Math.atan2(s.re[i],s.im[i])*180/Math.PI).toFixed(1);
}
function selectCell(i,move=true){
  cell=i;for(const [j,b] of Array.from($("matrix").children).entries())b.setAttribute("aria-pressed",String(j===cell));
  const col=i%bank.w+1,row=Math.floor(i/bank.w)+1;
  $("selected").textContent=$("cellLabel").textContent="X"+col+" · Y"+row;
  plot($("wave"),C.frame(bank,0,cell));refreshHarmonic();
  if(move){$("x").value=Math.round((col-1)*1000/(bank.w-1));$("y").value=Math.round((row-1)*1000/(bank.h-1));}
  updateMorph();
}
function drawMatrix(){
  $("width").value=bank.w;$("height").value=bank.h;
  const bytes=C.size(bank.w,bank.h),kib=Math.ceil(bytes/4096)*4;
  $("size").textContent=bytes.toLocaleString()+" B · "+kib+" KiB on FM1";
  $("matrix").style.setProperty("--cols",bank.w);$("matrix").replaceChildren();
  for(let i=0;i<bank.w*bank.h;i++){
    const b=document.createElement("button"),canvas=document.createElement("canvas"),label=document.createElement("span");
    b.className="cell";b.type="button";canvas.width=128;canvas.height=56;
    label.textContent=(i%bank.w+1)+":"+(Math.floor(i/bank.w)+1);
    b.setAttribute("aria-label","Cell "+label.textContent);b.append(canvas,label);
    b.addEventListener("click",()=>selectCell(i));$("matrix").append(b);plot(canvas,C.frame(bank,0,i));
  }
  selectCell(Math.min(cell,bank.w*bank.h-1));
}
function changed(message){
  dirty=true;plot($("matrix").children[cell].firstChild,C.frame(bank,0,cell));selectCell(cell,false);status(message);
}
function mayReplace(){return !dirty||confirm("Replace the current unsaved matrix? Export it first if you need it.");}
$("fill").onclick=()=>run(()=>{if(!mayReplace())return;bank=C.fill(bank.w,bank.h,$("family").value);dirty=true;drawMatrix();status("Generated all cells with shared normalization.");});
$("resize").onclick=()=>run(()=>{const w=range("width"),h=range("height");if(w===bank.w&&h===bank.h)return;
  if((w<bank.w||h<bank.h)&&!confirm("Shrinking permanently discards cells outside the new matrix. Continue?"))return;
  const cx=cell%bank.w,cy=Math.floor(cell/bank.w);bank=C.resize(bank,w,h);cell=Math.min(cy,h-1)*w+Math.min(cx,w-1);dirty=true;drawMatrix();status("Matrix resized; overlapping cells preserved.");});
$("generate").onclick=()=>run(()=>{C.setSpectrum(bank,cell,C.synth($("kind").value,range("brightness")/100,range("shape")/100));changed("Generated selected cell.");});
$("copy").onclick=()=>{clipboard=C.CAPS.map((_,l)=>C.frame(bank,l,cell).slice());$("paste").disabled=false;status("Copied selected cell.");};
$("paste").onclick=()=>run(()=>{if(!clipboard)return;clipboard.forEach((t,l)=>C.frame(bank,l,cell).set(t));changed("Pasted cell across all six pitch bands.");});
$("harmonic").onchange=refreshHarmonic;
$("applyHarmonic").onclick=()=>run(()=>{const s=C.spectrum(C.frame(bank,0,cell)),i=range("harmonic")-1,a=range("amp")*300,p=range("phase")*Math.PI/180;
  if(!Number.isFinite(a)||a<0||a>60000||!Number.isFinite(p))throw Error("Invalid harmonic controls.");
  s.re[i]=a*Math.sin(p);s.im[i]=a*Math.cos(p);C.setSpectrum(bank,cell,s,false);changed("Harmonic updated; six bands regenerated.");});
$("applyRotate").onclick=()=>run(()=>{const r=range("rotate");if(!Number.isFinite(r))throw Error("Invalid phase rotation.");C.setSpectrum(bank,cell,C.rotate(C.spectrum(C.frame(bank,0,cell)),r/360),false);changed("Cycle rotated.");});
$("normalize").onclick=()=>run(()=>{C.setSpectrum(bank,cell,C.spectrum(C.frame(bank,0,cell)));changed("Cell normalized across all pitch bands.");});
$("open").onchange=async e=>{
  const f=e.target.files[0];e.target.value="";if(!f)return;const token=++openRequest;
  try{if(f.size>C.size(8,8))throw Error("MXT is too large.");const next=C.decode(await f.arrayBuffer());if(token!==openRequest||!mayReplace())return;
    bank=next;cell=0;dirty=false;$("name").value=f.name.replace(/\.mxt$/i,"").toUpperCase().replace(/[^A-Z0-9_-]/g,"").slice(0,8)||"MATRIX";drawMatrix();status("MXT loaded; original six-band data preserved.");
  }catch(err){status(err.message,true);}
};
$("export").onclick=()=>run(()=>{
  const name=$("name").value.trim().toUpperCase();if(!/^[A-Z0-9_-]{1,8}$/.test(name))throw Error("Use 1–8 filename characters: A–Z, 0–9, hyphen or underscore.");
  const bytes=C.encode(bank),url=URL.createObjectURL(new Blob([bytes],{type:"application/octet-stream"})),a=document.createElement("a");a.href=url;a.download=name+".MXT";a.click();setTimeout(()=>URL.revokeObjectURL(url),3000);dirty=false;status(name+".MXT exported. Copy it to the USB MATRIX folder.");
});
function channels(){return Array.from({length:sample.numberOfChannels},(_,i)=>sample.getChannelData(i));}
function sampleOverview(){
  const canvas=$("sampleWave"),g=canvas.getContext("2d"),w=canvas.width,h=canvas.height;g.clearRect(0,0,w,h);if(!sample)return;
  const cs=channels(),length=cs[0].length;g.strokeStyle="#71d7df";g.beginPath();
  for(let i=0;i<w;i++){let min=0,max=0;const a=Math.floor(i*length/w),b=Math.min(length,Math.max(a+1,Math.floor((i+1)*length/w))),step=Math.max(1,Math.floor((b-a)/100));for(let j=a;j<b;j+=step){let v=0;for(const c of cs)v+=c[j]/cs.length;min=Math.min(min,v);max=Math.max(max,v);}g.moveTo(i,h/2-max*h*.45);g.lineTo(i,h/2-min*h*.45);}g.stroke();
  const pos=range("start")/1000/sample.duration*w,span=range("hz")>0?w/(range("hz")*sample.duration):0;g.fillStyle="#f3bf56";g.fillRect(pos,0,Math.max(2,span),h);
}
$("sampleWave").onclick=e=>{if(!sample)return;const r=e.currentTarget.getBoundingClientRect();$("start").value=((e.clientX-r.left)/r.width*sample.duration*1000).toFixed(2);sampleOverview();};
$("start").oninput=$("hz").oninput=sampleOverview;
$("detect").onclick=()=>run(()=>{if(!sample)return;$("hz").value=C.estimatePitch(channels(),sample.sampleRate,range("start")).toFixed(2);sampleOverview();status("Estimated fundamental; adjust manually if the extracted cycle is not correct.");});
function context(){if(!audio){const AC=window.AudioContext||window.webkitAudioContext;if(!AC)throw Error("Web Audio is unavailable.");audio=new AC();}return audio;}
$("sample").onchange=async e=>{
  const f=e.target.files[0];e.target.value="";if(!f)return;const token=++sampleRequest;$("extract").disabled=$("detect").disabled=true;sample=null;sampleOverview();$("sampleInfo").textContent="Decoding…";
  try{if(f.size>20*1024*1024)throw Error("Choose a short audio file (20 MiB maximum).");const decoded=await context().decodeAudioData(await f.arrayBuffer());if(token!==sampleRequest)return;
    sample=decoded;$("start").value=0;$("start").max=Math.max(0,decoded.duration*1000);$("sampleInfo").textContent=f.name+" · "+decoded.duration.toFixed(3)+" s · "+decoded.sampleRate+" Hz";$("extract").disabled=$("detect").disabled=false;sampleOverview();status("Choose the start and fundamental frequency of one cycle.");
  }catch(err){if(token!==sampleRequest)return;$("sampleInfo").textContent="No audio selected.";status(err.message,true);}
};
$("extract").onclick=()=>run(()=>{if(!sample)throw Error("Choose audio first.");C.setSpectrum(bank,cell,C.extract(channels(),sample.sampleRate,range("start"),range("hz")));changed("One cycle extracted, DC removed and six bandlimited versions generated.");});
function stop(){if(osc){const o=osc,g=gain,t=audio.currentTime;g.gain.cancelScheduledValues(t);g.gain.setTargetAtTime(0,t,.015);o.stop(t+.09);osc=null;gain=null;}$("play").textContent="Play";$("play").setAttribute("aria-pressed","false");}
$("play").onclick=async()=>{if(osc){stop();return;}try{const ctx=context();await ctx.resume();if(osc)return;osc=ctx.createOscillator();gain=ctx.createGain();gain.gain.value=0;osc.connect(gain).connect(ctx.destination);if(motionRunning&&motion.mode===1)resetMotion();else updateMorph();osc.start();gain.gain.setTargetAtTime(range("volume")/100*.35,ctx.currentTime,.025);$("play").textContent="Stop";$("play").setAttribute("aria-pressed","true");}catch(e){stop();status(e.message,true);}};
$("volume").oninput=()=>{if(gain)gain.gain.setTargetAtTime(range("volume")/100*.35,audio.currentTime,.025);};
for(const id of ["x","y","note"])$(id).oninput=updateMorph;
function pointer(e){const el=$("xy"),r=el.getBoundingClientRect(),w=el.width,h=el.height;const f=(v,max)=>Math.max(0,Math.min(1,(v-14)/(max-28)));$("x").value=Math.round(f((e.clientX-r.left)*w/r.width,w)*1000);$("y").value=Math.round(f((e.clientY-r.top)*h/r.height,h)*1000);updateMorph();}
$("xy").onpointerdown=e=>{$("xy").setPointerCapture(e.pointerId);pointer(e);};
$("xy").onpointermove=e=>{if($("xy").hasPointerCapture(e.pointerId))pointer(e);};
for(let i=0;i<M.names.length;i++)option($("motionPath"),i,M.names[i]);
for(let i=0;i<M.divisions.length;i++)option($("motionDivision"),-i-1,M.divisions[i]);
$("motionDivision").value="-3";
for(const id of ["motionName","motionPath","motionMode","motionSeed","motionDx","motionDy","motionPhase","motionRotation","motionTiming","motionRate","motionDivision"])$(id).oninput=readMotion;
$("motionBpm").oninput=updateMorph;
$("motionCenter").onclick=()=>{$("x").value=500;$("y").value=500;updateMorph();};
$("motionReset").onclick=resetMotion;
$("motionRun").onclick=()=>{
  if(motionRunning){endMotion();return;}
  motionRunning=true;motionClock=0;motionLast=0;motionDrawTime=0;
  $("motionRun").textContent="Stop motion";$("motionRun").setAttribute("aria-pressed","true");updateMorph();motionFrame=requestAnimationFrame(animateMotion);
};
$("motionOpen").onchange=async e=>{
  const f=e.target.files[0];e.target.value="";if(!f)return;const token=++motionLoad;
  try{if(f.size!==32)throw Error("MXM1 motion must be 32 bytes.");const next=M.decode(await f.arrayBuffer());
    if(token!==motionLoad||(motionDirty&&!confirm("Replace unsaved motion? Export it first if needed.")))return;
    motion=next;motionDirty=false;syncMotionControls();resetMotion();status("MXM motion loaded. Base XY and matrix unchanged.");
  }catch(err){status(err.message,true);}
};
$("motionExport").onclick=()=>run(()=>{
  const bytes=M.encode(motion),name=motion.name.trim().toUpperCase().replace(/[^A-Z0-9_-]/g,"_").slice(0,8)||"MOTION";
  const url=URL.createObjectURL(new Blob([bytes],{type:"application/octet-stream"})),a=document.createElement("a");
  a.href=url;a.download=name+".MXM";a.click();setTimeout(()=>URL.revokeObjectURL(url),3000);motionDirty=false;status(name+".MXM exported. Import on either FM1 oscillator.");
});
window.addEventListener("pagehide",()=>{stop();endMotion();});window.addEventListener("beforeunload",e=>{if(dirty||motionDirty){e.preventDefault();e.returnValue="";}});
syncMotionControls();drawMatrix();
