// page.hpp: the page around a picture: one file without any download, that a person opens in a browser. It holds the answer as JSON, and every word and number on it is read from that.
// One page for direct and for alternating current: the latter has no volts, and a state at each frequency. The board itself is drawn by stage.hpp.
//
// What can be asked of it from outside: page.html#2 opens at the second thing it has to say, page.html#at=45.2,33.1,F.Cu at a place.
#pragma once
#include "colours.hpp"
#include "font.hpp"
#include "stage.hpp"
#include <string>
// tool.hpp knows a page of ours by its first lines, up to the title
inline const char* kPage = R"page(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Copper</title>
<style>
@font-face{font-family:"Board Letters";font-weight:300;src:url(data:font/ttf;base64,the thin letters)}
@font-face{font-family:"Board Letters";font-weight:500;src:url(data:font/ttf;base64,the strong letters)}
:root{--ground:#06080c;--ink:#f3f5f7;--ink2:#98a2af;--ink3:#5d6775;--line:#ffffff1c;--bad:#ff4b55;--unsure:#ffb938;--better:#5df0b0;--hot:#ffcb78;--side:360px;color-scheme:dark}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}html,body{margin:0;height:100%;overflow:hidden;background:var(--ground)}
body{color:var(--ink);font:500 15px/1.4 "Board Letters",system-ui,sans-serif;-webkit-font-smoothing:antialiased;user-select:none;-webkit-user-select:none}
button{font:inherit;color:inherit;background:none;border:0;padding:0;cursor:pointer;text-align:left}button:focus-visible,[tabindex]:focus-visible,a:focus-visible{outline:2px solid var(--hot);outline-offset:3px;border-radius:3px}
#space,#marks{position:fixed;inset:0;width:100%;height:100%;display:block}#space{touch-action:none;cursor:grab;outline:0}#space.held{cursor:grabbing}#space.over{cursor:crosshair}#marks{pointer-events:none}
.up{position:fixed;z-index:2}
#shade{position:fixed;inset:0;pointer-events:none;background:linear-gradient(90deg,#06080cf2 0,#06080cd9 calc(var(--side) - 40px),#06080c00 calc(var(--side) + 130px)),linear-gradient(-90deg,#06080cf2 0,#06080cd9 150px,#06080c00 300px),linear-gradient(0deg,#06080ce6 0,#06080cb3 90px,#06080c00 200px)}
#said{left:36px;top:32px;width:var(--side);bottom:84px;display:flex;flex-direction:column;pointer-events:none}#said>*{pointer-events:auto}
#about{margin:0;color:var(--ink2);font-size:14px}#about b{color:var(--ink);font-weight:500}
h1{font-weight:300;font-size:46px;line-height:1.02;letter-spacing:-.012em;margin:18px 0 10px;text-wrap:balance}#note{margin:0;color:var(--ink2);font-size:16px;max-width:30ch;text-wrap:balance}#note span{display:block;font-size:14px;opacity:.75;margin-top:5px}
#tour{list-style:none;margin:26px 0 0;padding:0 12px 0 0;overflow-y:auto;scrollbar-width:none;flex:0 1 auto;mask-image:linear-gradient(#000 calc(100% - 28px),#0000)}#tour::-webkit-scrollbar{display:none}#tour li:last-child{padding-bottom:28px}
#tour button{display:grid;grid-template-columns:26px 1fr auto;gap:0 8px;width:100%;padding:11px 0;border-top:1px solid var(--line);align-items:baseline;transition:color .2s}
#tour .n{color:var(--ink3);font-size:13px}#tour .t{color:var(--ink2)}#tour .v{font-weight:300;font-size:21px;line-height:1;white-space:nowrap}
#tour .w{grid-column:2/4;color:var(--ink2);font-size:14px;display:grid;grid-template-rows:0fr;transition:grid-template-rows .35s cubic-bezier(.2,.8,.2,1)}#tour .w span{overflow:hidden}
#tour button:hover .t,#tour .on .t{color:var(--ink)}#tour .on .w{grid-template-rows:1fr}#tour .on .w span{padding-top:5px}
#tour .bad .n,#tour .bad .v{color:var(--bad)}#tour .unsure .n,#tour .unsure .v{color:var(--unsure)}#tour .better .n,#tour .better .v{color:var(--better)}
#right{right:36px;top:32px;bottom:118px;width:168px;display:flex;flex-direction:column;gap:26px;pointer-events:none}#right>*{pointer-events:auto;flex:none}
.set{display:flex;flex-direction:column}#right>#nets{flex:0 1 auto;min-height:0;overflow:auto;scrollbar-width:none}#help{left:36px;bottom:30px;width:var(--side);margin:0;color:var(--ink3);font-size:13px;transition:opacity .8s}.set>p{margin:0 0 4px;color:var(--ink3);font-size:13px}
.set button{display:flex;justify-content:space-between;align-items:center;gap:10px;min-height:32px;color:var(--ink2);border-top:1px solid var(--line);transition:color .2s}.set button:hover{color:var(--ink)}
.set button[aria-pressed=true]{color:var(--ink)}.set button i{width:56px;height:2px;background:var(--line);position:relative;flex:none}.set button i::after{content:"";position:absolute;left:0;top:0;height:2px;width:calc(var(--p)*100%);background:currentColor}
.set button[aria-pressed=true] i::after{background:var(--hot)}.set button span{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.set button kbd{font:inherit;color:var(--ink3);font-size:13px}
#dock{left:calc(var(--side) + 84px);right:calc(168px + 84px);bottom:26px;display:flex;flex-direction:column;gap:14px;pointer-events:none;max-width:700px;margin:0 auto}#dock>*{pointer-events:auto}
#row{display:flex;gap:26px;align-items:flex-end;width:100%}
.tabs{display:flex;gap:18px;flex:none;align-items:center}.tabs p{margin:0;color:var(--ink3);font-size:13px}.tabs button{min-height:32px;color:var(--ink3);transition:color .2s;white-space:nowrap}.tabs button:hover{color:var(--ink2)}.tabs button[aria-pressed=true]{color:var(--ink);box-shadow:inset 0 -2px var(--hot)}
#scale{flex:1;min-width:0;position:relative}#ramp{height:6px;border-radius:3px}#ticks{display:flex;justify-content:space-between;color:var(--ink2);font-size:13px;margin-top:6px;white-space:nowrap}
#needle{position:absolute;top:-5px;width:2px;height:16px;margin-left:-1px;background:#fff;opacity:0;transition:opacity .15s;box-shadow:0 0 0 2px var(--ground)}
#curve{width:100%;height:96px;display:none;touch-action:none;cursor:ew-resize;overflow:visible}
#curve path{fill:none;stroke:var(--ink2);stroke-width:1.5}#curve .f{fill:url(#fade);stroke:none}#curve circle{fill:var(--ground);stroke:var(--ink2);stroke-width:1.5}#curve .on{fill:var(--hot);stroke:var(--hot)}#curve line{stroke:var(--hot);stroke-width:1}#curve text{fill:var(--ink2);font-size:13px}#curve .big{fill:var(--ink)}
#tip{left:0;top:0;pointer-events:none;opacity:0;transition:opacity .12s;white-space:nowrap;padding:8px 12px;background:#06080cd9;border-radius:4px;z-index:4}#tip b{display:block;font-weight:300;font-size:26px;line-height:1.1}#tip span{display:block;color:var(--ink2);font-size:14px}#tip .d{color:var(--hot)}
#pins button{position:fixed;left:0;top:0;z-index:1;min-width:24px;height:24px;border-radius:12px;padding:0 7px;text-align:center;font-size:13px;line-height:24px;background:#10151dcc;color:var(--ink2);box-shadow:0 0 0 1px #ffffff38;transition:color .2s,background .2s,opacity .25s,box-shadow .2s;will-change:transform}
#pins button:hover{color:var(--ink);background:#1b2330}#pins .bad{box-shadow:0 0 0 1px var(--bad);color:var(--bad)}#pins .unsure{box-shadow:0 0 0 1px var(--unsure);color:var(--unsure)}#pins .better{box-shadow:0 0 0 1px var(--better);color:var(--better)}
#pins .on{z-index:3;height:34px;line-height:34px;border-radius:17px;padding:0 14px;font-size:20px;font-weight:300;background:var(--ink);color:#0a0d12!important;box-shadow:0 0 0 5px #06080c99}#pins .on.bad{background:var(--bad);color:#fff!important}#pins .on.better{background:var(--better)}#pins .on.unsure{background:var(--unsure)}
#tools{right:36px;bottom:26px;width:168px}#tools button[hidden]{display:none}
#drawer{position:fixed;z-index:5;inset:0 0 0 auto;width:min(860px,100%);background:#0a0d13;transform:translateX(102%);visibility:hidden;transition:transform .45s cubic-bezier(.2,.8,.2,1),visibility .45s;overflow:auto;padding:30px 36px 60px;user-select:text;-webkit-user-select:text}#drawer.open{transform:none;visibility:visible;transition:transform .45s cubic-bezier(.2,.8,.2,1)}
#drawer>header{display:flex;justify-content:space-between;align-items:center;gap:16px}#drawer h2{font-weight:300;font-size:32px;margin:0}#drawer h3{font-weight:500;font-size:16px;margin:30px 0 4px}#drawer>header button{min-height:36px;color:var(--ink2)}#drawer>header button:hover{color:var(--ink)}
.table{overflow-x:auto}table{border-collapse:collapse;width:100%}td,th{text-align:left;padding:7px 16px 7px 0;border-bottom:1px solid var(--line);vertical-align:top}th{color:var(--ink3);font-weight:500;font-size:13px}td.n,th.n{text-align:right;white-space:nowrap}
tr[tabindex]{cursor:pointer}tr[tabindex]:hover td{color:var(--hot)}
#load{position:fixed;inset:0;display:grid;place-content:center;color:var(--ink2);z-index:6;background:var(--ground);transition:opacity .6s;pointer-events:none}#load.gone{opacity:0}
#more{display:none}
@media(max-width:1120px){:root{--side:300px}h1{font-size:38px}#said{left:24px;top:24px}#right,#tools{right:24px}#help{left:24px}#right{top:24px}#dock{left:calc(var(--side) + 48px);right:calc(168px + 48px)}#row{flex-wrap:wrap;gap:12px 20px}#scale{flex-basis:100%}}
@media(max-width:860px){
#said{left:0;right:0;top:0;bottom:auto;width:auto;padding:calc(16px + env(safe-area-inset-top)) 20px 0}#about{font-size:13px;padding-right:124px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}h1{font-size:33px;margin:10px 0 6px}#note{font-size:15px;max-width:none}
#tour{position:fixed;left:0;right:0;bottom:calc(var(--dock,120px) + 22px + env(safe-area-inset-bottom));margin:0;padding:0 20px;display:flex;gap:10px;overflow-x:auto;overflow-y:hidden;scroll-snap-type:x mandatory;scroll-padding:20px;mask-image:none}
#tour li,#tour li:last-child{flex:0 0 min(300px,82%);scroll-snap-align:start;padding:0}#tour button{border:0;background:#10151dd9;border-radius:8px;padding:12px 14px;height:100%;grid-template-columns:auto 1fr auto;align-content:start;transition:background .2s}#tour .on button,#tour button.on{background:#1b2330}#tour .w{grid-template-rows:1fr;grid-column:1/4}#tour .w span{padding-top:5px}
#right{left:0;right:0;width:auto;top:auto;bottom:0;pointer-events:auto;padding:18px 20px calc(20px + env(safe-area-inset-bottom));background:#0a0d13;border-radius:16px 16px 0 0;z-index:5;transform:translateY(102%);visibility:hidden;transition:transform .35s cubic-bezier(.2,.8,.2,1),visibility .35s;max-height:70%;overflow:auto;gap:18px}#right.open{transform:none;visibility:visible;transition:transform .35s cubic-bezier(.2,.8,.2,1)}.set button{min-height:44px}
#dock{left:20px;right:20px;bottom:calc(12px + env(safe-area-inset-bottom));gap:8px}#row{gap:6px 20px;max-width:none}.tabs button{min-height:40px}#curve{height:74px}
#tools,#help{display:none}#shade{background:linear-gradient(180deg,#06080ce6 0,#06080cb3 120px,#06080c00 220px),linear-gradient(0deg,#06080cf2 0,#06080cd9 calc(var(--dock,120px) + 60px),#06080c00 calc(var(--dock,120px) + 190px))}#more{display:flex;right:20px;top:calc(8px + env(safe-area-inset-top));gap:16px;color:var(--ink2)}#more button{min-height:36px}#drawer{padding:22px 20px 60px}.set button kbd{display:none}#tip{font-size:14px}}
@media(max-height:640px) and (min-width:861px){h1{font-size:34px;margin:10px 0 6px}#tour{margin-top:14px}#right{gap:14px}.set button{min-height:28px}}
@media(prefers-reduced-motion:reduce){*{transition:none!important}}
.bare #said,.bare #right,.bare #tools,.bare #more,.bare #help,.bare #pins,.bare #row{display:none}.bare #drawer{width:100%;transform:none;visibility:visible;transition:none}.bare #drawer .tabs{margin:14px 0}
</style></head><body>
<canvas id="space" tabindex="0" aria-label="The board. Arrow keys: from one finding to the next."></canvas><div id="shade"></div><canvas id="marks" aria-hidden="true"></canvas><div id="pins"></div>
<div id="said" class="up"><p id="about"></p><h1 id="title"></h1><p id="note"></p><ol id="tour"></ol></div>
<div id="more" class="up"><button id="open">Layers</button><button class="numbers">Numbers</button></div>
<div id="right" class="up"><div class="set" id="views"><p>View</p></div><div class="set" id="layers"><p>Layer</p></div><div class="set" id="nets"><p>Net</p></div></div>
<div id="dock" class="up"><div class="tabs" id="states"></div><svg id="curve" role="slider" tabindex="0" aria-label="Frequency"></svg>
<div id="row"><div class="tabs" id="what"></div><div id="scale"><div id="ramp"></div><div id="needle"></div><div id="ticks"><span id="t0"></span><span id="t1"></span><span id="t2"></span></div></div></div></div>
<div id="tools" class="up set"><button id="copy"><span>Copy for your agent</span><kbd>C</kbd></button><button class="numbers"><span>Numbers</span><kbd>N</kbd></button></div>
<p id="help" class="up">Drag to turn, scroll to zoom, click to mark a point. Arrow keys go from one finding to the next.</p>
<div id="tip" class="up"></div>
<aside id="drawer" aria-label="Numbers"><header><h2>Numbers</h2><button id="close">Close</button></header><div id="tables"></div></aside>
<div id="load">Loading the board</div>
<script type="application/json" id="answer">"put the answer here"</script>
<script>
"use strict";(()=>{
const COLOURS="put the colours here";
"put the stage here";
const A=JSON.parse(document.getElementById("answer").textContent),M=A.maps,$=i=>document.getElementById(i),F=k=>A.facts.filter(f=>f.fact===k);
const ac=!!M.hertz,unit=ac?" A/mm":" A/mm²",H=ac?M.hertz.length:1;  // alternating current: no volts
const make=(k,text,to)=>{const e=document.createElement(k);if(text!==undefined)e.textContent=text;if(to)to.append(e);return e};
const plain=s=>s.replace(/ {2,}/g,", ");  // the text of a fact has two spaces between its parts
const short=x=>{const a=Math.abs(x);return a===0?"0":a>=100?x.toFixed(0):a>=1?x.toPrecision(3):String(+x.toPrecision(3))},dense=x=>ac?si(x,"A/mm"):short(x)+unit;  // the current at a point
const volts=v=>Math.abs(v)<1?short(v*1e3)+" mV":short(v)+" V";
const hz=h=>{const [d,u]=h>=1e9?[1e9,"GHz"]:h>=1e6?[1e6,"MHz"]:h>=1e3?[1e3,"kHz"]:[1,"Hz"];return +(h/d).toPrecision(12)+" "+u},about=h=>{const t=hz(h).split(" ");return short(+t[0])+" "+t[1]};
const si=(x,u)=>{if(x==null)return "";const e=x?Math.max(-15,Math.min(9,3*Math.floor(Math.log10(Math.abs(x))/3))):0;return short(x/10**e)+" "+["f","p","n","µ","m","","k","M","G"][e/3+5]+u};
const phone=()=>innerWidth<=860;

// Where somebody was when the browser took the graphics away, as it can from a page in the background: see lost()
const size=$("answer").textContent.length,back=(()=>{try{const b=history.state?.back;if(b)history.replaceState({...history.state,back:null},"");return b?.size===size?b:null}catch{return null}})();
let stage=null,state=back?.state??M.first,net=back?.net??-1,layer=back?.layer??-1,view=back?.view??"apart",now=null,looks=[],probe=null,over=null,mode=back?.mode??(M.looks.find(l=>l.state===state)?.show==="volts"?"volts":"amps");
if(ac)mode="amps";
const split=s=>[Math.floor(s/H),s%H];

// Words
document.title=A.board;
const line=$("about");make("b",A.board,line);line.append(ac?"  AC":"  DC");
const buttons=(id,names,pick)=>{const e=$(id);e.querySelectorAll("button").forEach(b=>b.remove());return names.map((n,i)=>{const b=make("button",undefined,e);make("span",n,b);b.onclick=()=>pick(i);return b})};
const press=(all,i)=>all.forEach((b,k)=>b.setAttribute("aria-pressed",k===i));
function say(){
  const h=M.heads[state],seen=phone()?7:9;$("title").textContent=h.title.replace(/(\S+) (to|V|mV|Ω|mΩ|kΩ)(?= |$)/g,(t,a,b)=>a+"\u00a0"+b).replace(/\u00a0to /g,"\u00a0to\u00a0");$("note").textContent=h.note;if(h.sure)make("span",h.sure,$("note"));looks=M.looks.filter(l=>l.state===state).slice(0,seen);now=null;
  const t=$("tour");t.replaceChildren();looks.forEach((l,i)=>{const e=make("li",undefined,t),b=make("button",undefined,e);b.className=l.tone;for(const [c,v] of [["n",i+1],["t",l.title],["v",l.value]])make("span",v,b).className=c;const w=make("span",undefined,b);w.className="w";make("span",l.note,w);b.onclick=()=>visit(now===i?-1:i);l.row=b});
  const p=$("pins");p.replaceChildren();looks.forEach((l,i)=>{if(!l.at)return;const b=l.pin=make("button",String(i+1),p);b.className=l.tone;b.title=l.title+": "+l.value;b.onclick=()=>visit(now===i?-1:i)})}

// Where to look
const zs=()=>view==="apart"?1:0;
function home(pace){quiet();const tilt=view==="flat"?.72:.98,ways=view==="top"?[{yaw:0,tilt:0}]:[-.5,-.8,-1.1].map(yaw=>({yaw,tilt}));let best=null;  // turned further where the board then fills more of the screen, as on a phone
  for(const q of ways){const f=stage.fit(q,null,zs());if(!best||f.size<best.size-.07)best=f}stage.go({...best,apart:zs()},pace)}
const quiet=()=>{over=null;tip.style.opacity=0;$("needle").style.opacity=0};  // the board moves away from under the pointer
function choose(i){quiet();now=i<0?null:i;looks.forEach((l,k)=>{l.row.classList.toggle("on",k===now);if(l.pin){l.pin.classList.toggle("on",k===now);l.pin.textContent=k===now?l.value:String(k+1)}});if(now===null)stage.focus(layer,layer>=0)}
function visit(i){
  choose(i);if(now===null){home(4.2);return}
  const l=looks[now];if(l.show!==mode&&!ac){mode=l.show;paint()}
  l.row.scrollIntoView({block:"nearest",inline:"start",behavior:"smooth"});
  if(!l.at){stage.focus(layer,layer>=0);home(4.2);return}
  const on=l.layer||0;stage.focus(layer>=0?layer:on,layer>=0,layer>=0?layer:l.to??on);near(l.at,on,4.2)}
function near(at,l,pace){quiet();const r=Math.max(9,Math.min(stage.size*.2,26)),b=[at[0]-r,at[1]-r*.8,2*r,1.6*r],z=stage.height(l,zs()),q=view==="top"?{yaw:0,tilt:0}:{yaw:-.38,tilt:.74},f=stage.fit(q,b,zs());stage.go({...f,...aim(f,at,z),apart:zs()},pace)}
// Straight at a place: the free room's middle is the middle of the picture already
const aim=(f,at,z)=>({x:at[0],y:at[1],z});

// What is painted
let asked=0;
async function paint(){const mine=++asked,busy=on=>$("space").setAttribute("aria-busy",on);busy(true);const high=await stage.show(state,mode==="volts",net);if(mine!==asked)return;busy(false);
  press(whats,mode==="amps"?0:1);const c=COLOURS[mode];$("ramp").style.background="linear-gradient(90deg,"+c.join()+")";
  const v=mode==="volts";$("t0").textContent=v?"0 V":"0";$("t1").textContent=v?volts(high/2):dense(high/4);$("t2").textContent=v?volts(high):dense(high)+" and above";bars()}
const whats=buttons("what",ac?["Current density"]:["Current density","Voltage drop"],i=>{mode=i?"volts":"amps";paint()});
const views=buttons("views",["Exploded","Stacked","Top"],i=>{view=["apart","flat","top"][i];press(views,i);if(now!==null&&looks[now].at)near(looks[now].at,looks[now].layer||0,4.2);else home(4.2);shut()});press(views,["apart","flat","top"].indexOf(view));
const layers=buttons("layers",["All",...M.layers.map(l=>l.name)],i=>{layer=i-1;press(layers,i);stage.focus(layer,layer>=0);shut()});press(layers,layer+1);
const nets=buttons("nets",["All",...M.nets],i=>{net=i-1;press(nets,i);paint();shut()});press(nets,net+1);if(M.nets.length<2)$("nets").remove();if(M.layers.length<2)$("layers").remove();
// Beside each layer: how dense the current gets in it, against the others
function bars(){const d=M.layers.map(l=>l.states[state].dense),m=Math.max(...d)||1;layers.slice(1).forEach((b,i)=>{let e=b.querySelector("i");if(!e)e=make("i",undefined,b);e.style.setProperty("--p",Math.sqrt(d[i]/m))})}
if(A.states.length>1){const s=buttons("states",A.states,i=>{turn(i*H+state%H);press(s,i)});press(s,split(state)[0]);$("states").prepend(make("p","State"))}else $("states").remove();
function turn(s){if(s===state)return;if(!stage){state=s;curve();tables();return}const was=now!==null&&looks[now]?looks[now].title:null;state=s;say();paint();curve();if($("drawer").classList.contains("open"))tables();const i=was?looks.findIndex(l=>l.title===was):-1;i<0?choose(i):visit(i)}  // somebody who compares states or frequencies stays where they are

// Alternating current: what is seen over frequency, and with it the frequency itself
function curve(){if(!ac||H<2)return;const e=$("curve");e.style.display="block";const w=e.clientWidth||600,h=e.clientHeight||96,[s,f]=split(state),x=i=>8+(w-16)*(Math.log(M.hertz[i]/M.hertz[0])/Math.log(M.hertz[H-1]/M.hertz[0]));
  const all=F("seen").filter(q=>q.state===A.states[s]),one=all[0]&&all.filter(q=>q.from===all[0].from&&q.to===all[0].to),top=26,low=h-22;e.replaceChildren();
  const svg=(k,a,text)=>{const n=document.createElementNS("http://www.w3.org/2000/svg",k);for(const i in a)n.setAttribute(i,a[i]);if(text!==undefined)n.textContent=text;e.append(n);return n};
  const d=svg("defs",{});d.innerHTML='<linearGradient id="fade" x1="0" x2="0" y1="0" y2="1"><stop offset="0" stop-color="#98a2af" stop-opacity=".22"/><stop offset="1" stop-color="#98a2af" stop-opacity="0"/></linearGradient>';
  let y=()=>(top+low)/2;if(one&&one.length===H){const v=one.map(q=>Math.log(q.size)),a=Math.min(...v),b=Math.max(...v);y=i=>b>a?low-(low-top)*(v[i]-a)/(b-a):(top+low)/2}
  const p=M.hertz.map((_,i)=>x(i).toFixed(1)+" "+y(i).toFixed(1));svg("path",{class:"f",d:"M"+x(0)+" "+low+"L"+p.join("L")+"L"+x(H-1)+" "+low+"Z"});svg("path",{d:"M"+p.join("L")});svg("line",{x1:x(f),x2:x(f),y1:y(f),y2:low});
  for(let i=0;i<H;i++)svg("circle",{cx:x(i),cy:y(i),r:i===f?5:2.5,...(i===f?{class:"on"}:{})});
  const side=x(f)>w*.72?"end":x(f)<w*.28?"start":"middle";svg("text",{x:x(f)+(side==="end"?6:side==="start"?-6:0),y:Math.max(12,y(f)-12),"text-anchor":side,class:"big"},about(M.hertz[f])+(one&&one.length===H?", "+si(one[f].size,"Ω"):""));
  for(const [i,a] of [[0,"start"],[H-1,"end"]])if(Math.abs(x(i)-x(f))>90)svg("text",{x:x(i),y:h-2,"text-anchor":a},about(M.hertz[i]));
  e.setAttribute("aria-valuetext",about(M.hertz[f]));e.setAttribute("aria-valuemin",0);e.setAttribute("aria-valuemax",H-1);e.setAttribute("aria-valuenow",f);
  const to=ev=>{const r=e.getBoundingClientRect(),q=(ev.clientX-r.left-8)/(w-16);let best=0;for(let i=1;i<H;i++)if(Math.abs((x(i)-8)/(w-16)-q)<Math.abs((x(best)-8)/(w-16)-q))best=i;turn(s*H+best)};
  e.onpointerdown=ev=>{e.setPointerCapture(ev.pointerId);to(ev)};e.onpointermove=ev=>{if(ev.buttons)to(ev)};
  e.onkeydown=ev=>{const k={ArrowLeft:-1,ArrowDown:-1,ArrowRight:1,ArrowUp:1}[ev.key];if(k){ev.preventDefault();ev.stopPropagation();turn(s*H+Math.max(0,Math.min(H-1,f+k)))}}}
)page" R"page(
// What lies over the board: names, rings and the lines that lead to what is said
const marks=$("marks"),g=marks.getContext("2d");
const asks=new Set,ask=pins=>{if(typeof pins==="string")for(const p of pins.split("+"))if(p.includes("."))asks.add(p.slice(0,p.lastIndexOf(".")))};for(const h of M.hops){ask(h.from);ask(h.to)}for(const f of A.facts){ask(f.pin);ask(f.from)}
for(const p of M.around.parts){p.mine=asks.has(p.name);p.x=(p.box[0]+p.box[4])/2;p.y=(p.box[1]+p.box[5])/2;p.r=Math.min(Math.hypot(p.box[2]-p.box[0],p.box[3]-p.box[1]),Math.hypot(p.box[4]-p.box[2],p.box[5]-p.box[3]))}
M.around.parts.sort((a,b)=>b.mine-a.mine||b.r-a.r);
const tone={bad:"#ff4b55",unsure:"#ffb938",better:"#5df0b0",plain:"#f3f5f7"};
function overlay(){
  const d=Math.min(2,devicePixelRatio||1),w=innerWidth,h=innerHeight;if(marks.width!==Math.round(w*d)||marks.height!==Math.round(h*d)){marks.width=Math.round(w*d);marks.height=Math.round(h*d)}
  g.setTransform(d,0,0,d,0,0);g.clearRect(0,0,w,h);const placed=[];
  const clash=(x,y,a,b)=>placed.some(q=>Math.abs(q[0]-x)<q[2]+a&&Math.abs(q[1]-y)<q[3]+b),last=M.layers.length-1,flat=stage.eye.tilt.v<.2;
  // Rings and their leaders first: names give way to them
  looks.forEach((l,i)=>{if(!l.at)return;const on=i===now;if(!on&&phone()&&l.tone==="plain"){l.pin.style.opacity=0;l.pin.style.pointerEvents="none";return}l.pin.style.pointerEvents="";const p=stage.spot(l.at[0],l.at[1],l.layer||0),hide=now!==null&&!on,b=l.pin,bw=b.offsetWidth,bh=b.offsetHeight;let x=p[0],y=p[1]-(on?58:30);
    for(let k=0;k<8&&clash(x,y,bw/2+2,bh/2+2);k++)y-=bh+5;placed.push([x,y,bw/2,bh/2]);b.style.transform="translate("+(x-bw/2).toFixed(1)+"px,"+(y-bh/2).toFixed(1)+"px)";b.style.opacity=hide?.45:1;
    const c=tone[l.tone];g.strokeStyle=c;g.globalAlpha=on?1:hide?.25:.55;g.lineWidth=on?1.5:1;g.beginPath();g.moveTo(x,y+bh/2+(on?5:1));g.lineTo(p[0],p[1]-(on?9:3.5));g.stroke();g.beginPath();
    if(on){const t=stage.running?(performance.now()%2200)/2200:0;g.arc(p[0],p[1],9,0,7);g.stroke();g.globalAlpha=(1-t)*.7;g.beginPath();g.arc(p[0],p[1],9+t*26,0,7);g.stroke()}else{g.arc(p[0],p[1],3.5,0,7);g.stroke()}g.globalAlpha=1});
  if(probe){const p=stage.spot(probe.x,probe.y,probe.l);g.strokeStyle="#ffcb78";g.lineWidth=1.5;g.beginPath();for(const [a,b] of [[1,0],[-1,0],[0,1],[0,-1]]){g.moveTo(p[0]+a*5,p[1]+b*5);g.lineTo(p[0]+a*13,p[1]+b*13)}g.stroke();
    if(over){const q=stage.spot(over.x,over.y,over.l);g.setLineDash([3,4]);g.globalAlpha=.7;g.beginPath();g.moveTo(p[0],p[1]);g.lineTo(q[0],q[1]);g.stroke();g.setLineDash([]);g.globalAlpha=1}}
  const per=Math.hypot(...[0,1].map(i=>stage.spot(stage.eye.x.v+1,stage.eye.y.v,0)[i]-stage.spot(stage.eye.x.v,stage.eye.y.v,0)[i]));
  g.textAlign="center";g.textBaseline="middle";for(const p of M.around.parts){if(!p.mine&&p.r*per<46)continue;const up=flat?0:(p.high||0),q=stage.spot(p.x,p.y,p.back?last:0,up);if(q[2]<=0||q[0]<-40||q[0]>w+40||q[1]<-20||q[1]>h+20)continue;
    g.font=(p.mine?"500 14px":"500 12px")+" 'Board Letters',sans-serif";const a=g.measureText(p.name).width/2;if(clash(q[0],q[1],a+3,8))continue;placed.push([q[0],q[1],a,8]);
    g.globalAlpha=p.mine?.95:.5;g.lineWidth=3.5;g.lineJoin="round";g.strokeStyle="#06080cb0";g.strokeText(p.name,q[0],q[1]);g.fillStyle=p.mine?"#dfeaf8":"#98a2af";g.fillText(p.name,q[0],q[1])}
  g.globalAlpha=1}

// The pointer
const space=$("space"),tip=$("tip"),down=new Map;let moved=0,began=null;
const where=f=>M.nets[f.net]+" on "+M.layers[f.l].name;
function read(ev){if(!stage)return;over=stage.pick(ev.clientX,ev.clientY);space.classList.toggle("over",!!over);$("needle").style.opacity=over?1:0;if(!over){tip.style.opacity=0;return}
  $("needle").style.left=over.t*100+"%";tip.replaceChildren();const v=mode==="volts";const lost=()=>volts(Math.abs(over.volts))+" drop",flows=()=>dense(over.amps);make("b",v?lost():flows(),tip);if(!ac)make("span",v?flows():lost(),tip);make("span",where(over),tip);make("span",over.x.toFixed(1)+", "+over.y.toFixed(1)+" mm",tip);
  if(probe&&!ac&&probe.net===over.net)make("span",volts(Math.abs(over.volts-probe.volts))+" between here and the mark",tip).className="d";
  const w=tip.offsetWidth,h=tip.offsetHeight;tip.style.opacity=1;tip.style.transform="translate("+Math.max(6,ev.clientX+20+w>innerWidth?ev.clientX-w-16:ev.clientX+20)+"px,"+Math.max(6,ev.clientY+18+h>innerHeight?ev.clientY-h-14:ev.clientY+18)+"px)";stage.wake()}
const slide=(dx,dy,pace)=>{const e=stage.eye,k=Math.exp(e.size.v)/innerHeight,c=Math.cos(e.yaw.v),s=Math.sin(e.yaw.v),t=Math.max(.35,Math.cos(e.tilt.v));stage.go({x:e.x.to-(c*dx*k+s*dy*k/t),y:e.y.to-(-s*dx*k+c*dy*k/t)},pace)};
const zoom=(f,x,y)=>{const e=stage.eye,p=stage.plane(x,y,e.z.v),size=Math.max(Math.log(2.5),Math.min(Math.log(stage.size*4),e.size.to-Math.log(f))),k=1-Math.exp(size-e.size.to);stage.go({size,...(p?{x:e.x.to+(p[0]-e.x.to)*k,y:e.y.to+(p[1]-e.y.to)*k}:{})},16)};
space.onpointerdown=e=>{space.setPointerCapture(e.pointerId);down.set(e.pointerId,[e.clientX,e.clientY]);if(down.size===1){moved=0;began=[e.clientX,e.clientY]}else moved=99;space.classList.add("held")};
const lift=e=>{if(!down.delete(e.pointerId))return;if(!down.size)space.classList.remove("held");if(e.type==="pointerup"&&moved<6&&!down.size){read(e);if(over){probe=probe&&Math.hypot(probe.x-over.x,probe.y-over.y)*innerHeight/Math.exp(stage.eye.size.v)<9?null:over}else probe=null;if(e.pointerType==="touch"&&!over)tip.style.opacity=0;stage.wake()}};
space.onpointerup=space.onpointercancel=lift;space.onpointerleave=()=>{tip.style.opacity=0;$("needle").style.opacity=0;over=null;stage.wake()};
space.onpointermove=e=>{const was=down.get(e.pointerId);if(!was){read(e);return}const dx=e.clientX-was[0],dy=e.clientY-was[1];moved=Math.max(moved,Math.hypot(e.clientX-began[0],e.clientY-began[1]));
  if(down.size===2){const o=[...down].find(q=>q[0]!==e.pointerId)[1],D=p=>Math.hypot(p[0]-o[0],p[1]-o[1]),T=p=>Math.atan2(p[1]-o[1],p[0]-o[0]),n=[e.clientX,e.clientY];zoom(D(n)/Math.max(D(was),1),(n[0]+o[0])/2,(n[1]+o[1])/2);slide(dx/2,dy/2,20);let a=T(n)-T(was);a=Math.atan2(Math.sin(a),Math.cos(a));if(view!=="top")stage.go({yaw:stage.eye.yaw.to+a},20)}
  else if(moved>=6){tip.style.opacity=0;if(e.buttons&6||e.shiftKey||view==="top")slide(dx,dy,24);else stage.go({yaw:stage.eye.yaw.to-dx*.006,tilt:Math.max(0,Math.min(Math.PI*.98,stage.eye.tilt.to-dy*.006))},24)}
  down.set(e.pointerId,[e.clientX,e.clientY])};
space.oncontextmenu=e=>e.preventDefault();space.addEventListener("wheel",e=>{e.preventDefault();zoom(Math.exp(-e.deltaY*(e.ctrlKey?.01:.0016)),e.clientX,e.clientY);read(e)},{passive:false});
space.ondblclick=e=>{const p=stage.pick(e.clientX,e.clientY);if(p)near([p.x,p.y],p.l,5);else visit(-1)};

// Words that an agent can act on: what is looked at, and where
function reference(){const s=A.states[split(state)[0]],l=now!==null?looks[now]:null,rows=["Board "+A.board+", question "+A.question+", state "+s+(ac?", "+hz(M.hertz[split(state)[1]]):"")];
  if(l)rows.push(l.title+": "+l.value+(l.note?" ("+l.note+")":"")+(l.at?", at "+l.at.map(v=>+v.toFixed(3)).join(", ")+" mm on "+M.layers[l.layer||0].name:""));
  if(probe)rows.push("Marked: "+probe.x.toFixed(2)+", "+probe.y.toFixed(2)+" mm, "+where(probe)+", "+dense(probe.amps)+(ac?"":", "+volts(Math.abs(probe.volts))+" drop"));
  if(!l&&!probe)rows.push(M.heads[state].title+". "+M.heads[state].note);return rows.join("\n")}
async function copy(){const b=$("copy").firstChild,t=reference();let done=false;try{await navigator.clipboard.writeText(t);done=true}catch{const a=make("textarea",undefined,document.body);a.value=t;a.select();try{done=document.execCommand("copy")}catch{}a.remove()}b.textContent=done?"Copied":"No access to copy";setTimeout(()=>b.textContent="Copy for your agent",1600)}
$("copy").onclick=copy;
const shut=()=>$("right").classList.remove("open"),drawer=on=>{$("drawer").classList.toggle("open",on);if(on){tables();$("close").focus()}else space.focus({preventScroll:true})};
$("open").onclick=()=>$("right").classList.toggle("open");document.querySelectorAll(".numbers").forEach(b=>b.onclick=()=>drawer(true));$("close").onclick=()=>drawer(false);space.addEventListener("pointerdown",shut);
addEventListener("keydown",e=>{if(e.metaKey||e.ctrlKey||e.altKey||!stage)return;const open=$("drawer").classList.contains("open"),k=e.key.toLowerCase();if(k==="escape"){if(open)drawer(false);else{probe=null;visit(-1)}return}if(open){if(k==="n")drawer(false);return}
  const step=d=>{if(looks.length)visit(now===null?(d>0?0:looks.length-1):(now+d+looks.length)%looks.length)};
  if(k==="arrowright"||k==="arrowdown")step(1);else if(k==="arrowleft"||k==="arrowup")step(-1);else if(k==="c")copy();else if(k==="n")drawer(true);else if(k==="v"&&!ac)whats[mode==="volts"?0:1].click();else if(k>="1"&&k<="3")views[k-1].click();else if(k===" "){stage.run(!stage.running)}else return;e.preventDefault()});

// All numbers as tables
function go(f){if(!f.at||!stage)return;drawer(false);const l=Math.max(0,M.layers.findIndex(l=>l.name===f.layer));looks.forEach(q=>{q.row.classList.remove("on");if(q.pin)q.pin.classList.remove("on")});now=null;stage.focus(l,false);near(f.at,l,4.2);stage.read&&setTimeout(()=>{probe=stage.read(l,...f.at)},50)}
function table(title,rows,cols){if(!rows.length)return;make("h3",title,$("tables"));const d=make("div",undefined,$("tables")),t=make("table",undefined,d),r=make("tr",undefined,t);d.className="table";
  for(const [k,,n] of cols)make("th",k,r).className=n?"n":"";
  for(const f of rows){const r=make("tr",undefined,t);for(const [,v,n] of cols)make("td",v(f),r).className=n?"n":"";if(f.at&&stage){r.tabIndex=0;r.onclick=()=>go(f);r.onkeydown=e=>{if(e.key==="Enter"){e.stopPropagation();go(f)}}}}}
// of alternating current: the facts of the state and the frequency that are chosen
function alternating(){
  const [p,q]=split(state),s=A.states[p],h=M.hertz[q],on=k=>F(k).filter(f=>f.state===s&&f.hertz===h);
  const num=v=>v==null?"":short(v),pins=(a,b)=>a+" to "+b,after=(v,more)=>v==null?"no return path":short(v)+" ("+(more>0?"+":"")+short(more)+"%)";
  const what=f=>f.part!==undefined?pins(f.part,f["part to"]):"via of "+f["via of"]+" at "+f.x+", "+f.y;
  table("Impedance",on("seen"),[["from",f=>f.from],["to",f=>f.to],["resistance, Ω",f=>num(f.ohms),1],["error at most",f=>num(f["off ohms"]),1],["inductance or capacitance",f=>f.henries!==undefined?si(f.henries,"H"):si(f.farads,"F"),1],
    ["error at most",f=>f.henries!==undefined?si(f["off henries"],"H"):si(f["off farads"],"F"),1],["impedance, Ω",f=>num(f.size),1],["phase, °",f=>num(f.degrees),1]]);
  table("Components",on("part"),[["from",f=>f.from],["to",f=>f.to],["current, A",f=>num(f.amps),1],["phase, °",f=>num(f.degrees),1],["voltage",f=>f.volts==null?"":volts(f.volts),1]]);
  table("Voltage between two points",on("meter"),[["from",f=>f.from],["to",f=>f.to],["voltage",f=>f.volts==null?"":volts(f.volts),1],["phase, °",f=>num(f.degrees),1]]);
  table("Return current",on("back"),[["net",f=>f.net],["half within",f=>num(f["half within mm"])+" mm",1],["90% within",f=>num(f["90% within mm"])+" mm",1],["of the current in",f=>f.of]]);
  table("What to change first",on("change").map(f=>f.x===undefined?f:{...f,at:[f.x,f.y]}),[["loop",f=>pins(f.from,f.to)],["component or via",what],["impedance, Ω",f=>num(f.size),1],["with a second one",f=>after(f["with two"],f["percent with two"]),1],
    ["without",f=>after(f.without,f["percent without"]),1]]);
  table("Components that could be removed",F("spare").filter(f=>f.state===s),[["component",f=>pins(f.from,f.to)],["largest effect at",f=>hz(f.hertz),1],["impedance there, Ω",f=>num(f.size),1],["without",f=>after(f.without,f["percent without"]),1]]);
  table("Coupled loops",F("pair").filter(f=>f.hertz===h),[["loop",f=>pins(f.from,f.to)],["with",f=>pins(f.with,f.and)],["mutual inductance",f=>si(f.henries,"H"),1],["coupling factor",f=>num(f.coupling),1],["best power transfer",f=>f["link %"]==null?"":short(f["link %"])+"%",1],
    ["load, Ω",f=>num(f.load),1],["series capacitors",f=>f.farads==null?"":si(f.farads,"F")+" and "+si(f["farads of the other"],"F"),1]]);
  table("Notes",F("note"),[["",f=>f.text]])}
function tables(){
  $("tables").replaceChildren();make("p","State "+A.states[split(state)[0]]+(ac?", "+hz(M.hertz[split(state)[1]]):"")+". Question: "+A.question+(ac?"":". Voltages are relative to the first pin of each net."),$("tables")).style.color="var(--ink2)";
  if(ac){alternating();return}const s=A.states[state],on=k=>F(k).filter(f=>f.state===s),A2=f=>f["A/mm2"],off=f=>f["off by"]??f["off amps"];
  const why=F("why")[0];
  table("Limits",F("limit"),[["result",f=>f.verdict],["where",f=>(f.from||f.net||"")+(f.to?" to "+f.to:"")],["value",f=>f.volts!==undefined?volts(f.volts):short(f.ohms??A2(f)),1],["limit",f=>f.volts!==undefined?volts(f.allowed):short(f.allowed),1]]);
  if(why){table("Voltage drop between "+why.against+" and "+why.pin+(A.states.length>1?", "+why.state:""),F("takes"),[["share",f=>f["%"]+"%",1],["drop",f=>volts(f.volts),1],["net",f=>f.net||""],["where",f=>plain(f.what)]]);
    table("What to change first",F("change"),[["drop less by",f=>f["% less"]+"%",1],["drop remaining",f=>volts(f.leaves),1],["net",f=>f.net||"all"],["change",f=>plain(f.do)]])}
  table("Highest current density",["track","via","leg","area"].flatMap(on).sort((x,y)=>A2(y)-A2(x)).slice(0,20),[["type",f=>({leg:"lead",area:"zone"})[f.fact]||f.fact],["net",f=>f.net],["layer",f=>f.layer+(f.to?" to "+f.to:"")],["current",f=>f.amps!==undefined?short(f.amps)+" A":short(f["amps for each mm"])+" A/mm",1],["density, A/mm²",f=>short(A2(f)),1]]);
  table("Components",on("part"),[["from",f=>f.from],["to",f=>f.to],["current, A",f=>short(f.amps),1],["voltage",f=>f.volts===null?"unknown":volts(f.volts),1],["power, W",f=>f.watts===undefined?"":short(f.watts),1]]);
  table("Current sharing between pins",on("share"),[["pin",f=>f.pin],["group",f=>f.of],["current, A",f=>short(f.amps),1],["share",f=>f["%"]==null?"":f["%"]+"%",1]]);
  table("Pins",on("pin"),[["pin",f=>f.pin],["net",f=>f.net],["current in, A",f=>short(f.amps),1],["voltage",f=>volts(f.volts)+(f.pin===f.against?"":" relative to "+f.against),1]]);
  table("Notes",F("note"),[["",f=>f.text]])}

// Without graphics: the numbers alone, of any state and frequency
function bare(why){stage=null;document.body.classList.add("bare");$("load").textContent="";$("load").className="gone";$("close").remove();const d=$("drawer"),s=$("states");d.querySelector("header").after(make("p",why),...(s?[s]:[]),$("curve"));curve();tables()}
// The graphics are gone: load the page again and go back to the same place. In the background that waits until somebody looks. Where they go again and again, the numbers have to do
function lost(){const tries=performance.now()<1e4?(back?.tries||0)+1:0,why="The graphics of this browser stopped working, so there is no 3D view. The results are below.";if(tries>1){bare(why);return}
  const eye={};for(const n in stage.eye)eye[n]=stage.eye[n].to;try{history.replaceState({...history.state,back:{size,tries,state,net,layer,view,mode,now,eye,mark:probe&&[probe.l,probe.x,probe.y]}},"")}catch{bare(why);return}
  const again=()=>location.reload();document.hidden?addEventListener("visibilitychange",again,{once:true}):again()}

// The room that the words leave free
function measure(){const r=stage.room,d=$("dock").getBoundingClientRect(),p=phone();document.documentElement.style.setProperty("--dock",innerHeight-d.top+"px");
  if(p){r.left=r.right=14;r.top=$("note").getBoundingClientRect().bottom+34;r.bottom=innerHeight-$("tour").getBoundingClientRect().top+16}else{r.left=$("said").getBoundingClientRect().right+20;r.right=innerWidth-$("right").getBoundingClientRect().left+24;r.top=44;r.bottom=innerHeight-d.top+18}
  stage.resize(innerWidth,innerHeight,devicePixelRatio||1)}
let wide=innerWidth;addEventListener("resize",()=>{if(stage)measure();curve();if(stage&&innerWidth!==wide)now===null?home():visit(now);wide=innerWidth});
(async()=>{
  say();try{stage=await Stage($("space"),M,COLOURS,ac)}catch(e){console.error(e)}
  if(!stage){bare("This browser has no WebGL 2, which the 3D view needs. The results are below.");return}
  stage.onlost(lost);
  await document.fonts.ready;if(!stage)return;curve();measure();await paint();if(!stage)return;stage.onframe(overlay);  // the graphics can go at any time
  const hash=decodeURIComponent(location.hash.slice(1)),at=/^at=([-\d.]+),([-\d.]+)(?:,(.+))?$/.exec(hash),q=view==="apart"?{yaw:-.9,tilt:.55}:{};
  if(back){visit(back.now??-1);if(mode!==back.mode){mode=back.mode;paint()}if(back.mark)probe=stage.read(...back.mark);for(const n in back.eye)stage.eye[n].jump(back.eye[n])}else{
  const from=stage.fit({yaw:-.95,tilt:.42},null,0);for(const n in from)stage.eye[n].jump(from[n]);stage.eye.size.jump(from.size+.18);
  if(/^\d+$/.test(hash)&&looks[hash-1])visit(hash-1);else if(at){const l=Math.max(0,M.layers.findIndex(l=>l.name===at[3]));stage.focus(l,false);near([+at[1],+at[2]],l,4);probe=stage.read(l,+at[1],+at[2])}
  else{home(2.1);const f=M.hops.find(h=>Math.abs(h.amps[state])>0);stage.energize(f?[f.a[0],f.a[1]]:[stage.box[0],stage.box[1]])}}
  stage.start();$("load").className="gone";space.focus({preventScroll:true});
})();
})();
</script></body></html>
)page";

// The page with this answer in it, its picture as "maps"
inline std::string page_with(const std::string& answer) {
    std::string page = kPage;
    const auto put = [&](const std::string& here, const std::string& what) { page.replace(page.find(here), here.size(), what); };
    put("the thin letters", kThin);
    put("the strong letters", kStrong);
    put("\"put the colours here\"", colours_json());
    put("\"put the stage here\";", kStage);
    put("\"put the answer here\"", answer);
    return page;
}
