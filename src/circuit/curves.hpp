// curves.hpp: what a circuit does, as a page: each volt, amp and watt that somebody asked for in a panel of its own, over time or over frequency, with its limits. One file, for any browser.
#pragma once
#include "solved.hpp"
#include "../parts/json.hpp"

// One thing over time, in columns that are as wide as a pixel or so: the lowest and the highest in each, so that no peak gets lost
struct Columns {
    double from = 0, to = 0;
    std::vector<double> low, high;
    Columns(const Track& t, double a, double b, int n) : from(a), to(b), low(size_t(n), INFINITY), high(size_t(n), -INFINITY) {
        const double wide = (b - a) / n;
        t.each(a, b, [&](const Track::Piece& p, double s0, double s1) {
            const double t0 = p.t + s0 * p.h, t1 = p.t + s1 * p.h;
            const int k0 = std::clamp(int((t0 - a) / wide), 0, n - 1), k1 = std::clamp(int((t1 - a) / wide), 0, n - 1), looks = p.points == 2 ? 1 : k0 == k1 ? 8 : 2;
            for (int k = k0; k <= k1; k++) {  // in each column from side to side, both sides included
                const double left = std::max(t0, a + k * wide), right = std::min(t1, a + (k + 1) * wide);
                for (int i = 0; i <= looks && right >= left; i++) { const double v = Track::in(p, std::clamp((left + (right - left) * i / looks - p.t) / p.h, 0., 1.)); low[size_t(k)] = std::min(low[size_t(k)], v); high[size_t(k)] = std::max(high[size_t(k)], v); }
            }
        });
        for (size_t k = 0; k < low.size(); k++) if (!(low[k] <= high[k])) low[k] = high[k] = k ? high[k - 1] : t.at(a);  // (nothing of it lies there: as before)
    }
};

inline std::string list_of(const std::vector<double>& v) {
    std::string s = "[";
    for (size_t i = 0; i < v.size(); i++) { if (i) s += ','; s += std::isfinite(v[i]) ? printed("%.7g", v[i]) : "null"; }
    return s + "]";
}

// Every curve of this circuit as JSON: {"time":[{"of":"V(out)","views":[{"from":0,"to":0.002,"low":[...],"high":[...]}, ...]}], "hertz":[{"of":"V(out)","at":[...],"db":[...],"degrees":[...]}]}
inline std::string curves_of(const Solver& solver, double certain) {
    std::string time, hertz;
    solver.pass(certain, 0, [&](Measures& m) {
        constexpr int kWide = 1200;
        for (const auto& [of, track] : m.tracks()) if (!track->piece.empty()) {
            const double end = track->end(), begin = track->piece.front().t;
            std::vector<std::pair<double, double>> views{{begin, end}};
            if (solver.period > 0 && end - begin > 8 * solver.period) views.push_back({end - 3 * solver.period, end});
            std::string all;
            for (const auto& [a, b] : views) { const Columns c(*track, a, b, kWide); all += (all.empty() ? "" : ",") + printed("{\"from\":%.9g", a) + printed(",\"to\":%.9g", b) + ",\"low\":" + list_of(c.low) + ",\"high\":" + list_of(c.high) + "}"; }
            time += (time.empty() ? "" : ",") + std::string("{\"of\":") + in_quotes(of) + ",\"views\":[" + all + "]}";
        }
        if (m.hertz.size() > 1) {
            const double low = std::log(m.hertz.front()), high = std::log(m.hertz.back());
            constexpr int kPoints = 400;
            std::vector<double> at;
            for (int i = 0; i <= kPoints; i++) at.push_back(std::exp(low + (high - low) * i / kPoints));
            for (const std::string& of : m.swinging_ones()) {
                std::vector<double> db, degrees;
                for (double f : at) { const auto z = m.swinging(of, f); db.push_back(20 * std::log10(std::max(std::abs(z), 1e-300))); degrees.push_back(std::arg(z) * 57.295779513082320877); }
                for (size_t i = 1; i < degrees.size(); i++) degrees[i] -= 360 * std::round((degrees[i] - degrees[i - 1]) / 360);  // it goes on turning: no jump from -180 to 180
                hertz += (hertz.empty() ? "" : ",") + std::string("{\"of\":") + in_quotes(of) + ",\"at\":" + list_of(at) + ",\"db\":" + list_of(db) + ",\"degrees\":" + list_of(degrees) + "}";
            }
        }
    });
    return "{\"time\":[" + time + "],\"hertz\":[" + hertz + "]}";
}

inline const char* kCurves = R"page(<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Circuit</title>
<style>
:root{--plane:#f9f9f9;--surface:#fff;--ink:#191919;--ink2:#666;--line:#e7e7e7;--series:#257de0;--bad:#dc3c3d;color-scheme:light}
@media(prefers-color-scheme:dark){:root{--plane:#0b0b0b;--surface:#191919;--ink:#efefef;--ink2:#9c9c9c;--line:#303030;--series:#338ced;--bad:#eb6263;color-scheme:dark}}
*{box-sizing:border-box}body{margin:0;background:var(--plane);color:var(--ink);font:15px/1.45 system-ui,sans-serif}
main{max-width:1100px;margin:0 auto;padding:16px}h1{font-size:20px;margin:0 0 2px}h2{font-size:15px;margin:22px 0 6px}
p{margin:0;color:var(--ink2)}.row{display:flex;flex-wrap:wrap;gap:8px 16px;margin:14px 0 10px;align-items:center}
label{color:var(--ink2);display:flex;gap:6px;align-items:center}select{font:inherit;color:var(--ink);background:var(--surface);border:1px solid var(--line);border-radius:6px;padding:6px 8px;min-height:36px}
.box{background:var(--surface);border:1px solid var(--line);border-radius:8px;position:relative;margin-bottom:12px;padding:10px 0 4px}
svg{display:block;width:100%;touch-action:pan-y;cursor:crosshair}svg:focus{outline:2px solid var(--series);outline-offset:-2px;border-radius:8px}
svg text{font:12px system-ui,sans-serif;fill:var(--ink2);font-variant-numeric:tabular-nums}svg text.name{font-size:14px;fill:var(--ink);font-weight:600}
#tip{position:absolute;pointer-events:none;background:var(--surface);border:1px solid var(--line);border-radius:6px;padding:6px 9px;box-shadow:0 2px 8px #0003;display:none;white-space:nowrap;z-index:2;font-size:13px}
#tip b{font-variant-numeric:tabular-nums}#tip div{display:flex;gap:10px;justify-content:space-between}#tip span{color:var(--ink2)}
.table{overflow-x:auto}table{border-collapse:collapse;width:100%}td,th{text-align:left;padding:6px 14px 6px 0;border-bottom:1px solid var(--line);vertical-align:top}
th{color:var(--ink2);font-weight:500;font-size:13px}td.n,th.n{text-align:right;font-variant-numeric:tabular-nums;white-space:nowrap}
</style></head><body><main>
<h1 id="name"></h1><p id="about"></p>
<div class="row"><label id="pick">Show <select id="view"></select></label></div>
<div class="box" id="box"><svg id="s" tabindex="0" role="img"></svg><div id="tip"></div></div>
<div id="tables"></div></main>
<script type="application/json" id="answer">"put the answer here"</script>
<script>
"use strict";(()=>{
const A=JSON.parse(document.getElementById("answer").textContent),$=i=>document.getElementById(i),F=k=>A.facts.filter(f=>f.fact===k),T=A.curves.time,H=A.curves.hertz;
const short=x=>{const a=Math.abs(x);return a===0?"0":a>=1e3?x.toFixed(0):String(+x.toPrecision(4))};
const si=(x,u)=>{if(x==null)return "";const e=x?Math.max(-15,Math.min(9,3*Math.floor(Math.log10(Math.abs(x))/3+1e-9))):0;return short(x/10**e)+" "+["f","p","n","µ","m","","k","M","G"][e/3+5]+u};
const unit=of=>{const t=of.toLowerCase().replace(/\s/g,"");return !t.endsWith(")")?"":t.startsWith("v(")?"V":t.startsWith("i")?"A":t.startsWith("w(")?"W":t.startsWith("t(")?"°C":""};
const show=(x,u)=>u==="°"?short(x)+"°":u==="°C"||u==="dB"?short(x)+" "+u:si(x,u),same=(a,b)=>a.replace(/\s/g,"").toLowerCase()===b.replace(/\s/g,"").toLowerCase();
const limits=F("limit"),worst=f=>["highest","lowest","volts","amps","watts","celsius","is"].map(k=>f[k]).find(v=>v!=null),way=f=>f.highest!=null?"below":f.lowest!=null?"above":(worst(f)>=f.allowed)===(f["room %"]>=0)?"above":"below";
$("name").textContent=A.circuit;$("about").textContent="What this circuit does"+(A.question?", by "+A.question:"")+".";
const views=[];
if(T.length)T[0].views.forEach((v,i)=>views.push([i?"the last three periods":"the whole run",()=>({x0:v.from,x1:v.to,log:false,panels:T.map(c=>{const w=c.views[i];return{of:c.of,unit:unit(c.of),low:w.low,high:w.high,lines:limits.filter(l=>same(l.of||l.from,c.of)&&l.state==="time")}})})]));
if(H.length)views.push(["over frequency",()=>({x0:Math.log10(H[0].at[0]),x1:Math.log10(H[0].at.at(-1)),log:true,panels:H.flatMap(c=>[{of:c.of+", size",unit:"dB",low:c.db,high:c.db,lines:[]},{of:c.of+", angle",unit:"°",low:c.degrees,high:c.degrees,lines:[]}])})]);
views.forEach(([n],i)=>{const o=document.createElement("option");o.value=i;o.textContent=n;$("view").append(o)});
if(views.length<2)$("pick").style.display="none";if(!views.length)$("box").style.display="none";
const NS="http://www.w3.org/2000/svg",make=(k,a,p)=>{const e=document.createElementNS(NS,k);for(const n in a)e.setAttribute(n,a[n]);(p||$("s")).append(e);return e};
const steps=(a,b,n)=>{const r=(b-a)/n,p=10**Math.floor(Math.log10(r)),s=[1,2,5,10].map(k=>k*p).find(k=>k>=r);const o=[];for(let v=Math.ceil(a/s-1e-9)*s;v<=b+s*1e-9;v+=s)o.push(Math.abs(v)<s*1e-9?0:v);return o};
const tall=150,gap=40,left=74,right=16,head=24;let now=null,cross=null,at=-1;
function draw(){
  if(!views.length)return;now=views[$("view").value][1]();const s=$("s"),w=Math.max(320,s.clientWidth),h=now.panels.length*(tall+gap)+22;s.replaceChildren();s.setAttribute("viewBox",`0 0 ${w} ${h}`);s.style.height=h+"px";
  s.setAttribute("aria-label",now.panels.map(p=>p.of).join(", ")+(now.log?" over frequency":" over time")+". The same numbers are in the tables below.");
  const W=w-left-right,X=f=>left+f*W;now.w=w;now.X=X;
  const ticks=now.log?Array.from({length:Math.floor(now.x1+1e-9)-Math.ceil(now.x0-1e-9)+1},(_,i)=>Math.ceil(now.x0-1e-9)+i):steps(now.x0,now.x1,Math.min(8,W/90));
  now.panels.forEach((p,i)=>{
    const top=i*(tall+gap)+head,ok=v=>v!=null;let a=Math.min(...p.low.filter(ok)),b=Math.max(...p.high.filter(ok));for(const l of p.lines){a=Math.min(a,l.allowed);b=Math.max(b,l.allowed)}
    if(!(b>a)){const d=Math.abs(a)*.1||1;a-=d;b+=d}const d=(b-a)*.06;a-=d;b+=d;const Y=v=>top+tall-(v-a)/(b-a)*tall;p.Y=Y;
    make("text",{x:left,y:top-9,class:"name"}).textContent=p.of;
    for(const v of steps(a,b,4)){make("line",{x1:left,x2:left+W,y1:Y(v),y2:Y(v),stroke:"var(--line)"});make("text",{x:left-8,y:Y(v)+4,"text-anchor":"end"}).textContent=show(v,p.unit)}
    for(const t of ticks){const x=X((t-now.x0)/(now.x1-now.x0));make("line",{x1:x,x2:x,y1:top,y2:top+tall,stroke:"var(--line)"});if(i===now.panels.length-1)make("text",{x,y:top+tall+18,"text-anchor":x>w-40?"end":"middle"}).textContent=now.log?si(10**t,"Hz"):si(t,"s")}
    const said=[],when=t=>X((t-now.x0)/(now.x1-now.x0));
    for(const l of p.lines){const y=Y(l.allowed),x=Math.max(left,when(l.after||0));if(x>=left+W)continue;make("line",{x1:x,x2:left+W,y1:y,y2:y,stroke:"var(--ink2)","stroke-width":1.5,"stroke-dasharray":"6 4"});let ty=way(l)==="below"?(y-5<top+8?y+14:y-5):(y+14>top+tall-2?y-5:y+14),tx=left+W-4;while(said.some(([a,b])=>Math.abs(a-tx)<190&&Math.abs(b-ty)<14)&&tx>left+200)tx-=190;said.push([tx,ty]);make("text",{x:tx,y:ty,"text-anchor":"end",style:"paint-order:stroke;stroke:var(--surface);stroke-width:4px"}).textContent="allowed "+way(l)+" "+show(l.allowed,p.unit)+(l["over seconds"]?" over "+si(l["over seconds"],"s"):"")}
    const n=p.low.length,x=k=>X((k+.5)/n);let q="",up=true;for(let k=0;k<n;k++){if(p.low[k]==null)continue;const l=Y(p.low[k]),u=Y(p.high[k]);q+=(q?"L":"M")+x(k).toFixed(1)+" "+(up?l:u).toFixed(1);if(Math.abs(l-u)>.3){q+="L"+x(k).toFixed(1)+" "+(up?u:l).toFixed(1);up=!up}}
    make("path",{d:q,fill:"none",stroke:"var(--series)","stroke-width":2,"stroke-linejoin":"round","stroke-linecap":"round"});
    for(const l of p.lines){if(l.verdict!=="broken"||l.at==null||l.at<now.x0||l.at>now.x1)continue;const q=when(l.at),e=Y(worst(l)),far=l["over seconds"]?Math.max(6,when(l.at+l["over seconds"])-q):0;
      for(const [c,t] of [["var(--surface)",4],["var(--bad)",0]])far?make("line",{x1:q,x2:q+far,y1:e,y2:e,stroke:c,"stroke-width":4+t,"stroke-linecap":"round"}):make("circle",{cx:q,cy:e,r:5+t/2,fill:c});
      const r=q+far>left+W*.65;make("text",{x:r?q-10:q+far+10,y:e+4,"text-anchor":r?"end":"start",style:"fill:var(--ink);paint-order:stroke;stroke:var(--surface);stroke-width:4px"}).textContent="✕ broken: "+show(worst(l),p.unit)}});
  cross=make("line",{y1:head,y2:h-22,stroke:"var(--ink2)",visibility:"hidden"});at=-1}
function tip(k){
  const n=now.panels[0].low.length,t=$("tip");at=k=Math.max(0,Math.min(n-1,k));const x=now.X((k+.5)/n),v=now.x0+(k+.5)/n*(now.x1-now.x0);cross.setAttribute("x1",x);cross.setAttribute("x2",x);cross.setAttribute("visibility","visible");t.replaceChildren();
  const line=(a,b)=>{const d=document.createElement("div"),e=document.createElement("b"),s=document.createElement("span");e.textContent=a;s.textContent=b;d.append(e,s);t.append(d)};
  line(now.log?si(10**v,"Hz"):si(v,"s"),now.log?"":"after the start");
  for(const p of now.panels){const l=p.low[k],u=p.high[k];if(l==null)continue;const a=show(l,p.unit),b=show(u,p.unit);line(a===b?a:a+" to "+b,p.of)}
  t.style.display="block";const s=$("s").clientWidth/now.w,px=x*s;t.style.left=Math.max(4,px+14+t.offsetWidth>$("box").clientWidth?px-t.offsetWidth-14:px+14)+"px";t.style.top="34px"}
const s=$("s"),hide=()=>{$("tip").style.display="none";if(cross)cross.setAttribute("visibility","hidden")};
s.onpointermove=s.onpointerdown=e=>{const b=s.getBoundingClientRect(),n=now.panels[0].low.length;tip(Math.floor(((e.clientX-b.left)*now.w/b.width-left)/(now.w-left-right)*n))};
s.onpointerleave=s.onblur=hide;s.onkeydown=e=>{const d={ArrowLeft:-1,ArrowRight:1}[e.key];if(d){e.preventDefault();tip((at<0?0:at)+d*(e.shiftKey?60:6))}else if(e.key==="Escape")hide()};
$("view").onchange=()=>{hide();draw()};let wide=0;new ResizeObserver(()=>{if(s.clientWidth!==wide){wide=s.clientWidth;hide();draw()}}).observe(s);
function table(title,rows,cols){if(!rows.length)return;const h=document.createElement("h2"),d=document.createElement("div"),t=document.createElement("table"),r=document.createElement("tr");h.textContent=title;d.className="table";
  for(const [k,,n] of cols){const e=document.createElement("th");e.textContent=k;if(n)e.className="n";r.append(e)}t.append(r);
  for(const f of rows){const r=document.createElement("tr");for(const [,v,n] of cols){const e=document.createElement("td");e.textContent=v(f);if(n)e.className="n";r.append(e)}t.append(r)}d.append(t);$("tables").append(h,d)}
const num=(v,of)=>v==null?"":show(v,unit(of||""));
table("Limits",limits,[["of",f=>f.from],["",f=>f.highest!=null?"highest":f.lowest!=null?"lowest":""],["value",f=>num(worst(f),f.of||f.from),1],["allowed",f=>way(f)+" "+num(f.allowed,f.of||f.from)+(f["over seconds"]?" over "+si(f["over seconds"],"s"):"")+(f.after?", after "+si(f.after,"s"):""),1],["at",f=>f.at==null?"":si(f.at,"s"),1],["",f=>({kept:"✓ kept",broken:"✕ broken"})[f.verdict]||"? "+f.verdict]]);
table("What to change first",F("change").filter(f=>f.gives!=null),[["of",f=>f.of],["gives",f=>num(f.gives,f.of),1],["with",f=>f.with],["",f=>({kept:"✓ kept",broken:"✕ still broken"})[f.verdict]||""],["then broken",f=>f.breaks||""]]);
table("Over time",F("time"),[["of",f=>f.of],["highest",f=>num(f.highest,f.of),1],["lowest",f=>num(f.lowest,f.of),1],["at the end",f=>num(f.ends,f.of),1]]);
table("Once it repeats",F("again"),[["of",f=>f.of],["average",f=>num(f.average,f.of),1],["ripple",f=>num(f.ripple,f.of),1],["rms",f=>num(f.rms,f.of),1],["every",f=>si(f.every,"s"),1]]);
table("Measured",F("meas"),[["",f=>f.of],["value",f=>short(f.is),1],["off by at most",f=>short(f.off),1]]);
table("At rest",F("rest"),[["of",f=>f.of],["value",f=>num(worst(f),f.of),1]]);
table("Where the watts go",F("loses"),[["part",f=>f.of],["watts",f=>si(f.watts,"W"),1],["of all",f=>f["%"]==null?"":short(f["%"])+"%",1]]);
table("Loops",F("loop").filter(f=>f["degrees left"]!=null),[["at",f=>f.of],["gain 1 at",f=>si(f["gain 1 at"],"Hz"),1],["degrees left",f=>short(f["degrees left"]),1]]);
table("Notes",[...F("means").filter(f=>f.odd).map(f=>f.odd),...F("note").map(f=>f.text)].filter(Boolean),[["",f=>f]]);
})();
</script></body></html>
)page";

inline std::string curves_page(const std::string& answer) {
    std::string page = kCurves;
    const std::string here = "\"put the answer here\"";
    page.replace(page.find(here), here.size(), answer);
    return page;
}
