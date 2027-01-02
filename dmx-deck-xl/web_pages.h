// ESP32-DMX-Deck-XL — the Deck's own web pages (Lights, Settings, Users, Diagnostics)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// The shared pages (sign-in, setup, Network, Update) and the page head, tab bar,
// messages and Settings cards come from src/webui (esp-webui-core): see its DESIGN.md.
#pragma once
#include <Arduino.h>
#include "app_config.h"
#include "board.h"
#include "src/webui/pages.h"   // PAGE_HEAD, WEBUI_H2 and the shared cards

const char USERS_PAGE[] PROGMEM = PAGE_HEAD("Users - " APP_NAME) R"rawliteral(
<body><div class="container">
  <div id="msg" class="status"></div>
  <div class="cards">
  )rawliteral" WEBUI_CARD_THIS_DEVICE R"rawliteral(
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Operator access</h2>
    <p class="hint">Operators can sign in with approval at the deck, or with this password if one is set. They get the Lights page; presets marked "Operator can edit" they can change too.</p>
    <div class="status-item"><span>Operator password</span><span id="opState">…</span></div>
    <div class="form-group">
      <label for="op">New operator password (at least 4 characters)</label>
      <input type="password" id="op" maxlength="64" autocomplete="new-password">
      <p class="hint">Not the same as the admin password: the password alone decides who signs in.</p>
    </div>
    <button class="touch-button" onclick="setOp()">Save operator password</button>
    <button class="touch-button secondary" id="opClear" onclick="clearOp()" style="margin-top:10px;display:none">Remove operator password</button>
  </div>
  )rawliteral" WEBUI_CARD_SIGNED_IN WEBUI_CARD_ADMIN_PASSWORD R"rawliteral(
  </div>
  )rawliteral" WEBUI_RECOVERY_INFO R"rawliteral(
</div>
<script>
const $=id=>document.getElementById(id);
async function post(url,data){const r=await fetch(url,{method:'POST',body:new URLSearchParams(data)});return {ok:r.ok,text:await r.text()};}
async function load(){
  try{
    const m=await (await fetch('/api/me')).json();
    $('opState').innerHTML=m.operatorPassword?'<span class="badge ok">Set</span>':'<span class="badge warn">None (approval only)</span>';
    $('opClear').style.display=m.operatorPassword?'':'none';
  }catch(e){}
}
async function setOp(){
  const pw=$('op').value;
  if(pw.length<4){msg('Use at least 4 characters.',false);return;}
  const r=await post('/api/users/operator',{pw}); msg(r.ok?'Operator password saved. Operators sign in again.':r.text,r.ok);
  if(r.ok){ $('op').value=''; if(window.wuiClean) wuiClean($('op')); }
  load();
}
async function clearOp(){
  if(!confirm('Remove the operator password? Operators will need approval at the deck.'))return;
  const r=await post('/api/users/operator',{pw:''}); msg(r.ok?'Operator password removed.':r.text,r.ok); load();
}
load(); wuiEvery(load,5000);
</script></body></html>)rawliteral";

const char DMX_PAGE[] PROGMEM = PAGE_HEAD("Diagnostics - " APP_NAME) R"rawliteral(
<body><div class="container">
  <div id="msg" class="status"></div>
  <div class="cards">

  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">DMX</h2>
    <div class="tiles">
      <div class="status-item"><span>Mode</span><span id="mode">…</span></div>
      <div class="status-item"><span>Send DMX (automatic)</span>
        <label class="toggle-switch"><input type="checkbox" id="on" onchange="setOut()"><span class="toggle-slider"></span></label></div>
      <div class="status-item"><span>Frames per second</span><span id="fps">…</span></div>
      <div class="status-item"><span>Channels per frame</span><span id="slots">…</span></div>
      <div class="status-item"><span>Console signal</span><span id="inSig">…</span></div>
      <div class="status-item"><span>Console frames/s · channels</span><span id="inFps">…</span></div>
      <div class="status-item"><span>Other frames / errors</span><span id="inErr">…</span></div>
    </div>
    <p class="hint">Sends automatically, and stops by itself whenever a console is sending on the same line (Console mode). Switching this off forces sending off for troubleshooting, until it's switched back on or the device restarts.</p>
  </div>

  <div class="card" id="deckCard" style="display:none">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Stream Deck</h2>
    <div class="tiles">
      <div class="status-item"><span>Deck</span><span id="dkState">…</span></div>
      <div class="status-item"><span>Model</span><span id="dkModel">—</span></div>
      <div class="status-item"><span>Serial · firmware</span><span id="dkSerial">—</span></div>
      <div class="status-item"><span>Brightness</span><span id="dkBr">—</span></div>
      <div class="status-item"><span>Keys held</span><span id="dkKeys">—</span></div>
      <div class="status-item"><span>Presses · last key</span><span id="dkPress">—</span></div>
      <div class="status-item"><span>One key image</span><span id="dkKey">—</span></div>
      <div class="status-item"><span>All 32 keys</span><span id="dkFull">—</span></div>
      <div class="status-item"><span>USB errors</span><span id="dkErr">—</span></div>
    </div>
    <p class="hint" id="dkMsg"></p>
    <pre id="dkLog" style="font-size:12px;line-height:1.4;white-space:pre-wrap;word-break:break-word;background:#1b222c;border-radius:8px;padding:8px 10px;margin:10px 0;color:#b8c2cc"></pre>
    <p class="hint">Keys are numbered 1-32, left to right from the top row (8 to a row). )rawliteral" DECK_PORT_TEXT R"rawliteral(</p>
  </div>
  </div>
</div>
<script>
const $=id=>document.getElementById(id);
async function post(url,data){return fetch(url,{method:'POST',body:new URLSearchParams(data)});}
let st=null, ws=null;
function show(s){
  st=s;
  $('on').checked=!s.forced;
  $('mode').innerHTML=s.mode=='console'?'<span class="badge">Console in control</span>':
    s.mode=='off'?'<span class="badge warn">Forced off</span>':'<span class="badge ok">Presets</span>';
  $('fps').textContent=s.on?s.fps.toFixed(1):'—';
  $('slots').textContent=s.slots;
  const n=s.in, live=n.age>=0&&n.age<1000;
  $('inSig').innerHTML=live?'<span class="badge ok">receiving</span>':n.age<0?'<span class="badge warn">none yet</span>':
    '<span class="badge warn">lost '+Math.round(n.age/1000)+' s ago</span>';
  $('inFps').textContent=live?n.fps.toFixed(1)+' / '+n.slots:'—';
  $('inErr').textContent=n.bad+' / '+n.err;
  showDeck(s.deck);
}
function showDeck(d){
  $('deckCard').style.display=d&&d.sup?'':'none';
  if(!d||!d.sup) return;
  const ST={starting:'<span class="badge warn">starting</span>',waiting:'<span class="badge warn">not connected</span>',
    ready:'<span class="badge ok">connected</span>',other:'<span class="badge warn">other device</span>',error:'<span class="badge warn">error</span>'};
  $('dkState').innerHTML=ST[d.st]||d.st;
  $('dkModel').textContent=d.on?d.model+' ('+d.pid+'), '+(d.speed||'?')+'-speed USB':'—';
  $('dkSerial').textContent=d.on?(d.serial||'?')+' · '+(d.fw||'?'):'—';
  $('dkBr').textContent=d.br+'%';
  const held=[]; for(let k=0;k<32;k++) if(Math.floor(d.keys/2**k)%2) held.push(k+1);
  $('dkKeys').textContent=held.length?held.join(', '):'none';
  $('dkPress').textContent=d.presses+(d.last>=0?' · key '+(d.last+1):'')+(d.on&&d.poll?' (polling)':'');
  $('dkKey').textContent=d.keyMs?d.keyMs+' ms ('+(d.jpg/1024).toFixed(1)+' KB)':'—';
  $('dkFull').textContent=d.fullMs?d.fullMs+' ms':'—';
  $('dkErr').textContent=d.err;
  $('dkMsg').textContent=d.msg||'';
  $('dkLog').textContent=(d.log||[]).join('\n')||'(no USB messages yet)';
}
// Live connection: the device pushes every change. Reconnects on its own.
function connect(){
  ws=new WebSocket('ws://'+location.host+'/ws');
  ws.onopen=()=>lostContact(false);
  ws.onmessage=e=>{ try{ show(JSON.parse(e.data)); }catch(x){} };
  ws.onclose=()=>{
    // If signed out, this request takes you to the sign-in page.
    fetch('/api/dmx').catch(()=>{}).finally(()=>{ if(ws.readyState!==1) lostContact(true); });
    setTimeout(connect,1500);
  };
}
async function act(url,data){ const r=await post(url,data); if(r.ok) show(await r.json()); }
function setOut(){ act('/api/dmx/output',{on:$('on').checked?'1':'0'}); }
connect();
</script></body></html>)rawliteral";

// Shared fader strips: the Lights page faders and preset editor.
const char FADERS_JS[] PROGMEM = R"rawliteral(
// ESP32-DMX-Deck-XL fader strips. SPDX-License-Identifier: GPL-3.0-or-later
// Strips(box, layoutBar, onChange[, follow]) -> {build(labels), set(i,v), values(), held(), lock(i,on), mark(i,cls,on),
//   cols(), apply(), onLayout(fn)}. With follow (another Strips), rows/columns and size copy that one.
// Like a physical fader: grab the round handle and slide it; touches elsewhere
// scroll the page. Moving your finger away from the fader while dragging gives
// 1/2, 1/4, 1/8 speed. Layout: rows (phone) or columns: one row when they all fit,
// else as few even rows as fit (16 -> 2x8, 18 -> 2x9); Auto / Rows / Columns
// remembered per browser.
function Strips(box,bar,onChange,follow){
  const vals=new Array(48).fill(0), locked=new Array(48).fill(false), rows=[], faders=[], hooks=[];
  let held=-1, layout='auto';
  try{ layout=localStorage.getItem('faderLayout')||'auto'; }catch(e){}
  function apply(){
    const N=rows.length||16, w=box.clientWidth, wide=Math.floor((w+4)/54), narrow=Math.floor((w+4)/48);
    const one=N<=wide, perRow=one?N:Math.ceil(N/Math.ceil(N/Math.max(1,narrow))), fit8=narrow>=Math.min(8,N);
    let k=40, g=52, cols;
    if(follow){                                   // same rows/columns and size as the main faders
      cols=follow.cols(); box.className='strips '+(cols?'cols':'rows');
      const st=getComputedStyle(follow.box); k=parseFloat(st.getPropertyValue('--k'))||40; g=parseFloat(st.getPropertyValue('--g'))||52;
    } else {
      cols=layout=='cols'||(layout=='auto'&&fit8);
      box.className='strips '+(cols?'cols'+(one?' c16':''):'rows');
      box.style.setProperty('--n',perRow);
      if(cols){ const n=perRow, pitch=(w-(n-1)*4)/n; k=Math.max(22,Math.min(40,pitch-8)); g=Math.min(1.5*k,pitch); }
      else { k=w<500?32:40; g=k+4; }
    }
    box.style.setProperty('--k',k+'px'); box.style.setProperty('--g',g+'px');
    if(bar) bar.querySelectorAll('button').forEach(b=>b.className=b.dataset.l==layout?'on':'');
    hooks.forEach(f=>f());
  }
  if(bar) bar.querySelectorAll('button').forEach(b=>b.onclick=()=>{
    layout=b.dataset.l; try{ localStorage.setItem('faderLayout',layout); }catch(e){} apply(); });
  window.addEventListener('resize',apply);
  const esc=t=>{const d=document.createElement('div');d.textContent=t;return d.innerHTML;};
  function build(labels){
    box.innerHTML=labels.map(l=>`<div class="strip"><div class="lbl"><span class="num">${l.name?l.ch:''}</span>`+
      `<span class="nm">${l.name?esc(l.name):'Ch '+l.ch}</span></div>`+
      `<div class="fader"><div class="fill"></div><div class="knob"></div></div><span class="v">0</span></div>`).join('');
    rows.length=0; faders.length=0;
    box.querySelectorAll('.strip').forEach((row,i)=>{ rows[i]=row; faders[i]=row.querySelector('.fader'); drag(i); set(i,vals[i]); });
    apply();
  }
  // Values past 255 (a preset brightened past full) show as more than 100; the fader
  // stays at the top and keeps its value until it is moved.
  function set(i,v){ vals[i]=v; if(!rows[i]) return; faders[i].style.setProperty('--f',Math.min(v,255)/255);
    // Shown as a percentage without the sign; above 100 = brighter than full (output stops at 100).
    const t=rows[i].querySelector('.v'); t.textContent=Math.round(v/2.55); t.title='DMX '+Math.min(v,255); }
  function drag(i){
    const el=faders[i], num=rows[i].querySelector('.num');
    let d=null, numText='';
    const gainFor=off=>{ off=Math.abs(off); return off<50?1:off<110?2:off<170?4:8; };
    el.onpointerdown=e=>{
      if(locked[i]||!e.target.closest('.knob')) return;
      const cols=box.classList.contains('cols'), r=el.getBoundingClientRect();
      d={id:e.pointerId,cols,x:e.clientX,y:e.clientY,v:Math.min(vals[i],255),
         mid:cols?r.left+r.width/2:r.top+r.height/2, len:(cols?r.height:r.width)-el.querySelector('.knob').offsetWidth};
      numText=num.textContent; held=i; el.setPointerCapture(e.pointerId);
    };
    el.onpointermove=e=>{
      if(!d||e.pointerId!==d.id) return;
      const along=d.cols?d.y-e.clientY:e.clientX-d.x, g=gainFor((d.cols?e.clientX:e.clientY)-d.mid);
      d.v=Math.max(0,Math.min(255,d.v+along*255/d.len/g)); d.x=e.clientX; d.y=e.clientY;
      num.textContent=g>1?'1/'+g+'×':numText;
      const v=Math.round(d.v);
      if(v!=vals[i]){ set(i,v); onChange(i,v); }
    };
    el.onpointerup=el.onpointercancel=()=>{ if(d) num.textContent=numText; d=null; if(held===i) held=-1; };
  }
  return { build, set, values:()=>vals.slice(), held:()=>held, box, apply,
    cols:()=>box.classList.contains('cols'), onLayout:f=>hooks.push(f),
    lock:(i,on)=>{ locked[i]=on; if(rows[i]) rows[i].classList.toggle('locked',on); },
    mark:(i,cls,on)=>{ if(rows[i]) rows[i].classList.toggle(cls,on); } };
}
)rawliteral";

const char SETTINGS_PAGE[] PROGMEM = PAGE_HEAD("Settings - " APP_NAME) R"rawliteral(
<body><div class="container">
  <div id="msg" class="status"></div>
  <div class="cards">
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">DMX</h2>
    <div class="form-group">
      <label for="first">First DMX channel</label>
      <input type="number" id="first" min="1" max="512" inputmode="numeric">
    </div>
    <div class="form-group">
      <label for="count">Channels</label>
      <input type="number" id="count" min="1" max="48" inputmode="numeric">
      <p class="hint" id="firstHint">How many channels the presets and faders control.</p>
    </div>
    <div class="form-group">
      <label for="mstep">Lights −/+ step (%)</label>
      <input type="number" id="mstep" min="1" max="50" step="1" inputmode="numeric">
      <p class="hint">How much the Lights − and Lights + keys change the whole stage per press. Lights + can go past 100 % (up to 400 %) until every lit channel is at full.</p>
    </div>
    <div class="form-group">
      <label for="mgrand">Lights −/+ between presets</label>
      <select id="mgrand">
        <option value="0">Back to 100 % at each preset</option>
        <option value="1">Stays (grand master)</option>
      </select>
      <p class="hint">Stays: Lights −/+ is the one brightness control and doesn't change between presets; presets play at their saved levels times it. Holding a key saves what's on stage without the brightness, so a look built at 45 % is saved at its full levels. On the deck, hold a playing preset's key and press Lights −/+ to change just that preset. The Lights keys are orange in this mode; press both together for 100 %.</p>
    </div>
    <div class="form-group">
      <button class="touch-button secondary" id="scaleBtn" onclick="scaleFull()">Scale presets so the brightest light is 100&nbsp;%</button>
      <p class="hint" id="scaleHint">Once, for presets saved dimmed: each preset is brightened until its brightest light is at 100&nbsp;%, keeping its balance (house dimmers too). Can't be undone; make a backup first.</p>
    </div>
    <p class="ed-note autonote"></p>
  </div>
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Fades</h2>
    <div class="form-group">
      <label for="fade">Default fade time (seconds)</label>
      <input type="number" id="fade" min="0" max="60" step="0.1" data-bstep="0.5" inputmode="decimal">
      <p class="hint">Used by presets without their own fade time, when the Fade key is on Normal. 0 = instant.</p>
    </div>
    <div class="form-group">
      <label for="fast">Fast fade (seconds)</label>
      <input type="number" id="fast" min="0" max="60" step="0.1" data-bstep="0.5" inputmode="decimal">
    </div>
    <div class="form-group">
      <label for="slow">Slow fade (seconds)</label>
      <input type="number" id="slow" min="0" max="60" step="0.1" data-bstep="0.5" inputmode="decimal">
      <p class="hint">The Fade key cycles Fast / Normal / Slow for every preset recall.</p>
    </div>
    <p class="ed-note autonote"></p>
  </div>
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Power-up and console hand-off</h2>
    <div class="form-group">
      <label for="pwron">At power-up</label>
      <select id="pwron">
        <option value="1">Fade back to the last preset</option>
        <option value="0">Start at preset 1 (Off)</option>
      </select>
      <p class="hint">After a power cut the lights come back to the last preset and brightness. If the console is sending, it stays in control.</p>
    </div>
    <div class="form-group">
      <label for="hback">When the console stops sending</label>
      <select id="hback">
        <option value="0">Hold the console's last look</option>
        <option value="1">Fade to preset 1 (Off)</option>
        <option value="2">Go back to the last preset</option>
      </select>
      <p class="hint">The device takes over sending 1 s after the console stops (switched off or unplugged).</p>
    </div>
    <div class="form-group">
      <label for="blinks">Deck blinks when it takes over again</label>
      <input type="number" id="blinks" min="0" max="3" step="1" inputmode="numeric">
      <p class="hint">The whole deck goes dark and back. 0 turns it off.</p>
    </div>
    <p class="ed-note autonote"></p>
  </div>
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Channel names</h2>
    <p class="hint">Shown on the faders instead of channel numbers, e.g. "Choir L". Up to 12 characters; long names wrap to two lines. Leave blank to show the number.</p>
    <div class="names" id="names"></div>
    <button class="touch-button" onclick="save()">Save channel names</button>
  </div>
  <div class="card" id="maxcard">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Channel maximums</h2>
    <p class="hint">The most a channel ever gets, whatever a preset, live fader or Lights + says. For a fixture that's too bright, or to make a lamp last longer. 100 = no limit.</p>
    <div class="row" style="gap:10px;align-items:flex-end;flex-wrap:wrap;margin-bottom:14px">
      <div class="form-group" style="margin:0;flex:0 1 200px">
        <label for="mxAll">Set all to (%)</label>
        <input type="number" id="mxAll" min="10" max="100" step="5" inputmode="numeric" placeholder="100">
      </div>
      <button class="touch-button secondary" style="width:auto;min-height:52px;margin:0" onclick="setAllMax()">Set all</button>
    </div>
    <div class="names" id="maxes"></div>
    <p class="ed-note" id="maxNote"></p>
  </div>
  <div class="card" id="housecard">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">House lights</h2>
    <p class="hint">Network wall dimmers and switches, shown on the Lights page under the faders. Presets can switch them too.</p>
    <div class="status-item"><span>Turned on</span>
      <label class="toggle-switch"><input type="checkbox" id="hOn"><span class="toggle-slider"></span></label></div>
    <p class="hint">On: the lights below show on the Lights page, presets switch them, and this device runs the MQTT broker for ESPHome lights. Off: they're hidden and get no commands; their wall switches keep working as normal. Saved as soon as you switch it. <span class="ed-note" id="hNoteOn"></span></p>

    <p class="hint">In the order they show on the Lights page.
      <b>ESPHome</b> devices: their ESPHome <code>name:</code>; a dimmer needs a light called "Dimmer", a switch a switch called "Switch".
      <b>Kasa HS200</b>: its MAC address (on its label; the device finds its IP, even if it changes) or a fixed IP address.
      Dimmers' <b>Lowest</b>: the level where the lamps glow steadily; the fader's 1 % starts there.
      A light's key on the deck: <a href="/">Lights</a> page &gt; Edit a key. A new light goes on the first empty house light key.
      <b>Demo</b>: the light acts as connected everywhere, but nothing is sent to the real one. Its address can wait until you switch Demo off.</p>
    <div id="hList"></div>
    <div class="btn-row" style="margin-top:10px">
      <button class="touch-button secondary" onclick="hAdd()">Add a light</button>
      <button class="touch-button" id="hSaveL" data-dirty="own" onclick="hSave('L')" disabled>Save lights</button>
    </div>
    <p class="ed-note" id="hNoteL"></p>

  </div>
  <div class="card" id="mqttcard">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">House lights: ESPHome (MQTT)</h2>
    <p class="hint">ESPHome lights connect to this device (MQTT, port 1883) with this login. Put it in each one's ESPHome <code>mqtt:</code> section, with <code>broker: </code><code id="hBroker"></code> (this device's IP address: some lights can't find <code>.local</code> names, so give this device a fixed IP). Use a password of its own, not the admin one: every light keeps it in plain text.</p>
    <div class="row" style="gap:12px;flex-wrap:wrap">
      <div class="form-group" style="flex:1 1 180px">
        <label for="hUser">Username</label>
        <input type="text" id="hUser" class="cred" maxlength="32" autocapitalize="none" autocomplete="off" data-lpignore="true" data-1p-ignore data-bwignore>
      </div>
      <div class="form-group" style="flex:1 1 180px">
        <label for="hPass">Password</label>
        <input type="password" id="hPass" class="cred" maxlength="64" autocapitalize="none" autocomplete="new-password" data-lpignore="true" data-1p-ignore data-bwignore>
      </div>
    </div>
    <div class="form-group" style="max-width:260px">
      <label for="hStep">Dimmer updates every (ms)</label>
      <input type="number" id="hStep" min="100" max="1000" step="50" inputmode="numeric">
    </div>
    <p class="hint">How often a fade or a fader move sends a new level to an ESPHome dimmer. Shorter is smoother, but if a dimmer stutters or jumps back and forth, make it longer. Default 200.</p>
    <div class="btn-row"><button class="touch-button" id="hSaveM" data-dirty="own" onclick="hSave('M')" disabled>Save ESPHome settings</button></div>
    <p class="ed-note" id="hNoteM"></p>

  </div>
  <div class="card" id="kasacard">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">House lights: TP-Link Kasa account</h2>
    <p class="hint">Kasa HS200 switches are controlled on the local network with the TP-Link account they were set up with. Only a hash of the password is kept. Leave the password empty to keep the saved one; clear the email to forget the login. In the Kasa/Tapo app turn on Third-Party Compatibility, and turn off automatic firmware updates. <span id="kState"></span></p>
    <div class="row" style="gap:12px;flex-wrap:wrap">
      <div class="form-group" style="flex:1 1 180px">
        <label for="kUser">TP-Link email</label>
        <input type="text" inputmode="email" id="kUser" class="cred" maxlength="64" autocapitalize="none" autocomplete="off" data-lpignore="true" data-1p-ignore data-bwignore>
      </div>
      <div class="form-group" style="flex:1 1 180px">
        <label for="kPass">TP-Link password</label>
        <input type="password" id="kPass" class="cred" maxlength="64" autocapitalize="none" autocomplete="new-password" data-lpignore="true" data-1p-ignore data-bwignore>
      </div>
    </div>
    <div class="btn-row"><button class="touch-button" id="kSave" data-dirty="own" onclick="hSave('K')" disabled>Save Kasa account</button></div>
    <p class="ed-note" id="kNote"></p>
  </div>
  <div class="card" id="deckcard">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Stream Deck</h2>
    <div class="form-group">
      <label for="maxBright">Maximum brightness (%)</label>
      <input type="number" id="maxBright" min="10" max="100" step="10" inputmode="numeric">
      <p class="hint">The brightest the Deck + key goes. Above about 50 % the deck gets glaring in a dark room and hardly looks brighter.</p>
    </div>
    <div class="form-group">
      <label for="corner">Rounded corners on coloured keys (px)</label>
      <input type="number" id="corner" min="0" max="20" step="2" inputmode="numeric">
      <p class="hint">Draws coloured keys as a rounded tile so the colour follows the rounded keycap. 0 = square. Default 10.</p>
    </div>
    <div class="status-item"><span>Suggest preset names</span>
      <label class="toggle-switch"><input type="checkbox" id="sugNames" onchange="setSugNames()"><span class="toggle-slider"></span></label></div>
    <p class="hint">After a save on the deck, the key offers a name made from the lights that are on, or the preset's own name. Tap it within 3 seconds to use it, or hold it to type a name on the deck; otherwise the old name stays. Also shows the Suggest button when you edit a key.</p>
    <div class="form-group">
      <label>Key colours</label>
      <div id="colRows"></div>
      <p class="hint">Active: the scene or zone is playing, or the house light is on. Command keys have no active colour. The deck shows a colour while you choose it, and the text turns black or white to suit. Dark colours look darker there than on a screen.</p>
      <button class="touch-button secondary" id="colDef" onclick="resetCols()">Reset all colours</button>
    </div>
    <p class="ed-note" id="deckNote"></p>
  </div>
  <div class="card" id="deckreset">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Password reset from the deck</h2>
    <div class="status-item"><span>Allowed</span>
      <label class="toggle-switch"><input type="checkbox" id="deckReset" onchange="setDeckReset()"><span class="toggle-slider"></span></label></div>
    <p class="hint">For a forgotten admin password: hold <b>Lock</b> and <b>Status</b> on the deck while switching the device on, and keep holding about 15 seconds. Clears the admin password and signs everyone out; Wi-Fi, presets and settings stay. Off (the default): use the board's )rawliteral" WEBUI_BUTTON_NAME R"rawliteral( button instead (see below).</p>
  </div>
  )rawliteral" WEBUI_CARD_ACCENT WEBUI_CARD_ICON WEBUI_CARD_DEVICE(", presets, channel names and house lights") R"rawliteral(
  </div>
  )rawliteral" WEBUI_RECOVERY_INFO R"rawliteral(
</div>
<script>
const $=id=>document.getElementById(id);
let saved=null;          // settings as last saved on the device
function show(s){
  saved=s;
  $('first').value=s.first; $('count').value=s.count; $('fade').value=s.fade; $('mgrand').value=s.mgrand?'1':'0';
  chHint(s);
  $('fast').value=s.fast; $('slow').value=s.slow; $('mstep').value=s.mstep;
  $('hback').value=s.hback; $('blinks').value=s.blinks; $('pwron').value=s.pwron;
  $('names').innerHTML=s.names.slice(0,s.count).map((n,i)=>`<div class="form-group"><label for="n${i}">Ch ${i+1} <small>(DMX ${s.first+i})</small></label>`+
    `<input type="text" id="n${i}" maxlength="12" autocomplete="off"></div>`).join('');
  s.names.slice(0,s.count).forEach((n,i)=>$('n'+i).value=n);
  showMax(s);
}
async function load(){ try{ show(await (await fetch('/api/settings/dmx')).json()); }catch(e){} }
// Presets, Fades and Console hand-off save themselves a moment after a change.
// Channel names keep their own Save button (several fields, typed together).
const AUTO=['first','count','mstep','mgrand','fade','fast','slow','hback','blinks','pwron'];
function chHint(s){ $('firstHint').textContent='Presets and faders use DMX '+s.first+(s.count>1?'–'+(s.first+s.count-1):'')+
  ' ('+s.count+' channel'+(s.count>1?'s':'')+'). Changing the number only shows or hides channels: presets keep their levels.'; }
let autoT=null;
function autoNote(t,ok){
  document.querySelectorAll('.autonote').forEach(n=>{ n.textContent=t; n.style.color=ok?'':'#ff8a80'; });
  if(ok) setTimeout(()=>document.querySelectorAll('.autonote').forEach(n=>{ if(n.textContent==t) n.textContent=''; }),2500);
}
function autoSave(){
  clearTimeout(autoT);
  autoT=setTimeout(async()=>{
    if(!saved||AUTO.some(id=>$(id).value==='')) return;
    const d={first:$('first').value,count:$('count').value,fade:$('fade').value,fast:$('fast').value,slow:$('slow').value,mstep:$('mstep').value,mgrand:$('mgrand').value,
             hback:$('hback').value,blinks:$('blinks').value,pwron:$('pwron').value};
    saved.names.forEach((n,i)=>d['n'+i]=n);          // names: as saved, not unsaved edits
    try{
      const r=await fetch('/api/settings/dmx',{method:'POST',body:new URLSearchParams(d)});
      if(!r.ok){ autoNote(await r.text(),false); return; }
      const was=saved.count; saved=await r.json(); chHint(saved);
      if(saved.count!=was){ show(saved); }           // channels shown or hidden: redraw names and maximums
      saved.names.forEach((n,i)=>{ const l=document.querySelector('label[for=n'+i+'] small'); if(l) l.textContent='(DMX '+(saved.first+i)+')'; });
      autoNote('Saved.',true);
    }catch(e){ autoNote('Not saved: no answer from the device.',false); }
  },700);
}
AUTO.forEach(id=>{ $(id).addEventListener('change',autoSave); $(id).addEventListener('input',autoSave); });
async function save(){
  const d={first:$('first').value,count:$('count').value,fade:$('fade').value,fast:$('fast').value,slow:$('slow').value,mstep:$('mstep').value,mgrand:$('mgrand').value,
           hback:$('hback').value,blinks:$('blinks').value,pwron:$('pwron').value};
  for(let i=0;i<saved.count;i++) d['n'+i]=$('n'+i).value;
  const r=await fetch('/api/settings/dmx',{method:'POST',body:new URLSearchParams(d)});
  if(!r.ok){ msg(await r.text(),false); return; }
  show(await r.json()); msg('Channel names saved.',true);
}
async function post(url,data){const r=await fetch(url,{method:'POST',body:new URLSearchParams(data)});return {ok:r.ok,text:await r.text()};}
async function scaleFull(){
  if(!confirm('Brighten every preset so its brightest light is at 100 %? Each keeps its balance. This can\'t be undone (make a backup first).')) return;
  const b=$('scaleBtn'); b.disabled=true;
  const r=await post('/api/settings/dmx/scale',{}); b.disabled=false;
  $('scaleHint').textContent=r.text;      // shown in place: the page doesn't jump
}
// (loaded with the rest at the end, one after another)
// ---- house lights ----
let hDevs=[], hState={};
function hRow(d,i){
  const st=hState[d.s], dot=d.s<0?'<span class="hdot"></span>':`<span class="hdot${st&&st[1]?' on':''}" data-s="${d.s}" title="${d.demo?'Demo':st&&st[1]?'Connected':'Not connected'}${d.at?' (at '+d.at+')':''}">●</span>`;
  const e=t=>String(t).replace(/&/g,'&amp;').replace(/"/g,'&quot;').replace(/</g,'&lt;');
  return `<div class="hset">${dot}`+
    `<div class="htype"><select onchange="hDevs[${i}].type=this.value;hDraw()"><option value="dimmer"${d.type=='dimmer'?' selected':''}>ESPHome dimmer</option><option value="switch"${d.type=='switch'?' selected':''}>ESPHome switch</option><option value="kasa"${d.type=='kasa'?' selected':''}>Kasa HS200</option></select>`+
    `<label class="hdemo" title="Acts as a connected light; nothing is sent to the real one"><input type="checkbox"${d.demo?' checked':''} onchange="hDevs[${i}].demo=this.checked;hDraw()"> Demo</label></div>`+
    `<input type="text" class="hn" maxlength="16" placeholder="Name" autocomplete="off" data-lpignore="true" data-1p-ignore data-bwignore value="${e(d.name)}" oninput="hDevs[${i}].name=this.value;hDirty()">`+
    `<input type="text" class="hnode" maxlength="31" placeholder="${d.type=='kasa'?'IP or MAC address':'ESPHome name'}${d.demo?' (later)':''}" autocapitalize="none" autocomplete="off" data-lpignore="true" data-1p-ignore data-bwignore value="${e(d.node)}" oninput="hDevs[${i}].node=this.value.trim();hDirty()">`+
    (d.type=='dimmer'?`<label class="hmin" title="The dimmer level the fader's 1 % gives: the lowest steady glow">Lowest <input type="number" min="0" max="50" step="1" inputmode="numeric" value="${Math.round((d.min||0)/2.55)}" oninput="hDevs[${i}].min=Math.round(Math.min(50,Math.max(0,+this.value||0))*2.55);hDirty()"> %</label>`:'<span class="hmin"></span>')+
    `<span class="hbtns"><button title="Up" onclick="hMove(${i},-1)" ${i?'':'disabled'}>↑</button><button title="Down" onclick="hMove(${i},1)" ${i<hDevs.length-1?'':'disabled'}>↓</button>`+
    `<button title="Remove" onclick="hDel(${i})">✕</button></span></div>`;
}
function hDraw(){ $('hList').innerHTML=hDevs.length?hDevs.map(hRow).join(''):'<p class="hint">None yet.</p>'; hDirty(); }
// What was last saved; each section's Save sends its own changes and the saved values of the others.
let hSaved=null;
const hDevsStr=l=>l.map(d=>[d.s,d.type,d.node,(d.type=='dimmer'?d.min||0:0)+',,'+(d.demo?1:0),d.name].join('|')).join('\n');
function hDirty(){
  if(!hSaved) return;
  $('hSaveL').disabled=hDevsStr(hDevs)===hDevsStr(hSaved.devices);
  $('hSaveM').disabled=$('hUser').value===hSaved.user&&!$('hPass').value&&+$('hStep').value===+(hSaved.step||200);
  $('kSave').disabled=$('kUser').value.trim()===(hSaved.kuser||'')&&!$('kPass').value;
}
function hShow(c){
  $('hOn').checked=c.on; $('hUser').value=c.user; $('hPass').value=''; $('hStep').value=c.step||200;
  $('kUser').value=c.kuser||''; $('kPass').value=''; $('kPass').placeholder=c.kasaSet?'Unchanged':''; $('kState').textContent='';
  $('hPass').placeholder=c.passSet?'Unchanged':'At least 8 characters';
  hDevs=c.devices.map(d=>({s:d.s,name:d.name,node:d.node,type:d.type,min:d.min||0,demo:!!d.demo,at:d.at||''}));
  hSaved={on:c.on,user:c.user,step:c.step||200,kuser:c.kuser||'',devices:hDevs.map(d=>({...d}))};
  hState={}; (c.hs||[]).forEach(x=>hState[x[0]]=x); hDraw();
}
function hAdd(){ if(hDevs.length>=16){ $('hNoteL').textContent='Up to 16 lights.'; return; } hDevs.push({s:-1,name:'',node:'',type:hDevs.length?hDevs[hDevs.length-1].type:'kasa',min:0}); hDraw(); }   // same type as the last one
function hMove(i,d){ const t=hDevs[i]; hDevs[i]=hDevs[i+d]; hDevs[i+d]=t; hDraw(); }
function hDel(i){ if(hDevs[i].s>=0&&!confirm('Remove "'+hDevs[i].name+'"? Presets forget what they did with it.')) return; hDevs.splice(i,1); hDraw(); }
// part: 'L' lights, 'M' ESPHome/MQTT, 'K' Kasa account, 'on' the on/off switch.
async function hSave(part){
  const S=hSaved, note=$({L:'hNoteL',M:'hNoteM',K:'kNote',on:'hNoteOn'}[part]);
  const body={on:(part=='on'?$('hOn').checked:S.on)?'1':'0',
    devs:hDevsStr(part=='L'?hDevs:S.devices),
    user:part=='M'?$('hUser').value:S.user, pass:part=='M'?$('hPass').value:'', step:part=='M'?$('hStep').value:S.step,
    kuser:part=='K'?$('kUser').value.trim():S.kuser, kpass:part=='K'?$('kPass').value:''};
  const r=await fetch('/api/house/config',{method:'POST',body:new URLSearchParams(body)});
  if(!r.ok){ note.textContent=await r.text(); note.style.color='#ff8a80'; if(part=='on') $('hOn').checked=S.on; return; }
  const c=await r.json();
  // Keep what's being edited in the other sections; only this one takes the saved values.
  const keep={devs:hDevs.map(d=>({...d})),user:$('hUser').value,pass:$('hPass').value,step:$('hStep').value,ku:$('kUser').value,kp:$('kPass').value};
  hShow(c);
  if(part!='L'){ hDevs=keep.devs; hDraw(); }
  if(part!='M'){ $('hUser').value=keep.user; $('hPass').value=keep.pass; $('hStep').value=keep.step; }
  if(part!='K'){ $('kUser').value=keep.ku; $('kPass').value=keep.kp; }
  hDirty();
  note.style.color=''; note.textContent='Saved.';
  setTimeout(()=>{ if(note.textContent=='Saved.') note.textContent=''; },2500);
}
['hUser','hPass','hStep','kUser','kPass'].forEach(id=>$(id).addEventListener('input',hDirty));
$('hStep').addEventListener('change',hDirty);
$('hOn').addEventListener('change',()=>hSave('on'));
async function hStart(){
  try{ const s=await (await fetch('/api/status')).json(); $('hBroker').textContent=s.ip||location.hostname; }catch(e){ $('hBroker').textContent=location.hostname; }
  try{ hShow(await (await fetch('/api/house/config')).json()); }catch(e){}
}
// Keep the connected dots current (only the dots: nothing being typed is touched).
wuiEvery(async()=>{
  if(!document.querySelector('#hList .hdot[data-s]')) return;
  await fetch('/api/house/config').then(r=>r.json()).then(c=>{
    hState={}; (c.hs||[]).forEach(x=>hState[x[0]]=x);
    const at={}; (c.devices||[]).forEach(d=>{ if(d.at) at[d.s]=d.at; });
    document.querySelectorAll('#hList .hdot[data-s]').forEach(el=>{
      const st=hState[el.dataset.s], on=!!(st&&st[1]);
      el.classList.toggle('on',on);
      el.title=(on?'Connected':'Not connected')+(at[el.dataset.s]?' (at '+at[el.dataset.s]+')':'');
    });
  }).catch(()=>{});
},3000);
// ---- channel maximums ----
function showMax(s){
  if(document.querySelector('#maxcard :focus')) return;
  $('maxes').innerHTML=s.max.slice(0,s.count).map((m,i)=>`<div class="form-group"><label for="mx${i}">${s.names[i]?s.names[i].replace(/</g,'&lt;'):'Ch '+(i+1)}</label>`+
    `<input type="number" class="stepped" id="mx${i}" min="10" max="100" step="5" inputmode="numeric" value="${m}"></div>`).join('');
  for(let i=0;i<s.count;i++){ $('mx'+i).addEventListener('input',saveMax); $('mx'+i).addEventListener('change',saveMax); }
}
function setAllMax(){
  const v=+$('mxAll').value;
  if(!(v>=10&&v<=100)){ $('maxNote').textContent='Use 10 to 100.'; return; }
  for(let i=0;i<saved.count;i++) $('mx'+i).value=v;
  saveMax();
}
let maxT=null;
function saveMax(){
  clearTimeout(maxT);
  maxT=setTimeout(async()=>{
    const d={}; for(let i=0;i<saved.count;i++){ const v=$('mx'+i).value; if(v==='') return; d['m'+i]=v; }
    try{ const r=await fetch('/api/settings/limits',{method:'POST',body:new URLSearchParams(d)});
      if(!r.ok){ $('maxNote').textContent=await r.text(); return; }
      (await r.json()).slice(0,saved.count).forEach((m,i)=>{ if(document.activeElement!==$('mx'+i)) $('mx'+i).value=m; });
      $('maxNote').textContent='Saved.'; setTimeout(()=>$('maxNote').textContent='',2500);
    }catch(e){ $('maxNote').textContent='Not saved: no answer from the device.'; }
  },700);
}
async function loadDeck(){ try{ const d=await (await fetch('/api/settings/deck')).json(); $('maxBright').value=d.maxBright; $('corner').value=d.corner; $('sugNames').checked=d.names; showCols(d); }catch(e){} }
// Key colours: shown on the deck while choosing (one request at a time, then the newest), saved when done.
let colDefs=[], colBusy=false, colNext=null;
function showCols(d){
  if(!d.cols) return; colDefs=d.defs;
  if(!$('colRows').children.length){
    const T=['Scenes','Zones','House lights','Command keys'], row='display:grid;grid-template-columns:minmax(0,1fr) 64px 64px 44px;gap:8px;align-items:center;',
      pick=(i,l)=>`<input type="color" id="col${i}" aria-label="${l}" style="width:64px;height:44px;border:0;background:none;padding:0" oninput="sendCol(${i},1)" onchange="sendCol(${i},0)">`;
    $('colRows').innerHTML=`<div class="hint" style="${row}margin:0"><span></span><span style="text-align:center">Inactive</span><span style="text-align:center">Active</span><span></span></div>`+
      T.map((t,i)=>`<div class="status-item" style="${row}"><span>${t}</span>${pick(i,t+', inactive')}${i<3?pick(i+4,t+', active'):'<span></span>'}
        <button class="touch-button secondary" id="colR${i}" title="Reset ${t.toLowerCase()}" aria-label="Reset ${t.toLowerCase()}" style="width:44px;min-width:0;height:44px;min-height:0;padding:0;margin:0;font-size:20px" onclick="resetCols(${i})">&#8634;</button></div>`).join('');
  }
  d.cols.forEach((c,i)=>{ $('col'+i).value=c; });
  const def=i=>i>=d.cols.length||d.cols[i]==colDefs[i];
  for(let i=0;i<4;i++) $('colR'+i).disabled=def(i)&&def(i+4);
  $('colDef').disabled=d.cols.every((c,i)=>def(i));
}
function sendCol(i,live){ postCols({['c'+i]:$('col'+i).value},live); }
function resetCols(row){ const d={}; colDefs.forEach((c,i)=>{ if(row==null||i%4==row) d['c'+i]=c; }); postCols(d,0); }   // one row, or all
async function postCols(d,live){
  if(colBusy){ colNext={d:{...(colNext?colNext.d:{}),...d},live:live&&(!colNext||colNext.live)}; return; }   // one to save stays one to save
  colBusy=true;
  try{ const r=await fetch('/api/settings/deck',{method:'POST',body:new URLSearchParams(live?{...d,live:1}:d)}); if(!r.ok) throw 0;
    const a=await r.json();
    if(!live&&!colNext){ showCols(a); $('deckNote').textContent='Saved.'; setTimeout(()=>$('deckNote').textContent='',2500); }
  }catch(e){ $('deckNote').textContent='Not saved: no answer from the device.'; }
  colBusy=false; if(colNext){ const n=colNext; colNext=null; postCols(n.d,n.live); }
}
async function setSugNames(){
  const c=$('sugNames'), on=c.checked;
  try{ const r=await fetch('/api/settings/deck',{method:'POST',body:new URLSearchParams({names:on?'1':'0'})}); if(!r.ok) throw 0;
    c.checked=(await r.json()).names; $('deckNote').textContent='Saved.'; setTimeout(()=>$('deckNote').textContent='',2500);
  }catch(e){ c.checked=!on; $('deckNote').textContent='Not saved: no answer from the device.'; }
}
let deckT=null;
function saveDeck(){
  clearTimeout(deckT);
  deckT=setTimeout(async()=>{
    if($('maxBright').value===''||$('corner').value==='') return;
    try{ const r=await fetch('/api/settings/deck',{method:'POST',body:new URLSearchParams({maxBright:$('maxBright').value,corner:$('corner').value})});
      const d=await r.json(); $('maxBright').value=d.maxBright; $('corner').value=d.corner; $('deckNote').textContent='Saved.'; setTimeout(()=>$('deckNote').textContent='',2500);
    }catch(e){ $('deckNote').textContent='Not saved: no answer from the device.'; }
  },700);
}
['maxBright','corner'].forEach(id=>{ $(id).addEventListener('change',saveDeck); $(id).addEventListener('input',saveDeck); });
async function loadRecovery(){ try{ $('deckReset').checked=(await (await fetch('/api/settings/recovery')).json()).deckReset; }catch(e){} }
async function setDeckReset(){
  const on=$('deckReset').checked;
  if(on&&!confirm('Anyone at the deck who switches the device off and on while holding Lock + Status could then clear the admin password. Allow it?')){ $('deckReset').checked=false; return; }
  try{ $('deckReset').checked=(await (await fetch('/api/settings/recovery',{method:'POST',body:new URLSearchParams({deckReset:on?'1':'0'})})).json()).deckReset; }catch(e){}
}
// Start-up loads one after another, not all at once: on a board without extra memory
// (the Thing Plus) each open request holds a send buffer, and a page that asks for
// everything together dips free memory far lower than the same requests in a row.
window.wuiPageLoad=(async()=>{ await load(); await hStart(); await loadDeck(); await loadRecovery(); })();   // the shared cards load after it
</script></body></html>)rawliteral";

const char PRESETS_PAGE[] PROGMEM = PAGE_HEAD("Lights - " APP_NAME) R"rawliteral(
<body><div class="container wide">
  <!-- One line of space for messages, so the deck never moves when one shows -->
  <div class="banner-slot">
  <div class="status warn-box" id="outWarn" style="display:none">DMX output is switched off.
    <button class="bn-btn" id="outOnBtn" style="display:none" onclick="outputOn()">Turn on</button><span id="outOnHint"> Ask an admin.</span></div>
  <div class="status console-box" id="conBox" style="display:none">The console is in control; the deck is paused.</div>
  <div class="status held-box" id="heldBox" style="display:none">Console gone: holding its last look.</div>
  <div class="status warn-box" id="lockBox" style="display:none"><span id="lockHint">Locked.</span></div>
  <div class="status pick-box" id="pickBox" style="display:none">Tap the preset to save the faders into. <button class="bn-btn" onclick="pickEnd()">Cancel</button></div>
  <div class="status ghost" id="ghost" aria-hidden="true">&nbsp;</div>
  </div>

  <div class="card deck-card" id="deckCard">
  <div id="list" class="deck"></div>
  </div>

  <div class="card toolbar" id="toolbar">
    <div class="seg modeseg" id="modeSeg">
      <button data-m="live" onclick="setMode('live')">Live</button><button data-m="edit" onclick="setMode('edit')">Edit a key</button>
    </div>
    <div class="tb-row" id="tbLive">
      <button class="touch-button secondary" id="saveToBtn" data-dirty="off" onclick="pickStart()">Save faders to a preset…</button>
    </div>
    <div class="tb-row" id="tbEdit" style="display:none">
      <span class="tb-what" id="edWhat"></span>
      <select id="edPick" onchange="pickEdit()" style="max-width:220px" title="Scenes and zones that aren't on a key are here too"></select>
      <button class="touch-button" id="saveBtn" data-dirty="own" onclick="save()" disabled>Save</button>
      <button class="touch-button secondary" id="revertBtn" onclick="revertEdit()" disabled>Revert</button>
    </div>
    <div class="tb-prev" id="tbPrev" style="display:none">
      <div id="typeBox">
        <div class="seg" id="typeSeg">
          <button data-t="s" onclick="setType('s')">Scene</button><button data-t="z" onclick="setType('z')">Zone</button><button data-t="h" onclick="setType('h')">House light</button>
        </div>
        <p class="hint" id="typeHint"></p>
        <div class="onkey" id="onKeyRow"><label for="onKey">On this key</label><select id="onKey" onchange="pickOnKey()"></select></div>
      </div>
      <div class="status-item" id="prevRow"><span>Preview on stage</span>
        <label class="toggle-switch"><input type="checkbox" id="prev" onchange="setPreview()"><span class="toggle-slider"></span></label></div>
      <p class="hint" id="prevHint">On: the lights (house lights too) follow the preset you're editing, even when you switch presets, until you turn it off. Turning it off or leaving Edit puts them back.</p>
    </div>
    <div class="tb-row" id="tbUndo" style="display:none">
      <button class="touch-button secondary" id="undoBtn" onclick="undoSave()">Undo save</button>
    </div>
    <p class="ed-note" id="edNote"></p>
  </div>

  <div class="card" id="fadersCard">
    <h2 style="color:#2c3e50;border-color:#ecf0f1"><span id="fTitle">Live</span> <span id="dirty" class="dirty" title="Unsaved changes" style="display:none">●</span></h2>
    <p class="hint" id="fHint"></p>
    <div id="faders" class="strips rows"></div>
    <div id="edOpts" style="display:none">
      <div class="opt-grid">
        <div class="row" style="align-items:flex-start;gap:14px">
          <div class="key" id="keyPrev"></div>
          <div class="form-group" style="flex:1">
            <label for="name">Name (shown on the deck key)</label>
            <div style="display:flex;flex-wrap:wrap;gap:8px"><input type="text" id="name" maxlength="24" autocomplete="off" style="flex:1 1 200px;min-width:0">
              <button class="touch-button secondary" id="sugBtn" onclick="suggestName()" title="A name from the lights that are on" style="margin:0">Suggest</button></div>
          </div>
        </div>
        <div class="form-group">
          <label for="fadeT">Fade time (seconds)</label>
          <input type="number" id="fadeT" min="0" max="60" step="0.1" data-bstep="0.5" inputmode="decimal">
          <p class="hint" id="fadeHint"></p>
        </div>
        <div>
          <label class="row" id="opRow" style="justify-content:space-between;cursor:pointer;margin-top:10px">
            <span>Operators can edit this preset</span>
            <input type="checkbox" id="opEdit" onchange="checkDirty()" style="width:28px;height:28px;flex:none">
          </label>
        </div>
        <div>
          <button class="touch-button secondary" onclick="capture()">Copy from stage</button>
          <select id="copyFrom" onchange="copyFrom()" style="margin-top:10px"></select>
        </div>
      </div>
    </div>
    <div class="seg" id="layout" style="margin:16px auto 0;max-width:420px">
      <button data-l="auto">Auto</button><button data-l="rows">Rows</button><button data-l="cols">Columns</button>
    </div>
  </div>
  <div class="card house" id="houseCard" style="display:none">
    <h2 class="hhead"><span>House lights</span><button class="hide-btn" id="hHide" onclick="hToggle()">Hide</button></h2>
    <div class="hbody" id="hbody"><div id="hdim"></div><div class="tiles" id="hTiles"></div></div>
  </div>
  <div class="card house" id="houseEd" style="display:none">
    <h2>House lights in this preset</h2>
    <p class="hint" id="hEdHint"></p>
    <div class="hrows" id="hEdRows"></div>
  </div>
  <div class="card house" id="keyLights" style="display:none">
    <h2>House lights on this key</h2>
    <p class="hint" id="klHint"></p>
    <div class="tiles" id="klTiles"></div>
  </div>
  <div class="card" id="delCard" style="display:none">
    <button class="touch-button danger" id="delBtn" data-dirty="off" onclick="deletePreset()">Delete</button>
    <p class="hint" id="delHint"></p>
  </div>
</div>
<script src="/faders.js?v=)rawliteral" FW_VERSION R"rawliteral("></script>
<script>
const $=id=>document.getElementById(id);
const esc=t=>{const d=document.createElement('div');d.textContent=t;return d.innerHTML;};
async function post(url,data){return fetch(url,{method:'POST',body:new URLSearchParams(data)});}
let data=null, ws=null, mode='live', picking=false;
// The key being edited: {k: key 0-23 (-1: a preset that isn't on one), type: 's'cene, 'z'one, 'h'ouse
// lights or '' (empty), kt/kn/kl: its type, preset and lights as saved, lights:[slots],
// n: the preset (0 = none), orig:{...}, vals:[16], house:[...]}
let ed=null;
const edP=()=>!!(ed&&ed.n&&(ed.type=='s'||ed.type=='z'));     // a preset is being edited
const isZ=()=>!!ed&&ed.type=='z';
const hk=k=>!!(data.hkeys>>k&1);                               // key k is for house lights
const keyOf=n=>data.kmap.findIndex((m,k)=>m==n&&!hk(k));       // where preset n is, -1 = not on a key
const keyName=k=>'row '+((k>>3)+1)+', key '+((k&7)+1);
const lightsOn=k=>(data.hdev||[]).filter(d=>d.key==k+1);
// A new one goes by this until it's saved, not by its number in the store.
const newName=t=>t=='z'?'New Zone':'New Scene';
function edName(){
  if(edP()) return ed.fresh?newName(ed.type):data.presets[ed.n-1].name;
  return ed.type=='h'&&ed.lights.length?ed.lights.map(x=>((data.hdev||[]).find(d=>d.s==x)||{}).name||'').join(' + '):ed.type=='h'?'House light key':'Empty key';
}
let pending={}, snapshot=null, touched=[];
// One set of faders: Live shows the stage, Edit shows the preset being edited.
const strips=Strips($('faders'),$('layout'),(i,v)=>{
  if(mode=='live'){
    // Live: the fader stops at the channel's maximum (Settings), like the output.
    const cap=Math.round(((data.settings.max||[])[i]||100)*2.55);
    if(v>cap){ v=cap; strips.set(i,cap); }
    pending[data.settings.first+i]=v; touched[i]=Date.now(); return;
  }
  // Back where it was saved, as far as the % shown can tell (several DMX values
  // show the same %), or back at the top on a channel saved past full: that's
  // the saved value again, not a change.
  const o0=ed.orig.levels[i];
  if(Math.round(v/2.55)===Math.round(o0/2.55)||(v>=255&&o0>255)){ v=o0; strips.set(i,v); }
  ed.vals[i]=v; checkDirty();
  if($('prev').checked) pending[data.settings.first+i]=v;
});
let built='';
function labels(){ return data.settings.names.slice(0,data.settings.count||16).map((nm,i)=>({ch:data.settings.first+i,name:nm})); }
function lockedOut(){ return data.locked&&data.role!='admin'; }
function canEdit(){ return data.presets.some(s=>s.edit||s.hedit)&&!lockedOut(); }
const offOnly=()=>!!ed&&ed.n==1;   // Off: only its house lights can be edited

// ---- the deck ----
// 8 x 4 keys on two pages, as the deck: each key's role comes with its face
// (data.faces[i] = [text, bg, fg, role, arg]): s preset, c light, h house light,
// m- m+ fade b- b+ lock st pg command keys, '' blank.
const OTHER={'m-':'Lights −','m+':'Lights +','b-':'Deck −','b+':'Deck +','fade':'Fade','lock':'Lock','st':'Status','pg':'Lights ▸',
             'zo':'Zones off','ho':'House off','rv':'Revert','un':'Undo save'};
// Every key shows exactly what the deck shows: the device sends each key's
// text and colours (data.faces), the same ones it draws on the real keys.
function face(i,k){
  const f=data.faces&&data.faces[i];
  if(!f) return {html:esc(OTHER[k]||''),style:''};
  const lines=f[0].replace(/ -(\n|$)/,' −$1').replace(/ \+(\n|$)/,' +$1').replace(/^Lights >$/,'Lights ▸').replace(/^< Presets$/,'◂ Presets').split('\n');
  return {html:esc(lines[0]).replace(/\+(?=\S)/g,'+<wbr>')+(lines.length>1?'<small>'+lines.slice(1).map(esc).join(' ')+'</small>':''),
          style:`background:${f[1]};color:${f[2]};border-color:${f[1]=='#000000'?'#2a2f36':f[1]}`};
}
// Update only the keys that changed, in place. Rebuilding the grid (or swapping
// a key, e.g. "Lights + 100%" -> "max") made Safari jump while a fader moved.
let keyHtml=[];
function setKeys(list){ keyHtml=morph($('list'),list,keyHtml); }
function morph(box,list,keyHtml){
  if(box.children.length!==list.length){ box.innerHTML=list.join(''); return list; }
  // Change the existing element's attributes and text rather than replacing it:
  // Safari scrolls the page when a key element is swapped out.
  const t=document.createElement('template');
  list.forEach((h,i)=>{
    if(h===keyHtml[i]) return;
    const old=box.children[i]; t.innerHTML=h; const nu=t.content.firstElementChild;
    if(old.tagName!==nu.tagName){ old.replaceWith(nu); return; }
    [...old.attributes].forEach(a=>{ if(!nu.hasAttribute(a.name)) old.removeAttribute(a.name); });
    [...nu.attributes].forEach(a=>{ if(old.getAttribute(a.name)!==a.value) old.setAttribute(a.name,a.value); });
    if(old.innerHTML!==nu.innerHTML) old.innerHTML=nu.innerHTML;
  });
  return list;
}
function render(){
  const con=data.mode=='console', lo=lockedOut();
  $('outWarn').style.display=data.forced&&!con?'block':'none';
  $('conBox').style.display=con?'block':'none';
  $('heldBox').style.display=data.held&&!con?'block':'none';
  $('lockBox').style.display=data.locked&&!con?'block':'none';
  $('lockHint').textContent=data.role=='admin'?'Locked for operators. Tap Lock to unlock.':'Locked. Hold Lock on the deck 2 s to unlock.';
  $('pickBox').style.display=picking?'block':'none';
  // Nothing to say: an invisible banner of the same height holds the space, so nothing moves.
  $('ghost').style.display=['outWarn','conBox','heldBox','lockBox','pickBox'].some(id=>$(id).style.display=='block')?'none':'block';
  $('outOnBtn').style.display=data.role=='admin'?'':'none';
  $('outOnHint').style.display=data.role=='admin'?'none':'';
  // In Edit mode (or while picking where to save) the preset keys choose a preset instead of recalling it.
  const choosing=mode=='edit'||picking;
  $('list').className='deck'+(choosing?' editing':'')+(con&&!choosing?' console':'');
  $('deckCard').classList.toggle('edit-mode',choosing);
  setKeys((data.faces||[]).map((f,i)=>{
    const k=f[3], arg=f[4], fc=face(i,k);
    if(lo&&(k=='s'||k=='c'||k=='h'||k=='m-'||k=='m+'||k=='fade'||k=='zo'||k=='ho'||k=='rv'||k=='un'))
      fc.style=(k=='s'||k=='c'||k=='h')?'background:#101010;color:#5a5a5a;border-color:#2a2f36':'background:#1f2a38;color:#4a4f57;border-color:#1f2a38';
    if(k=='s'){
      const s=data.presets[arg-1];
      const ok=picking?s.edit:(s.edit||s.hedit);
      const cls=['dkey',choosing?(ok?'can':'no')+(f[2]=='#000000'?' lit':''):'',mode=='edit'&&ed&&ed.k==i?'cur':''].join(' ');
      const title=choosing?(ok?(picking?'Save here':s.edit?'Edit':'House lights only'):s.n==1?'Fixed':'Admin only'):s.zone?'Add or take out':'Play';
      return `<button class="${cls}" style="${fc.style}" onclick="keyTap(${s.n},${i})" onpointerdown="keyDown(${s.n})" onpointerup="keyUp()" onpointerleave="keyUp()" oncontextmenu="return false" title="${title}">${esc(s.name)}</button>`;
    }
    if(k=='c') return `<button class="dkey light" style="${fc.style}" onclick="fnKey('k=${arg}')" title="On or off">${fc.html}</button>`;
    // Edit: the admin can change any key of rows 1-3 (on page 2 only row 3 is the same as on page 1).
    if(mode=='edit'&&!picking&&(k=='h'||!k)&&data.role=='admin'&&(i<16?!data.page:i<24))
      return `<button class="dkey light can${f[2]=='#000000'?' lit':''}${ed&&ed.k==i?' cur':''}" style="${fc.style}" onclick="chooseKey(${i})" title="Edit">${fc.html}</button>`;
    if(k=='h') return f[0]?`<button class="dkey light${f[5]?' pinned':''}" style="${fc.style}" onclick="houseKey(${arg})" onpointerdown="houseDown(${arg})" onpointerup="keyUp()" onpointerleave="keyUp()" oncontextmenu="return false" title="${f[5]?'On or off. Pinned: presets leave it alone. Hold to unpin':'On or off. Hold to pin it: presets then leave it alone'}">${fc.html}</button>`
                          :`<button class="dkey other" disabled></button>`;
    if(k=='pg') return `<button class="dkey fn page" style="${fc.style}" onclick="pageKey()" title="Other deck page">${fc.html}</button>`;
    if(k=='m-'||k=='m+') return `<button class="dkey fn" style="${fc.style}" onclick="fnKey('m=${k=='m+'?1:-1}')">${fc.html}</button>`;
    if(k=='b-'||k=='b+'){
      if(!data.dk||!data.dk.on) return `<button class="dkey other" disabled title="No deck connected">${OTHER[k]}</button>`;
      return `<button class="dkey fn" style="${fc.style}" onclick="deckKey('b=${k=='b+'?1:-1}')">${fc.html}</button>`;
    }
    if(k=='fade') return `<button class="dkey fn" style="${fc.style}" onclick="fnKey('f=1')" title="${data.fmode}">${fc.html}</button>`;
    if(k=='zo'||k=='rv'||k=='un') return `<button class="dkey fn" style="${fc.style}" onclick="fnKey('${k}=1')" title="${OTHER[k]}">${fc.html}</button>`;
    if(k=='ho') return `<button class="dkey fn" style="${fc.style}" onclick="houseOff()" title="Every house light off">${fc.html}</button>`;
    if(k=='lock'){
      if(data.role=='admin') return `<button class="dkey fn" style="${fc.style}" onclick="lockKey()" title="${data.locked?'Unlock':'Lock'}">${fc.html}</button>`;
      return `<button class="dkey other" style="${fc.style}" disabled title="Hold Lock on the deck for 2 s">${fc.html}</button>`;
    }
    if(!k) return `<button class="dkey other" disabled></button>`;
    return `<button class="dkey other" style="${fc.style}" disabled>${fc.html}</button>`;
  }));
  renderTools(); renderFaders(); renderHouse();
}
// Long-press (0.5 s) a preset in Live: add it to what's playing, or take it out
// (combining presets; the deck does it by holding one key and tapping others).
let lpTimer=null, lpDone=false;
function keyDown(n){
  lpDone=false; clearTimeout(lpTimer);
  if(picking||mode=='edit'||n<2||data.mode=='console'||lockedOut()) return;
  lpTimer=setTimeout(()=>{ lpDone=true; if(ws&&ws.readyState===1) ws.send('c='+n); if(navigator.vibrate) navigator.vibrate(25); },500);
}
function keyUp(){ clearTimeout(lpTimer); }
function keyTap(n,i){
  if(lpDone){ lpDone=false; return; }          // that was a long-press
  const s=data.presets[n-1];
  if(picking){ if(s.edit) saveInto(n); return; }
  if(mode=='edit'){ if(s.edit||s.hedit) chooseKey(i); return; }
  if(data.mode=='console'||lockedOut()) return;
  if(s.zone){ if(ws&&ws.readyState===1) ws.send('c='+n); return; }   // a zone: add it to what's playing, or take it out
  recall(n);
}
async function outputOn(){ const r=await post('/api/dmx/output',{on:'1'}); if(r.ok){ data.forced=false; render(); } }
function blinkKeys(){                    // hand-back from the console: the deck goes dark and back
  const n=data.settings.blinks, el=$('list');
  if(!n) return;
  let i=0; const step=()=>{ el.style.opacity=i%2==0?'0.08':''; if(++i<n*2) setTimeout(step,200); }; step();
}
// While choosing a preset (Edit, or picking where to save) the dimmed keys do nothing;
// More / Back still switches pages.
const choosingNow=()=>mode=='edit'||picking;
function pageKey(){ if(ws&&ws.readyState===1) ws.send('p=1'); }
// Held 2 s (as on the deck): pin the house light, or unpin it.
function houseDown(i){
  lpDone=false; clearTimeout(lpTimer);
  if(choosingNow()||lockedOut()) return;
  lpTimer=setTimeout(()=>{ lpDone=true; if(ws&&ws.readyState===1) ws.send('y='+i); if(navigator.vibrate) navigator.vibrate(25); },2000);
}
function houseKey(i){ if(lpDone){ lpDone=false; return; } if(choosingNow()||lockedOut()) return; if(ws&&ws.readyState===1) ws.send('x='+i); }
function houseOff(){ if(choosingNow()||lockedOut()) return; if(ws&&ws.readyState===1) ws.send('ho=1'); }
function deckKey(cmd){ if(choosingNow()) return; if(ws&&ws.readyState===1) ws.send(cmd); }
function fnKey(cmd){ if(choosingNow()||data.mode=='console'||lockedOut()) return; if(ws&&ws.readyState===1) ws.send(cmd); }
function lockKey(){
  if(choosingNow()) return;
  if(!data.locked&&!confirm('Lock the deck? Presets, Lights −/+ and Fade stop responding on the deck and for operators here, until it is unlocked.')) return;
  if(ws&&ws.readyState===1) ws.send('l='+(data.locked?0:1));
}
async function recall(n){
  if(ws&&ws.readyState===1){ ws.send('r='+n); return; }
  const r=await post('/api/presets/recall',{n}); if(r.ok){ data=keep(await r.json()); render(); }
}
let noteT=null;
function note(t){ $('edNote').textContent=t; clearTimeout(noteT); noteT=setTimeout(()=>$('edNote').textContent='',4000); }

// ---- toolbar: Live / Edit, and saving the faders into a preset ----
function setMode(m){
  if(m==mode) return;
  if(mode=='edit'&&!discardOk()) return;
  if(mode=='edit') stopEdit();
  pickEnd(true);
  mode=m;
  if(m=='edit'&&!ed){ const a=data.presets.find(x=>x.n==data.active&&(x.edit||x.hedit))||data.presets.find(x=>x.edit); if(a) choose(a.n,true); }
  render();
}
function renderTools(){
  const ce=canEdit();
  $('toolbar').style.display=ce?'':'none';
  if(!ce&&mode=='edit'){ mode='live'; stopEdit(); }
  document.querySelectorAll('#modeSeg button').forEach(b=>b.className=b.dataset.m==mode?'on':'');
  $('toolbar').classList.toggle('edit-mode',mode=='edit');
  $('tbLive').style.display=mode=='live'?'':'none';
  $('tbEdit').style.display=mode=='edit'?'':'none';
  $('tbPrev').style.display=mode=='edit'?'':'none';
  $('saveToBtn').textContent=picking?'Pick a preset on the deck…':'Save faders to a preset…';
  // Undo the last save (one level), until the next save.
  const u=data.undo&&data.presets[data.undo-1];
  $('tbUndo').style.display=u&&u.edit&&!picking?'':'none';
  if(u) $('undoBtn').textContent='Undo save of "'+u.name+'"';
  if(ed) $('edWhat').innerHTML='Editing <b>'+esc(edName())+'</b><small>'+(ed.k<0?'Not on a key. To put it on one, tap that key and pick it there.':'On '+keyName(ed.k)+'. Tap another key on the deck, or pick one here.')+'</small>';
  // Every scene and zone, also those that aren't on a key.
  const opts='<option value="">Edit another…</option>'+data.presets.filter(x=>(x.edit||x.hedit)&&(!x.free||keyOf(x.n)>=0))
    .map(x=>`<option value="${x.n}">${esc(x.name)}${x.zone?' (zone)':''}${keyOf(x.n)<0?' · not on a key':''}</option>`).join('');
  if($('edPick').innerHTML!==opts) $('edPick').innerHTML=opts;
  if(ed) renderType();
}
// What the key is: one tap switches the page below to that kind.
function renderType(){
  const adm=data.role=='admin', p=edP();
  $('typeBox').style.display=adm&&ed.n!=1?'':'none';
  document.querySelectorAll('#typeSeg button').forEach(b=>{ b.className=b.dataset.t==ed.type?'on':''; b.disabled=b.dataset.t=='h'&&ed.k<0; b.style.opacity=b.disabled?.4:''; });
  $('typeHint').textContent=ed.type=='s'?'A tap plays it alone.':ed.type=='z'?'A tap adds it to what\'s playing, or takes it out.':ed.type=='h'?'A tap switches the lights chosen below.':'This key is empty. Choose what it\'s for.';
  $('onKeyRow').style.display=p&&ed.k>=0?'':'none';
  $('prevRow').style.display=$('prevHint').style.display=p||ed.n==1?'':'none';
  if(p&&ed.k>=0){
    const cur=data.presets[ed.n-1], nw=freePreset();
    const opt=(x,t)=>`<option value="${x.n}"${x.n==ed.n?' selected':''}>${t}</option>`;
    const o=data.presets.filter(x=>x.n>1&&(x.n==ed.n||!x.free||keyOf(x.n)>=0)).map(x=>{
      const k=keyOf(x.n);
      return opt(x,x.n==ed.n?esc(edName())+(x.zone&&!ed.fresh?' (zone)':''):esc(x.name)+(x.zone?' (zone)':'')+(k<0?' · not on a key':' · swap with '+keyName(k))); }).join('')+
      (nw&&nw!=ed.n&&!(cur.free&&keyOf(ed.n)!=ed.k)?`<option value="${nw}">${newName(ed.type)}</option>`:'');
    if($('onKey').innerHTML!==o) $('onKey').innerHTML=o;
    $('onKey').value=ed.n;
  }
  const del=p&&adm&&ed.n>1&&(!data.presets[ed.n-1].free||keyOf(ed.n)>=0);
  $('delCard').style.display=del?'':'none';
  if(del){ const z=data.presets[ed.n-1].zone?'zone':'scene';
    $('delBtn').textContent='Delete this '+z; $('delHint').textContent='Its key is empty afterwards. To only take it off its key, put something else there: the '+z+' stays saved.'; }
}
function freePreset(){ const x=data.presets.find(x=>x.free&&!data.kmap.includes(x.n)); return x?x.n:0; }
function discardOk(){ return !isDirty()||confirm('Discard your unsaved changes to "'+edName()+'"?'); }
function setType(t){
  if(!ed||t==ed.type) return;
  if(t=='h'){ previewOff(); ed.type='h'; if(!ed.lights.length) ed.lights=lightsOn(ed.k).map(d=>d.s); }   // the ones it had before
  else {
    if(!ed.n){                       // the one that was on this key before, else a new one
      const o=data.presets[data.kmap[ed.k]-1], n=o&&(o.free||o.zone==(t=='z'))?o.n:freePreset();
      if(!n){ note('All '+data.presets.length+' scenes and zones are in use. Delete one first.'); return; }
      loadPreset(n,t);
    }
    if(ed.fresh){
      if($('name').value==newName(ed.type)){ $('name').value=newName(t); updateKey(); }
      ed.orig.name=newName(t); ed.orig.zone=t=='z';
    }
    const was=isZ(); ed.type=t;
    if(was!=isZ()||(isZ()&&ed.house.some(x=>x[0]))) zoneSet();
  }
  render(); fillFaders();
}
function previewOff(){ if($('prev').checked){ $('prev').checked=false; setPreview(); } }
// Another scene or zone for this key; it's put there on Save.
function pickOnKey(){
  const n=+$('onKey').value; if(!n||n==ed.n) return;
  if(presetDirty()&&!confirm('Discard your unsaved changes to "'+edName()+'"?')){ $('onKey').value=ed.n; return; }
  const t=ed.type; loadPreset(n,t); ed.type=data.presets[n-1].free?t:data.presets[n-1].zone?'z':'s';
  if($('prev').checked){ sendLevels(ed.vals); hPreview(); }
  render(); fillFaders();
}
async function deletePreset(){
  const s=data.presets[ed.n-1], k=ed.k, kn=keyOf(s.n);
  if(!confirm('Delete "'+s.name+'"? '+(kn<0?'':'Its key will be empty. ')+'This can\'t be undone.')) return;
  const r=await post('/api/presets/delete',{n:s.n});
  if(!r.ok){ note(await r.text()); return; }
  previewOff(); ed=null; data=keep(await r.json()); openKey(k<0?0:k,k<0?1:0,true); render(); note('"'+s.name+'" is deleted.');
}
function pickEdit(){ const n=+$('edPick').value; $('edPick').value=''; if(n) choose(n); }
function pickStart(){ if(picking){ pickEnd(); return; } picking=true; render(); }
function pickEnd(quiet){ if(!picking) return; picking=false; if(!quiet) render(); }
async function saveInto(n){
  const s=data.presets[n-1];
  if(!confirm('Save the faders into "'+s.name+'"? Its saved levels are replaced; name and fade stay.')) return;
  const d={n,name:s.name,levels:(data.raw||data.stage).join(','),fade:s.fade==null?'':s.fade,stage:'1'};
  if(data.role=='admin') d.op=s.op?'1':'0';
  if(n==data.active) d.activate='1';
  const r=await post('/api/presets/save',d);
  picking=false;
  if(!r.ok){ note(await r.text()); render(); return; }
  data=keep(await r.json()); render(); note('Saved the faders into "'+s.name+'".');
}

// ---- the faders ----
let shown='';
function renderFaders(){
  const key=JSON.stringify(labels());
  if(key!==built){ strips.build(labels()); built=key; shown=''; }
  const what=mode+(ed?ed.k+'/'+ed.n:'');
  if(what!==shown){ shown=what; fillFaders(); }
  const con=data.mode=='console', lo=lockedOut();
  const edit=mode=='edit'&&ed;
  $('fadersCard').classList.toggle('edit-mode',!!edit);
  $('fadersCard').style.display=edit&&!edP()?'none':'';
  if(edit&&!edP()){ checkDirty(); return; }
  $('edOpts').style.display=edit?'':'none';
  if(edit){
    $('fTitle').textContent='Editing: '+edName();
    $('fHint').textContent=offOnly()?'Off keeps every channel at 0: only what it does to the house lights can be changed (below).':
      $('prev').checked?'Preview is on: the lights follow these faders.':'The stage doesn\'t change while you edit. Save keeps the changes; Revert goes back to the saved preset.';
    for(let i=0;i<data.settings.count;i++) strips.lock(i,offOnly());
    [$('name').closest('.row'),$('fadeT').closest('.form-group'),$('copyFrom').parentElement].forEach(x=>x.style.display=offOnly()?'none':'');
    if(offOnly()) $('opRow').style.display='none';
    $('faders').style.display=$('layout').style.display=offOnly()?'none':'';
  } else {
    $('fTitle').textContent='Live';
    $('fHint').textContent=con?'The console is in control: these show what it is sending.':
      lo?'Locked: the faders show the stage but can\'t be moved.':
      data.manual?'Changed by hand since the last preset. Recalling a preset fades over it.':
      'What\'s on stage now. Moving a fader changes the light straight away.';
    for(let i=0;i<data.settings.count;i++) strips.lock(i,con||lo);
    $('faders').style.display=$('layout').style.display='';
  }
  checkDirty();
}
function fillFaders(){
  if(mode=='edit'&&ed) (ed.vals||[]).forEach((v,i)=>strips.set(i,v));
  else showStage(true);
}
function showStage(all){
  if(!data||!data.stage||mode=='edit') return;
  const now=Date.now();
  data.stage.forEach((v,i)=>{ const ch=data.settings.first+i;
    if(all||(strips.held()!==i&&!(ch in pending)&&!(now-(touched[i]||0)<600))) strips.set(i,v); });
}

// ---- editing a preset ----
// Edit preset n, on its key if it has one; or key k (0-23), whatever it's for.
function choose(n,quiet){ openKey(keyOf(n),n,quiet); }
function chooseKey(k){ openKey(k,0); }
function openKey(k,n,quiet){
  if(k>=0) n=hk(k)?0:data.kmap[k];
  if(ed&&ed.k==k&&(k>=0||ed.n==n)) return;
  if(ed&&!quiet&&!discardOk()) return;
  if(!n) previewOff();
  if(ed) stopEdit(true);      // a preview carries on to this preset
  const kl=k>=0&&hk(k)?lightsOn(k).map(d=>d.s):[];
  ed={k,n:0,type:k>=0&&hk(k)?'h':'',kt:k>=0&&hk(k)?'h':n?'p':'',kn:n,kl,lights:kl.slice(),house:[]};
  if(n){ loadPreset(n); ed.type=data.presets[n-1].zone?'z':'s'; }
  pending={};
  if(n&&$('prev').checked){      // Preview on stays on: this preset goes on stage now
    if(!snapshot) snapshot=(data.stage||ed.vals).slice();
    if(!hSnap) hSnap={};
    sendLevels(ed.vals); hPreview();
  }
  if(!quiet) render();
  if(mode=='edit') fillFaders();
}
// Preset n into the editor's fields.
function loadPreset(n,t){
  const s=data.presets[n-1], fresh=!!s.free&&keyOf(n)<0, name=fresh?newName(t):s.name;
  Object.assign(ed,{n,fresh,hkeep:null,orig:{name,fade:s.fade==null?'':String(s.fade),op:s.op,zone:fresh?t=='z':!!s.zone,levels:s.levels.slice(),house:JSON.stringify(s.house||[])},
      vals:s.levels.slice(),house:(s.house||[]).map(x=>x.slice())});
  $('name').value=name; $('sugBtn').style.display=data.names&&n>1?'':'none'; $('fadeT').value=ed.orig.fade;
  $('fadeHint').textContent='Blank = default ('+data.settings.fade.toFixed(1)+' s).';
  $('fadeT').placeholder=data.settings.fade.toFixed(1);
  $('opRow').style.display=data.role=='admin'?'':'none'; $('opEdit').checked=s.op;
  $('copyFrom').innerHTML='<option value="">'+((data.hdev||[]).length?'Copy levels and house lights from…':'Copy levels from…')+'</option>'+
    data.presets.filter(x=>x.n!=n&&!x.free).map(x=>`<option value="${x.n}">${esc(x.name)}</option>`).join('');
  updateKey();
}
// keep: moving to another preset with Preview on (the stage isn't put back yet).
function stopEdit(keep){
  if(!keep){
    if(snapshot) sendLevels(snapshot);  // put the stage back after a preview
    hRestore(); snapshot=null;
  }
  ed=null;
}
// Unsaved = anything differs from the saved preset (moving a fader and back isn't a change).
function presetDirty(){
  if(!edP()&&!offOnly()) return false;
  const o=ed.orig;
  return $('name').value!==o.name || $('fadeT').value!==o.fade ||
    (data.role=='admin'&&$('opEdit').checked!==o.op) || (data.role=='admin'&&ed.n>1&&isZ()!==o.zone) ||
    ed.vals.some((v,i)=>v!==o.levels[i]) ||
    JSON.stringify(ed.house)!==o.house;
}
// The key itself: something else is on it than what's saved.
function keyDirty(){
  if(!ed||ed.k<0||!ed.type) return false;
  if(ed.type=='h') return ed.kt!='h'||ed.lights.slice().sort().join()!==ed.kl.slice().sort().join();
  return ed.kt!='p'||ed.kn!=ed.n;
}
function isDirty(){ return !!ed&&(keyDirty()||presetDirty()); }
// Save and Revert only work when something differs from the saved preset.
function checkDirty(){ const d=isDirty(); $('dirty').style.display=d?'':'none'; $('saveBtn').disabled=!d; $('revertBtn').disabled=!d; }
function updateKey(){ $('keyPrev').textContent=$('name').value||' '; }
$('name').oninput=()=>{ updateKey(); checkDirty(); };
$('fadeT').oninput=checkDirty;
async function suggestName(){
  const e=ed, r=await post('/api/presets/suggest',{n:ed.n,levels:ed.vals.join(','),house:ed.house.map(x=>x[0]+':'+x[1]).join(',')});
  const t=await r.text(); if(ed!==e) return;
  if(!r.ok||!t){ note(r.ok?'No name to suggest: no lights are on in it.':t); return; }
  $('name').value=t; updateKey(); checkDirty();
}
function setLevels(lv){ ed.vals=lv.slice(); fillFaders(); checkDirty(); if($('prev').checked) sendLevels(lv); }
function sendLevels(lv){ lv.forEach((v,i)=>pending[data.settings.first+i]=Math.min(v,255)); }
function capture(){ setLevels(data.raw||data.stage); note('Copied the levels on stage now (brightness included).'); }
function copyFrom(){             // levels and house lights (as that preset has them)
  const n=+$('copyFrom').value; if(!n) return;
  const src=data.presets[n-1];
  if(!isZ()&&src.house&&src.house.length&&(data.hdev||[]).length){ ed.house=src.house.map(x=>x.slice()); renderHouseEd(); hPreview(); }
  setLevels(src.levels); $('copyFrom').value='';
}
function setPreview(){
  if($('prev').checked){
    if(data.forced||data.mode=='console') note('DMX isn\'t being sent right now, so the preview won\'t reach the lights.');
    snapshot=data.stage.slice(); sendLevels(ed.vals);
    hSnap={}; hPreview();
  } else { if(snapshot){ sendLevels(snapshot); snapshot=null; } hRestore(); }
  renderFaders();
}
function revertEdit(){ if(!ed||!isDirty()) return; const k=ed.k, n=ed.n; stopEdit(true); openKey(k,n,true); render(); fillFaders(); note('Back to what was saved.'); }
// A reply without the deck's keys and house lights: they haven't changed.
function keep(d){ return d.kmap?d:{kmap:data.kmap,hkeys:data.hkeys,hdev:data.hdev,hs:data.hs,faces:data.faces,page:data.page,hstep:data.hstep,...d}; }
async function undoSave(){
  const u=data.presets[data.undo-1]; if(!u) return;
  if(ed&&ed.n==u.n&&isDirty()&&!confirm('Discard your unsaved changes to "'+u.name+'" and undo its last save?')) return;
  const r=await post('/api/presets/undo',{});
  if(!r.ok){ note(await r.text()); return; }
  const n=ed&&ed.n, k=ed&&ed.k, st=data.stage; if(ed) stopEdit(true);
  data=await r.json(); data=keep(data); data.stage=data.stage||st; if(k!=null&&k!==false) openKey(k,n,true); render(); note('Undone: "'+data.presets[u.n-1].name+'" is back as it was before its last save.');
}
async function save(){
  if(!ed||!ed.type) return;
  const k=ed.k, n=ed.n, st=data.stage;
  let r;
  if(ed.type=='h') r=await post('/api/deck/keys',{key:k+1,lights:ed.lights.join(',')});
  else {
    const d={n,name:$('name').value,levels:ed.vals.join(','),fade:$('fadeT').value};
    if(ed.house.length) d.house=ed.house.map(x=>x[0]+':'+x[1]).join(',');
    if($('prev').checked) d.activate='1';      // previewed on stage: it becomes the active preset
    if(data.role=='admin') d.op=$('opEdit').checked?'1':'0';
    if(data.role=='admin'&&n>1) d.zone=isZ()?'1':'0';
    if(data.role=='admin'&&keyDirty()) d.key=k+1;
    r=await post('/api/presets/save',d);
  }
  if(!r.ok){ note(await r.text()); return; }
  // Previewed: it's now the active preset on stage, so turning Preview off later
  // leaves it there (nothing to put back); Preview itself stays on.
  const what=ed.type=='h'?'Key saved.':'"'+$('name').value+'" saved.';
  if($('prev').checked){ snapshot=null; hSnap=null; } ed=null;
  data=keep(await r.json()); data.stage=data.stage||st; openKey(k,n,true); render(); note(what);
}

// ---- house lights: network wall dimmers and switches ----
// Dimmers are faders that follow the main faders' rows/columns; switches are tiles.
let hHidden=false; try{ hHidden=localStorage.getItem('houseHidden')=='1'; }catch(e){}
let hDims=[], hBuilt='', hPending={}, hTouched={}, hTileHtml=[], hEdHtml=[];
const hStrips=Strips($('hdim'),null,(i,v)=>{ const d=hDims[i]; if(!d) return; hPending[d.s]=v; hTouched[d.s]=Date.now(); },strips);
strips.onLayout(()=>{ hStrips.apply(); hLayout(); });
function hLayout(){ $('hbody').className='hbody '+(strips.cols()?'hcols':'hrowsl')+(hDims.length?'':' nodim'); }
function hLive(s){ return (data.hs||[]).find(x=>x[0]==s); }
function hToggle(){ hHidden=!hHidden; try{ localStorage.setItem('houseHidden',hHidden?'1':'0'); }catch(e){} renderHouse(); }
function hTap(s,v){ if(ws&&ws.readyState===1) ws.send('h'+s+'='+v); }
function renderHouse(){
  const devs=data.hdev||[], edit=mode=='edit'&&!!ed;
  $('houseCard').style.display=devs.length&&!edit?'':'none';
  $('houseEd').style.display=devs.length&&edit&&(edP()||offOnly())?'':'none';
  if(!edit||!edP()) $('delCard').style.display='none';
  $('keyLights').style.display=edit&&ed.type=='h'?'':'none';
  if(edit&&ed.type=='h') renderKeyLights();
  if(!devs.length) return;
  $('houseCard').classList.toggle('folded',hHidden); $('hHide').textContent=hHidden?'Show':'Hide';
  const key=JSON.stringify(devs);
  if(key!==hBuilt){
    hBuilt=key; hDims=devs.filter(d=>d.type=='dimmer');
    hStrips.build(hDims.map(d=>({ch:'',name:d.name}))); hLayout();
  }
  const lo=lockedOut(), now=Date.now();
  hDims.forEach((d,i)=>{
    const st=hLive(d.s), ol=!!(st&&st[1]);
    hStrips.lock(i,lo||!ol); hStrips.mark(i,'offline',!ol);
    if(hStrips.held()!==i&&!(d.s in hPending)&&!(now-(hTouched[d.s]||0)<1500)) hStrips.set(i,ol&&st[2]?st[3]:0);
  });
  hTileHtml=morph($('hTiles'),devs.filter(d=>d.type!='dimmer').map(d=>{
    const st=hLive(d.s), ol=!!(st&&st[1]), on=ol&&!!st[2];
    return `<button class="tile${!ol?' off-line':on?' on':''}"${!ol||lo?' disabled':''} onclick="hTap(${d.s},${on?0:1})">${esc(d.name)}<small>${!ol?'Offline':on?'On':'Off'}${d.demo?' (demo)':''}</small></button>`;
  }),hTileHtml);
  if(edit&&ed.n) renderHouseEd();
}
// A house light key: which lights it switches.
let klHtml=[];
function renderKeyLights(){
  const devs=data.hdev||[];
  $('klHint').innerHTML=devs.length?'Tap the lights for this key. Several on one key switch together, and a light that\'s on another key moves here. Names, and adding lights: <a href="/settings">Settings</a> &gt; House lights.':
    'No house lights yet, or they\'re turned off: see <a href="/settings">Settings</a> &gt; House lights.';
  klHtml=morph($('klTiles'),devs.map(d=>{
    const on=ed.lights.includes(d.s), k=d.key-1;
    const at=on?(k==ed.k&&ed.kt=='h'?'On this key':k>=0&&hk(k)&&k!=ed.k?'Moves here from '+keyName(k):'On this key'):k>=0&&hk(k)&&k!=ed.k?'On '+keyName(k):'Not on a key';
    return `<button class="tile${on?' on':''}" onclick="klTap(${d.s})">${esc(d.name)}<small>${at}</small></button>`;
  }),klHtml);
}
function klTap(s){ ed.lights=ed.lights.includes(s)?ed.lights.filter(x=>x!=s):[...ed.lights,s]; checkDirty(); render(); }
// Edit a preset: Leave / Off / On (dimmers: Level, with a fader) for each light.
function renderHouseEd(){
  const z=isZ();          // a zone leaves them all alone
  $('hEdHint').textContent=z?'A zone only sets stage lights: it leaves the house lights as they are.':'Leave = recalling this preset doesn\'t touch that light. Lights −/+ also dims the dimmers it turns on.';
  hEdHtml=morph($('hEdRows'),(data.hdev||[]).map(d=>{
    const h=ed.house[d.s]||[0,0], dim=d.type=='dimmer';
    const seg=['Leave','Off',dim?'Level':'On'].map((t,m)=>`<button class="${h[0]==m?'on':''}"${z?' disabled style="opacity:.4;cursor:default"':''} onclick="hSetMode(${d.s},${m})">${t}</button>`).join('');
    const lv=dim&&h[0]==2?`<div class="lvl"><input type="range" min="1" max="255" value="${h[1]||255}" oninput="hSetLevel(${d.s},this.value)"><span class="v" id="hv${d.s}">${Math.round((h[1]||255)/2.55)}</span></div>`:'';
    return `<div class="hrow"><span class="hn">${esc(d.name)}</span><div class="seg">${seg}</div>${lv}</div>`;
  }),hEdHtml);
}
// Changed to a zone: every house light to Leave; back to a scene: as they were.
function zoneSet(){
  if(isZ()){ ed.hkeep=ed.house; ed.house=ed.house.map(()=>[0,0]); }
  else if(ed.hkeep){ ed.house=ed.hkeep; ed.hkeep=null; }
  checkDirty(); renderHouseEd(); hPreview();
}
function hSetMode(s,m){
  const d=(data.hdev||[]).find(x=>x.s==s); if(!d||!ed.house[s]) return;
  ed.house[s]=[m,m==2&&d.type=='dimmer'?(ed.house[s][1]||255):0];
  checkDirty(); renderHouseEd(); hPreview();
}
function hSetLevel(s,v){ ed.house[s][1]=+v; $('hv'+s).textContent=Math.round(v/2.55); checkDirty(); hPreview(); }
// Preview on stage: house lights follow the preset being edited too. hSnap keeps how
// each light was before the preview changed it, to put it back afterwards.
let hSnap=null;
function hPreview(){
  if(!hSnap||!ed||!ed.n||!$('prev').checked) return;
  (data.hdev||[]).forEach(d=>{
    const h=ed.house[d.s]; if(!h) return;
    if(!(d.s in hSnap)){
      if(h[0]==0) return;                     // Leave: not touched
      const st=hLive(d.s); hSnap[d.s]=st&&st[1]&&st[2]?(d.type=='dimmer'?st[3]:1):0;
    }
    hPending[d.s]=h[0]==0?hSnap[d.s]:h[0]==1?0:d.type=='dimmer'?Math.min(h[1]||255,255):1;
  });
}
function hRestore(){ if(hSnap) for(const s in hSnap) hPending[s]=hSnap[s]; hSnap=null; }

// Fader moves go out over the live connection, newest value per channel, every 40 ms.
setInterval(()=>{
  if(!ws||ws.readyState!==1) return;
  for(const ch in pending){ ws.send(ch+'='+pending[ch]); delete pending[ch]; }
},40);
// House dimmers: at most one update per Settings > House lights > Dimmer updates (default 200 ms).
let hLastSend=0;
setInterval(()=>{
  if(!ws||ws.readyState!==1||Date.now()-hLastSend<((data&&data.hstep)||200)) return;
  let sent=false;
  for(const s in hPending){ ws.send('h'+s+'='+hPending[s]); delete hPending[s]; sent=true; }
  if(sent) hLastSend=Date.now();
},50);
async function load(){ try{ data=keep(await (await fetch('/api/presets')).json()); if(ed&&ed.n&&!data.presets[ed.n-1].edit&&!data.presets[ed.n-1].hedit) stopEdit(); render(); }catch(e){} }
function connect(){
  ws=new WebSocket('ws://'+location.host+'/ws');
  ws.onopen=()=>lostContact(false);
  ws.onmessage=e=>{
    let s; try{ s=JSON.parse(e.data); }catch(x){ return; }
    if(!data) return;
    data.stage=s.stage; if(s.raw) data.raw=s.raw; showStage();
    if(s.sv!==data.sv){ data.sv=s.sv; load(); return; }      // a preset or setting was saved somewhere
    const blink=s.hb>data.hb;
    const dk=s.deck&&{on:s.deck.on,br:s.deck.br};
    let re=false;
    if(JSON.stringify(dk)!==JSON.stringify(data.dk)){ data.dk=dk; re=true; }
    if(JSON.stringify(s.faces)!==JSON.stringify(data.faces)){ data.faces=s.faces; re=true; }
    if((s.page||0)!==(data.page||0)){ data.page=s.page||0; re=true; }   // preset page (More / Back)
    if(s.hs&&JSON.stringify(s.hs)!==JSON.stringify(data.hs)){
      const slots=a=>(a||[]).map(x=>x[0]).join();
      if(slots(s.hs)!==(data.hdev||[]).map(d=>d.s).join()){ data.hs=s.hs; load(); return; }   // lights added/removed in Settings
      data.hs=s.hs; re=true;
    }
    if(s.locked!==data.locked||s.manual!==data.manual){ data.locked=s.locked; data.manual=s.manual; re=true; }
    if(s.active!==data.active||s.forced!==data.forced||s.mode!==data.mode||s.held!==data.held||
       s.master!==data.master||s.fmode!==data.fmode||s.hb!==data.hb){
      Object.assign(data,{active:s.active,forced:s.forced,mode:s.mode,held:s.held,master:s.master,fmode:s.fmode,hb:s.hb});
      re=true;
    }
    if(re) render();
    if(blink) blinkKeys();
  };
  ws.onclose=()=>{
    fetch('/api/presets').catch(()=>{}).finally(()=>{ if(ws.readyState!==1) lostContact(true); });
    setTimeout(connect,1500);
  };
}
load().then(connect);
</script></body></html>)rawliteral";
