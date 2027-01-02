// stage.hpp: the board in space, drawn by the graphics chip: the part of the page (page.hpp) that knows no words. What it has to keep to:
//   The colour of copper is the one of the scale, exactly, wherever one layer is seen from the top. So nothing glows on copper, only beside it, and only a line at its edge is lit.
//   What moves is the solved current: lines that follow it, with lights that run along them, faster where more flows. Nothing is drawn where nothing flows.
//   With alternating current they go to and fro, each place in its own turn, as far as it is ahead.
// show (src/show) draws the same scene without a browser. Change both.
#pragma once
inline const char* kStage = R"stage(
// Packed numbers: packed.hpp says how
const unpacked=async s=>{const b=atob(s),n=new Uint8Array(b.length);for(let i=0;i<n.length;i++)n[i]=b.charCodeAt(i);return new Uint8Array(await new Response(new Blob([n]).stream().pipeThrough(new DecompressionStream("deflate"))).arrayBuffer())};
const words=async s=>{const b=await unpacked(s),n=b.length/2,o=new Uint16Array(n);let v=0;for(let i=0;i<n;i++){const z=b[i]|b[n+i]<<8;v=v+((z>>1)^-(z&1))&65535;o[i]=v}return o};
const rgb=h=>[1,3,5].map(i=>parseInt(h.slice(i,i+2),16)/255);

// The lines that the current follows on one layer. A generator, so that a page can do a little of it in each frame. Each line is as long as the copper lets it be, and they keep their distance: less where more
// flows. out: for every piece x, y, time, x, y, time, line, ahead. Time: how many lights further on it is
const cosines=Float32Array.from({length:256},(_,i)=>Math.cos(i/128*Math.PI)),sines=Float32Array.from({length:256},(_,i)=>Math.sin(i/128*Math.PI));
function*streams(M,l,s,high,net,ac,rows){
  const W=M.wide,H=M.tall,N=W*H,at=l.at,edge=l.edge,taken=new Uint8Array(N),out=[],long=Math.max(W,H),least=high*.0015;
  const J=i=>s.dense*(s.a[i]/65535)**2;
  const pull=j=>.16+.84*Math.sqrt(Math.min(1,j/high));  // how fast, against the fastest
  const apart=j=>long/rows*Math.min(2.6,Math.max(.8,.55/Math.sqrt(Math.min(1,j/high))));
  const D=[0,0,0,0];  // x, y, how much, ahead
  // Where the line itself has been: one that turns in a ring, or winds inward, ends when it meets its own track
  const q=3,Q=Math.ceil(W/q),been=new Int32Array(Q*Math.ceil(H/q)),far=1<<15;let id=0;
  const met=(x,y,n)=>{const c=(y/q|0)*Q+(x/q|0),v=been[c]-id*2*far;if(v>0&&v<2*far)return Math.abs(v-far-n)>14;been[c]=id*2*far+far+n;return false};
  const field=(x,y,px,py)=>{const i=Math.floor(x-.5),j=Math.floor(y-.5),f=x-.5-i,g=y-.5-j;let u=0,v=0,sum=0,all=0,ph=0,rx=px,ry=py;
    for(let k=0;k<4;k++){const a=i+(k&1),b=j+(k>>1);if(a<0||b<0||a>=W||b>=H)continue;const p=at[b*W+a];if(p<0||net>=0&&l.of[b*W+a]!==net)continue;
      const w=(k&1?f:1-f)*(k>>1?g:1-g),m=J(p);let c=cosines[s.w[p]],d=sines[s.w[p]],q=ac?(s.h[p]-128)/256*Math.PI:0;
      if(ac){if(rx===0&&ry===0){rx=c;ry=d}if(c*rx+d*ry<0){c=-c;d=-d;q+=Math.PI}}
      u+=c*w*m;v+=d*w*m;ph+=q*w*m;sum+=w*m;all+=w}
    const r=Math.hypot(u,v);if(!(sum>0)||!(r>sum*.2)){D[2]=0;return}D[0]=u/r;D[1]=v/r;D[2]=sum/all;D[3]=ph/sum};
  const free=(x,y)=>x>=0&&y>=0&&x<W&&y<H&&at[(y|0)*W+(x|0)]>=0;
  const from=(x,y,way,start)=>{const P=[];let px=start[0]*way,py=start[1]*way,time=0,since=0,lx=px,ly=py;
    for(let n=0;n<6*long;n++){
      field(x,y,ac?px:0,ac?py:0);if(D[2]<least)break;let a=D[0],b=D[1];const half=ac?1:way;
      field(x+a*.5*half,y+b*.5*half,ac?a:0,ac?b:0);if(D[2]<least)break;let u=D[0]*half,v=D[1]*half;
      const k=(y|0)*W+(x|0);if(edge[k]<2.1){u+=((edge[k+1]||0)-(edge[k-1]||0))*.12;v+=((edge[k+W]||0)-(edge[k-W]||0))*.12}  // what is rounded off must not lead it out of a thin track
      if(px*u+py*v<-.2&&n)break;
      if(since>=4||n===0||u*lx+v*ly<.995*Math.hypot(u,v)){P.push([x,y,time,D[2],D[3]]);since=0;lx=u/Math.hypot(u,v);ly=v/Math.hypot(u,v)}
      x+=u;y+=v;px=u;py=v;since++;time+=1/pull(D[2]);if(!free(x,y)||taken[(y|0)*W+(x|0)]>1||met(x,y,(n+1)*way))break}
    if(since)P.push([x-px,y-py,time-1,P.length?P[P.length-1][3]:0,P.length?P[P.length-1][4]:0]);return P};
  // Places to start from, in an order that is the same each time but looks like none
  let many=0,prime=7919;while(l.cells.length%prime===0)prime+=2;const all=l.cells.length;
  for(let n=0,c=0;n<all;n++,c=(c+prime*131)%all){
    if((n&1023)===0)yield;
    let p=l.cells[c];if(taken[p]||J(at[p])<2*least||net>=0&&l.of[p]!==net)continue;
    const want=Math.min(12,apart(J(at[p]))/2);
    for(let k=0;k<24&&edge[p]<want;k++){let b=p;for(const d of [1,-1,W,-W,W+1,W-1,-W+1,-W-1])if(at[p+d]>=0&&edge[p+d]>edge[b])b=p+d;if(b===p)break;p=b}  // to the middle of a thin track
    if(taken[p])continue;
    const x=p%W+.5,y=(p/W|0)+.5;field(x,y,0,0);if(D[2]<2*least)continue;const start=[D[0],D[1]];if(++id*2*far>2**31-2*far){been.fill(0);id=1}met(x,y,0);
    const on=from(x,y,1,start),back=from(x,y,-1,start),line=back.slice(1).reverse().map(q=>[q[0],q[1],-q[2],q[3],q[4]+(ac?Math.PI:0)]).concat(on);
    if(line.length<2){taken[p]=2;continue}
    for(const q of line){const r=apart(q[3]),k=(q[1]|0)*W+(q[0]|0),room=Math.min(r,1.6*(edge[k]||1)+1),R=Math.ceil(room);
      for(let b=-R;b<=R;b++)for(let a=-R;a<=R;a++){const d=a*a+b*b,X=(q[0]|0)+a,Y=(q[1]|0)+b;if(d>room*room||X<0||Y<0||X>=W||Y>=H)continue;const t=Y*W+X,v=d<room*room*.25?2:1;if(taken[t]<v)taken[t]=v}}
    const span=line[line.length-1][2]-line[0][2];if(span<3)continue;
    const seed=(many++*.61803398875)%1,light=long*.17;  // steps between two lights where it is fastest
    for(let k=1;k<line.length;k++){const a=line[k-1],b=line[k];out.push(M.left+a[0]*M.step,M.top+a[1]*M.step,a[2]/light,M.left+b[0]*M.step,M.top+b[1]*M.step,b[2]/light,seed,(a[4]+b[4])/2)}}
  return new Float32Array(out)}

const Stage=async(canvas,M,colours,ac)=>{
  const gl=canvas.getContext("webgl2",{antialias:false,alpha:false,depth:false,powerPreference:"high-performance"});if(!gl)return null;
  const calm=matchMedia("(prefers-reduced-motion:reduce)").matches,sharp=gl.getExtension("EXT_texture_filter_anisotropic"),many=M.layers.length,A=M.around;
  const program=(vertex,fragment)=>{const p=gl.createProgram();for(const [kind,text] of [[gl.VERTEX_SHADER,vertex],[gl.FRAGMENT_SHADER,fragment]]){const s=gl.createShader(kind);gl.shaderSource(s,"#version 300 es\nprecision highp float;precision highp int;\n"+text);gl.compileShader(s);
      if(!gl.getShaderParameter(s,gl.COMPILE_STATUS))throw new Error(gl.getShaderInfoLog(s));gl.attachShader(p,s)}
    gl.linkProgram(p);if(!gl.getProgramParameter(p,gl.LINK_STATUS))throw new Error(gl.getProgramInfoLog(p));const at={};return{p,at:n=>n in at?at[n]:at[n]=gl.getUniformLocation(p,n)}};
  const texture=(w,h,inner,format,data,mips,wrap)=>{const t=gl.createTexture();gl.bindTexture(gl.TEXTURE_2D,t);gl.pixelStorei(gl.UNPACK_ALIGNMENT,1);gl.texImage2D(gl.TEXTURE_2D,0,inner,w,h,0,format,gl.UNSIGNED_BYTE,data);
    gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_S,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_WRAP_T,gl.CLAMP_TO_EDGE);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MAG_FILTER,gl.LINEAR);gl.texParameteri(gl.TEXTURE_2D,gl.TEXTURE_MIN_FILTER,mips?gl.LINEAR_MIPMAP_LINEAR:gl.LINEAR);
    if(mips){gl.generateMipmap(gl.TEXTURE_2D);if(sharp)gl.texParameterf(gl.TEXTURE_2D,sharp.TEXTURE_MAX_ANISOTROPY_EXT,8)}return t};

  // One layer: a plate of glass with its copper. Where the eye looks past an edge it sees the side of the copper
  const sheet=program(`uniform mat4 see;uniform vec4 area;uniform float z;out vec2 at;void main(){vec2 c=vec2(gl_VertexID&1,gl_VertexID>>1);at=area.xy+c*area.zw;gl_Position=see*vec4(at,z,1);gl_Position.z=0.;}`,
  `in vec2 at;out vec4 ink;uniform sampler2D copper,value,before,board;uniform vec4 fine,grid,area;uniform vec2 dots;uniform vec3 eye,now[7],old[7];uniform float thick,near_,turn,glass,there,plate,lit;uniform vec2 from;
  vec3 on(vec3 s[7],float t){float x=clamp(t,0.,1.)*6.;int i=min(5,int(x));return mix(s[i],s[i+1],x-float(i));}
  vec2 known(sampler2D t,vec2 u,vec2 dx,vec2 dy){return textureGrad(t,u,dx,dy).rg+.03*textureLod(t,u,2.).rg+.001*textureLod(t,u,4.).rg;}
  // The colour at a place, and where on the scale it is
  vec4 painted(vec2 p,vec2 gx,vec2 gy){
    vec2 w=(p-grid.xy)*grid.zw,v=known(value,w,gx,gy),b=known(before,w,gx,gy);
    float t=v.r/max(v.g,1e-5),s=b.r/max(b.g,1e-5);vec3 dead=vec3(.085,.095,.115);
    vec3 col=mix(mix(dead,on(old,s),step(1e-4,b.g)),mix(dead,on(now,t),step(1e-4,v.g)),turn);t=mix(s*step(1e-4,b.g),t*step(1e-4,v.g),turn);
    float wave=length(p-from);float live=smoothstep(lit,lit-18.,wave);vec3 flash=vec3(1.,.86,.66)*exp(-pow((wave-lit+6.)/5.,2.))*step(lit,9e3);return vec4(mix(mix(dead,col,.12),col,live)+flash*.5,t);}
  void main(){
    vec2 u=(at-fine.xy)*fine.zw,dx=dFdx(u),dy=dFdy(u),g=(at-grid.xy)*grid.zw,gx=dFdx(g),gy=dFdy(g);
    float each=clamp(sqrt(length(dx*dots)*length(dy*dots)),.02,1.);  // points of the grid in one of the screen
    vec2 c=textureGrad(copper,u,dx,dy).rg;
    float top=clamp((c.r-.5)/each+.5,0.,1.),rest=clamp((c.g-.5)/each+.5,0.,1.),side=0.,deep=0.;vec2 hit=at;
    if(top<.99&&thick>0.&&textureLod(copper,u,near_).r>0.)for(int i=1;i<=7;i++){float d=thick*float(i)/7.;vec2 p=at+(at-eye.xy)*d/eye.z;float a=clamp((textureGrad(copper,(p-fine.xy)*fine.zw,dx,dy).r-.5)/each+.5,0.,1.);if(a>side+.02){if(side<.5){hit=p;deep=float(i)/7.;}side=a;}}
    float in_=texture(board,(at-area.xy)/area.zw).r;vec4 o=vec4(vec3(.030,.042,.058),1.)*in_*plate*there;
    float ghost=rest*.11*there;o=o*(1.-ghost)+vec4(vec3(.48,.56,.68),1.)*ghost;
    if(top+side<.004){ink=vec4(o.rgb,o.a*.6);return;}  // most of the screen: nothing more to do there
    vec4 q=painted(at,gx,gy),q2=side>0.?painted(hit,gx,gy):q;vec3 col=q.rgb;  // the side may be of other copper, across a gap
    vec2 e=1.2/dots;vec2 slope=vec2(texture(copper,u+vec2(e.x,0)).r-texture(copper,u-vec2(e.x,0)).r,texture(copper,u+vec2(0,e.y)).r-texture(copper,u-vec2(0,e.y)).r);
    float near=(c.r-.5)/each,rim=top*(1.-smoothstep(.6,2.2,near))*smoothstep(.95,.35,each),light=dot(slope,normalize(vec2(1.,1.4)));
    vec3 face=mix(col,light>0.?mix(col,vec3(1.,.97,.92),.5):col*.55,rim*min(1.,abs(light)*1.6+.25)*smoothstep(0.,.06,abs(light)));  // none where it has no slope: there the colour is the scale's own
    float body=mix(glass,1.,smoothstep(.02,.38,q.a))*there,wall=side*(1.-top)*mix(glass,1.,smoothstep(.02,.38,q2.a))*there;o=o*(1.-wall)+vec4(q2.rgb*mix(.52,.24,deep),1.)*wall;
    float a=top*body;o=o*(1.-a)+vec4(face,1.)*a;
    ink=vec4(o.rgb,o.a*.6+min(1.,a+wall)*.4);}`);

  // Lines: what flows, edges, posts between layers, arcs through parts. size: at least so many points of the screen wide, and so many mm
  const stroke=program(`layout(location=0)in vec4 a;layout(location=1)in vec4 b;layout(location=2)in vec4 how;layout(location=3)in vec4 look;layout(location=4)in vec3 size;
  uniform mat4 see;uniform float heights[32],under;uniform vec2 screen;uniform float focal;uniform sampler2D value;uniform vec4 grid;uniform vec3 hot,dark;out vec2 across;out vec4 way,tint;out vec3 lamp;flat out float kind;
  void main(){vec4 p=see*vec4(a.xy,heights[int(a.z)]+a.w,1),q=see*vec4(b.xy,heights[int(b.z)]+b.w,1);p.w=max(p.w,1e-3);q.w=max(q.w,1e-3);
    vec2 s=p.xy/p.w*screen*.5,e=q.xy/q.w*screen*.5,d=e-s;float l=length(d);d=l>1e-4?d/l:vec2(1,0);
    bool end=(gl_VertexID&1)==1;float up=float(gl_VertexID>>1)*2.-1.,half_=max(size.x,size.y*focal/(end?q.w:p.w))*.5,r=half_+1.;
    vec2 v=under>.5?textureLod(value,((end?b.xy:a.xy)-grid.xy)*grid.zw,1.).rg:vec2(0);lamp=mix(hot,dark,smoothstep(.7,.8,v.r/max(v.g,1e-4)));  // dark ones where the copper is as bright as they are
    vec2 at=(end?e+d*size.z:s-d*size.z)+vec2(-d.y,d.x)*up*r;across=vec2(up*r,half_);float t=end?how.y:how.x;way=vec4(t,how.z,how.w,end?1.:0.);tint=look;kind=step(.5,abs(how.x-how.y)*1e6);
    gl_Position=vec4(at/(screen*.5),0,1);}`,
  `in vec2 across;in vec4 way,tint;in vec3 lamp;flat in float kind;out vec4 ink;uniform float clock,line,there,live,under;
  float head(float q){return pow(q,5.)*smoothstep(1.,.965,q);}
  void main(){float off=abs(across.x),body=clamp(across.y+.5-off,0.,1.);
    if(kind<.5){ink=tint*body*there;return;}
    ${ac?"float turn=clock*1.5+way.z,push=cos(turn),q=fract(way.x-.32*sin(turn)+way.y),b=push>0.?head(q)*push:-push*head(1.-q);":"float q=fract(way.x-clock*.42+way.y),b=head(q);"}
    float thin=clamp(mix(.45,1.,b)*across.y+.5-off,0.,1.);
    float lit=line*body+b*thin*(1.-line*body);ink=vec4((tint.rgb*tint.a*body+lamp*lit)*there*live,mix(tint.a*body,lit*live,under)*there);}`);

  // The walls of parts: light that gets less the higher it is
  const veil=program(`layout(location=0)in vec4 a;layout(location=1)in vec4 look;uniform mat4 see;uniform float heights[32];out vec4 tint;void main(){gl_Position=see*vec4(a.xy,heights[int(a.z)]+a.w,1);gl_Position.z=0.;tint=look;}`,
  `in vec4 tint;out vec4 ink;uniform float there;void main(){ink=vec4(tint.rgb*tint.a*tint.a,0.)*there*2.;}`);
  // A point each 10 mm below it all: how large it is
  const floor=program(`uniform mat4 see;uniform vec4 area;uniform float z;out vec2 at;void main(){at=area.xy+(vec2(gl_VertexID&1,gl_VertexID>>1)*3.-1.)*area.zw;gl_Position=see*vec4(at,z,1);gl_Position.z=0.;}`,
  `in vec2 at;out vec4 ink;uniform vec4 area;uniform float there;void main(){vec2 m=abs(fract((at-area.xy)/10.+.5)-.5)*10.,e=fwidth(at);float r=.11;vec2 k=clamp((r-m)/e+.5,0.,1.)*min(vec2(1.),2.*r/e+.25);vec2 d=(at-area.xy-area.zw*.5)/area.zw;float far=smoothstep(1.25,.35,length(d));ink=vec4(vec3(.42,.5,.62)*k.x*k.y*far*there*.6,0.);}`);
  const whole=`out vec2 u;void main(){u=vec2(gl_VertexID&1,gl_VertexID>>1)*2.;gl_Position=vec4(u*2.-1.,0,1);}`;
  const bright=program(whole,`in vec2 u;out vec4 ink;uniform sampler2D t;uniform vec2 e;void main(){vec3 c=vec3(0);for(int i=0;i<4;i++){vec3 p=texture(t,u+(vec2(i&1,i>>1)-.5)*e).rgb;float m=max(p.r,max(p.g,p.b));c+=p*smoothstep(.42,1.,m);}ink=vec4(c*.25,1);}`);
  const less=program(whole,`in vec2 u;out vec4 ink;uniform sampler2D t;uniform vec2 e;void main(){vec3 c=texture(t,u).rgb*4.;for(int i=0;i<4;i++)c+=texture(t,u+(vec2(i&1,i>>1)*2.-1.)*e).rgb;ink=vec4(c/8.,1);}`);
  const more=program(whole,`in vec2 u;out vec4 ink;uniform sampler2D t;uniform vec2 e;uniform float much;void main(){vec3 c=vec3(0);for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)c+=texture(t,u+vec2(x,y)*e).rgb*float((2-abs(x))*(2-abs(y)));ink=vec4(c/16.*much,1);}`);
  const end=program(whole,`in vec2 u;out vec4 ink;uniform sampler2D t,glow;uniform vec3 ground;uniform vec2 screen;uniform float time;
  void main(){vec4 c=texture(t,u);vec2 d=(u-.5)*vec2(screen.x/screen.y,1.);vec3 back=ground*(1.25-.75*smoothstep(.1,1.,length(d)))+vec3(.006,.012,.022)*smoothstep(.9,.0,length(d-vec2(.0,.05)));
    vec3 o=back*(1.-c.a)+c.rgb+texture(glow,u).rgb*(1.-smoothstep(.55,1.,c.a));o+=(fract(sin(dot(gl_FragCoord.xy,vec2(12.9898,78.233)))*43758.5453)-.5)/255.;ink=vec4(o,1);}`);

  // What stays the same: where the copper is, the board's shape, edges, parts
  const box=[A.left,A.top,A.wide*A.step,A.tall*A.step],size=Math.max(box[2],box[3]);
  await Promise.all(M.layers.map(async(l,i)=>{const [ours,others,runs]=await Promise.all([unpacked(A.layers[i].ours),unpacked(A.layers[i].others),words(l.runs)]);
    const both=new Uint8Array(2*ours.length);for(let k=0;k<ours.length;k++){both[2*k]=ours[k];both[2*k+1]=others[k]}
    l.copper=texture(A.wide,A.tall,gl.RG8,gl.RG,both,true);A.layers[i]=null;
    // Of each point of the values' grid: which value, which net, how far to the edge
    const n=runs.length/4,N=M.wide*M.tall;l.at=new Int32Array(N).fill(-1);l.of=new Uint16Array(N);l.runs=runs;l.count=0;
    for(let r=0;r<n;r++){const p=runs[r]*M.wide+runs[n+r];for(let k=0;k<runs[2*n+r];k++){l.at[p+k]=l.count++;l.of[p+k]=runs[3*n+r]}}
    l.cells=new Uint32Array(l.count);for(let p=0,k=0;p<N;p++)if(l.at[p]>=0)l.cells[k++]=p;
    const W=M.wide,d=l.edge=new Float32Array(N);for(const way of [1,-1])for(let q=way>0?0:l.count-1;q>=0&&q<l.count;q+=way){const p=l.cells[q],o=l.of[p],x=p%W;const of=(k,c)=>{const t=p+k;return t<0||t>=N||l.at[t]<0||l.of[t]!==o?c*.5:d[t]+c};
        const v=x===0||x===W-1?.5:Math.min(of(-way,1),of(-way*W,1),of(-way*W-way,1.414),of(-way*W+way,1.414));d[p]=way>0?v:Math.min(d[p],v)}}));
  const shape=(()=>{const k=Math.min(2048,gl.getParameter(gl.MAX_TEXTURE_SIZE)),f=k/size,c=new OffscreenCanvas(Math.ceil(box[2]*f),Math.ceil(box[3]*f)),g=c.getContext("2d");g.scale(c.width/box[2],c.height/box[3]);g.translate(-box[0],-box[1]);g.fillStyle="#fff";
    g.beginPath();let any=false;for(const p of A.outline){if(p.length<8)continue;any=true;g.moveTo(p[0],p[1]);for(let k=2;k<p.length;k+=2)g.lineTo(p[k],p[k+1]);g.closePath()}
    if(any)g.fill("evenodd");else g.fillRect(...box);
    const d=g.getImageData(0,0,c.width,c.height).data,o=new Uint8Array(c.width*c.height);for(let i=0;i<o.length;i++)o[i]=d[4*i+3];return texture(c.width,c.height,gl.R8,gl.RED,o,true)})();
  const lines=rows=>{const v=gl.createVertexArray(),b=gl.createBuffer();gl.bindVertexArray(v);gl.bindBuffer(gl.ARRAY_BUFFER,b);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(rows.flat()),gl.STATIC_DRAW);[4,4,4,4,3].reduce((o,n,i)=>{gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,n,gl.FLOAT,false,76,o);gl.vertexAttribDivisor(i,1);return o+4*n},0);return{v,b,n:rows.length}};
  const drop=q=>{if(q){gl.deleteVertexArray(q.v);gl.deleteBuffer(q.b)}};
  const edges=M.layers.map((_,l)=>lines(A.outline.flatMap(o=>{const r=[];for(let k=2;k<o.length;k+=2)r.push([o[k-2],o[k-1],l,0,o[k],o[k+1],l,0,0,0,0,0,.20,.27,.36,0,1.1,0,0]);return r}).concat(
    A.parts.filter(p=>!p.mine&&(p.back?l===many-1:l===0)).flatMap(p=>[0,1,2,3].map(i=>[p.box[2*i],p.box[2*i+1],l,0,p.box[(2*i+2)%8],p.box[(2*i+3)%8],l,0,0,0,0,0,.115,.14,.17,0,1,0,0])))));
  const seen=A.parts.filter(p=>p.mine),walls=[0,1].map(back=>{const r=[],e=[];for(const p of seen)if(p.back==back){const l=back?many-1:0,s=back?-1:1,h=s*Math.min(.09*size,Math.max(.016*size,.55*Math.min(Math.hypot(p.box[2]-p.box[0],p.box[3]-p.box[1]),Math.hypot(p.box[4]-p.box[2],p.box[5]-p.box[3])))),o=s*.12;p.high=h;
        for(let i=0;i<4;i++){const a=[p.box[2*i],p.box[2*i+1]],b=[p.box[(2*i+2)%8],p.box[(2*i+3)%8]],c=[.62,.76,.95,.27],z=[.62,.78,1,0];r.push(...a,l,o,...c,...b,l,o,...c,...a,l,h,...z,...b,l,o,...c,...b,l,h,...z,...a,l,h,...z);e.push([...a,l,o,...b,l,o,0,0,0,0,.27,.34,.43,0,1.25,0,0])}}
    const v=gl.createVertexArray(),b=gl.createBuffer();gl.bindVertexArray(v);gl.bindBuffer(gl.ARRAY_BUFFER,b);gl.bufferData(gl.ARRAY_BUFFER,new Float32Array(r),gl.STATIC_DRAW);for(const i of [0,1]){gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,4,gl.FLOAT,false,32,16*i)}return{v,n:r.length/8,edge:lines(e)}});
  const nothing=gl.createVertexArray();

  // The eye. Each number runs after the one it should have, as if on a spring, so that it never jumps and can be led elsewhere at any time
  const spring=(v,pace)=>({v,to:v,speed:0,pace,step(dt){if(calm){this.v=this.to;return false}const k=this.pace,x=this.v-this.to,e=Math.exp(-k*dt),c=this.speed+k*x;this.v=this.to+(x+c*dt)*e;this.speed=(this.speed-c*k*dt)*e;if(Math.abs(this.v-this.to)<1e-5*(1+Math.abs(this.to))&&Math.abs(this.speed)<1e-4){this.v=this.to;this.speed=0;return false}return true},jump(v){this.v=this.to=v;this.speed=0}});
  const eye={x:spring(box[0]+box[2]/2,5),y:spring(box[1]+box[3]/2,5),z:spring(0,5),yaw:spring(-.5,5),tilt:spring(.6,5),size:spring(Math.log(size*1.4),5),apart:spring(0,3.2)},there=M.layers.map(()=>spring(1,7)),turn=spring(1,7),lit=spring(1e4,1.5);
  const room={left:0,right:0,top:0,bottom:0},fov=.5,far=1/Math.tan(fov/2);let W=1,H=1,ratio=1,see=new Float32Array(16),axes=null;
  const real=(()=>{const z=[0];for(let l=1;l<many;l++)z.push(z[l-1]-(M.gaps[l-1]||.2));const m=(z[0]+z[many-1])/2;return z.map(v=>v-m)})(),between=many>1?Math.min(.34,1.05/(many-1))*Math.min(box[2],box[3])*1.05:0;
  const height=(l,a)=>real[l]*(1-a)+((many-1)/2-l)*between*a;
  const look=(q,w,h)=>{const s=Math.sin(q.tilt),c=Math.cos(q.tilt),a=Math.sin(q.yaw),b=Math.cos(q.yaw),size=Math.exp(q.size),d=[s*a,s*b,c],right=[b,-a,0],up=[-c*a,-c*b,s];  // all in the board's own way: y goes down
    const distance=size/2*far,e=[q.x+d[0]*distance,q.y+d[1]*distance,q.z+d[2]*distance];return{d,right,up,e,distance,fx:far*h/w,fy:far,sx:(room.left-room.right)/w,sy:(room.bottom-room.top)/h,w,h}};
  const spot=(k,x,y,z)=>{const u=[x-k.e[0],y-k.e[1],z-k.e[2]],dot=(a,b)=>a[0]*b[0]+a[1]*b[1]+a[2]*b[2],w=-dot(u,k.d);return[((k.fx*dot(u,k.right)/w+k.sx)*.5+.5)*k.w,(.5-(k.fy*dot(u,k.up)/w+k.sy)*.5)*k.h,w]};
  const now=()=>({x:eye.x.v,y:eye.y.v,z:eye.z.v,yaw:eye.yaw.v,tilt:eye.tilt.v,size:eye.size.v}),goal=()=>({x:eye.x.to,y:eye.y.to,z:eye.z.to,yaw:eye.yaw.to,tilt:eye.tilt.to,size:eye.size.to});
  const matrix=k=>{const r=k.right,u=k.up,d=k.d,e=k.e,t=(a)=>-(a[0]*e[0]+a[1]*e[1]+a[2]*e[2]);for(let i=0;i<3;i++){see[4*i]=k.fx*r[i]-k.sx*d[i];see[4*i+1]=k.fy*u[i]-k.sy*d[i];see[4*i+2]=0;see[4*i+3]=-d[i]}see[12]=k.fx*t(r)-k.sx*t(d);see[13]=k.fy*t(u)-k.sy*t(d);see[14]=0;see[15]=-t(d)};
  // Where to stand so that this box fills the free room of the screen
  const fit=(q,b,zs)=>{const c={...q,x:b[0]+b[2]/2,y:b[1]+b[3]/2,z:(zs[0]+zs[1])/2,size:Math.log(size*2)};const w=Math.max(60,W-room.left-room.right),h=Math.max(60,H-room.top-room.bottom);
    for(let n=0;n<14;n++){const k=look(c,W,H);let x0=1e9,y0=1e9,x1=-1e9,y1=-1e9;for(const z of zs)for(const [i,j] of [[0,0],[1,0],[0,1],[1,1]]){const p=spot(k,b[0]+i*b[2],b[1]+j*b[3],z);x0=Math.min(x0,p[0]);x1=Math.max(x1,p[0]);y0=Math.min(y0,p[1]);y1=Math.max(y1,p[1])}
      const per=Math.exp(c.size)/H,dx=((x0+x1)/2-(room.left+w/2))*per,dy=((y0+y1)/2-(room.top+h/2))*per;for(const [i,n] of ["x","y","z"].entries())c[n]+=k.right[i]*dx-k.up[i]*dy;c.size+=Math.log(Math.max((x1-x0)/w,(y1-y0)/h))*.9}return c};
  const go=(q,pace=5)=>{for(const n in q)if(eye[n]){eye[n].pace=n==="apart"?Math.min(pace,3.6):pace;if(n==="yaw")q[n]=eye.yaw.v+((q[n]-eye.yaw.v+Math.PI*9)%(2*Math.PI)-Math.PI);eye[n].to=q[n]}wake()};

  // What is drawn
  let state=null,lamps=[],hops=null,posts=[],work=null,lights=[],later=[],focus=-1,front=-1,below=-1,running=!calm,clock=0,high=1,ramp=colours.amps.map(rgb).flat(),old=ramp,hot=[1,.93,.8],dark=[0,0,0],awake=3,last=0,slow=0,quality=1,targets=null,each_frame=()=>{};
  const wake=()=>{awake=3};
  for(const l of M.layers)l.now=l.was=texture(1,1,gl.RG8,gl.RG,new Uint8Array(2),false);
  const values=async(l,s)=>{const q=l.states[s];if(!q.a){const [a,w,h,v]=await Promise.all([words(q.amps),unpacked(q.way),ac?unpacked(q.ahead):null,ac?null:words(q.volts)]);Object.assign(q,{a,w,h,v});q.amps=q.way=q.ahead=q.volts=null}return q};
  const V=(q,i)=>q.least+(q.most-q.least)*q.v[i]/65535,J=(q,i)=>q.dense*(q.a[i]/65535)**2;
  async function show(s,volts,net){const sets=await Promise.all(M.layers.map(l=>values(l,s)));
    // The top of the scale, over all layers, so that they can be compared. Current: what 1 in 200 points passes, for it is endless in a sharp corner
    let top=0;const some=[];M.layers.forEach((l,n)=>{const q=sets[n];for(let k=0;k<l.count;k++)if(net<0||l.of[l.cells[k]]===net){if(volts)top=Math.max(top,Math.abs(V(q,k)));else if(k%7===0)some.push(J(q,k))}});
    if(!volts){const a=Float64Array.from(some).sort();top=a.length?a[Math.floor(a.length*.995)]||a[a.length-1]:0}high=top||1;
    M.layers.forEach((l,n)=>{const q=sets[n],d=new Uint8Array(2*M.wide*M.tall);for(let k=0;k<l.count;k++){const p=l.cells[k];if(net>=0&&l.of[p]!==net)continue;d[2*p]=Math.round(255*Math.min(1,volts?Math.abs(V(q,k))/high:Math.sqrt(J(q,k)/high)));d[2*p+1]=255}
      if(l.was!==l.now)gl.deleteTexture(l.was);l.was=l.now;l.now=texture(M.wide,M.tall,gl.RG8,gl.RG,d,true)});
    const before=state;old=ramp;ramp=colours[volts?"volts":"amps"].map(rgb).flat();hot=volts?[.86,.97,1]:[1,.93,.8];dark=volts?[.03,.16,.30]:[.42,.13,.02];turn.v=before?0:1;turn.to=1;turn.speed=0;
    if(before&&before.volts!==volts&&before.s===s&&before.net===net)carry(s,volts,net);
    if(!before||before.s!==s||before.net!==net){let J=0;for(const q of sets)J=Math.max(J,q.dense);const a=[];sets.forEach(q=>{for(let k=0;k<q.a.length;k+=11)a.push(q.dense*(q.a[k]/65535)**2)});const o=Float64Array.from(a).sort(),most=o[Math.floor(o.length*.995)]||J||1;
      for(const q of lights)drop(q);lights=lamps.map(q=>q);lamps=[];later=M.layers.map((l,n)=>({n,run:streams(M,l,sets[n],most,net,ac,Math.min(105,Math.max(38,Math.min(W-room.left-room.right,(H-room.top-room.bottom)*1.5)/8)))}));carry(s,volts,net)}
    state={s,volts,net};wake();return high}
  // Posts and arcs of this state
  function carry(s,volts,net){for(const q of posts)drop(q);drop(hops);const top=Math.max(1e-30,...M.shafts.map(q=>Math.abs(q.amps[s]))),hot=(t)=>{const r=volts?["#1a2430","#9fb4c6","#f2fffb"]:colours.amps,n=r.length-1,x=Math.min(1,t)*n,i=Math.min(n-1,x|0),a=rgb(r[i]),b=rgb(r[i+1]);return a.map((v,k)=>v+(b[k]-v)*(x-i))};
    posts=Array.from({length:Math.max(0,many-1)},(_,g)=>lines(M.shafts.flatMap((q,n)=>{if(g<q.from||g>=q.to||net>=0&&q.net!==net)return[];const t=Math.sqrt(Math.abs(q.amps[s])/top),down=q.amps[s]>=0,c=hot(.2+.75*t),k=.18+.62*t,z=(n*.618)%1,ph=ac?q.ahead[s]/180*Math.PI:0,a=[q.at[0],q.at[1],g,0],b=[q.at[0],q.at[1],g+1,0],u=g-q.from,lively=t>.04;
      return[[...(down?a:b),...(down?b:a),lively?(down?u:-u)*.7:0,lively?(down?u+1:1-u)*.7:0,z,ph,c[0]*k,c[1]*k,c[2]*k,.75*k,1.2,2*q.r*(.55+.45*t),0]]})));
    const most=Math.max(1e-30,...M.hops.map(h=>Math.abs(h.amps[s]))),rows=[];
    M.hops.forEach((h,n)=>{const t=Math.sqrt(Math.abs(h.amps[s])/most);if(t<.02)return;const on=h.amps[s]>=0,[a,b]=on?[h.a,h.b]:[h.b,h.a],d=Math.hypot(a[0]-b[0],a[1]-b[1]),up=(a[2]>=many/2&&many>1&&b[2]>=many/2?-1:1)*Math.min(.22*size,.09*size+.28*d),l=up>0?0:many-1,K=28,c=hot(.35+.5*t),ph=ac?h.ahead[s]/180*Math.PI:0;let was=null;
      for(let k=0;k<=K;k++){const f=k/K,p=[a[0]+(b[0]-a[0])*f,a[1]+(b[1]-a[1])*f,l,up*4*f*(1-f)];if(was)rows.push([...was,...p,(k-1)/K*1.5,f*1.5,(n*.618)%1,ph,c[0]*.34*t,c[1]*.34*t,c[2]*.34*t,0,1.3+1.3*t,0,0]);was=p}});hops=lines(rows)}
  const stream=(data)=>{const v=gl.createVertexArray(),b=gl.createBuffer();gl.bindVertexArray(v);gl.bindBuffer(gl.ARRAY_BUFFER,b);gl.bufferData(gl.ARRAY_BUFFER,data,gl.STATIC_DRAW);return{v,b,n:data.length/8}};
  // Of these the buffer holds only what differs: x, y, time of both ends, then line and ahead
  function flows(data,layer){const n=data.length/8,o=new Float32Array(n*12);for(let i=0;i<n;i++)o.set([data[8*i],data[8*i+1],layer,0,data[8*i+3],data[8*i+4],layer,0,data[8*i+2],data[8*i+5],data[8*i+6],data[8*i+7]],12*i);const q=stream(o);q.n=n;q.layer=layer;q.old=0;q.age=spring(0,4);q.age.to=1;for(const i of [0,1,2]){gl.enableVertexAttribArray(i);gl.vertexAttribPointer(i,4,gl.FLOAT,false,48,16*i);gl.vertexAttribDivisor(i,1)}return q}

  function make(w,h){if(targets&&targets.w===w&&targets.h===h)return;if(targets)for(const t of targets.all){gl.deleteTexture(t.t);gl.deleteFramebuffer(t.f)}const one=(w,h)=>{const t=texture(w,h,gl.RGBA8,gl.RGBA,null,false),f=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,f);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,t,0);return{t,f,w,h}};
    const all=[one(w,h)];for(let i=1;i<7;i++)all.push(one(Math.max(2,w>>i),Math.max(2,h>>i)));targets={w,h,all}}
  const use=(p,set)=>{gl.useProgram(p.p);for(const n in set){const v=set[n],a=p.at(n);if(a===null)continue;if(typeof v==="number")gl.uniform1f(a,v);else if(v.length===16)gl.uniformMatrix4fv(a,false,v);else if(n==="now"||n==="old"||v.length===3)gl.uniform3fv(a,v);else if(n==="heights")gl.uniform1fv(a,v);else if(v.length===2)gl.uniform2fv(a,v);else gl.uniform4fv(a,v)}};
  const bind=(p,n,i,t)=>{gl.activeTexture(gl.TEXTURE0+i);gl.bindTexture(gl.TEXTURE_2D,t);gl.uniform1i(p.at(n),i)};
  function draw(){
    const w=Math.round(W*ratio*quality),h=Math.round(H*ratio*quality);if(canvas.width!==w||canvas.height!==h){canvas.width=w;canvas.height=h}make(w,h);
    const k=axes=look(now(),W,H);matrix(k);const a=eye.apart.v,Z=new Float32Array(32);for(let l=0;l<many;l++)Z[l]=height(l,a);
    const flat=Math.max(0,1-Math.max(0,eye.tilt.v)/.25),alone=focus>=0?1:0,scale=h/2*k.fy,thick=Math.min(.45,Math.max(.035,5*Math.exp(eye.size.v)/H))*(1-flat);
    gl.bindFramebuffer(gl.FRAMEBUFFER,targets.all[0].f);gl.viewport(0,0,w,h);gl.clearColor(0,0,0,0);gl.clear(gl.COLOR_BUFFER_BIT);gl.enable(gl.BLEND);
    const over=()=>gl.blendFunc(gl.ONE,gl.ONE_MINUS_SRC_ALPHA),glow=()=>gl.blendFuncSeparate(gl.ONE,gl.ONE_MINUS_SRC_COLOR,gl.ZERO,gl.ONE);
    const grid=[M.left,M.top,1/(M.wide*M.step),1/(M.tall*M.step)],common={see,heights:Z,screen:[w,h],focal:scale,clock,hot,dark,line:.10,under:0},quad=()=>{gl.bindVertexArray(nothing);gl.drawArrays(gl.TRIANGLE_STRIP,0,4)},many_=q=>{if(q&&q.n){gl.bindVertexArray(q.v);gl.drawArraysInstanced(gl.TRIANGLE_STRIP,0,4,q.n)}};
    use(stroke,{});bind(stroke,"value",1,M.layers[0].now);gl.activeTexture(gl.TEXTURE0);gl.bindTexture(gl.TEXTURE_2D,null);
    glow();use(floor,{see,area:box,z:Z[many-1]-.10*size*a-.02*size,there:1-flat});quad();
    const sheets=M.layers.map((_,l)=>({l,d:Math.abs(k.e[2]-Z[l]),sort:0})).concat(posts.map((_,g)=>({g,d:Math.abs(k.e[2]-(Z[g]+Z[g+1])/2)})),[0,1].map(b=>({b,d:Math.abs(k.e[2]-Z[b?many-1:0])-.01*(((k.e[2]>Z[0])===!b)?1:-1)}))).sort((x,y)=>y.d-x.d);
    const nearest=sheets.filter(q=>q.l!==undefined&&there[q.l].v>.5).pop()?.l;
    for(const q of sheets){
      if(q.l!==undefined){const l=M.layers[q.l],t=there[q.l].v;if(t<.004)continue;over();
        use(sheet,{see,area:box,z:Z[q.l],fine:[A.left,A.top,1/(A.wide*A.step),1/(A.tall*A.step)],dots:[A.wide,A.tall],grid,eye:[k.e[0],k.e[1],Math.abs(k.e[2]-Z[q.l])],now:ramp,old,thick,near_:Math.max(0,Math.log2(Math.max(1,thick/A.step*Math.tan(Math.min(1.35,eye.tilt.v%Math.PI)))))+1.5,turn:turn.v,glass:Math.max(front>=0&&q.l===below?.94:.5,flat*(alone?1:.8)),there:t,plate:.42*a+(1-a)*(q.l===(k.e[2]>0?many-1:0)?.95:.12),lit:lit.v,from:lit.from||[0,0]});
        bind(sheet,"copper",0,l.copper);bind(sheet,"value",1,l.now);bind(sheet,"before",2,l.was);bind(sheet,"board",3,shape);quad();
        glow();use(stroke,{...common,there:t*(q.l===nearest?1:1-flat),live:1});many_(edges[q.l]);
        const px=Math.min(3.4,Math.max(1.5,.13*scale/k.distance/(ratio*quality)))*ratio*quality;
        for(const f of [...lights,...lamps])if(f.layer===q.l){const live=f.age.v*(lit.v>9e3?1:Math.min(1,lit.v/size*.6));if(live<.01)continue;use(stroke,{there:t,live,line:.15,under:1,grid});bind(stroke,"value",1,l.now);gl.blendFuncSeparate(gl.ONE,gl.ONE_MINUS_SRC_ALPHA,gl.ZERO,gl.ONE);gl.bindVertexArray(f.v);gl.vertexAttrib4f(3,0,0,0,0);gl.vertexAttrib3f(4,px,0,0);gl.drawArraysInstanced(gl.TRIANGLE_STRIP,0,4,f.n)}
      }else if(q.g!==undefined){const t=Math.min(there[q.g].v,there[q.g+1].v)*.85+.15*Math.max(there[q.g].v,there[q.g+1].v);if(a<.01)continue;over();use(stroke,{...common,there:t*Math.min(1,a*3),live:1,line:.05});many_(posts[q.g])}
      else{const t=there[q.b?many-1:0].v*.9+.1;glow();use(stroke,{...common,there:t,live:1});many_(walls[q.b].edge);if(walls[q.b].n){use(veil,{see,heights:Z,there:t*(1-flat)});gl.bindVertexArray(walls[q.b].v);gl.drawArrays(gl.TRIANGLES,0,walls[q.b].n)}
        if(!q.b&&hops){use(stroke,{...common,there:1-flat,live:1,line:.16});many_(hops)}}}
    // What is bright, blurred: seven times half as large, and back
    gl.disable(gl.BLEND);gl.bindVertexArray(nothing);const T=targets.all,pass=(p,to,from,set)=>{gl.bindFramebuffer(gl.FRAMEBUFFER,to?to.f:null);gl.viewport(0,0,to?to.w:w,to?to.h:h);use(p,set);bind(p,"t",0,from.t);gl.drawArrays(gl.TRIANGLES,0,3)};
    pass(bright,T[1],T[0],{e:[1/w,1/h]});for(let i=2;i<T.length;i++)pass(less,T[i],T[i-1],{e:[1/T[i-1].w,1/T[i-1].h]});
    gl.enable(gl.BLEND);gl.blendFunc(gl.ONE,gl.ONE);for(let i=T.length-1;i>1;i--)pass(more,T[i-1],T[i],{e:[1/T[i].w,1/T[i].h],much:.68});gl.disable(gl.BLEND);
    gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.viewport(0,0,w,h);use(end,{ground:rgb(colours.ground),screen:[w,h]});bind(end,"glow",1,T[1].t);bind(end,"t",0,T[0].t);gl.drawArrays(gl.TRIANGLES,0,3)}

  let gone_for_good=false,lost=()=>{};
  function frame(t){if(gone_for_good)return;requestAnimationFrame(frame);const gone=Math.min(.1,(t-last)/1e3||0);last=t;if(document.hidden)return;
    if(later.length){const until=performance.now()+7;while(later.length&&performance.now()<until){const r=later[0].run.next();if(r.done){if(r.value.length)lamps.push(flows(r.value,later[0].n));later.shift()}}wake()}
    let moving=turn.step(gone);for(const s of [...Object.values(eye),...there])moving=s.step(gone)||moving;moving=lit.step(gone)||moving;if(lit.v>size*2.4&&lit.to<9e3)lit.jump(1e4);for(const q of lamps)moving=q.age.step(gone)||moving;
    for(const q of lights){q.age.to=0;moving=q.age.step(gone)||moving;if(q.age.v<.02){q.gone=true;drop(q)}}lights=lights.filter(q=>!q.gone);
    if(running)clock+=gone;if(moving)wake();if(!running&&awake<=0)return;awake--;draw();each_frame();
    // A chip that can't keep up gets fewer points to draw
    slow=slow*.95+gone*.05;if(slow>.034&&quality>.55){quality*=.85;slow=.016}}
  gl.canvas.addEventListener("webglcontextlost",e=>{e.preventDefault();gone_for_good=true;lost()});

  return{box,size,eye,M,show,go,wake,height,many,room,
    start(){last=performance.now();requestAnimationFrame(frame)},
    resize(w,h,r){W=w;H=h;ratio=Math.min(2,r);wake()},
    onframe(f){each_frame=f},
    onlost(f){lost=f},  // the browser took the graphics away: nothing here can be drawn any more
    // Which layer is in front of the others, or all down to another one: -1 none. alone: the others go away altogether
    focus(l,alone,to=l){focus=alone?l:-1;front=l;below=Math.max(l,to);there.forEach((s,i)=>s.to=l<0||i>=l&&i<=below?1:alone?0:i<l?.06:.3);wake()},
    get running(){return running},run(on){running=on;wake()},
    energize(at){if(calm)return;lit.from=at;lit.v=0;lit.speed=size*.2;lit.to=size*2.5;wake()},
    fit:(q,b,a)=>fit(q,b||box,[height(0,a)+(b?0:.03*size),height(many-1,a)]),
    spot:(x,y,l,up=0)=>axes?spot(axes,x,y,height(l,eye.apart.v)+up):[0,0,1],
    // What lies under this point of the screen: the first copper that the eye meets
    pick(px,py){if(!axes)return null;const k=axes,x=((px/k.w*2-1)-k.sx)/k.fx,y=((1-py/k.h*2)-k.sy)/k.fy,d=[0,1,2].map(i=>k.right[i]*x+k.up[i]*y-k.d[i]);
      const order=M.layers.map((_,l)=>l).filter(l=>there[l].to>.2).sort((a,b)=>Math.abs(k.e[2]-height(a,eye.apart.v))-Math.abs(k.e[2]-height(b,eye.apart.v)));
      for(const l of order){const f=(height(l,eye.apart.v)-k.e[2])/d[2];if(!(f>0))continue;const at=this.read(l,k.e[0]+d[0]*f,k.e[1]+d[1]*f);if(at)return at}return null},
    // A point of the board on the plane through what the eye looks at
    plane(px,py,z){const k=axes,x=((px/k.w*2-1)-k.sx)/k.fx,y=((1-py/k.h*2)-k.sy)/k.fy,d=[0,1,2].map(i=>k.right[i]*x+k.up[i]*y-k.d[i]),f=(z-k.e[2])/d[2];return f>0?[k.e[0]+d[0]*f,k.e[1]+d[1]*f]:null},
    read(l,x,y){const i=Math.floor((x-M.left)/M.step),j=Math.floor((y-M.top)/M.step);if(i<0||j<0||i>=M.wide||j>=M.tall)return null;const c=M.layers[l],p=c.at[j*M.wide+i],net=c.of[j*M.wide+i];if(p<0||state&&state.net>=0&&net!==state.net)return null;const q=c.states[state?state.s:0];if(!q.a)return null;
      const a=J(q,p),v=ac?null:V(q,p);return{l,x,y,net,amps:a,volts:v,t:Math.min(1,state.volts?Math.abs(v)/high:Math.sqrt(a/high))}},
    get high(){return high}}};
)stage";
