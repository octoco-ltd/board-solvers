// page.hpp: the page around a picture. It holds the answer as JSON, and everything on it is read from that. One page for direct and for alternating current: the latter has no volts, and a
// state at each frequency.
#pragma once
#include <string>
inline const char* kPage = R"page(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Copper</title>
<style>
:root{--plane:#f9f9f9;--surface:#fff;--ink:#191919;--ink2:#666;--line:#e7e7e7;--mark:#dc3c3d;color-scheme:light}
@media(prefers-color-scheme:dark){:root{--plane:#0b0b0b;--surface:#191919;--ink:#efefef;--ink2:#9c9c9c;--line:#303030;--mark:#eb6263;color-scheme:dark}}
*{box-sizing:border-box}body{margin:0;background:var(--plane);color:var(--ink);font:15px/1.45 system-ui,sans-serif}
main{max-width:1240px;margin:0 auto;padding:16px}h1{font-size:20px;margin:0 0 2px}h2{font-size:15px;margin:22px 0 6px}
p{margin:0;color:var(--ink2)}.row{display:flex;flex-wrap:wrap;gap:8px 16px;margin:14px 0 10px;align-items:center}
label{color:var(--ink2);display:flex;gap:6px;align-items:center}select,button{font:inherit;color:var(--ink);background:var(--surface);border:1px solid var(--line);border-radius:6px;padding:6px 8px;min-height:36px;max-width:60vw}
.box{background:var(--surface);border:1px solid var(--line);border-radius:8px;overflow:hidden;position:relative}
canvas{display:block;width:100%;touch-action:none;cursor:crosshair}
#tip{position:absolute;pointer-events:none;background:var(--surface);border:1px solid var(--line);border-radius:6px;padding:6px 9px;box-shadow:0 2px 8px #0003;display:none;white-space:nowrap;z-index:2}
#tip b{font-variant-numeric:tabular-nums}#tip span{color:var(--ink2);display:block}
.scale span{white-space:nowrap}.scale{display:flex;align-items:center;gap:10px;margin:10px 0 0;color:var(--ink2);font-size:13px}#ramp{height:10px;flex:1;min-width:0;max-width:420px;border-radius:3px}
.table{overflow-x:auto}table{border-collapse:collapse;width:100%}td,th{text-align:left;padding:6px 14px 6px 0;border-bottom:1px solid var(--line);vertical-align:top}
th{color:var(--ink2);font-weight:500;font-size:13px}td.n,th.n{text-align:right;font-variant-numeric:tabular-nums;white-space:nowrap}
tr[tabindex]{cursor:pointer}tr[tabindex]:hover,tr[tabindex]:focus{background:var(--plane);outline:0}
</style></head><body><main>
<h1 id="name"></h1><p id="about"></p>
<div class="row"><label>Show <select id="what"><option value="v">volts lost</option><option value="a">current density</option></select></label>
<label>State <select id="state"></select></label><label>Layer <select id="layer"></select></label><label>Net <select id="net"></select></label><button id="whole">Whole board</button></div>
<div class="box"><canvas id="c"></canvas><div id="tip"></div></div>
<div class="scale"><span id="least"></span><canvas id="ramp" width="420" height="10"></canvas><span id="most"></span></div><p id="means" style="font-size:13px;margin-top:4px"></p>
<div id="tables"></div></main>
<script type="application/json" id="answer">"put the answer here"</script>
<script>
"use strict";(()=>{
const A=JSON.parse(document.getElementById("answer").textContent),M=A.maps,$=i=>document.getElementById(i),F=k=>A.facts.filter(f=>f.fact===k);
const ac=!("volts" in M.layers[0].states[0]),unit=ac?" A/mm":" A/mm²";  // alternating current: no volts
const words=s=>{const b=atob(s),n=b.length/2,o=new Uint16Array(n);for(let i=0;i<n;i++)o[i]=b.charCodeAt(2*i)|b.charCodeAt(2*i+1)<<8;return o};
const plain=s=>s.replace(/ {2,}/g,", ");  // the text of a fact has two spaces between its parts
const short=x=>{const a=Math.abs(x);return a===0?"0":a>=100?x.toFixed(0):a>=1?x.toPrecision(3):String(+x.toPrecision(3))};
const volts=v=>Math.abs(v)<1?short(v*1e3)+" mV":short(v)+" V";
const hz=h=>{const [d,u]=h>=1e9?[1e9,"GHz"]:h>=1e6?[1e6,"MHz"]:h>=1e3?[1e3,"kHz"]:[1,"Hz"];return +(h/d).toPrecision(4)+" "+u};
const si=(x,u)=>{if(x==null)return "";const e=x?Math.max(-15,Math.min(9,3*Math.floor(Math.log10(Math.abs(x))/3))):0;return short(x/10**e)+" "+["f","p","n","µ","m","","k","M","G"][e/3+5]+u};
for(const l of M.layers){l.runs=words(l.runs);l.at=null;for(const s of l.states){if(!ac)s.v=words(s.volts);s.a=words(s.amps);s.volts=s.amps=0}}
const V=(s,i)=>s.least+(s.most-s.least)*s.v[i]/65535,J=(s,i)=>s.dense*(s.a[i]/65535)**2;
$("name").textContent=A.board;$("about").textContent=ac?"Alternating current in the copper, by "+A.question+".":"Direct current in the copper, by "+A.question+". Volts are against the first pin of each net.";
const fill=(id,names)=>names.forEach((n,i)=>{const o=document.createElement("option");o.value=i;o.textContent=n;$(id).append(o)});
fill("state",ac?A.states.flatMap(s=>M.hertz.map(h=>s+", "+hz(h))):A.states);fill("layer",M.layers.map(l=>l.name));fill("net",["all"].concat(M.nets));
// start on the layer that carries the most
$("layer").value=M.layers.map((l,i)=>[l.runs.length?Math.max(...l.states.map(s=>s.dense)):-1,i]).sort((x,y)=>y[0]-x[0])[0][1];
if(ac){$("what").value="a";$("what").parentElement.style.display="none"}
let view=null,mark=null;
const c=$("c"),g=c.getContext("2d"),dark=matchMedia("(prefers-color-scheme:dark)");
const ramp=()=>{const s=["#cce3fd","#9dc8f7","#6aabf1","#338ced","#2370cd","#1757ac","#0e3d7e"].map(h=>[1,3,5].map(i=>parseInt(h.slice(i,i+2),16)));if(dark.matches)s.reverse();return t=>{const x=Math.min(Math.max(t,0),1)*6,i=Math.min(5,x|0),f=x-i;return s[i].map((v,k)=>v+(s[i+1][k]-v)*f)}};
const now=()=>({l:M.layers[$("layer").value],s:+$("state").value,net:+$("net").value-1,a:$("what").value==="a"});
function top(){ // of what is shown, over all layers, so that layers can be compared. Current: what 1 in 200 points passes, for it is endless in a sharp corner
  const {s,net,a}=now();let m=0;const all=[];
  for(const l of M.layers){const q=l.states[s];let k=0;for(let r=0;r<l.runs.length;r+=4){const n=l.runs[r+2];if(net<0||l.runs[r+3]===net)for(let i=k;i<k+n;i++){if(a){if(i%7===0)all.push(J(q,i))}else m=Math.max(m,Math.abs(V(q,i)))}k+=n}}
  if(!a)return m;all.sort((x,y)=>x-y);return all.length?all[Math.floor(all.length*.995)]||all[all.length-1]:0}
let paint=null,high=1;
function draw(){
  const {l,s,net,a}=now(),q=l.states[s],R=ramp(),im=new ImageData(M.wide,M.tall);high=top()||1;l.at=new Int32Array(M.wide*M.tall).fill(-1);l.of=new Uint16Array(M.wide*M.tall);
  const grey=dark.matches?[56,56,56]:[225,225,225];let k=0;
  for(let r=0;r<l.runs.length;r+=4){const [y,x,n,w]=l.runs.subarray(r,r+4);for(let i=0;i<n;i++){const p=y*M.wide+x+i,on=net<0||w===net,t=on?(a?Math.sqrt(J(q,k+i)/high):Math.abs(V(q,k+i))/high):0,o=on?R(t):grey;l.at[p]=k+i;l.of[p]=w;im.data.set([o[0],o[1],o[2],255],4*p)}k+=n}
  paint=new OffscreenCanvas(M.wide,M.tall);paint.getContext("2d").putImageData(im,0,0);
  const e=$("ramp").getContext("2d");for(let i=0;i<420;i++){e.fillStyle="rgb("+R(i/419)+")";e.fillRect(i,0,1,10)}
  $("least").textContent=a?"0":"0 V";$("most").textContent=a?short(high)+unit+" and more":volts(high);
  $("means").textContent=a?(ac?"Amps through each mm of width, both faces of the copper together. ":"")+"Half way along the scale is a quarter of the most.":"";show()}
function show(){
  const w=c.clientWidth,h=Math.max(240,Math.min(innerHeight*.7,w*M.tall/M.wide)),d=devicePixelRatio||1;c.style.height=h+"px";c.width=w*d;c.height=h*d;
  const fit=Math.min(w/M.wide,h/M.tall);if(!view)view={z:fit,x:(w-M.wide*fit)/2,y:(h-M.tall*fit)/2};view.fit=fit;
  g.setTransform(d,0,0,d,0,0);g.clearRect(0,0,w,h);g.imageSmoothingEnabled=view.z<1;g.drawImage(paint,view.x,view.y,M.wide*view.z,M.tall*view.z);
  if(mark){const x=view.x+(mark[0]-M.left)/M.step*view.z,y=view.y+(mark[1]-M.top)/M.step*view.z;for(const [r,s] of [[13,css("--surface")],[11,css("--mark")]]){g.beginPath();g.arc(x,y,r,0,7);g.lineWidth=r>12?6:3;g.strokeStyle=s;g.stroke()}}}
const css=v=>getComputedStyle(document.documentElement).getPropertyValue(v);
function tip(ev){
  const b=c.getBoundingClientRect(),x=ev.clientX-b.left,y=ev.clientY-b.top,i=Math.floor((x-view.x)/view.z),j=Math.floor((y-view.y)/view.z),{l,s}=now(),t=$("tip"),p=i>=0&&j>=0&&i<M.wide&&j<M.tall?l.at[j*M.wide+i]:-1;
  if(p<0){t.style.display="none";return}
  const q=l.states[s];t.replaceChildren();const line=(k,v)=>{const e=document.createElement(k);e.textContent=v;t.append(e);return e};
  line("b",(ac?"":volts(V(q,p))+"   ")+short(J(q,p))+unit);line("span",M.nets[l.of[j*M.wide+i]]);line("span","at "+(M.left+(i+.5)*M.step).toFixed(1)+", "+(M.top+(j+.5)*M.step).toFixed(1)+" mm");
  t.style.display="block";t.style.left=Math.max(4,Math.min(x+14,b.width-t.offsetWidth-4))+"px";t.style.top=(y+18+t.offsetHeight>b.height?Math.max(4,y-t.offsetHeight-10):y+18)+"px"}
const down=new Map;
c.onpointerdown=e=>{c.setPointerCapture(e.pointerId);down.set(e.pointerId,[e.clientX,e.clientY]);tip(e)};
c.onpointerup=c.onpointercancel=e=>down.delete(e.pointerId);c.onpointerleave=()=>$("tip").style.display="none";
const zoom=(f,x,y)=>{const z=Math.min(Math.max(view.z*f,view.fit*.8),view.fit*60);view.x=x-(x-view.x)*z/view.z;view.y=y-(y-view.y)*z/view.z;view.z=z};
c.onpointermove=e=>{if(!down.has(e.pointerId)){tip(e);return}const was=down.get(e.pointerId),b=c.getBoundingClientRect();
  if(down.size===2){const o=[...down].find(q=>q[0]!==e.pointerId)[1],D=p=>Math.hypot(p[0]-o[0],p[1]-o[1]);zoom(D([e.clientX,e.clientY])/Math.max(D(was),1),(e.clientX+o[0])/2-b.left,(e.clientY+o[1])/2-b.top)}else{view.x+=e.clientX-was[0];view.y+=e.clientY-was[1]}
  down.set(e.pointerId,[e.clientX,e.clientY]);show();tip(e)};
c.addEventListener("wheel",e=>{e.preventDefault();const b=c.getBoundingClientRect();zoom(Math.exp(-e.deltaY*.002),e.clientX-b.left,e.clientY-b.top);show();tip(e)},{passive:false});
for(const i of ["what","layer","net"])$(i).onchange=draw;$("state").onchange=()=>{draw();tables()};$("whole").onclick=()=>{view=mark=null;show()};let wide=innerWidth;addEventListener("resize",()=>{if(innerWidth!==wide){wide=innerWidth;view=null}show()});dark.onchange=draw;
function go(f){if(!f.at)return;const n=M.layers.findIndex(l=>l.name===f.layer);if(n>=0)$("layer").value=n;mark=f.at;const w=c.clientWidth,h=c.clientHeight,z=Math.max(view.z,view.fit*4);view={fit:view.fit,z,x:w/2-(f.at[0]-M.left)/M.step*z,y:h/2-(f.at[1]-M.top)/M.step*z};draw();c.scrollIntoView({block:"nearest",behavior:"smooth"})}
function table(title,rows,cols){if(!rows.length)return;const h=document.createElement("h2"),d=document.createElement("div"),t=document.createElement("table"),r=document.createElement("tr");h.textContent=title;d.className="table";
  for(const [k,,n] of cols){const e=document.createElement("th");e.textContent=k;if(n)e.className="n";r.append(e)}t.append(r);
  for(const f of rows){const r=document.createElement("tr");for(const [,v,n] of cols){const e=document.createElement("td");e.textContent=v(f);if(n)e.className="n";r.append(e)}if(f.at){r.tabIndex=0;r.onclick=()=>go(f);r.onkeydown=e=>{if(e.key==="Enter")go(f)}}t.append(r)}
  d.append(t);$("tables").append(h,d)}
// of alternating current: the facts of the state and the frequency that are chosen
function alternating(){
  const p=+$("state").value,s=A.states[Math.floor(p/M.hertz.length)],h=M.hertz[p%M.hertz.length],on=k=>F(k).filter(f=>f.state===s&&f.hertz===h);
  const num=v=>v==null?"":short(v),pins=(a,b)=>a+" to "+b,after=(v,more)=>v==null?"no way back":short(v)+" ("+(more>0?"+":"")+short(more)+"%)";
  const what=f=>f.part!==undefined?"part "+pins(f.part,f["part to"]):"via of "+f["via of"]+" at "+f.x+", "+f.y;
  table("What is seen",on("seen"),[["from",f=>f.from],["to",f=>f.to],["ohms",f=>num(f.ohms),1],["off by",f=>num(f["off ohms"]),1],["henries or farads",f=>f.henries!==undefined?si(f.henries,"H"):si(f.farads,"F"),1],
    ["off by",f=>f.henries!==undefined?si(f["off henries"],"H"):si(f["off farads"],"F"),1],["size, ohms",f=>num(f.size),1],["degrees",f=>num(f.degrees),1]]);
  table("Parts",on("part"),[["from",f=>f.from],["to",f=>f.to],["amps",f=>num(f.amps),1],["degrees",f=>num(f.degrees),1],["volts",f=>f.volts==null?"":volts(f.volts),1]]);
  table("Meters",on("meter"),[["from",f=>f.from],["to",f=>f.to],["volts",f=>f.volts==null?"":volts(f.volts),1],["degrees",f=>num(f.degrees),1]]);
  table("Where the current comes back",on("back"),[["net",f=>f.net],["half within",f=>num(f["half within mm"])+" mm",1],["90% within",f=>num(f["90% within mm"])+" mm",1],["of",f=>f.of]]);
  table("What to change first",on("change").map(f=>f.x===undefined?f:{...f,at:[f.x,f.y]}),[["driven",f=>pins(f.from,f.to)],["what",what],["size, ohms",f=>num(f.size),1],["with two",f=>after(f["with two"],f["percent with two"]),1],
    ["without",f=>after(f.without,f["percent without"]),1]]);
  table("Parts that could go",F("spare").filter(f=>f.state===s),[["part",f=>pins(f.from,f.to)],["matters most at",f=>hz(f.hertz),1],["size there, ohms",f=>num(f.size),1],["without",f=>after(f.without,f["percent without"]),1]]);
  table("Pairs",F("pair").filter(f=>f.hertz===h),[["line",f=>pins(f.from,f.to)],["with",f=>pins(f.with,f.and)],["henries",f=>si(f.henries,"H"),1],["coupling",f=>num(f.coupling),1],["link at best",f=>f["link %"]==null?"":short(f["link %"])+"%",1],
    ["load, ohms",f=>num(f.load),1],["farads in a row",f=>f.farads==null?"":si(f.farads,"F")+" and "+si(f["farads of the other"],"F"),1]]);
  table("Notes",F("note"),[["",f=>f.text||"At "+hz(f.hertz)+" these pins lie "+f.wavelengths+" of a wavelength apart: more than a tenth, so part of the current goes through the laminate and the air, and that isn't in this answer"]])}
function tables(){
  $("tables").replaceChildren();if(ac){alternating();return}const s=A.states[$("state").value],on=k=>F(k).filter(f=>f.state===s),A2=f=>f["A/mm2"];
  const why=F("why")[0];
  if(why){table("What takes the voltage between "+why.pin+" and "+why.against+(A.states.length>1?", "+why.state:""),F("takes"),[["part of it",f=>f["%"]+"%",1],["volts",f=>volts(f.volts),1],["net",f=>f.net||""],["what",f=>plain(f.what)]]);
    table("What to change first",F("change"),[["less lost",f=>f["% less"]+"%",1],["left",f=>volts(f.leaves),1],["net",f=>f.net||"all"],["change",f=>plain(f.do)]])}
  table("Most loaded",["track","via","leg","area"].flatMap(on).sort((x,y)=>A2(y)-A2(x)).slice(0,20),[["what",f=>f.fact],["net",f=>f.net],["layer",f=>f.layer+(f.to?" to "+f.to:"")],["amps",f=>f.amps!==undefined?short(f.amps):short(f["amps for each mm"])+" per mm",1],["A/mm²",f=>short(A2(f)),1]]);
  table("Parts",on("part"),[["from",f=>f.from],["to",f=>f.to],["amps",f=>short(f.amps),1],["volts",f=>f.volts===null?"unknown":volts(f.volts),1],["watts",f=>f.watts===undefined?"":short(f.watts),1]]);
  table("How pins share",on("share"),[["pin",f=>f.pin],["of",f=>f.of],["amps",f=>short(f.amps),1],["part",f=>f["%"]==null?"":f["%"]+"%",1]]);
  table("Pins",on("pin"),[["pin",f=>f.pin],["net",f=>f.net],["amps in",f=>short(f.amps),1],["volts",f=>volts(f.volts)+(f.pin===f.against?"":" against "+f.against),1]]);
  table("Notes",F("note"),[["",f=>f.text]])}
draw();tables();
})();
</script></body></html>
)page";

// The page with this answer in it, its picture as "maps"
inline std::string page_with(const std::string& answer) {
    std::string page = kPage;
    const std::string here = "\"put the answer here\"";
    page.replace(page.find(here), here.size(), answer);
    return page;
}
