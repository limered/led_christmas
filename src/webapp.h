#pragma once
#include <Arduino.h>

// The phone controller webapp — one HTML file served from PROGMEM. Seat
// comes from the URL path (/front, /back — the URLs say where to stand);
// any other path is a spectator view. Plain (un-gzipped): 16 MB flash makes
// the gzip build pipeline pointless for ~5 KB.
//
// Served by arena.h over the softAP HONK; protocol = short text lines
// (see arena.h). The webapp is MY side of the ownership split
// (docs/interactive-modes.md), like the rest of the framework.

static const char WEBAPP_HTML[] PROGMEM = R"HTML(<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no,viewport-fit=cover">
<title>HONK</title>
<style>
*{margin:0;padding:0;box-sizing:border-box;-webkit-user-select:none;user-select:none;-webkit-tap-highlight-color:transparent;font-family:system-ui,sans-serif}
html,body{height:100%;background:#000;color:#fff;overflow:hidden}
body{display:flex;flex-direction:column}
#st{padding:10px;text-align:center;font-size:14px;color:#7ab;min-height:38px}
#score{display:none;text-align:center;font-size:20px;font-weight:bold;padding:6px 0;border-bottom:1px solid #222}
#stand{padding:8px 16px;font-size:15px;line-height:1.45;overflow:auto;border-top:1px solid #222}
.row{display:flex;justify-content:space-between;gap:8px}
#name{display:none;flex-direction:column;gap:12px;padding:24px;flex:1;justify-content:center}
#name .lbl{text-align:center;font-size:16px;color:#9ad}
#nm{background:#0d1117;border:2px solid #345;border-radius:12px;color:#fff;font-size:30px;text-align:center;padding:14px;text-transform:uppercase;letter-spacing:4px}
#name button{background:#070;border:none;border-radius:12px;color:#fff;font-size:22px;font-weight:bold;padding:18px}
#ready{display:none;flex-direction:column;align-items:center;justify-content:center;gap:16px;flex:1}
#ready .big{font-size:20px}
#arm{background:#c62;border:none;border-radius:14px;color:#fff;font-size:22px;font-weight:bold;padding:20px 34px;touch-action:none}
#arm.armed{background:#070}
#armst{font-size:14px;color:#9ad;text-align:center;line-height:1.5}
#btns{display:none;flex:1;gap:10px;padding:12px}
#btns button{flex:1;border:none;border-radius:16px;color:#fff;font-size:19px;font-weight:bold;touch-action:none}
#L,#R{background:#258}
#P{background:#c62}
#over{display:none;flex-direction:column;flex:1;justify-content:center;gap:10px}
#winner{text-align:center;font-size:28px;color:#0d0;font-weight:bold;padding:12px}
#links{display:flex;gap:10px;justify-content:center;padding:0 12px 10px}
#links a{display:block;background:#0d1117;border:1px solid #345;border-radius:10px;color:#7cf;font-size:15px;padding:12px 10px;text-decoration:none}
</style></head><body>
<div id="st">connecting&hellip;</div>
<div id="score"></div>
<div id="name"><div class="lbl" id="seatlbl">seat</div>
<input id="nm" maxlength="5" placeholder="NAME" autocomplete="off" list="dl">
<datalist id="dl"></datalist>
<button onclick="join()">JOIN</button></div>
<div id="ready"><div class="big">tap POWER when ready</div>
<button id="arm" onclick="arm()">POWER</button><div id="armst"></div></div>
<div id="btns"><button id="L">LEFT</button><button id="P">POWER</button><button id="R">RIGHT</button></div>
<div id="over"><div id="winner"></div>
<div id="links"><a href="/front">honk.local/front</a><a href="/back">honk.local/back</a></div></div>
<div id="stand"></div>
<script>
const seat=location.pathname.includes('front')?'front':location.pathname.includes('back')?'back':'spec';
const $=i=>document.getElementById(i);
$('seatlbl').textContent='seat: '+(seat==='spec'?'spectator':seat);
let ws=null,state='',myName='',armed=false,busyDenied=false,scoreF=0,scoreB=0;
let known=[];try{known=JSON.parse(localStorage.getItem('honk_names')||'[]')}catch(e){}
const seatState={front:'-',back:'-'},armState={front:0,back:0};
function show(v){for(const id of['name','ready','btns','over'])$(id).style.display=id===v?'flex':'none'}
function send(s){if(ws&&ws.readyState===1)ws.send(s)}
function connect(){ws=new WebSocket('ws://'+location.host+'/ws');
 ws.onopen=()=>{send('H '+seat);
  // #NAME in the URL auto-joins (bench/bookmark shortcut; guests use the
  // name view as before)
  const h=(location.hash||'').slice(1).toUpperCase().replace(/[^A-Z0-9]/g,'').slice(0,5);
  if(h&&seat!=='spec')doJoin(h);};
 ws.onmessage=e=>handle(e.data);
 ws.onclose=()=>{$('st').textContent='reconnecting…';setTimeout(connect,1000)}}
function handle(line){const p=line.trim().split(/\s+/);
 if(p[0]==='S')setState(p[1],p.slice(2).join(' '));
 else if(p[0]==='D')renderD(line.slice(2));
 else if(p[0]==='SC'){scoreF=+p[1];scoreB=+p[2];renderScore();}
 else if(p[0]==='N'){seatState[p[1]]=p[2];renderSeats()}
 else if(p[0]==='A'){armState[p[1]]=+p[2];renderSeats()}
 else if(p[0]==='E'){$('st').textContent=p.slice(1).join(' ');
  if(line.indexOf('seat taken')>=0)busyDenied=true;}}
function setState(s,extra){state=s;
 $('st').textContent=s==='BANNER'?(extra+' wins!'):s==='VOID'?(extra+' left — void'):s;
 $('score').style.display=(s==='GAME'||s==='BANNER')?'block':'none';
 if(s==='GAME'||s==='BANNER')renderScore();
 if(s==='LOBBY'){
  const claimed=seat!=='spec'&&seatState[seat]!=='-'&&myName;
  $('winner').textContent=claimed?'waiting for the other player…':'';
  $('links').style.display=claimed?'none':'flex';
  show(claimed||seat==='spec'?'over':'name');}
 else if(s==='READY'){if(seat==='spec')show('over');
  else{armed=false;$('arm').classList.remove('armed');$('arm').textContent='POWER';show('ready')}}
 else if(s==='GAME')show(seat==='spec'?'over':'btns');
 else if(s==='BANNER'){show('over');$('winner').textContent=extra+' wins!'}
 else if(s==='VOID'){show('over');$('winner').textContent=''}}
function renderD(t){const sp=t.indexOf(' ');
 const list=sp<0?'':t.slice(sp+1);
 const entries=list?list.split(',').filter(x=>x.includes(':')):[];
 $('stand').innerHTML=entries.length?entries.map(x=>{const i=x.indexOf(':');
  return '<div class=row><span>'+x.slice(0,i)+'</span><span>'+x.slice(i+1)+'</span></div>'}).join('')
  :'<div style="color:#666">no wins yet</div>';
 const names=entries.map(x=>x.slice(0,x.indexOf(':')));
 const all=[...new Set([...known,...names])];
 $('dl').innerHTML=all.map(n=>'<option value="'+n+'">').join('');}
function renderScore(){
 $('score').textContent=(seatState.front||'front')+'  '+scoreF+' : '+scoreB+'  '+(seatState.back||'back');}
function renderSeats(){
 // Self-heal only after an explicit seat-busy rejection: the greeting's
 // "N <seat> -" means "not claimed yet", NOT "denied" — re-H on it looped.
 if(seat!=='spec'&&busyDenied&&seatState[seat]==='-'&&state==='LOBBY'){busyDenied=false;send('H '+seat);}
 // An open seat always offers the join view — even mid-game (bench: take
 // over a device-held seat live). Unclaimed buttons are dropped by the
 // referee, so joining is not optional for input.
 if(seat!=='spec'&&seatState[seat]==='-'&&(state==='GAME'||state==='READY')){
  $('st').textContent='seat open - join to take over';show('name');return;}
 if(state!=='READY')return;
 $('armst').innerHTML='front '+seatState.front+(armState.front?' ●':' ○')
  +'<br>back '+seatState.back+(armState.back?' ●':' ○');}
function doJoin(v){ if(!known.includes(v)){known.push(v);try{localStorage.setItem('honk_names',JSON.stringify(known))}catch(e){}}
 myName=v;send('J '+seat+' '+v);}
function join(){const v=$('nm').value.toUpperCase().replace(/[^A-Z0-9]/g,'').slice(0,5);
 if(!v){$('st').textContent='1–5 letters/digits';return}
 doJoin(v);}
function arm(){if(armed)return;armed=true;send('B A 1');
 $('arm').classList.add('armed');$('arm').textContent='waiting…';}
for(const[id,code]of[['L','L'],['P','A'],['R','R']]){const el=$(id);
 const dn=e=>{e.preventDefault();send('B '+code+' 1')};
 const up=e=>{e.preventDefault();send('B '+code+' 0')};
 el.addEventListener('pointerdown',dn);el.addEventListener('pointerup',up);
 el.addEventListener('pointercancel',up);el.addEventListener('pointerleave',up);}
// Keep the screen awake for the whole session (lobby waits, READY waits,
// game): Wake Lock with self-healing — browsers drop the lock when the page
// is hidden or under memory pressure, so re-acquire on visibilitychange, on
// release, and on a slow interval. iOS 16.4+/all Android browsers support it.
let wl=null;
async function keepAwake(){
 try{ if(!navigator.wakeLock||(wl&&!wl.released))return;
  wl=await navigator.wakeLock.request('screen');
  wl.addEventListener('release',()=>{wl=null;
   if(document.visibilityState==='visible')setTimeout(keepAwake,1000)});
 }catch(e){}
}
document.addEventListener('visibilitychange',()=>{if(document.visibilityState==='visible')keepAwake()});
setInterval(()=>{if(document.visibilityState==='visible')keepAwake()},10000);
// Keepalive (K every 2 s): the referee frees a seat claim that goes silent
// >6 s — a page frozen into the back-forward cache holds live TCP, so
// liveness is this heartbeat, not the socket. Frozen pages stop timers,
// which is exactly the signal.
setInterval(()=>send('K'),2000);
keepAwake();connect();
</script></body></html>)HTML";
