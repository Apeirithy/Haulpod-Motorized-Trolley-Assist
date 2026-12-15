/*
 * web_ui.h - Antarmuka smartphone HaulPod (Modern Industrial Hardware UI)
 * Simpan di src/web_ui.h (satu folder dengan main.cpp). Isinya sama dengan haulpod_ui.html.
 * Self-contained: tanpa CDN dan tanpa font eksternal, karena access point tidak punya internet.
 */
#pragma once
#include <Arduino.h>

const char INDEX_HTML[] PROGMEM = R"rawliteral(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#111113">
<title>HaulPod</title>
<link rel="icon" href="data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 32 32'%3E%3Crect width='32' height='32' rx='6' fill='%23111113'/%3E%3Crect x='9' y='9' width='14' height='14' rx='2' fill='%23DC2626'/%3E%3C/svg%3E">
<style>
:root{
  --bg:#111113;--panel:#1A1A1E;--line:#2C2C32;--track:#2C2C32;
  --fg:#FFFFFF;--sil:#A1A1AA;--sil2:#D4D4D8;
  --red:#DC2626;--red-h:#B91C1C;--red-t:#EF4444; /* --red-t: red for small text (AA contrast) */
  --cut:12px; /* chamfer size, like the corners of the enclosure */
}
*{box-sizing:border-box}
html{-webkit-text-size-adjust:100%}
body{margin:0 auto;max-width:760px;background:var(--bg);color:var(--fg);padding:0 16px 28px;
  font:16px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
.cond{font-family:"Avenir Next Condensed","Roboto Condensed","sans-serif-condensed","Arial Narrow",system-ui,sans-serif;
  font-weight:700;font-stretch:condensed;text-transform:uppercase;letter-spacing:.04em}

/* ---------- Header ---------- */
header{position:relative;display:flex;justify-content:space-between;align-items:center;gap:12px;padding:18px 0 16px;margin-bottom:14px}
header::after{content:"";position:absolute;left:0;right:0;bottom:0;height:2px;
  background:linear-gradient(90deg,var(--red) 0 72px,var(--line) 72px)}
.logo{display:block;height:34px;width:auto;max-width:56vw}
.badge{display:inline-flex;align-items:center;gap:10px;padding:5px 12px 5px 6px;border:1px solid var(--line);
  border-radius:6px;background:var(--panel);font-size:12px;color:var(--sil2);white-space:nowrap}
.rocker{width:22px;height:28px;flex:none;display:block}
.rocker .lit{fill:#2a2a2f}
.badge.on .lit{fill:var(--red)}
.badge.off{color:var(--red-t)}
.rocker .mk{stroke:#6b6b73;fill:none;stroke-width:1.4}
.rocker .mkb{fill:#6b6b73}
.badge.on .mk{stroke:#fff}.badge.on .mkb{fill:#fff}

/* ---------- Chamfered, screwed panels (enclosure look) ---------- */
.card,.mods{position:relative;background:var(--line);margin-bottom:12px;
  clip-path:polygon(0 0,calc(100% - var(--cut)) 0,100% var(--cut),100% 100%,var(--cut) 100%,0 calc(100% - var(--cut)))}
.card::before,.mods::before{content:"";position:absolute;inset:1px;z-index:0;
  background:
    repeating-linear-gradient(0deg,rgba(255,255,255,.022) 0 1px,transparent 1px 3px), /* 3D-print layer lines */
    var(--panel);
  clip-path:polygon(0 0,calc(100% - var(--cut) + 1px) 0,100% calc(var(--cut) - 1px),100% 100%,calc(var(--cut) - 1px) 100%,0 calc(100% - var(--cut) + 1px))}
.card::after,.mods::after{content:"";position:absolute;inset:0;z-index:1;pointer-events:none;
  background:
    radial-gradient(circle at 9px 9px,#4a4a52 0 2.6px,transparent 3px),
    radial-gradient(circle at calc(100% - 9px) calc(100% - 9px),#4a4a52 0 2.6px,transparent 3px)}
.card{padding:20px 18px}
.card>*{position:relative;z-index:2}

.lbl{font-size:12px;color:var(--sil);display:flex;align-items:center;gap:8px}
.lbl::before{content:"";width:14px;height:3px;background:var(--red);transform:skewX(-35deg);flex:none}
.emb{font-weight:800;letter-spacing:.2em;color:#C4C4CA;
  text-shadow:0 -1px 0 #000,0 1px 0 rgba(255,255,255,.14)}   /* raised lettering like BATTERY / HAULPOD on the lid */

.big{font-size:44px;line-height:1.05;font-variant-numeric:tabular-nums;color:var(--fg);letter-spacing:0}
.unit{font-size:16px;color:var(--sil);margin-left:4px;font-weight:600;text-transform:none}
.unit.red{color:var(--red-t)}
.note{color:var(--sil);font-size:12px}
.row{display:flex;justify-content:space-between;align-items:flex-end;gap:12px}

/* ---------- Banner ---------- */
#banner{display:flex;align-items:center;gap:10px;padding:12px 14px;margin-bottom:12px;background:var(--panel);
  border:1px solid var(--line);border-left:4px solid var(--red);border-radius:4px;color:var(--sil2);font-size:15px}
#banner svg{flex:none;width:18px;height:18px}
#banner.warn{border:2px solid var(--red);color:var(--fg)}
#banner.bad{background:var(--red);border-color:var(--red);color:#fff}
#banner.off{border-left-color:var(--line);color:var(--sil)}

/* ---------- Modules: battery pack + drive pod, joined by a seam ---------- */
.mods{display:grid;grid-template-columns:minmax(0,1fr)}
.mod{position:relative;z-index:2;padding:20px 18px}
.mod+.mod{border-top:2px solid #0c0c0d;box-shadow:0 -1px 0 #2c2c32}   /* seam between the two printed modules */
@media(min-width:640px){
  .mods{grid-template-columns:minmax(0,5fr) minmax(0,7fr)}
  .mod+.mod{border-top:0;border-left:2px solid #0c0c0d;box-shadow:-1px 0 0 #2c2c32}
}
.mod-h{display:flex;justify-content:space-between;align-items:center;margin-bottom:16px}
.mod-h .emb{font-size:13px}
.hero .big{font-size:72px}
.hero .unit{font-size:24px}
.sub{display:flex;align-items:baseline;gap:6px;margin-top:14px}
.sub .big{font-size:30px}
.pair{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:14px}
.pair .big{font-size:clamp(32px,9.5vw,44px)}
.motor{margin-top:16px;padding-top:14px;border-top:1px solid var(--line)}
.motor .row{align-items:center}

/* ---------- Slatted gauges (vent slots of the enclosure) ---------- */
.gauge{position:relative;height:14px;margin-top:12px;overflow:hidden;
  background:linear-gradient(90deg,var(--sil2),var(--red))}
.gauge.sm{height:10px;margin-top:8px}
.gauge>i{position:absolute;top:0;bottom:0;right:0;width:100%;background:var(--track);transition:width .35s}
.gauge.solid{background:var(--sil2)}
.gauge.solid.low{background:var(--red)}
.gauge::after,.mbar::after{content:"";position:absolute;inset:0;pointer-events:none;
  background:repeating-linear-gradient(110deg,transparent 0 9px,var(--panel) 9px 12px)}
.scale{display:flex;justify-content:space-between;color:var(--sil);font-size:11px;margin-top:4px;font-variant-numeric:tabular-nums}

/* ---------- Motor bar (zero in centre: left = FWD, right = REV, as on the remote) ---------- */
.mbar{position:relative;height:22px;margin-top:12px;background:var(--track);overflow:hidden}
.mbar .c{position:absolute;left:50%;top:0;bottom:0;width:2px;margin-left:-1px;background:var(--fg);z-index:3}
#mfill{position:absolute;top:0;bottom:0;background:var(--red);width:0;left:50%;transition:width .2s,left .2s}
.mends{display:flex;justify-content:space-between;color:var(--sil);font-size:11px;margin-top:4px}

/* ---------- Run stats ---------- */
.stats{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:12px;margin-top:6px}
.stats .big{font-size:34px}
.pass{margin-top:12px;padding-top:12px;border-top:1px solid var(--line);color:var(--sil);font-size:13px}

canvas{width:100%;height:150px;display:block;margin-top:10px}

/* ---------- Controls ---------- */
.btns{display:flex;gap:8px;flex-wrap:wrap}
button{font:inherit;font-size:14px;padding:11px 16px;border-radius:4px;border:1px solid var(--line);background:var(--panel);
  color:var(--sil2);cursor:pointer;min-height:44px;transition:background .15s,border-color .15s,color .15s}
button:hover{border-color:var(--sil)}
button:focus-visible{outline:2px solid var(--fg);outline-offset:2px}
button.main{background:var(--red);border-color:var(--red);color:#fff}
button.main:hover{background:var(--red-h);border-color:var(--red-h)}
button.rec{background:var(--panel);border-color:var(--red);color:var(--red-t)}
button.rec:hover{background:var(--red-h);color:#fff}
#info{margin:14px 0 0;font-variant-numeric:tabular-nums}
@media(prefers-reduced-motion:reduce){.gauge>i,#mfill{transition:none}}
</style>
</head>
<body>
<header>
  <!-- Wordmark: HAULPOD. Red cargo block in the U, red wheel hub in the O. -->
  <svg class="logo" viewBox="-24 0 534 118" role="img" aria-label="HaulPod">
    <g fill="none" stroke="#fff" stroke-width="12" stroke-linejoin="miter">
      <path d="M-20 16H6"/>
      <path d="M6 10V90M54 10V90M6 50H54"/>
      <path d="M72 90L100 10L128 90M82 68H118"/>
      <path d="M146 10V70L158 90H182L194 70V10"/>
      <path d="M216 10V90H256"/>
      <path d="M276 90V10H304A18 18 0 0 1 304 46H276"/>
      <circle cx="372" cy="50" r="34"/>
      <path d="M436 10V90H456A40 40 0 0 0 456 10Z"/>
    </g>
    <rect x="157" y="27" width="26" height="26" rx="3" fill="#DC2626"/>
    <circle cx="372" cy="50" r="12" fill="#DC2626"/>
    <circle cx="372" cy="50" r="4" fill="#111113"/>
    <rect x="0" y="104" width="502" height="8" fill="#DC2626"/>
  </svg>
  <!-- Status badge styled like the lit rocker switch on the enclosure: lit red = pod online -->
  <span id="link" class="badge cond off">
    <svg class="rocker" viewBox="0 0 22 28" aria-hidden="true">
      <rect x=".5" y=".5" width="21" height="27" rx="3" fill="#0b0b0c" stroke="#3a3a40"/>
      <rect class="lit" x="3.5" y="3.5" width="15" height="21" rx="2"/>
      <circle class="mk" cx="11" cy="9" r="2.6"/>
      <rect class="mkb" x="10.2" y="15" width="1.6" height="6"/>
    </svg>
    <span id="linkTxt">Connecting</span>
  </span>
</header>

<div id="banner" class="off cond">
  <svg id="bannerIcon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="9"/><path d="M12 7v6M12 16.5v.5"/></svg>
  <span id="bannerTxt">Waiting for data...</span>
</div>

<div class="mods">
  <!-- Battery module -->
  <section class="mod hero">
    <div class="mod-h"><span class="emb cond">Battery</span><span class="note cond">Est.</span></div>
    <div class="cond"><span class="big">~<span id="soc">--</span></span><span class="unit red">%</span></div>
    <div class="gauge solid" id="gSoc"><i id="gSocM"></i></div>
    <div class="scale"><span>0</span><span>50</span><span>100 %</span></div>
    <div class="sub cond"><span class="big" id="v">--</span><span class="unit">V</span><span class="note" style="margin-left:6px">pack voltage</span></div>
    <div class="note" style="margin-top:10px;text-transform:none">Rough estimate from voltage (3S Li-ion), not a capacity gauge. Held while the motor runs, updated when idle.</div>
  </section>

  <!-- Drive module -->
  <section class="mod">
    <div class="mod-h"><span class="emb cond">Drive Pod</span><span id="remote" class="note cond" style="text-align:right;white-space:pre-line;line-height:1.2">--</span></div>
    <div class="pair">
      <div>
        <div class="lbl cond">Current</div>
        <div class="cond"><span class="big" id="i">--</span><span class="unit">A</span></div>
        <div class="gauge sm"><i id="gI"></i></div>
        <div class="scale"><span>0</span><span>20 A</span></div>
      </div>
      <div>
        <div class="lbl cond">Power</div>
        <div class="cond"><span class="big" id="p">--</span><span class="unit">W</span></div>
        <div class="gauge sm"><i id="gP"></i></div>
        <div class="scale"><span>0</span><span>250 W</span></div>
      </div>
    </div>
    <div class="motor">
      <div class="row">
        <div><div class="lbl cond">Motor output</div>
          <div class="cond"><span class="big" id="cmd">0</span><span class="unit red">%</span></div></div>
        <div class="cond" id="dir" style="font-size:18px;color:var(--sil2)">Stopped</div>
      </div>
      <div class="mbar"><div id="mfill"></div><div class="c"></div></div>
      <div class="mends cond"><span>&#9664; Forward</span><span>Reverse &#9654;</span></div>
    </div>
  </section>
</div>

<div class="card">
  <div class="lbl cond">Run peak current</div>
  <div class="stats">
    <div><div class="cond"><span class="big" id="peak">0.0</span><span class="unit">A</span></div><div class="note">current run</div></div>
    <div><div class="cond"><span class="big" id="last">0.0</span><span class="unit">A</span></div><div class="note">last run</div></div>
    <div><div class="cond"><span class="big" id="ok">0</span><span class="unit">/ <span id="starts">0</span></span></div><div class="note">runs under 15 A <span id="pct"></span></div></div>
  </div>
  <div class="pass">Pass criterion: peak current of each run stays under the 15 A fuse rating.</div>
</div>

<div class="card">
  <div class="lbl cond">Battery current, last 30 s</div>
  <canvas id="cv"></canvas>
  <div class="note">Dashed lines: warning (10 A) and fuse (15 A). Scale 0-20 A.</div>
</div>

<div class="btns">
  <button id="btnRec" class="main">Start recording</button>
  <button id="btnDl">Download CSV</button>
  <button id="btnReset">Reset run counters</button>
</div>
<p id="info" class="note"></p>

<script>
const $=id=>document.getElementById(id);
const WARN_A=10,FUSE_A=15,MAXA=20,MAXW=250,HIST=120;
let hist=[],rec=false,log=[],t0=0;
const css=n=>getComputedStyle(document.documentElement).getPropertyValue(n).trim();
const mask=(el,frac)=>{el.style.width=(100-Math.round(Math.min(Math.max(frac,0),1)*100))+'%';};
const ICON_OK='<path d="M5 12.5l4.5 4.5L19 7.5"/>';
const ICON_ALERT='<circle cx="12" cy="12" r="9"/><path d="M12 7v6M12 16.5v.5"/>';

function offline(){
  $('link').className='badge cond off';$('linkTxt').textContent='Pod offline';
  $('banner').className='off cond';$('bannerIcon').innerHTML=ICON_ALERT;
  $('bannerTxt').textContent='No data from HaulPod. Check the Wi-Fi connection.';
}

function render(d){
  $('link').className='badge cond on';$('linkTxt').textContent='Pod online';
  $('v').textContent=d.v.toFixed(2);
  $('i').textContent=d.i.toFixed(2);
  $('p').textContent=d.p.toFixed(1);
  mask($('gI'),d.i/MAXA);mask($('gP'),d.p/MAXW);
  $('soc').textContent=d.soc;
  mask($('gSocM'),d.soc/100);
  $('gSoc').className='gauge solid'+(d.soc<=15?' low':'');
  const pc=Math.round(d.cmd/10),a=Math.min(Math.abs(pc),100);
  $('cmd').textContent=Math.abs(pc);
  $('dir').textContent=pc>0?'Forward':pc<0?'Reverse':'Stopped';
  const mf=$('mfill');mf.style.width=(a/2)+'%';mf.style.left=pc>0?(50-a/2)+'%':'50%';   // forward grows to the left
  $('peak').textContent=d.peak.toFixed(1);
  $('last').textContent=d.last.toFixed(1);
  $('ok').textContent=d.ok;$('starts').textContent=d.starts;
  $('pct').textContent=d.starts>0?'('+Math.round(100*d.ok/d.starts)+'%)':'';
  $('remote').textContent=d.link?('Remote connected\n'+(d.mode?'NORMAL':'SLOW')+' mode'):'Remote signal lost';
  $('remote').style.color=d.link?'var(--sil)':'var(--red-t)';
  const msg=['System normal','High current warning','Overload: motor stopped','Low battery'];
  $('bannerTxt').textContent=msg[d.alert]||msg[0];
  let cls=d.alert===0?'':(d.alert===1||d.alert===3)?'warn ':'bad ';
  if(d.alert===3&&d.fault===2)cls='bad ';
  $('banner').className=cls+'cond';
  $('bannerIcon').innerHTML=d.alert===0?ICON_OK:ICON_ALERT;
  hist.push(d.i);if(hist.length>HIST)hist.shift();
  draw();
  if(rec){
    if(!t0)t0=Date.now();
    log.push([((Date.now()-t0)/1000).toFixed(2),d.v,d.i,d.p,d.soc,d.cmd,d.peak].join(','));
  }
  $('info').textContent='uptime '+d.up+' s | rx ok '+d.rx+' | rx bad '+d.bad;
}

function draw(){
  const c=$('cv'),r=window.devicePixelRatio||1;
  const w=c.clientWidth,h=c.clientHeight;
  if(c.width!==Math.round(w*r)){c.width=Math.round(w*r);c.height=Math.round(h*r);}
  const x=c.getContext('2d');x.setTransform(r,0,0,r,0,0);x.clearRect(0,0,w,h);
  const y=a=>h-(Math.min(a,MAXA)/MAXA)*(h-4)-2;
  x.lineWidth=1;x.setLineDash([4,4]);
  x.strokeStyle=css('--sil');x.beginPath();x.moveTo(0,y(WARN_A));x.lineTo(w,y(WARN_A));x.stroke();
  x.strokeStyle=css('--red');x.beginPath();x.moveTo(0,y(FUSE_A));x.lineTo(w,y(FUSE_A));x.stroke();
  x.setLineDash([]);x.lineWidth=2;x.lineJoin='round';x.strokeStyle=css('--fg');x.beginPath();
  hist.forEach((a,k)=>{const px=(k/(HIST-1))*w;k?x.lineTo(px,y(a)):x.moveTo(px,y(a));});
  x.stroke();
}

async function poll(){
  const ac=new AbortController();const to=setTimeout(()=>ac.abort(),900);
  try{
    const r=await fetch('/api/telemetry',{cache:'no-store',signal:ac.signal});
    const d=await r.json();clearTimeout(to);render(d);
  }catch(e){clearTimeout(to);offline();}
  setTimeout(poll,250);
}

$('btnRec').onclick=()=>{
  rec=!rec;
  if(rec){log=[];t0=0;}
  $('btnRec').textContent=rec?'Stop recording':'Start recording';
  $('btnRec').className=rec?'rec':'main';
};
$('btnDl').onclick=()=>{
  const csv='time_s,voltage_V,current_A,power_W,soc_pct,cmd_x10,run_peak_A\n'+log.join('\n');
  const a=document.createElement('a');
  a.href=URL.createObjectURL(new Blob([csv],{type:'text/csv'}));
  a.download='haulpod_log.csv';a.click();
};
$('btnReset').onclick=()=>{fetch('/api/reset',{cache:'no-store'}).catch(()=>{});};

poll();
</script>
</body>
</html>
)rawliteral";