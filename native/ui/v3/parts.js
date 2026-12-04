// JediPalm V3 hardware, shared by every V3 board (Revenant, Lifeblood).
//
// Inlined by each board's build.py in place of {{PARTS}}, at the top of the
// board's script, so the boards draw the same knobs, footswitches, lamps,
// screens and anodised finishes from one source. Board-specific pieces (the
// pedal list, each pedal's layout and screens, the footer and the header
// mock) stay in the board's own page.

const Q=new URLSearchParams(location.search),MODE=Q.get('mode')||'preview';
const PREVIEW=MODE==='preview',LITSHEET=MODE==='lit',LIT=PREVIEW;
// Lit parts are registered rather than drawn: box is the area they light,
// glow included, in surface coordinates.
const SPRITES=[];
function sprite(id,box,svg,showInPreview){SPRITES.push({id,box:box.map(r2),svg,show:showInPreview});return ''}
const r2=n=>Math.round(n*100)/100,rad=d=>d*Math.PI/180;
// 3.6 readability: the smallest fifth of the plugins' lettering is drawn 3 px
// larger and the next fifth 2 px larger. ui/Readable.h holds the same rule for
// the lettering the editors draw live; change both together.
const readableSize=n=>n<=7.65?n+3:n<=8.65?n+2:n;
const readableMarkup=svg=>svg.replace(/font-size="([0-9.]+)"/g,(m,n)=>`font-size="${r2(readableSize(+n))}"`);
const ACCENT={lime:'#c3f276',teal:'#63d2d6',amber:'#f6b45e',cyan:'#7fe3f5'};
// Brushed, anodised finishes under a clear coat: light, mid, deep.
const FIN={
 teal:    {c:['#2b7477','#174a4d','#0a2729'],ink:'#e6f6f1'},
 titanium:{c:['#9aa1a5','#686f73','#3a3f43'],ink:'#f4f7f8',shadowInk:true},
 graphite:{c:['#535b5f','#30363a','#151819'],ink:'#e8edeb'},
 oxblood: {c:['#8a2a34','#581a22','#2d0b11'],ink:'#f8e4d6'},
 olive:   {c:['#78845a','#4f5937','#2b311d'],ink:'#f2f4df'},
 midnight:{c:['#24485a','#132b37','#07131a'],ink:'#e2f3fa'}
};
// Surface coordinates. The editor is 1000 x 1194 in both the standalone and
// the Complete Chain; the top 80 px is the shared section header.
const SURFACE={w:1000,h:1194,header:80};
const NW=222,WW=444,PH=448,GAP=28,X0=28,ROWS=[96,572];
const NARROW_KNOBS=[[62,102],[160,102],[62,192],[160,192]];
const L={surface:SURFACE,pedals:[],footer:{}};
const defsList=[];
let uid=0;const id=p=>p+(++uid);

// ── Shared definitions ──────────────────────────────────────────────────
function defs(){
 let g='';
 for(const [k,f] of Object.entries(FIN))g+=`<linearGradient id="fin-${k}" x1="0" y1="0" x2=".42" y2="1"><stop offset="0" stop-color="${f.c[0]}"/><stop offset=".52" stop-color="${f.c[1]}"/><stop offset="1" stop-color="${f.c[2]}"/></linearGradient>`;
 g+=`
 <filter id="brushed" x="0" y="0" width="1" height="1" color-interpolation-filters="sRGB"><feTurbulence type="fractalNoise" baseFrequency="1.15 .0035" numOctaves="3" seed="7" result="n"/><feColorMatrix in="n" type="matrix" values=".33 .33 .33 0 0 .33 .33 .33 0 0 .33 .33 .33 0 0 0 0 0 0 1"/><feComposite in2="SourceAlpha" operator="in"/></filter>
 <filter id="brushed-fine" x="0" y="0" width="1" height="1" color-interpolation-filters="sRGB"><feTurbulence type="fractalNoise" baseFrequency="2.4 .012" numOctaves="2" seed="19" result="n"/><feColorMatrix in="n" type="matrix" values=".33 .33 .33 0 0 .33 .33 .33 0 0 .33 .33 .33 0 0 0 0 0 0 1"/><feComposite in2="SourceAlpha" operator="in"/></filter>
 <filter id="concrete" x="0" y="0" width="1" height="1"><feTurbulence type="fractalNoise" baseFrequency=".012 .018" numOctaves="5" seed="3"/><feColorMatrix type="matrix" values=".33 .33 .33 0 0 .33 .33 .33 0 0 .33 .33 .33 0 0 0 0 0 0 1"/><feComposite in2="SourceAlpha" operator="in"/></filter>
 <filter id="grain" x="0" y="0" width="1" height="1"><feTurbulence type="fractalNoise" baseFrequency=".9" numOctaves="2" seed="5"/><feColorMatrix type="matrix" values=".33 .33 .33 0 0 .33 .33 .33 0 0 .33 .33 .33 0 0 0 0 0 0 1"/><feComposite in2="SourceAlpha" operator="in"/></filter>
 <filter id="drop" x="-30%" y="-30%" width="160%" height="170%"><feGaussianBlur stdDeviation="10"/></filter>
 <filter id="contact" x="-30%" y="-30%" width="160%" height="170%"><feGaussianBlur stdDeviation="3"/></filter>
 <filter id="soft" x="-80%" y="-80%" width="260%" height="260%"><feGaussianBlur stdDeviation="1.6"/></filter>
 <filter id="softer" x="-80%" y="-80%" width="260%" height="260%"><feGaussianBlur stdDeviation="2.6"/></filter>
 <filter id="glow" x="-200%" y="-200%" width="500%" height="500%"><feGaussianBlur stdDeviation="3.2"/></filter>
 <filter id="glow-wide" x="-100%" y="-300%" width="300%" height="700%"><feGaussianBlur stdDeviation="5"/></filter>
 <filter id="inset" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="1.2"/></filter>
 <linearGradient id="coat-glare" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".16"/><stop offset=".5" stop-color="#fff" stop-opacity=".05"/><stop offset="1" stop-color="#fff" stop-opacity=".0"/></linearGradient>
 <linearGradient id="coat-band" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".0"/><stop offset=".14" stop-color="#fff" stop-opacity=".09"/><stop offset=".22" stop-color="#fff" stop-opacity=".02"/><stop offset=".78" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000" stop-opacity=".28"/></linearGradient>
 <linearGradient id="bevel" x1="0" y1="0" x2=".35" y2="1"><stop offset="0" stop-color="#fff" stop-opacity=".62"/><stop offset=".08" stop-color="#fff" stop-opacity=".16"/><stop offset=".85" stop-color="#000" stop-opacity=".05"/><stop offset="1" stop-color="#000" stop-opacity=".6"/></linearGradient>
 <linearGradient id="edge-hi" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#fff" stop-opacity="0"/><stop offset=".2" stop-color="#fff" stop-opacity=".55"/><stop offset=".7" stop-color="#fff" stop-opacity=".25"/><stop offset="1" stop-color="#fff" stop-opacity="0"/></linearGradient>
 <linearGradient id="glass" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0d1514"/><stop offset=".55" stop-color="#050908"/><stop offset="1" stop-color="#020403"/></linearGradient>
 <linearGradient id="slot-glass" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#010202"/><stop offset=".6" stop-color="#0b1110"/><stop offset="1" stop-color="#171f1e"/></linearGradient>
 <linearGradient id="rail" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#2a3134"/><stop offset=".5" stop-color="#171c1e"/><stop offset="1" stop-color="#0b0e0f"/></linearGradient>
 <linearGradient id="header" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#102428"/><stop offset="1" stop-color="#081518"/></linearGradient>
 <radialGradient id="lime-light" cx=".08" cy="-.05" r=".8"><stop offset="0" stop-color="#c3f276" stop-opacity=".26"/><stop offset=".45" stop-color="#c3f276" stop-opacity=".06"/><stop offset="1" stop-color="#c3f276" stop-opacity="0"/></radialGradient>
 <radialGradient id="teal-light" cx=".95" cy="-.02" r=".8"><stop offset="0" stop-color="#63d2d6" stop-opacity=".26"/><stop offset=".45" stop-color="#63d2d6" stop-opacity=".06"/><stop offset="1" stop-color="#63d2d6" stop-opacity="0"/></radialGradient>
 <radialGradient id="vignette" cx=".5" cy=".46" r=".8"><stop offset=".55" stop-color="#000" stop-opacity="0"/><stop offset="1" stop-color="#000" stop-opacity=".6"/></radialGradient>
 <radialGradient id="skirt" cx=".38" cy=".32" r=".78"><stop offset="0" stop-color="#4a5257"/><stop offset=".5" stop-color="#1c2023"/><stop offset="1" stop-color="#07090a"/></radialGradient>
 <linearGradient id="dish" x1=".15" y1=".1" x2=".85" y2=".95"><stop offset="0" stop-color="#0c0e10"/><stop offset=".55" stop-color="#1b2023"/><stop offset="1" stop-color="#3b4348"/></linearGradient>
 <radialGradient id="cap" cx=".36" cy=".3" r=".9"><stop offset="0" stop-color="#f4f7f8"/><stop offset=".3" stop-color="#b9c1c5"/><stop offset=".72" stop-color="#5e676b"/><stop offset="1" stop-color="#2b3134"/></radialGradient>
 <linearGradient id="collar" x1=".15" y1=".1" x2=".85" y2=".95"><stop offset="0" stop-color="#cfd6d9"/><stop offset=".45" stop-color="#6f787c"/><stop offset="1" stop-color="#1c2124"/></linearGradient>
 <radialGradient id="lens" cx=".4" cy=".35" r=".7"><stop offset="0" stop-color="#2a302e"/><stop offset="1" stop-color="#050606"/></radialGradient>`;
 return g;
}

// ── Metal helpers ───────────────────────────────────────────────────────
// Light comes from the top left. A polished ring catches it in two lobes, the
// way a diamond-cut chamfer does; a spun face shows the same bowtie faintly.
function ringWedges(cx,cy,r0,r1,lo,hi,sharp=6,steps=96,phase=-45){
 let s='';
 for(let i=0;i<steps;i++){
  const a0=2*Math.PI*i/steps,a1=2*Math.PI*(i+1)/steps,mid=(a0+a1)/2;
  const v=Math.pow(Math.abs(Math.cos(mid-rad(phase+180))),sharp),b=lo+(hi-lo)*v;
  const c=Math.round(255*b);
  const p=(a,r)=>`${r2(cx+r*Math.cos(a))} ${r2(cy+r*Math.sin(a))}`;
  s+=`<path d="M${p(a0,r0)}L${p(a0,r1)}A${r1} ${r1} 0 0 1 ${p(a1+.002,r1)}L${p(a1+.002,r0)}A${r0} ${r0} 0 0 0 ${p(a0,r0)}Z" fill="rgb(${c},${Math.round(c*1.02)},${Math.round(c*1.04)})"/>`;
 }
 return s;
}
function spun(cx,cy,r,rings=26,alpha=.05){
 let s='';for(let i=1;i<=rings;i++){const rr=r*i/rings;s+=`<circle cx="${cx}" cy="${cy}" r="${r2(rr)}" fill="none" stroke="${i%2?'#fff':'#000'}" stroke-opacity="${alpha}" stroke-width="${r2(r/rings*.55)}"/>`}
 return s;
}
function screw(x,y){
 return `<circle cx="${x}" cy="${r2(y+.8)}" r="4.6" fill="#000" opacity=".45" filter="url(#soft)"/>`+ringWedges(x,y,0,3.9,.35,.95,3,24)+
 `<circle cx="${x}" cy="${y}" r="3.9" fill="none" stroke="rgba(0,0,0,.6)" stroke-width=".6"/><path d="M${r2(x-1.6)} ${r2(y-1.6)}L${r2(x+1.6)} ${r2(y+1.6)}M${r2(x+1.6)} ${r2(y-1.6)}L${r2(x-1.6)} ${r2(y+1.6)}" stroke="rgba(0,0,0,.62)" stroke-width="1"/>`;
}

// ── The knob: our fluted graphite knob, cut sharper ─────────────────────
// Skirt with 72 machined flutes, a polished diamond-cut chamfer, a spun dished
// crown and a lit pointer. Only the flutes and the pointer turn; the light
// stays where it is, as it does on hardware.
function knobBody(cx,cy,r,angle=0,withShadow=true){
 let s='';
 if(withShadow)s+=`<circle cx="${r2(cx+1.6)}" cy="${r2(cy+3.6)}" r="${r2(r*1.03)}" fill="#000" opacity=".7" filter="url(#softer)"/>`;
 s+=`<circle cx="${cx}" cy="${cy}" r="${r}" fill="url(#skirt)"/>`;
 const n=72;
 for(let i=0;i<n;i++){
  const a=rad(angle)+2*Math.PI*i/n,lx=Math.cos(a),ly=Math.sin(a);
  const lit=Math.max(0,(-lx-ly)/Math.SQRT2),shade=Math.max(0,(lx+ly)/Math.SQRT2);
  const x0=cx+lx*r*.84,y0=cy+ly*r*.84,x1=cx+lx*r*.985,y1=cy+ly*r*.985;
  s+=`<line x1="${r2(x0)}" y1="${r2(y0)}" x2="${r2(x1)}" y2="${r2(y1)}" stroke="${lit>shade?'#fff':'#000'}" stroke-opacity="${r2(.05+.32*Math.max(lit,shade))}" stroke-width="${r2(r*.045)}" stroke-linecap="round"/>`;
 }
 s+=`<circle cx="${cx}" cy="${cy}" r="${r2(r*.995)}" fill="none" stroke="rgba(255,255,255,.12)" stroke-width=".7"/>`;
 s+=ringWedges(cx,cy,r*.70,r*.82,.16,.98,8,96);
 s+=`<circle cx="${cx}" cy="${cy}" r="${r2(r*.82)}" fill="none" stroke="rgba(0,0,0,.55)" stroke-width=".6"/>`;
 s+=`<circle cx="${cx}" cy="${cy}" r="${r2(r*.70)}" fill="url(#dish)"/>`+spun(cx,cy,r*.70,22,.045)+ringWedges(cx,cy,0,r*.70,0,.06,4,48).replace(/fill="rgb\((\d+),(\d+),(\d+)\)"/g,(m,a)=>`fill="#fff" fill-opacity="${r2(a/255)}"`);
 s+=`<circle cx="${cx}" cy="${cy}" r="${r2(r*.70)}" fill="none" stroke="rgba(0,0,0,.7)" stroke-width=".7"/>`;
 return s;
}
// Lit pointer: a channel in the crown with an LED-bright core. Drawn live by
// the editor (RevenantLook::drawRotarySlider mirrors these four strokes).
function knobPointer(cx,cy,r,angle,accent){
 let s='';
 const a=rad(angle),ux=Math.sin(a),uy=-Math.cos(a),p=(f)=>[r2(cx+ux*r*f),r2(cy+uy*r*f)];
 const [ax,ay]=p(.16),[bx,by]=p(.64);
 s+=`<line x1="${ax}" y1="${ay}" x2="${bx}" y2="${by}" stroke="#000" stroke-opacity=".8" stroke-width="${r2(r*.16)}" stroke-linecap="round"/>`;
 s+=`<line x1="${ax}" y1="${ay}" x2="${bx}" y2="${by}" stroke="${accent}" stroke-opacity=".55" stroke-width="${r2(r*.2)}" stroke-linecap="round" filter="url(#soft)"/>`;
 s+=`<line x1="${ax}" y1="${ay}" x2="${bx}" y2="${by}" stroke="${accent}" stroke-width="${r2(r*.085)}" stroke-linecap="round"/>`;
 s+=`<line x1="${ax}" y1="${ay}" x2="${bx}" y2="${by}" stroke="#fff" stroke-opacity=".55" stroke-width="${r2(r*.03)}" stroke-linecap="round"/>`;
 return s;
}
// The socket and the value arc's light pipe belong to the plate.
const ARC0=-130,ARC1=130;
function arcPath(cx,cy,r,a0,a1){
 const p=a=>[r2(cx+r*Math.sin(rad(a))),r2(cy-r*Math.cos(rad(a)))],[x0,y0]=p(a0),[x1,y1]=p(a1);
 return `M${x0} ${y0}A${r} ${r} 0 ${a1-a0>180?1:0} 1 ${x1} ${y1}`;
}
function knobSocket(cx,cy,r){
 const R=r+9;
 return `<circle cx="${cx}" cy="${cy}" r="${R}" fill="#000" opacity=".5"/><circle cx="${cx}" cy="${r2(cy+.8)}" r="${R}" fill="none" stroke="rgba(255,255,255,.14)" stroke-width=".8"/>`+
  `<path d="${arcPath(cx,cy,r+6,ARC0,ARC1)}" fill="none" stroke="#020303" stroke-width="3.6" stroke-linecap="round"/>`+
  `<path d="${arcPath(cx,cy,r+6,ARC0,ARC1)}" fill="none" stroke="rgba(255,255,255,.05)" stroke-width="1.2" stroke-linecap="round"/>`;
}
function knobArc(cx,cy,r,value,accent){
 const a=ARC0+(ARC1-ARC0)*value;
 return `<path d="${arcPath(cx,cy,r+6,ARC0,a)}" fill="none" stroke="${accent}" stroke-width="5" stroke-linecap="round" opacity=".45" filter="url(#soft)"/><path d="${arcPath(cx,cy,r+6,ARC0,a)}" fill="none" stroke="${accent}" stroke-width="2" stroke-linecap="round"/>`;
}

// ── Footswitch: polished hex nut, light pipe, spun stainless cap ─────────
function footswitch(cx,cy){
 let s=`<ellipse cx="${r2(cx+2)}" cy="${r2(cy+6)}" rx="27" ry="25" fill="#000" opacity=".7" filter="url(#softer)"/>`;
 const R=25;
 for(let i=0;i<6;i++){
  const a0=rad(30+60*i),a1=rad(90+60*i),mid=(a0+a1)/2;
  const v=Math.max(0,(-Math.cos(mid)-Math.sin(mid))/Math.SQRT2),c=Math.round(62+160*v);
  s+=`<path d="M${cx} ${cy}L${r2(cx+R*Math.cos(a0))} ${r2(cy+R*Math.sin(a0))}L${r2(cx+R*Math.cos(a1))} ${r2(cy+R*Math.sin(a1))}Z" fill="rgb(${c},${c+4},${c+7})"/>`;
 }
 const hex=k=>`${Array.from({length:6},(_,i)=>`${i?'L':'M'}${r2(cx+R*k*Math.cos(rad(30+60*i)))} ${r2(cy+R*k*Math.sin(rad(30+60*i)))}`).join('')}Z`;
 s+=`<path d="${hex(1)}" fill="none" stroke="rgba(0,0,0,.6)" stroke-width=".8"/><path d="${hex(.93)}" fill="none" stroke="rgba(255,255,255,.18)" stroke-width=".6"/>`;
 s+=`<circle cx="${cx}" cy="${cy}" r="21.5" fill="#030404"/><circle cx="${cx}" cy="${cy}" r="21.5" fill="none" stroke="rgba(255,255,255,.2)" stroke-width=".7"/>`;
 s+=`<circle cx="${cx}" cy="${cy}" r="19.6" fill="none" stroke="#0e1413" stroke-width="2.6"/>`;
 s+=`<circle cx="${r2(cx+1.2)}" cy="${r2(cy+2.6)}" r="17.6" fill="#000" opacity=".85" filter="url(#soft)"/>`;
 // Knurled collar.
 s+=`<circle cx="${cx}" cy="${cy}" r="17.2" fill="url(#collar)"/>`;
 for(let i=0;i<84;i++){
  const a=2*Math.PI*i/84,lx=Math.cos(a),ly=Math.sin(a),lit=Math.max(0,(-lx-ly)/Math.SQRT2),shade=Math.max(0,(lx+ly)/Math.SQRT2);
  s+=`<line x1="${r2(cx+lx*14.7)}" y1="${r2(cy+ly*14.7)}" x2="${r2(cx+lx*16.9)}" y2="${r2(cy+ly*16.9)}" stroke="${lit>shade?'#fff':'#000'}" stroke-opacity="${r2(.12+.4*Math.max(lit,shade))}" stroke-width=".55"/>`;
 }
 s+=`<circle cx="${cx}" cy="${cy}" r="17.2" fill="none" stroke="rgba(0,0,0,.65)" stroke-width=".7"/>`;
 // Polished chamfer, then the spun dome.
 s+=ringWedges(cx,cy,13.1,14.7,.18,1,8,96);
 s+=`<circle cx="${cx}" cy="${cy}" r="13.1" fill="url(#cap)"/>`+spun(cx,cy,13.1,26,.07)+ringWedges(cx,cy,0,13.1,0,.2,10,72).replace(/fill="rgb\((\d+),(\d+),(\d+)\)"/g,(m,a)=>`fill="#fff" fill-opacity="${r2(a/255)}"`);
 s+=`<circle cx="${cx}" cy="${cy}" r="13.1" fill="none" stroke="rgba(0,0,0,.55)" stroke-width=".6"/>`;
 s+=`<circle cx="${cx}" cy="${cy}" r="3.4" fill="none" stroke="rgba(0,0,0,.28)" stroke-width=".8"/><circle cx="${r2(cx-.4)}" cy="${r2(cy-.5)}" r="3.4" fill="none" stroke="rgba(255,255,255,.35)" stroke-width=".5"/>`;
 s+=`<ellipse cx="${r2(cx-4.2)}" cy="${r2(cy-4.8)}" rx="4.2" ry="2.6" transform="rotate(-40 ${r2(cx-4.2)} ${r2(cy-4.8)})" fill="#fff" opacity=".5" filter="url(#soft)"/>`;
 return s;
}
function footRing(cx,cy,accent,strength=1){
 return `<circle cx="${cx}" cy="${cy}" r="19.6" fill="none" stroke="${accent}" stroke-width="7" opacity="${r2(.42*strength)}" filter="url(#glow)"/><circle cx="${cx}" cy="${cy}" r="19.6" fill="none" stroke="${accent}" stroke-width="2.2" opacity="${r2(strength)}"/><circle cx="${cx}" cy="${cy}" r="19.6" fill="none" stroke="#fff" stroke-width=".7" opacity="${r2(.5*strength)}"/>`;
}

// ── Small parts ─────────────────────────────────────────────────────────
function jewel(cx,cy){
 return ringWedges(cx,cy,4.6,6.6,.3,.95,5,48)+`<circle cx="${cx}" cy="${cy}" r="4.6" fill="url(#lens)"/><circle cx="${r2(cx-1.5)}" cy="${r2(cy-1.6)}" r="1.4" fill="#fff" opacity=".35"/>`;
}
function jewelLit(cx,cy,accent){
 return `<circle cx="${cx}" cy="${cy}" r="12" fill="${accent}" opacity=".55" filter="url(#glow)"/><circle cx="${cx}" cy="${cy}" r="4.5" fill="${accent}"/><circle cx="${cx}" cy="${cy}" r="2.4" fill="#fff" opacity=".8"/><circle cx="${r2(cx-1.5)}" cy="${r2(cy-1.6)}" r="1.2" fill="#fff" opacity=".9"/>`;
}
function statusSlot(cx,cy,w){
 const h=7,x=cx-w/2,y=cy-h/2;
 return `<rect x="${r2(x-1.6)}" y="${r2(y-1.6)}" width="${r2(w+3.2)}" height="${r2(h+3.2)}" rx="${r2(h/2+1.6)}" fill="#000" opacity=".55"/><rect x="${r2(x)}" y="${r2(y)}" width="${w}" height="${h}" rx="${h/2}" fill="url(#slot-glass)"/>`+
  `<rect x="${r2(x)}" y="${r2(y+.3)}" width="${w}" height="${h}" rx="${h/2}" fill="none" stroke="rgba(255,255,255,.16)" stroke-width=".6"/>`;
}
function statusLit(cx,cy,w,accent){
 const h=7,x=cx-w/2,y=cy-h/2;
 return `<rect x="${r2(x-4)}" y="${r2(y-3)}" width="${w+8}" height="${h+6}" rx="6" fill="${accent}" opacity=".5" filter="url(#glow-wide)"/><rect x="${r2(x+1)}" y="${r2(y+1)}" width="${w-2}" height="${h-2}" rx="${(h-2)/2}" fill="${accent}"/>`+
  `<rect x="${r2(x+4)}" y="${r2(y+2.4)}" width="${w-8}" height="1.6" rx=".8" fill="#fff" opacity=".7"/>`;
}
function pushButton(cx,cy,k=1){
 return `<circle cx="${r2(cx+1)}" cy="${r2(cy+2.4)}" r="${r2(11*k)}" fill="#000" opacity=".6" filter="url(#soft)"/>`+ringWedges(cx,cy,7.4*k,10.4*k,.25,.95,6,64)+
  `<circle cx="${cx}" cy="${cy}" r="${r2(7.4*k)}" fill="#0a0d0d"/><circle cx="${cx}" cy="${cy}" r="${r2(7.4*k)}" fill="none" stroke="rgba(0,0,0,.7)" stroke-width=".7"/><circle cx="${cx}" cy="${cy}" r="${r2(2.6*k)}" fill="url(#lens)"/>`;
}
function lampLabel(x,y,t,color,op=.55){return `<text x="${x}" y="${y}" class="lbl" font-size="8.6" letter-spacing="1.6" fill="${color}" opacity="${op}" text-anchor="middle">${t}</text>`}
function lamp(cx,cy){return ringWedges(cx,cy,3.2,4.8,.3,.95,5,40)+`<circle cx="${cx}" cy="${cy}" r="3.2" fill="url(#lens)"/><circle cx="${r2(cx-1)}" cy="${r2(cy-1.1)}" r=".9" fill="#fff" opacity=".35"/>`}
function lampLit(cx,cy,accent){return `<circle cx="${cx}" cy="${cy}" r="9" fill="${accent}" opacity=".55" filter="url(#glow)"/><circle cx="${cx}" cy="${cy}" r="3.1" fill="${accent}"/><circle cx="${cx}" cy="${cy}" r="1.5" fill="#fff" opacity=".85"/>`}
function pushLit(cx,cy,accent){
 return `<circle cx="${cx}" cy="${cy}" r="9" fill="${accent}" opacity=".5" filter="url(#glow)"/><circle cx="${cx}" cy="${cy}" r="2.8" fill="${accent}"/><circle cx="${cx}" cy="${cy}" r="1.3" fill="#fff" opacity=".85"/>`;
}
function sliderSlot(cx,y,w,labels,ink){
 const xs=labels.map((_,i)=>cx-w/2+8+i*(w-16)/(labels.length-1));
 let s=`<rect x="${r2(cx-w/2)}" y="${y-4.5}" width="${w}" height="9" rx="4.5" fill="#020303"/><rect x="${r2(cx-w/2)}" y="${r2(y-4.5+.6)}" width="${w}" height="9" rx="4.5" fill="none" stroke="rgba(255,255,255,.16)" stroke-width=".7"/>`;
 xs.forEach((x,i)=>{s+=`<text x="${r2(x)}" y="${y-11}" class="lbl" font-size="7.4" letter-spacing="1.1" fill="${ink}" opacity=".5" text-anchor="middle">${labels[i]}</text>`});
 return {svg:s,xs};
}
function sliderThumb(x,y){
 return `<circle cx="${r2(x+1)}" cy="${r2(y+2.2)}" r="7.6" fill="#000" opacity=".65" filter="url(#soft)"/>`+ringWedges(x,y,0,7,.3,1,3,48)+`<circle cx="${x}" cy="${y}" r="7" fill="none" stroke="rgba(0,0,0,.55)" stroke-width=".7"/>`+spun(x,y,7,10,.06)+`<circle cx="${r2(x-2)}" cy="${r2(y-2.3)}" r="1.8" fill="#fff" opacity=".6"/>`;
}

// ── Glyphs drawn under each name; lit live when the pedal is on ─────────
const GL={
 chorus:'M0 7C5 0 10 0 15 7S25 14 30 7S40 0 45 7S55 14 60 7',
 flanger:'M0 3Q5 14 10 3Q15 14 20 3Q25 14 30 3Q35 14 40 3Q45 14 50 3Q55 14 60 3',
 delay:'M2 7A3 3 0 1 0 8 7A3 3 0 1 0 2 7M15 7A2.4 2.4 0 1 0 19.8 7A2.4 2.4 0 1 0 15 7M26.2 7A1.9 1.9 0 1 0 30 7A1.9 1.9 0 1 0 26.2 7M36.5 7A1.5 1.5 0 1 0 39.5 7A1.5 1.5 0 1 0 36.5 7M45.8 7A1.2 1.2 0 1 0 48.2 7A1.2 1.2 0 1 0 45.8 7M54.1 7A.9 .9 0 1 0 55.9 7A.9 .9 0 1 0 54.1 7',
 velvet:'M0 7C4 7 6 1.5 12 1.5H20C26 1.5 28 12.5 34 12.5H42C48 12.5 50 7 54 7H60',
 tremolo:'M0 12H5V2.5H13V12H21V2.5H29V12H37V2.5H45V12H53V2.5H60',
 wraith:'M4 12Q30 -6 56 12M25 7A5 5 0 1 0 35 7A5 5 0 1 0 25 7M28.1 7A1.9 1.9 0 1 0 31.9 7A1.9 1.9 0 1 0 28.1 7'
};
function glyph(k,cx,cy,color,scale,opacity,lit){
 const t=`translate(${r2(cx-30*scale)},${r2(cy-7*scale)}) scale(${scale})`;
 const fill=k==='delay'?color:'none';
 let s='';
 if(lit)s+=`<path d="${GL[k]}" transform="${t}" fill="${fill}" stroke="${color}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round" opacity=".55" filter="url(#glow)"/>`;
 s+=`<path d="${GL[k]}" transform="${t}" fill="${fill}" stroke="${color}" stroke-width="1.35" stroke-linecap="round" stroke-linejoin="round" opacity="${opacity}"/>`;
 return s;
}

// ── Seven-segment geometry, shared with the editor ──────────────────────
// Segment polygons in a unit digit cell; Layout.h carries the same numbers.
const SEG7={slant:.09,thick:.15,gap:.03};
function segPolys(x,y,w,h){
 const t=w*SEG7.thick,g=w*SEG7.gap,sl=SEG7.slant;
 const H=(x0,x1,yy)=>[[x0,yy],[x0+t/2,yy-t/2],[x1-t/2,yy-t/2],[x1,yy],[x1-t/2,yy+t/2],[x0+t/2,yy+t/2]];
 const V=(xx,y0,y1)=>[[xx,y0],[xx+t/2,y0+t/2],[xx+t/2,y1-t/2],[xx,y1],[xx-t/2,y1-t/2],[xx-t/2,y0+t/2]];
 const segs={a:H(t/2+g,w-t/2-g,t/2),b:V(w-t/2,t/2+g,h/2-g),c:V(w-t/2,h/2+g,h-t/2-g),d:H(t/2+g,w-t/2-g,h-t/2),e:V(t/2,h/2+g,h-t/2-g),f:V(t/2,t/2+g,h/2-g),g:H(t/2+g,w-t/2-g,h/2)};
 const out={};for(const [k,pts] of Object.entries(segs))out[k]=pts.map(([px,py])=>[r2(x+px+sl*(h-py)),r2(y+py)]);
 out.dp=[r2(x+w+t*.7),r2(y+h-t/2),r2(t*.55)];
 return out;
}
const DIGITS={'0':'abcdef','1':'bc','2':'abdeg','3':'abcdg','4':'bcfg','5':'acdfg','6':'acdefg','7':'abc','8':'abcdefg','9':'abcdfg',' ':'','-':'g'};
function segDigit(x,y,w,h,ch,color,dot,ghost){
 const P=segPolys(x,y,w,h);let s='';
 for(const k of 'abcdefg'){
  const on=(DIGITS[ch]||'').includes(k),pts=P[k].map(p=>p.join(',')).join(' ');
  if(ghost)s+=`<polygon points="${pts}" fill="${color}" opacity=".075"/>`;
  else if(on)s+=`<polygon points="${pts}" fill="${color}"/>`;
 }
 if(ghost)s+=`<circle cx="${P.dp[0]}" cy="${P.dp[1]}" r="${P.dp[2]}" fill="${color}" opacity=".075"/>`;
 else if(dot)s+=`<circle cx="${P.dp[0]}" cy="${P.dp[1]}" r="${P.dp[2]}" fill="${color}"/>`;
 return s;
}
function segText(x,y,w,h,step,text,color,ghost){
 let s='',i=0;
 for(let k=0;k<text.length;k++){const ch=text[k];if(ch==='.')continue;const dot=text[k+1]==='.';s+=segDigit(x+i*step,y,w,h,ch,color,dot,ghost);i++}
 return s;
}

// ── Screens ─────────────────────────────────────────────────────────────
function screenFrame(x,y,w,h){
 return `<rect x="${r2(x-5)}" y="${r2(y-5)}" width="${w+10}" height="${h+10}" rx="9" fill="#000" opacity=".55" filter="url(#soft)"/>`+
  `<rect x="${r2(x-4)}" y="${r2(y-4)}" width="${w+8}" height="${h+8}" rx="8" fill="#050707"/><rect x="${r2(x-4)}" y="${r2(y-4)}" width="${w+8}" height="${h+8}" rx="8" fill="none" stroke="url(#bevel)" stroke-width="1.1"/>`+
  `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="5" fill="url(#glass)"/>`;
}
function screenSheen(x,y,w,h){
 return `<path d="M${x+5} ${y}H${r2(x+w*.56)}L${r2(x+w*.34)} ${y+h}H${x+5}Q${x} ${y+h} ${x} ${y+h-5}V${y+5}Q${x} ${y} ${x+5} ${y}Z" fill="#fff" opacity=".035"/><rect x="${x+.5}" y="${y+.5}" width="${w-1}" height="${h-1}" rx="4.6" fill="none" stroke="rgba(255,255,255,.07)" stroke-width="1"/>`;
}
function stage(){
 const {w,h}=SURFACE;
 return `<rect width="${w}" height="${h}" fill="#0d1311"/><rect width="${w}" height="${h}" fill="#fff" filter="url(#concrete)" opacity=".11" style="mix-blend-mode:overlay"/><rect width="${w}" height="${h}" fill="#fff" filter="url(#grain)" opacity=".035"/><rect width="${w}" height="${h}" fill="url(#lime-light)"/><rect width="${w}" height="${h}" fill="url(#teal-light)"/>`+
  `<rect width="${w}" height="${SURFACE.header}" fill="url(#header)"/><rect y="${SURFACE.header-1}" width="${w}" height="1" fill="#75dfda" opacity=".22"/>`;
}

// Shelf-pack the lit sprites into a sheet, two units apart so their glows
// never bleed into a neighbour when the editor samples a cell.
function pack(list,width){
 const order=[...list].sort((a,b)=>b.box[3]-a.box[3]);let x=2,y=2,row=0;
 for(const it of order){const w=Math.ceil(it.box[2]),h=Math.ceil(it.box[3]);if(x+w+2>width){x=2;y+=row+2;row=0}it.cell=[x,y,w,h];x+=w+2;row=Math.max(row,h)}
 return Math.ceil(y+row+2);
}

