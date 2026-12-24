// ESP32-DMX-Deck-XL — web pages (Stage 1c)
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Arduino.h>
#include "app_config.h"

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

// Shared <head>; pages use /touch.css and fetch JSON from /api/*
#define PAGE_HEAD(title) \
  "<!DOCTYPE html><html><head><meta charset='UTF-8'>" \
  "<meta name='viewport' content='width=device-width, initial-scale=1.0'>" \
  "<meta name='apple-mobile-web-app-capable' content='yes'><meta name='mobile-web-app-capable' content='yes'>" \
  "<meta name='apple-mobile-web-app-title' content='" APP_NAME "'>" \
  "<link rel='manifest' href='/manifest.json'><link rel='apple-touch-icon' href='/icon-180.png?v=ICONVER0'>" \
  "<link rel='icon' type='image/png' sizes='32x32' href='/tab-32.png'>" \
  "<link rel='icon' type='image/png' sizes='48x48' href='/tab-48.png'>" \
  "<link rel='icon' type='image/png' sizes='192x192' href='/icon-192.png?v=ICONVER0'>" \
  "<title>" title "</title><link rel='stylesheet' href='/touch.css?v=" FW_VERSION "'>" \
  "<link rel='stylesheet' href='/theme.css'>" \
  "<script src='/nav.js?v=" FW_VERSION "' defer></script>" \
  "<script>var quietLost=false;" \
  "function lostContact(on){let b=document.getElementById('lostBanner');if(!on&&!b)return;" \
  "if(!b){b=document.createElement('div');b.id='lostBanner';b.className='status error';" \
  "b.style.cssText='position:sticky;top:0;z-index:9';" \
  "b.textContent='Lost contact with the device. Retrying\u2026';document.body.prepend(b);}" \
  "b.style.display=on&&!quietLost?'block':'none';}" \
  "{const f=window.fetch;window.fetch=async(u,o={})=>{" \
  "if(!o.signal)o={...o,signal:AbortSignal.timeout(6000)};let r;" \
  "try{r=await f(u,o);}catch(e){lostContact(true);throw e;}lostContact(false);" \
  "if(r.status==401&&!location.pathname.startsWith('/login'))" \
  "location.href='/login?next='+encodeURIComponent(location.pathname);return r;};" \
  "document.addEventListener('keydown',e=>{const t=e.target;" \
  "if(e.key!='Enter'||t.tagName!='INPUT'||t.type=='checkbox'||t.type=='file')return;" \
  "const c=t.closest('.card');if(!c)return;e.preventDefault();" \
  "const f=[...c.querySelectorAll('input')].filter(i=>i.type!='checkbox'&&i.type!='file'),n=f.indexOf(t);" \
  "if(n<f.length-1){f[n+1].focus();f[n+1].select();return;}" \
  "const b=c.querySelector('button.touch-button:not(.secondary):not(.danger)');" \
  "if(b&&!b.disabled)b.click();});}" \
  "function steppers(){document.querySelectorAll('input[type=number]:not(.stepped)').forEach(inp=>{" \
  "inp.classList.add('stepped');const w=document.createElement('div');w.className='stepper';" \
  "inp.parentNode.insertBefore(w,inp);const dn=document.createElement('button'),up=document.createElement('button');" \
  "dn.type=up.type='button';dn.textContent='\u2212';up.textContent='+';w.append(dn,inp,up);" \
  "const step=d=>{const s=parseFloat(inp.dataset.bstep||inp.step)||1,mn=inp.min===''?-1e9:+inp.min,mx=inp.max===''?1e9:+inp.max;" \
  "let v=inp.value===''?(parseFloat(inp.placeholder)||0):parseFloat(inp.value);" \
  "v=Math.min(mx,Math.max(mn,Math.round((v+d*s)/s)*s));inp.value=+v.toFixed(3);" \
  "inp.dispatchEvent(new Event('input',{bubbles:true}));};" \
  "[[dn,-1],[up,1]].forEach(([b,d])=>{let t=null,on=false,rep=false,x0=0,y0=0;const stop=()=>{on=false;clearTimeout(t);clearInterval(t);t=null;};" \
  "b.onpointerdown=e=>{if(e.pointerType=='mouse')e.preventDefault();x0=e.clientX;y0=e.clientY;on=true;rep=false;" \
  "t=setTimeout(()=>{if(!on)return;rep=true;step(d);t=setInterval(()=>step(d),80);},500);};" \
  "b.onpointermove=e=>{if(on&&Math.hypot(e.clientX-x0,e.clientY-y0)>10)stop();};" \
  "b.onpointerup=()=>{if(on&&!rep)step(d);stop();};" \
  "b.onpointerleave=b.onpointercancel=stop;});});}" \
  "document.addEventListener('DOMContentLoaded',steppers);" \
  "try{history.scrollRestoration='manual';}catch(e){}" \
  "addEventListener('pagehide',()=>{try{sessionStorage.setItem('y:'+location.pathname,scrollY);}catch(e){}});" \
  "addEventListener('load',()=>{let y=0,nav=performance.getEntriesByType('navigation')[0];" \
  "try{y=+sessionStorage.getItem('y:'+location.pathname)||0;}catch(e){}" \
  "if(!y||!nav||nav.type!=='back_forward')return;let n=0;" \
  "const f=()=>{if(document.documentElement.scrollHeight-innerHeight>=y||n++>90){scrollTo(0,y);return;}requestAnimationFrame(f);};f();});" \
  "function sigHtml(r){if(!r)return '—';" \
  "const L=r>=-55?['Excellent','#27ae60']:r>=-67?['Good','#7cb342']:r>=-75?['Weak','#f39c12']:['Poor','#e74c3c'];" \
  "const w=Math.max(5,Math.min(100,(r+90)*2));" \
  "return '<span class=\"sig\"><span class=\"sigbar\"><i style=\"width:'+w+'%;background:'+L[1]+'\"></i></span>'+L[0]+' · '+r+' dBm</span>';}" \
  "</script></head>"

const char NETWORK_PAGE[] PROGMEM = PAGE_HEAD("Network - " APP_NAME) R"rawliteral(
<body><div class="container">
  <div id="msg" class="status"></div>

  <div class="card">
    <div class="tiles">
      <div class="status-item"><span>Status</span><span id="mode">…</span></div>
      <div class="status-item"><span>Saved network</span><span id="saved">…</span></div>
      <div class="status-item"><span>Signal</span><span id="rssi">…</span></div>
      <div class="status-item"><span>Access point</span><span id="ap">…</span></div>
      <div class="status-item"><span>Address</span><span id="addr">…</span></div>
    </div>
    <button class="touch-button secondary" id="pinBtn" onclick="navSetPin(!navPinned())">Pin to top of every page</button>
    <p class="hint">Keeps the Wi-Fi name, signal and address under the tabs on every page. Only on this browser.</p>
  </div>

  <div class="card-cols">
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Join a network</h2>
    <button class="touch-button secondary" id="scanBtn" onclick="scan()">Scan for networks</button>
    <ul class="net-list" id="nets"></ul>
    <div class="form-group">
      <label for="ssid">Network name (SSID)</label>
      <input type="text" id="ssid" autocapitalize="none" autocorrect="off" maxlength="32">
    </div>
    <div class="form-group">
      <label for="pass">Password</label>
      <div class="row">
        <input type="password" id="pass" maxlength="63">
        <button class="touch-button secondary" style="min-height:52px;padding:10px 16px"
                onclick="togglePw()" id="pwBtn">Show</button>
      </div>
      <p class="hint">Leave blank to keep the saved password for the same network.</p>
    </div>
    <button class="touch-button" onclick="join()">Save &amp; connect</button>
  </div>

  <div class="col">
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Device name</h2>
    <div class="form-group">
      <label for="host">Name on the network</label>
      <div class="row"><input type="text" id="host" autocapitalize="none" maxlength="32"><span>.local</span></div>
      <p class="hint">Letters, numbers and dashes.</p>
    </div>
    <button class="touch-button" onclick="saveHost()">Save name</button>
  </div>

  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Saved network</h2>
    <button class="touch-button danger" onclick="forget()">Forget saved network</button>
    <p class="hint">The device will start its setup hotspot.</p>
  </div>
  </div>
  </div>
</div>
<script>
document.addEventListener('pinchange',()=>{ const b=document.getElementById('pinBtn'); if(b) b.textContent=navPinned()?'Unpin from the top':'Pin to top of every page'; });
const $=id=>document.getElementById(id);
let joining=null;
function addrLinks(s){
  if(!s.linked && s.mode=='hotspot') return '<a class="addr" href="http://'+s.ip+'/">'+s.ip+'</a>';
  return '<a class="addr" href="http://'+s.host+'.local/">'+s.host+'.local</a>'+
         '<a class="addr" href="http://'+s.ip+'/">'+s.ip+'</a>';
}
function badgeFor(s){
  if(s.mode=='connected') return '<span class="badge ok">Connected</span>';
  if(s.mode=='hotspot' && s.linked) return '<span class="badge ok">Joined '+esc(s.ssid)+'</span>';
  if(s.mode=='hotspot') return '<span class="badge ap">Setup hotspot</span>';
  return '<span class="badge warn">Connecting…</span>';
}
function esc(t){const d=document.createElement('div');d.textContent=t;return d.innerHTML;}

function msg(t,ok){const m=$('msg');m.textContent=t;m.className='status '+(ok?'success':'error');m.style.display='block';
  window.scrollTo(0,0);}
function togglePw(){const p=$('pass');p.type=p.type=='password'?'text':'password';$('pwBtn').textContent=p.type=='password'?'Show':'Hide';}
async function post(url,data){
  const r=await fetch(url,{method:'POST',body:new URLSearchParams(data)});
  return {ok:r.ok,text:await r.text()};
}
async function load(){
  try{
    const s=await (await fetch('/api/status')).json();
    $('mode').innerHTML=badgeFor(s);
    $('saved').textContent=s.ssid||'none';
    $('rssi').innerHTML=s.linked?sigHtml(s.rssi):'—';
    $('ap').textContent=s.bssid?s.bssid+' · channel '+s.channel:'—';
    $('addr').innerHTML=addrLinks(s);
    if(joining && s.linked && s.ssid==joining && s.mode=='hotspot'){
      const m=$('msg');m.className='status success';m.style.display='block';
      m.innerHTML='Joined "'+esc(s.ssid)+'". '+
        (s.closesIn>0?'This hotspot closes in '+s.closesIn+' s and your phone will return to your normal Wi-Fi. ':'')+
        'Then open <a href="http://'+s.host+'.local/">'+s.host+'.local</a> '+
        '(or <a href="http://'+s.ip+'/">'+s.ip+'</a> once you\'re back on "'+esc(s.ssid)+'").';
    } else if(joining && s.mode=='connected'){ joining=null; }
    if(!$('host').value)$('host').value=s.host;
    if(!$('ssid').value&&s.ssid)$('ssid').value=s.ssid;
  }catch(e){}
}
async function scan(){
  $('scanBtn').disabled=true;$('scanBtn').textContent='Scanning…';$('nets').innerHTML='';
  for(let i=0;i<20;i++){
    const r=await (await fetch('/api/scan')).json();
    if(r.error){ msg(r.error,false); break; }
    if(i==19) msg('The scan took too long. Try again.',false);
    if(r.networks){
      r.networks.sort((a,b)=>b.rssi-a.rssi);
      $('nets').innerHTML=r.networks.map(n=>
        `<li data-ssid="${esc(n.ssid)}"><span>${esc(n.ssid)}${n.open?'':' 🔒'}${n.aps>1?` <small>(${n.aps} access points, best on ch ${n.ch})</small>`:` <small>(ch ${n.ch})</small>`}</span><span class="rssi">${sigHtml(n.rssi)}</span></li>`).join('')
        ||'<li>No networks found</li>';
      document.querySelectorAll('#nets li[data-ssid]').forEach(li=>li.onclick=()=>{
        $('ssid').value=li.dataset.ssid;$('pass').value='';$('pass').focus();});
      break;
    }
    await new Promise(r=>setTimeout(r,700));
  }
  $('scanBtn').disabled=false;$('scanBtn').textContent='Scan for networks';
}
async function join(){
  const ssid=$('ssid').value.trim();
  if(!ssid){msg('Enter or pick a network name first.',false);return;}
  const r=await post('/api/wifi',{ssid,pass:$('pass').value});
  if(r.ok){joining=ssid;msg('Saved. Joining "'+ssid+'"… the address will appear here once it connects.',true);}
  else msg(r.text,false);
}
async function saveHost(){
  const name=$('host').value.trim().toLowerCase();
  const r=await post('/api/hostname',{name});
  if(!r.ok){msg(r.text,false);return;}
  // If this page was opened by its .local name, follow the device to its new
  // name. Sign-ins belong to an address, so the new name asks for sign-in again.
  if(location.hostname.endsWith('.local') && location.hostname!==name+'.local'){
    msg('Saved. Moving to http://'+name+'.local … you\'ll need to sign in again there.',true);
    setTimeout(()=>{location.href='http://'+name+'.local/';},2500);
  } else {
    msg('Saved. The device is now '+name+'.local',true);
    load();
  }
}
async function forget(){
  if(!confirm('Forget the saved network and start the setup hotspot?'))return;
  const r=await post('/api/forget',{});
  msg(r.ok?'Forgotten. Connect to the )rawliteral" APP_HOTSPOT_PREFIX R"rawliteral(… hotspot to set it up again.':r.text,r.ok);
}
load(); setInterval(load,2000);
</script></body></html>)rawliteral";


const char FIRMWARE_PAGE[] PROGMEM = PAGE_HEAD("Update / Backup - " APP_NAME) R"rawliteral(
<body><div class="container">
  <div id="msg" class="status"></div>

  <div class="card">
    <div class="tiles">
      <div class="status-item"><span>Running</span><span id="ver">…</span></div>
      <div class="status-item"><span>Built</span><span id="built">…</span></div>
      <div class="status-item"><span>Board</span><span id="chip">…</span></div>
      <div class="status-item"><span>State</span><span id="state">…</span></div>
    </div>
  </div>

  <div class="card-cols">
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Install an update</h2>
    <div class="form-group">
      <label>Firmware file (.bin)</label>
      <input type="file" id="file" accept=".bin,application/octet-stream" style="display:none"
             onchange="$('fileName').textContent=this.files[0]?this.files[0].name:'No file chosen'">
      <button class="touch-button secondary" style="display:flex;width:fit-content;margin:0 auto" onclick="$('file').click()">
        <svg width="22" height="22" viewBox="0 0 24 24" fill="white" style="margin-right:8px">
          <path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8l-6-6m4 18H6V4h7v5h5v11Z"/></svg>Choose file</button>
      <p class="file-name" id="fileName">No file chosen</p>
      <p class="hint">Use the <b>-ota.bin</b> file. The -usb.bin file is for USB flashing only.</p>
    </div>
    <div class="progress" id="progWrap" style="display:none"><div class="bar" id="bar"></div></div>
    <p class="hint" id="progText"></p>
    <button class="touch-button" id="upBtn" onclick="upload()">Upload &amp; install</button>
  </div>

  <div class="card" id="slotCard" style="display:none">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Previous version</h2>
    <div class="status-item"><span>Stored version</span><span id="otherVer">…</span></div>
    <button class="touch-button secondary" id="rbBtn" onclick="rollback()">Switch back</button>
    <p class="hint" id="rbHint">Restarts into the previous firmware. Your settings are kept.</p>
  </div>
  </div>
  <div class="card" id="backup">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Backup &amp; restore</h2>
    <p class="hint">One file with the presets, channel names, fade, console and appearance settings. Keep it somewhere safe; restoring it brings them back, on this device or a replacement.</p>
    <label class="row" style="justify-content:space-between;cursor:pointer;margin:10px 0">
      <span>Include Wi-Fi, device name and sign-in passwords</span>
      <input type="checkbox" id="bkSecrets" style="width:28px;height:28px;flex:none">
    </label>
    <p class="hint">Passwords are stored scrambled (never readable), but the Wi-Fi password is in plain text: treat that file like a password.</p>
    <div class="btn-row" style="margin-top:10px">
      <button class="touch-button" onclick="downloadBackup()">Download</button>
      <button class="touch-button secondary" onclick="$('rsFile').click()">Restore…</button>
    </div>
    <input type="file" id="rsFile" accept=".json,application/json" style="display:none" onchange="restoreFile(this.files[0]);this.value=''">
    <p class="ed-note" id="rsNote"></p>
  </div>
</div>
<script src="/restore.js?v=)rawliteral" FW_VERSION R"rawliteral("></script>
<script>
const $=id=>document.getElementById(id);
function msg(t,ok){const m=$('msg');m.textContent=t;m.className='status '+(ok?'success':'error');m.style.display='block';window.scrollTo(0,0);}
let info=null, busy=false;
async function load(){
  try{
    const f=await (await fetch('/api/fw',{cache:'no-store'})).json();
    render(f);
    return f;
  }catch(e){return null;}
}
function render(f){
    info=f;
    $('ver').textContent=f.version; $('built').textContent=f.built; $('chip').textContent=f.chip;
    $('state').innerHTML=f.pendingVerify?'<span class="badge warn" title="The new firmware is checking it runs properly; if it doesn\'t, the previous version comes back">Confirming…</span>':'<span class="badge ok">Confirmed</span>';
    const o=f.other;
    if(o&&o.hasImage){
      $('slotCard').style.display='block';
      const bad=o.state=='invalid'||o.state=='aborted';
      $('otherVer').innerHTML=(o.version||'unknown')+(bad?' <span class="badge warn">not confirmed</span>':'');
      $('rbBtn').style.display=bad?'none':'';
      $('rbBtn').textContent='Switch back to '+(o.version||'previous');
      $('rbHint').textContent=bad?'That version was never confirmed (it crashed, hung, or was switched away from within 30 s). Upload it again to use it.':
        'Restarts into the previous firmware. Your settings are kept.';
    } else $('slotCard').style.display='none';
}
function done(text,ok){
  msg(text,ok); busy=false; quietLost=false;
  $('progWrap').style.display='none'; $('progText').textContent=''; $('upBtn').disabled=false; load();
}
// Follow an update or switch-back through the restart and, for a new
// install, through the 30 s confirmation (or the automatic rollback).
// Compares firmware slots, not version names, so re-installing the same
// version (or a build with an unchanged name) is followed correctly.
function follow(prevVer,prevSlot){
  busy=true; quietLost=true;
  const t0=Date.now(); let wentDown=false, phase='restart', newVer=null;
  const tick=async()=>{
    const secs=Math.round((Date.now()-t0)/1000);
    let f=null;
    try{const r=await fetch('/api/fw',{cache:'no-store'}); if(r.ok) f=await r.json();}catch(e){}
    if(!f) wentDown=true;
    if(phase=='restart'){
      $('progText').textContent='Restarting… '+secs+' s';
      if(f && (wentDown||secs>8)){
        if(f.running.label===prevSlot){ done('Still running '+prevVer+'. The new firmware did not start and was rolled back.',false); return; }
        newVer=f.version; render(f);
        if(!f.pendingVerify){ done('Now running '+newVer+'.',true); return; }
        phase='confirm';
      }
    } else {
      $('progText').textContent='Started '+newVer+', confirming it runs properly… '+secs+' s';
      if(f) render(f);
      if(f && f.running.label===prevSlot){ done(newVer+' failed to start and was rolled back to '+prevVer+'.',false); return; }
      if(f && !f.pendingVerify){ done(newVer+' installed and confirmed.',true); return; }
    }
    if(secs>150){ done('The device hasn\'t settled after 150 s. Check its power and Wi-Fi, then reload this page.',false); return; }
    setTimeout(tick,1500);
  };
  setTimeout(tick,2500);
}
async function upload(){
  const f=$('file').files[0];
  if(!f){msg('Choose a .bin file first.',false);return;}
  if(/(\.merged|-usb)\.bin$/i.test(f.name)){msg('That\'s the USB image (-usb.bin). Choose the -ota.bin file.',false);return;}
  if(info && info.other && info.other.size && f.size>info.other.size){
    msg('File is too big for this board ('+Math.round(f.size/1024)+' KB; the limit is '+Math.round(info.other.size/1024)+' KB).',false);return;}
  const first=new Uint8Array(await f.slice(0,1).arrayBuffer());
  if(first[0]!==0xE9){msg('This isn\'t ESP32 firmware.',false);return;}
  const fd=new FormData(); fd.append('firmware',f,f.name);
  const x=new XMLHttpRequest();
  x.open('POST','/api/fw/upload');
  $('upBtn').disabled=true; busy=true; $('progWrap').style.display='block'; $('bar').style.width='0%';
  $('msg').style.display='none';
  x.upload.onprogress=e=>{ if(e.lengthComputable){const p=Math.round(e.loaded*100/e.total);
    $('bar').style.width=p+'%'; $('progText').textContent='Uploading… '+p+'%';}};
  x.onload=()=>{
    if(x.status==200){ $('bar').style.width='100%'; follow(info.version,info.running.label); }
    else done(x.responseText||('Upload failed ('+x.status+')'),false);
  };
  x.onerror=()=>done('Upload interrupted. Check the Wi-Fi connection and try again.',false);
  x.send(fd);
}
async function rollback(){
  if(!confirm('Restart into the previous firmware?'))return;
  const prev=info.version, prevSlot=info.running.label;
  const r=await fetch('/api/fw/rollback',{method:'POST'});
  if(r.ok){ $('upBtn').disabled=true; $('progWrap').style.display='none'; follow(prev,prevSlot); } else msg(await r.text(),false);
}
load(); setInterval(()=>{ if(!busy) load(); },5000);
async function post(url,data){const r=await fetch(url,{method:'POST',body:new URLSearchParams(data)});return {ok:r.ok,text:await r.text()};}
// ---- backup / restore ----
function downloadBackup(){ location.href='/api/backup'+($('bkSecrets').checked?'?secrets=1':''); }
function restoreFile(f){ restoreBackup(f,{msg,note:t=>$('rsNote').textContent=t}); }
</script></body></html>)rawliteral";


const char SETUP_PAGE[] PROGMEM = PAGE_HEAD("Setup - " APP_NAME) R"rawliteral(
<body><div class="container">
  <h1>Welcome</h1>
  <div id="msg" class="status"></div>
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Create the admin password</h2>
    <p class="hint">The admin manages Wi-Fi, firmware and who can sign in. Keep this password somewhere safe.</p>
    <div class="form-group">
      <label for="pw">Admin password (at least 8 characters)</label>
      <input type="password" id="pw" maxlength="64" autocomplete="new-password">
    </div>
    <div class="form-group">
      <label for="pw2">Type it again</label>
      <input type="password" id="pw2" maxlength="64" autocomplete="new-password">
    </div>
    <button class="touch-button" id="go" onclick="create()">Create &amp; continue</button>
  </div>
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Replacing a device?</h2>
    <p class="hint">Restore a backup file instead. If the backup includes the passwords, they become this device's passwords: no need to create one above. If it doesn't, fill in a new admin password above first.</p>
    <button class="touch-button secondary" onclick="$('rsFile').click()">Restore a backup…</button>
    <input type="file" id="rsFile" accept=".json,application/json" style="display:none" onchange="restore(this.files[0]);this.value=''">
    <p class="ed-note" id="rsNote"></p>
  </div>
  <div class="info"><p>Keep it safe. A forgotten admin password means re-flashing the device over USB and restoring a backup, unless an admin allows a reset from the deck (Settings &gt; Stream Deck).</p></div>
</div>
<script>
const $=id=>document.getElementById(id);
function msg(t,ok){const m=$('msg');m.textContent=t;m.className='status '+(ok?'success':'error');m.style.display='block';window.scrollTo(0,0);}
async function create(){
  const pw=$('pw').value;
  if(pw.length<8){msg('Use at least 8 characters.',false);return;}
  if(pw!==$('pw2').value){msg('The two passwords don\'t match.',false);return;}
  $('go').disabled=true; msg('Saving…',true);
  let r;
  try{ r=await fetch('/api/setup',{method:'POST',body:new URLSearchParams({pw}),signal:AbortSignal.timeout(10000)}); }
  catch(e){ $('go').disabled=false; msg('Lost contact with the device. If it restarted with its setup hotspot, join ")rawliteral" APP_HOTSPOT_PREFIX R"rawliteral(…" and open http://192.168.4.1/',false); return; }
  if(!r.ok){$('go').disabled=false;msg(await r.text(),false);return;}
  next();
}
async function next(){
  let s=null; try{s=await (await fetch('/api/status')).json();}catch(e){}
  location.href=(s&&!s.ssid)?'/network':'/';
}
function newPw(){
  const pw=$('pw').value;
  if(pw.length<8 || pw!==$('pw2').value) return null;
  return pw;
}
async function restore(f){
  const ok=await restoreBackup(f,{msg,note:t=>$('rsNote').textContent=t,firstRun:true,setupPw:newPw});
  if(ok){ $('go').disabled=true; if(!/Wi-Fi/.test($('msg').textContent)) setTimeout(next,2500); }
}
</script>
<script src="/restore.js?v=)rawliteral" FW_VERSION R"rawliteral("></script></body></html>)rawliteral";


const char LOGIN_PAGE[] PROGMEM = PAGE_HEAD("Sign in - " APP_NAME) R"rawliteral(
<body><div class="container">
  )rawliteral" "<h1>" APP_NAME "</h1>" R"rawliteral(
  <div id="msg" class="status"></div>
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Sign in</h2>
    <div class="form-group">
      <label for="pw">Password</label>
      <input type="password" id="pw" maxlength="64" autocomplete="current-password">
      <p class="hint">Admin or operator password.</p>
    </div>
    <button class="touch-button" id="go" onclick="login()">Sign in</button>
  </div>
  <div class="card" id="apprCard">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">No password?</h2>
    <p class="hint" id="apprHint">Ask at the booth: press this, then press the flashing <b>Auth sign-in</b> key on the deck within 20 seconds. Signs this device in as operator.</p>
    <button class="touch-button secondary" id="apprBtn" onclick="ask()">Ask for approval</button>
  </div>
</div>
<script>
const $=id=>document.getElementById(id);
const q=new URLSearchParams(location.search);
const next=(q.get('next')||'/').startsWith('/')?(q.get('next')||'/'):'/';
function msg(t,ok){const m=$('msg');m.textContent=t;m.className='status '+(ok?'success':'error');m.style.display='block';window.scrollTo(0,0);}
if(q.get('admin')) msg('That page needs the admin password.',false);
const ADMIN_PAGES=['/network','/update','/users','/diagnostics','/settings'];
async function login(){
  $('go').disabled=true;
  const r=await fetch('/api/login',{method:'POST',body:new URLSearchParams({pw:$('pw').value})});
  $('go').disabled=false;
  if(!r.ok){msg(await r.text(),false);$('pw').select();return;}
  const role=r.headers.get('X-Role');
  // Operators go straight to the presets; admins to where they were heading.
  location.href=(role!='admin'&&ADMIN_PAGES.includes(next))?'/':next;
}
let waiting=false;
async function ask(){
  if(waiting)return;
  const r=await fetch('/api/login/approve',{method:'POST'});
  if(!r.ok){msg(await r.text(),false);return;}
  const {id}=await r.json();
  waiting=true; $('apprBtn').disabled=true;
  const t0=Date.now();
  const tick=async()=>{
    const left=20-Math.round((Date.now()-t0)/1000);
    $('apprBtn').textContent='Waiting for Auth sign-in on the deck… '+Math.max(left,0)+' s';
    let st='pending';
    try{st=await (await fetch('/api/login/approve?id='+id,{cache:'no-store'})).text();}catch(e){}
    if(st=='approved'){ location.href=ADMIN_PAGES.includes(next)?'/':next; return; }
    if(st=='expired'||left<=0){
      waiting=false; $('apprBtn').disabled=false; $('apprBtn').textContent='Ask for approval';
      msg('Not approved in time (or another device asked after you). Try again.',false); return;
    }
    setTimeout(tick,1000);
  };
  tick();
}
</script></body></html>)rawliteral";


const char USERS_PAGE[] PROGMEM = PAGE_HEAD("Users - " APP_NAME) R"rawliteral(
<body><div class="container">
  <div id="msg" class="status"></div>

  <div class="card-cols">
  <div class="col">
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">This device</h2>
    <div class="status-item"><span>Signed in as</span><span>Admin</span></div>
    <button class="touch-button secondary" onclick="navSignOut()">Sign out</button>
  </div>


  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Signed-in devices</h2>
    <div class="status-item"><span>Devices signed in</span><span id="sess">…</span></div>
    <button class="touch-button danger" onclick="signOutAll()">Sign out all devices</button>
    <p class="hint">Includes this one. Sign-ins otherwise last 30 days from last use.</p>
  </div>
  </div>
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Operator access</h2>
    <p class="hint">Operators can sign in with approval at the device, or with this password if one is set.</p>
    <div class="status-item"><span>Operator password</span><span id="opState">…</span></div>
    <div class="form-group">
      <label for="op">New operator password (at least 4 characters)</label>
      <input type="password" id="op" maxlength="64" autocomplete="new-password">
    </div>
    <button class="touch-button" onclick="setOp()">Save operator password</button>
    <button class="touch-button secondary" id="opClear" onclick="clearOp()" style="margin-top:10px">Remove operator password</button>
  </div>
  </div>



  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Change admin password</h2>
    <div class="form-group"><label for="cur">Current admin password</label>
      <input type="password" id="cur" maxlength="64" autocomplete="current-password"></div>
    <div class="form-group"><label for="nw">New admin password (at least 8 characters)</label>
      <input type="password" id="nw" maxlength="64" autocomplete="new-password"></div>
    <div class="form-group"><label for="nw2">Type it again</label>
      <input type="password" id="nw2" maxlength="64" autocomplete="new-password"></div>
    <button class="touch-button" onclick="setAdmin()">Change admin password</button>
  </div>
  <div class="info"><p>Forgot the admin password? If <a href="/settings#deckreset" style="color:inherit;text-decoration:underline">Settings &gt; Password reset from the deck</a> allows it, hold <b>Lock</b> and <b>Status</b> on the deck while switching the device on, for about 15 seconds. Otherwise: re-flash over USB and restore a backup.</p></div>
</div>
<script>
const $=id=>document.getElementById(id);
function msg(t,ok){const m=$('msg');m.textContent=t;m.className='status '+(ok?'success':'error');m.style.display='block';window.scrollTo(0,0);}
async function post(url,data){const r=await fetch(url,{method:'POST',body:new URLSearchParams(data)});return {ok:r.ok,text:await r.text()};}
async function load(){
  try{
    const m=await (await fetch('/api/me')).json();
    $('opState').innerHTML=m.operatorPassword?'<span class="badge ok">Set</span>':'<span class="badge warn">None (approval only)</span>';
    $('opClear').style.display=m.operatorPassword?'':'none';
    $('sess').textContent=m.sessions;
  }catch(e){}
}
async function setOp(){
  const pw=$('op').value;
  if(pw.length<4){msg('Use at least 4 characters.',false);return;}
  const r=await post('/api/users/operator',{pw}); msg(r.ok?'Operator password saved.':r.text,r.ok);
  if(r.ok)$('op').value=''; load();
}
async function clearOp(){
  if(!confirm('Remove the operator password? Operators will need approval at the device.'))return;
  const r=await post('/api/users/operator',{pw:''}); msg(r.ok?'Operator password removed.':r.text,r.ok); load();
}
async function signOutAll(){
  if(!confirm('Sign out every device, including this one?'))return;
  await post('/api/users/signoutall',{}); location.href='/login';
}
async function setAdmin(){
  const next=$('nw').value;
  if(next.length<8){msg('Use at least 8 characters.',false);return;}
  if(next!==$('nw2').value){msg('The new passwords don\'t match.',false);return;}
  const r=await post('/api/users/admin',{current:$('cur').value,next});
  msg(r.ok?'Admin password changed.':r.text,r.ok);
  if(r.ok){$('cur').value='';$('nw').value='';$('nw2').value='';}
}
load(); setInterval(load,3000);
</script></body></html>)rawliteral";


const char DMX_PAGE[] PROGMEM = PAGE_HEAD("Diagnostics - " APP_NAME) R"rawliteral(
<body><div class="container">
  <div id="msg" class="status"></div>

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

  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Device</h2>
    <div class="tiles">
      <div class="status-item"><span>Firmware</span><span id="fw">…</span></div>
      <div class="status-item"><span>Uptime</span><span id="up">…</span></div>
      <div class="status-item"><span>Free memory</span><span id="heap">…</span></div>
    </div>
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
    <h3 style="margin:14px 0 6px">Key image tests</h3>
    <div class="btn-row"><button class="touch-button" onclick="imSplit()">Splitting tests (about 1½ min)</button></div>
    <div class="btn-row"><button class="touch-button secondary" onclick="imPic()">Test picture (20 s)</button>
      <button class="touch-button secondary" onclick="imColour()">Colour test (10 s)</button></div>
    <label for="imEnc">JPEG encoder for the keys</label>
    <select id="imEnc" onchange="imTest()">
      <option value="0">Espressif, 4:2:0 (new)</option>
      <option value="1">Espressif, 4:4:4</option>
      <option value="2">JPEGENC (as before)</option>
    </select>
    <label for="imMode">How images are sent</label>
    <select id="imMode" onchange="imTest()">
      <option value="0">1. Full messages (as before)</option>
      <option value="1">3. Small complete messages</option>
    </select>
    <p class="hint" id="imMsg" style="min-height:1.4em"></p>
    <pre id="dkLog" style="font-size:12px;line-height:1.4;white-space:pre-wrap;word-break:break-word;background:#1b222c;border-radius:8px;padding:8px 10px;margin:10px 0;color:#b8c2cc"></pre>
    <p class="hint">Keys are numbered 1-32, left to right from the top row (8 to a row). The deck plugs into this board's USB-C port, powered from the shield's 5 V terminal.</p>
  </div>


</div>
<script>
const $=id=>document.getElementById(id);
function msg(t,ok){const m=$('msg');m.textContent=t;m.className='status '+(ok?'success':'error');m.style.display='block';window.scrollTo(0,0);}
async function post(url,data){return fetch(url,{method:'POST',body:new URLSearchParams(data)});}
let st=null, ws=null;
function fmtUp(s){const d=Math.floor(s/86400),h=Math.floor(s%86400/3600),m=Math.floor(s%3600/60); return (d?d+'d ':'')+(h?h+'h ':'')+m+'m';}
async function dev(){ try{ const s=await (await fetch('/api/status')).json();
  $('fw').textContent=s.fw; $('up').textContent=fmtUp(s.uptime); $('heap').textContent=Math.round(s.heap/1024)+' KB'; }catch(e){} }
dev(); setInterval(dev,5000);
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
let imHold=0;
async function imPost(data,text){
  $('imMsg').textContent='…'; imHold=Date.now()+3000;
  try{ const r=await post('/api/dmx/imgtest',data); if(r.ok) $('imMsg').textContent=text; else{ $('imMsg').textContent=await r.text(); imHold=0; } }
  catch(e){ $('imMsg').textContent='No answer from the device.'; imHold=0; }
}
function imTest(){ imPost({small:$('imMode').value,enc:$('imEnc').value},'Set. The keys are drawn again: look at the deck.'); }
function imSplit(){ imPost({split:'1'},'Watch the top row: red, green, blue, yellow, purple, cyan, orange, white, grey. Which colours get pictures (UP or BIG) in the top row?'); }
function imPic(){ imPost({picture:'1'},'For 20 seconds: UP on the left four columns, BIG on the right four, arrows pointing up.'); }
function imColour(){ imPost({colour:'1'},'Rows should be red, green, blue and white for 10 seconds.'); }
function showDeck(d){
  $('deckCard').style.display=d&&d.sup?'':'none';
  if(!d||!d.sup) return;
  const ST={starting:'<span class="badge warn">starting</span>',waiting:'<span class="badge warn">not connected</span>',
    ready:'<span class="badge ok">connected</span>',other:'<span class="badge warn">other device</span>',error:'<span class="badge warn">error</span>'};
  $('dkState').innerHTML=ST[d.st]||d.st;
  $('dkModel').textContent=d.on?d.model+' ('+d.pid+')':'—';
  $('dkSerial').textContent=d.on?(d.serial||'?')+' · '+(d.fw||'?'):'—';
  $('dkBr').textContent=d.br+'%';
  const held=[]; for(let k=0;k<32;k++) if(Math.floor(d.keys/2**k)%2) held.push(k+1);
  $('dkKeys').textContent=held.length?held.join(', '):'none';
  $('dkPress').textContent=d.presses+(d.last>=0?' · key '+(d.last+1):'')+(d.on&&d.poll?' (polling)':'');
  $('dkKey').textContent=d.keyMs?d.keyMs+' ms ('+(d.jpg/1024).toFixed(1)+' KB)':'—';
  $('dkFull').textContent=d.fullMs?d.fullMs+' ms':'—';
  $('dkErr').textContent=d.err;
  $('dkMsg').textContent=d.msg||'';
  if(Date.now()>imHold&&!['imMode','imEnc'].includes((document.activeElement||{}).id)){ $('imMode').value=d.ism?'1':'0'; $('imEnc').value=d.ienc; }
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


const char RESTORE_JS[] PROGMEM = R"rawliteral(
// Shared by the Update / Backup page and the first-run Setup page.
// Restores a backup file by replaying it through the normal settings APIs.
// ui: {msg(text,ok), note(text), firstRun, setupPw} where setupPw() returns
// a new admin password (first run, backup without passwords) or null.
async function restoreBackup(f,ui){
  if(!f) return false;
  const msg=ui.msg, note=ui.note||(()=>{});
  const post=async(url,data)=>{const r=await fetch(url,{method:'POST',body:new URLSearchParams(data)});return {ok:r.ok,text:await r.text()};};
  let b; try{ b=JSON.parse(await f.text()); }catch(e){ msg('That file isn\'t a backup (not readable).',false); return false; }
  // A backup from the 15-key DMX Deck fits too, but not its Wi-Fi, name and passwords:
  // both devices would answer to the same name.
  const mk2=b.app==='DMX Deck';
  if(mk2){ delete b.secrets; delete b.oper; delete b.host; }
  if((b.app!==")rawliteral" APP_NAME R"rawliteral(" && !mk2) || !Array.isArray(b.presets) || !b.settings){ msg('That file isn\'t a backup from this kind of device.',false); return false; }
  if(b.format>1){ msg('That backup is from newer firmware. Update this device first, then restore.',false); return false; }
  let pw=null;
  if(ui.firstRun && !b.secrets){
    pw=ui.setupPw();
    if(pw===null){ msg('This backup has no passwords in it. Fill in a new admin password above, then press Restore again.',false); return false; }
  }
  const what='presets, channel names and settings'+(b.secrets?', plus Wi-Fi ('+b.secrets.ssid+'), the device name ('+b.host+') and the sign-in passwords':'')+(mk2?' (a 15-key DMX Deck backup: its Wi-Fi, device name and passwords are left out)':'');
  if(!confirm('Restore '+what+' from '+f.name+'?'+(ui.firstRun?'':' This replaces what is on the device now.'))) return false;
  try{
    if(ui.firstRun){
      note('Signing in…');
      const r=b.secrets ? await post('/api/setup/restore',{admin:b.secrets.admin,oper:b.secrets.oper})
                        : await post('/api/setup',{pw});
      if(!r.ok) throw r.text;
    }
    if(b.house){                                          // house lights first: presets refer to them
      note('Restoring house lights…');
      const h=b.house, devs=(h.devices||[]).map(x=>[x.s,x.type,x.node,x.min||0,x.name].join('|')).join('\n');
      const r0=await post('/api/house/config',{on:h.on&&h.pass?'1':'0',user:h.user||'house',pass:h.pass||'',devs,step:h.step||'',
        ...(h.kauth?{kuser:h.kuser||'',khash:h.kauth}:{})});
      if(!r0.ok) throw 'House lights: '+r0.text;
    }
    note('Restoring settings…');
    const s=b.settings, d={first:s.first,count:s.count||16,fade:s.fade,fast:s.fast,slow:s.slow,mstep:s.mstep,hback:s.hback,blinks:s.blinks}; if(s.pwron!=null) d.pwron=s.pwron; if(s.mgrand!=null) d.mgrand=s.mgrand;   // count: 16 before v0.13
    s.names.forEach((n,i)=>d['n'+i]=n);
    let r=await post('/api/settings/dmx',d); if(!r.ok) throw r.text;
    if(s.max){ const mx={}; s.max.forEach((m,i)=>mx['m'+i]=m); r=await post('/api/settings/limits',mx); if(!r.ok) throw r.text; }
    for(const sc of b.presets){
      if(sc.n<2) continue;                                  // preset 1 (Off) is fixed
      note('Restoring preset '+sc.n+'…');
      r=await post('/api/presets/save',{n:sc.n,name:sc.name,levels:sc.levels.join(','),fade:sc.fade==null?'':sc.fade,op:sc.op?'1':'0',
        ...(sc.zone!=null?{zone:sc.zone?'1':'0'}:{}),
        ...(sc.house?{house:sc.house.map(x=>x[0]+':'+x[1]).join(',')}:{})});
      if(!r.ok) throw 'Preset '+sc.n+': '+r.text;
    }
    r=await post('/api/settings/ui',{accent:b.accent||''}); if(!r.ok) throw r.text;
    if(b.deckMaxBright){ const dk={maxBright:b.deckMaxBright}; if(b.deckCorner!=null) dk.corner=b.deckCorner;
      r=await post('/api/settings/deck',dk); if(!r.ok) throw r.text; }
    const sec={};
    if(b.secrets) Object.assign(sec,{admin:b.secrets.admin,oper:b.secrets.oper,host:b.host,ssid:b.secrets.ssid,pass:b.secrets.pass});
    r=await post('/api/restore/secrets',sec); if(!r.ok) throw r.text;
    note('');
    msg('Restored from '+f.name+'.'+(b.secrets&&b.secrets.ssid?' The device is joining the Wi-Fi network "'+b.secrets.ssid+'"'+(ui.firstRun?' and its hotspot will close. Reconnect your phone to that network, then':'. If the network or device name changed,')+' find it at http://'+b.host+'.local/ (sign in with the backup\'s admin password).':''),true);
    return true;
  }catch(e){ note(''); msg('Restore stopped: '+e,false); return false; }
}
)rawliteral";


// Shared fader strips: the Lights page faders and preset editor.
// Tab bar on every page (admins), operator sign-out bar, and the optional
// pinned Wi-Fi line (per browser). Loaded with defer by every page.
const char NAV_JS[] PROGMEM = R"rawliteral(
// ESP32-DMX-Deck-XL tab bar. SPDX-License-Identifier: GPL-3.0-or-later
(function(){
  const TABS=[['/','Lights','Lights'],['/settings','Settings','Settings'],['/network','Network','Net'],
              ['/update','Update<span class="xl"> / Backup</span>','Update'],['/users','Users','Users'],['/diagnostics','Diagnostics','Diag']];
  const here=location.pathname=='/lights'?'/':location.pathname;
  if(here=='/login'||here=='/setup') return;
  const bar=document.createElement('nav'); bar.className='tabbar'; bar.id='tabbar';
  document.body.prepend(bar);
  let pinT=null;
  const esc=t=>{const d=document.createElement('div');d.textContent=t;return d.innerHTML;};
  window.navSignOut=async()=>{ try{ await fetch('/api/logout',{method:'POST'}); }catch(e){} location.href='/login'; };
  window.navPinned=()=>{ try{ return localStorage.getItem('pinWifi')=='1'; }catch(e){ return false; } };
  window.navSetPin=on=>{ try{ localStorage.setItem('pinWifi',on?'1':'0'); }catch(e){} pin(); };
  async function tick(){
    const l=document.getElementById('pinLine'); if(!l) return;
    try{
      const s=await (await fetch('/api/status')).json();
      const ap=s.mode=='hotspot'&&!s.linked;
      const q=s.rssi>=-67?'ok':s.rssi>=-75?'mid':'bad';
      const fw=s.fw?` · ${esc(s.fw)}`:'';
      l.innerHTML=(ap?`<b>Hotspot</b> ${esc(s.hotspot)} · ${esc(s.ip)}`:
        s.linked?`<span class="dot ${q}"></span><b>${esc(s.ssid)}</b> · ${s.rssi} dBm · ${esc(s.ip)}`:
        '<span class="dot bad"></span>Connecting…')+fw;
    }catch(e){ l.innerHTML='<span class="dot bad"></span>No answer'; }
  }
  function pin(){
    const l=document.getElementById('pinLine');
    clearInterval(pinT);
    if(l){ const on=navPinned(); l.style.display=on?'':'none'; if(on){ if(!l.innerHTML) l.innerHTML='&nbsp;'; tick(); pinT=setInterval(tick,3000); } }
    document.dispatchEvent(new Event('pinchange'));
  }
  function draw(role){
    if(role=='admin'){
      bar.innerHTML='<div class="tabs">'+TABS.map(t=>`<a href="${t[0]}"${t[0]==here?' class="on"':''}>`+
        `<span class="lg">${t[1]}</span><span class="sm">${t[2]}</span></a>`).join('')+'</div>'+
        '<div class="pinline" id="pinLine" style="display:none"></div>';
    } else if(role=='operator'){
      bar.innerHTML='<div class="tabs op"><span>Signed in as operator</span><a href="#" class="on" onclick="navSignOut();return false">Sign out</a></div>';
    } else { bar.innerHTML=''; bar.style.display='none'; return; }
    bar.style.display='';
    pin();
  }
  let last=null; try{ last=localStorage.getItem('navRole'); }catch(e){}
  if(last) draw(last);
  fetch('/api/me').then(r=>r.json()).then(m=>{
    try{ localStorage.setItem('navRole',m.role); }catch(e){}
    if(m.role!==last) draw(m.role);
  }).catch(()=>{});
})();
)rawliteral";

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
  <div class="card-cols">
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
      <p class="hint">Stays: Lights −/+ is the one brightness control. Presets only choose which lights are on: a channel (or house dimmer) saved above 10 % plays at full times the brightness, one at 10 % or below is off. Saved levels are kept, so switching back brings them back. The Lights keys are orange in this mode; press both together for 100 %.</p>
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

    <h3 class="hsec">Lights</h3>
    <p class="hint">In the order they show on the Lights page.
      <b>ESPHome</b> devices: their ESPHome <code>name:</code>; a dimmer needs a light called "Dimmer", a switch a switch called "Switch".
      <b>Kasa HS200</b>: its MAC address (on its label; the device finds its IP, even if it changes) or a fixed IP address.
      Dimmers' <b>Lowest</b>: the level where the lamps glow steadily; the fader's 1 % starts there.</p>
    <div id="hList"></div>
    <div class="btn-row" style="margin-top:10px">
      <button class="touch-button secondary" onclick="hAdd()">Add a light</button>
      <button class="touch-button" id="hSaveL" onclick="hSave('L')" disabled>Save lights</button>
    </div>
    <p class="ed-note" id="hNoteL"></p>

    <h3 class="hsec">ESPHome devices (MQTT)</h3>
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
    <div class="btn-row"><button class="touch-button" id="hSaveM" onclick="hSave('M')" disabled>Save ESPHome settings</button></div>
    <p class="ed-note" id="hNoteM"></p>

    <h3 class="hsec">TP-Link Kasa account</h3>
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
    <div class="btn-row"><button class="touch-button" id="kSave" onclick="hSave('K')" disabled>Save Kasa account</button></div>
    <p class="ed-note" id="kNote"></p>
  </div>
  <div class="card-cols top">
  <div class="col">
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Accent colour</h2>
    <div class="status-item"><span>Colour</span>
      <input type="color" id="accent" style="width:72px;height:44px;border:0;background:none;padding:0" oninput="pickAccent()"></div>
    <div class="form-group">
      <label for="accentHex">Hex code</label>
      <input type="text" id="accentHex" maxlength="7" autocapitalize="none" autocomplete="off" placeholder="#4a8fcc" oninput="typeAccent()">
      <p class="hint">Buttons, faders and highlights. Pick a colour, or type a hex code like #4395d1. Default is #4a8fcc.</p>
    </div>
    <div class="btn-row" style="margin-top:10px">
      <button class="touch-button" onclick="saveAccent()">Save colour</button>
      <button class="touch-button secondary" onclick="resetAccent()">Default</button>
    </div>
  </div>
  <div class="card" id="device">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Device</h2>
    <p class="hint">Factory reset erases every setting: Wi-Fi, device name, passwords, sign-ins, presets and channel names. The firmware stays. The device restarts with its open setup hotspot.</p>
    <button class="touch-button danger" onclick="factoryReset()">Factory reset…</button>
  </div>
  </div>
  <div class="card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Home-screen icon</h2>
    <div class="row" id="iconShapes" style="gap:14px;align-items:center;flex-wrap:wrap">
      <img src="/icon-192.png" alt="" style="width:64px;height:64px;border-radius:22%;flex:none">
      <img src="/icon-192.png" alt="" style="width:64px;height:64px;border-radius:34%;flex:none">
      <img src="/icon-192.png" alt="" style="width:64px;height:64px;border-radius:50%;flex:none">
    </div>
    <p class="hint" id="iconHint">Shown when a phone adds this page to its home screen. Phones cut it to their own shape (as above), so keep what matters in the middle.</p>
    <div class="form-group" style="margin-top:10px">
      <input type="file" id="iconFile" accept="image/*" onchange="pickIcon()">
      <p class="hint">Any square-ish picture; it's cropped to a square. Fill the whole square with a background (transparent parts get the colour below) and keep the subject inside the middle 80%.</p>
    </div>
    <div class="status-item"><span>Background</span>
      <input type="color" id="iconBg" value="#ffffff" style="width:72px;height:44px;border:0;background:none;padding:0" oninput="drawIcon()"></div>
    <div class="btn-row" style="margin-top:10px">
      <button class="touch-button" id="iconSave" onclick="saveIcon()" disabled>Save icon</button>
      <button class="touch-button secondary" onclick="defaultIcon()">Default icon</button>
    </div>
  </div>
  <div class="col">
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
    <p class="ed-note" id="deckNote"></p>
  </div>
  <div class="card" id="deckreset">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Password reset from the deck</h2>
    <div class="status-item"><span>Allowed</span>
      <label class="toggle-switch"><input type="checkbox" id="deckReset" onchange="setDeckReset()"><span class="toggle-slider"></span></label></div>
    <p class="hint">For a forgotten admin password: hold <b>Lock</b> and <b>Status</b> on the deck while switching the device on, and keep holding about 15 seconds. Clears the passwords and signs everyone out; Wi-Fi, presets and settings stay. Off (the default): re-flash over USB and restore a backup instead.</p>
  </div>
  </div>
  </div>
  </div>
</div>
<script>
const $=id=>document.getElementById(id);
function msg(t,ok){const m=$('msg');m.textContent=t;m.className='status '+(ok?'success':'error');m.style.display='block';window.scrollTo(0,0);}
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
async function factoryReset(){
  const c=prompt('This erases ALL settings, including Wi-Fi. Type RESET to confirm.');
  if(c===null)return;
  const r=await post('/api/users/factoryreset',{confirm:c.trim().toUpperCase()});
  if(!r.ok){msg(r.text,false);return;}
  msg('Erasing and restarting. Join the )rawliteral" APP_HOTSPOT_PREFIX R"rawliteral(… hotspot and open http://192.168.4.1/ to set it up again.',true);
}
load();
// ---- house lights ----
let hDevs=[], hState={};
function hRow(d,i){
  const st=hState[d.s], dot=d.s<0?'<span class="hdot"></span>':`<span class="hdot${st&&st[1]?' on':''}" data-s="${d.s}" title="${st&&st[1]?'Connected':'Not connected'}${d.at?' (at '+d.at+')':''}">●</span>`;
  const e=t=>String(t).replace(/&/g,'&amp;').replace(/"/g,'&quot;').replace(/</g,'&lt;');
  return `<div class="hset">${dot}`+
    `<select onchange="hDevs[${i}].type=this.value;hDraw()"><option value="dimmer"${d.type=='dimmer'?' selected':''}>ESPHome dimmer</option><option value="switch"${d.type=='switch'?' selected':''}>ESPHome switch</option><option value="kasa"${d.type=='kasa'?' selected':''}>Kasa HS200</option></select>`+
    `<input type="text" class="hn" maxlength="16" placeholder="Name" autocomplete="off" data-lpignore="true" data-1p-ignore data-bwignore value="${e(d.name)}" oninput="hDevs[${i}].name=this.value;hDirty()">`+
    `<input type="text" class="hnode" maxlength="31" placeholder="${d.type=='kasa'?'IP or MAC address':'ESPHome name'}" autocapitalize="none" autocomplete="off" data-lpignore="true" data-1p-ignore data-bwignore value="${e(d.node)}" oninput="hDevs[${i}].node=this.value.trim();hDirty()">`+
    (d.type=='dimmer'?`<label class="hmin" title="The dimmer level the fader's 1 % gives: the lowest steady glow">Lowest <input type="number" min="0" max="50" step="1" inputmode="numeric" value="${Math.round((d.min||0)/2.55)}" oninput="hDevs[${i}].min=Math.round(Math.min(50,Math.max(0,+this.value||0))*2.55);hDirty()"> %</label>`:'<span class="hmin"></span>')+
    `<span class="hbtns"><button title="Up" onclick="hMove(${i},-1)" ${i?'':'disabled'}>↑</button><button title="Down" onclick="hMove(${i},1)" ${i<hDevs.length-1?'':'disabled'}>↓</button>`+
    `<button title="Remove" onclick="hDel(${i})">✕</button></span></div>`;
}
function hDraw(){ $('hList').innerHTML=hDevs.length?hDevs.map(hRow).join(''):'<p class="hint">None yet.</p>'; hDirty(); }
// What was last saved; each section's Save sends its own changes and the saved values of the others.
let hSaved=null;
const hDevsStr=l=>l.map(d=>[d.s,d.type,d.node,d.type=='dimmer'?d.min||0:0,d.name].join('|')).join('\n');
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
  hDevs=c.devices.map(d=>({s:d.s,name:d.name,node:d.node,type:d.type,min:d.min||0,at:d.at||''}));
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
fetch('/api/status').then(r=>r.json()).then(s=>{ $('hBroker').textContent=s.ip||location.hostname; }).catch(()=>{ $('hBroker').textContent=location.hostname; });
fetch('/api/house/config').then(r=>r.json()).then(hShow).catch(()=>{});
// Keep the connected dots current (only the dots: nothing being typed is touched).
setInterval(()=>{
  if(document.hidden||!document.querySelector('#hList .hdot[data-s]')) return;
  fetch('/api/house/config').then(r=>r.json()).then(c=>{
    hState={}; (c.hs||[]).forEach(x=>hState[x[0]]=x);
    const at={}; (c.devices||[]).forEach(d=>{ if(d.at) at[d.s]=d.at; });
    document.querySelectorAll('#hList .hdot[data-s]').forEach(el=>{
      const st=hState[el.dataset.s], on=!!(st&&st[1]);
      el.classList.toggle('on',on);
      el.title=(on?'Connected':'Not connected')+(at[el.dataset.s]?' (at '+at[el.dataset.s]+')':'');
    });
  }).catch(()=>{});
},3000);
let accentDefault='#4a8fcc';
function previewAccent(){ document.documentElement.style.setProperty('--accent',$('accent').value); }
function pickAccent(){ $('accentHex').value=$('accent').value; previewAccent(); }
function typeAccent(){
  let v=$('accentHex').value.trim(); if(v&&v[0]!='#') v='#'+v;
  if(/^#[0-9a-f]{6}$/i.test(v)){ $('accent').value=v.toLowerCase(); previewAccent(); }
}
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
async function loadDeck(){ try{ const d=await (await fetch('/api/settings/deck')).json(); $('maxBright').value=d.maxBright; $('corner').value=d.corner; }catch(e){} }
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
loadDeck();
['maxBright','corner'].forEach(id=>{ $(id).addEventListener('change',saveDeck); $(id).addEventListener('input',saveDeck); });
async function loadRecovery(){ try{ $('deckReset').checked=(await (await fetch('/api/settings/recovery')).json()).deckReset; }catch(e){} }
async function setDeckReset(){
  const on=$('deckReset').checked;
  if(on&&!confirm('Anyone at the deck who switches the device off and on while holding Lock + Status could then clear the passwords. Allow it?')){ $('deckReset').checked=false; return; }
  try{ $('deckReset').checked=(await (await fetch('/api/settings/recovery',{method:'POST',body:new URLSearchParams({deckReset:on?'1':'0'})})).json()).deckReset; }catch(e){}
}
loadRecovery();
async function loadAccent(){ try{ const u=await (await fetch('/api/settings/ui')).json(); accentDefault=u.default; $('accent').value=u.accent; $('accentHex').value=u.accent; }catch(e){} }
async function saveAccent(){
  const r=await fetch('/api/settings/ui',{method:'POST',body:new URLSearchParams({accent:$('accent').value})});
  msg(r.ok?'Accent colour saved.':await r.text(),r.ok);
}
function resetAccent(){ $('accent').value=accentDefault; $('accentHex').value=accentDefault; previewAccent(); saveAccent(); }
let iconImg=null;
function pickIcon(){
  const f=$('iconFile').files[0]; if(!f) return;
  const img=new Image();
  img.onload=()=>{ iconImg=img; drawIcon(); $('iconSave').disabled=false; };
  img.onerror=()=>msg('That file isn\'t a picture this browser can read.',false);
  img.src=URL.createObjectURL(f);
}
function iconTo(size){
  const c=document.createElement('canvas'); c.width=c.height=size;
  const g=c.getContext('2d');
  g.fillStyle=$('iconBg').value; g.fillRect(0,0,size,size);
  const s=Math.min(iconImg.width,iconImg.height);
  g.drawImage(iconImg,(iconImg.width-s)/2,(iconImg.height-s)/2,s,s,0,0,size,size);
  return c;
}
function showIcon(url,note){ $('iconShapes').querySelectorAll('img').forEach(i=>i.src=url); $('iconHint').textContent=note; }
function drawIcon(){ if(iconImg) showIcon(iconTo(192).toDataURL(),'New icon (not saved yet), as rounded-square, squircle and round phones would cut it.'); }
async function saveIcon(){
  const blob=(c)=>new Promise(res=>c.toBlob(res,'image/png'));
  const fd=new FormData();
  // Android wants a large icon for shortcuts; JPEG keeps it small for the device's file space.
  let big=null;
  for(const q of [0.92,0.85,0.75,0.6]){ big=await new Promise(res=>iconTo(512).toBlob(res,'image/jpeg',q)); if(big.size<64*1024) break; }
  fd.append('icon-512',big,'icon-512.jpg');
  fd.append('icon-180',await blob(iconTo(180)),'icon-180.png');
  const r=await fetch('/api/settings/icon',{method:'POST',body:fd});
  if(!r.ok){ msg(await r.text(),false); return; }
  msg('Icon saved. Remove the old home-screen icon and add the page again to see it.',true);
  showIcon('/icon-192.png?'+Date.now(),'Saved. Phones cut it to their own shape (as above).'); $('iconSave').disabled=true;
}
async function defaultIcon(){
  const r=await fetch('/api/settings/icon/default',{method:'POST'});
  msg(r.ok?'Back to the built-in icon.':await r.text(),r.ok);
  showIcon('/icon-192.png?'+Date.now(),'Built-in icon.');
}
loadAccent();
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
      <button data-m="live" onclick="setMode('live')">Live</button><button data-m="edit" onclick="setMode('edit')">Edit a preset</button>
    </div>
    <div class="tb-row" id="tbLive">
      <button class="touch-button secondary" id="saveToBtn" onclick="pickStart()">Save faders to a preset…</button>
    </div>
    <div class="tb-row" id="tbEdit" style="display:none">
      <span class="tb-what" id="edWhat"></span>
      <select id="edPick" onchange="pickEdit()" style="max-width:220px" title="Presets not on the deck (more than 7 scenes or 8 zones) are here too"></select>
      <button class="touch-button" id="saveBtn" onclick="save()" disabled>Save</button>
      <button class="touch-button secondary" id="revertBtn" onclick="revertEdit()" disabled>Revert</button>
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
            <input type="text" id="name" maxlength="14" autocomplete="off">
          </div>
        </div>
        <div class="form-group">
          <label for="fadeT">Fade time (seconds)</label>
          <input type="number" id="fadeT" min="0" max="60" step="0.1" data-bstep="0.5" inputmode="decimal">
          <p class="hint" id="fadeHint"></p>
        </div>
        <div>
          <div class="status-item"><span>Preview on stage</span>
            <label class="toggle-switch"><input type="checkbox" id="prev" onchange="setPreview()"><span class="toggle-slider"></span></label></div>
          <p class="hint">Off: the stage doesn't change while you edit. On: the lights (house lights too) follow the preset; Revert or leaving Edit puts them back.</p>
          <label class="row" id="opRow" style="justify-content:space-between;cursor:pointer;margin-top:10px">
            <span>Operators can edit this preset</span>
            <input type="checkbox" id="opEdit" onchange="checkDirty()" style="width:28px;height:28px;flex:none">
          </label>
          <label class="row" id="zoneRow" style="justify-content:space-between;cursor:pointer;margin-top:10px">
            <span>Zone (row 2 of the deck: a tap adds it to what's playing)</span>
            <input type="checkbox" id="zoneEdit" onchange="checkDirty()" style="width:28px;height:28px;flex:none">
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
    <p class="hint">Leave = recalling this preset doesn't touch that light. Lights −/+ also dims the dimmers it turns on.</p>
    <div class="hrows" id="hEdRows"></div>
  </div>
</div>
<script src="/faders.js?v=)rawliteral" FW_VERSION R"rawliteral("></script>
<script>
const $=id=>document.getElementById(id);
const esc=t=>{const d=document.createElement('div');d.textContent=t;return d.innerHTML;};
async function post(url,data){return fetch(url,{method:'POST',body:new URLSearchParams(data)});}
let data=null, ws=null, mode='live', picking=false;
let ed=null;                 // preset being edited: {n, orig:{...}, vals:[16]}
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
const offOnly=()=>ed&&ed.n==1;   // Off: only its house lights can be edited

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
  return {html:esc(lines[0])+(lines.length>1?'<small>'+lines.slice(1).map(esc).join(' ')+'</small>':''),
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
      const cls=['dkey',choosing?(ok?'can':'no'):'',mode=='edit'&&ed&&ed.n==s.n?'cur':''].join(' ');
      const title=choosing?(ok?(picking?'Save here':s.edit?'Edit':'House lights only'):s.n==1?'Fixed':'Admin only'):s.zone?'Add or take out':'Play';
      return `<button class="${cls}" style="${choosing?'':fc.style}" onclick="keyTap(${s.n})" onpointerdown="keyDown(${s.n})" onpointerup="keyUp()" onpointerleave="keyUp()" oncontextmenu="return false" title="${title}">${esc(s.name)}</button>`;
    }
    if(k=='c') return `<button class="dkey light" style="${fc.style}" onclick="fnKey('k=${arg}')" title="On or off">${fc.html}</button>`;
    if(k=='h') return f[0]?`<button class="dkey light" style="${fc.style}" onclick="houseKey(${arg})" title="On or off">${fc.html}</button>`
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
function keyTap(n){
  if(lpDone){ lpDone=false; return; }          // that was a long-press
  const s=data.presets[n-1];
  if(picking){ if(s.edit) saveInto(n); return; }
  if(mode=='edit'){ if(s.edit||s.hedit) choose(n); return; }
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
function houseKey(i){ if(choosingNow()||lockedOut()) return; if(ws&&ws.readyState===1) ws.send('x='+i); }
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
  const r=await post('/api/presets/recall',{n}); if(r.ok){ data=await r.json(); render(); }
}
let noteT=null;
function note(t){ $('edNote').textContent=t; clearTimeout(noteT); noteT=setTimeout(()=>$('edNote').textContent='',4000); }

// ---- toolbar: Live / Edit, and saving the faders into a preset ----
function setMode(m){
  if(m==mode) return;
  if(mode=='edit'&&isDirty()&&!confirm('Discard your unsaved changes to "'+data.presets[ed.n-1].name+'"?')){ return; }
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
  $('saveToBtn').textContent=picking?'Pick a preset on the deck…':'Save faders to a preset…';
  // Undo the last save (one level), until the next save.
  const u=data.undo&&data.presets[data.undo-1];
  $('tbUndo').style.display=u&&u.edit&&!picking?'':'none';
  if(u) $('undoBtn').textContent='Undo save of "'+u.name+'"';
  if(ed) $('edWhat').innerHTML='Editing <b>'+esc(data.presets[ed.n-1].name)+'</b>'+'<small>Tap another preset on the deck, or pick one here.</small>';
  // Every preset, also those the deck doesn't show (more than 7 scenes or 8 zones).
  const opts='<option value="">Edit another…</option>'+data.presets.filter(x=>x.edit||x.hedit)
    .map(x=>`<option value="${x.n}">${x.n}. ${esc(x.name)}${x.zone?' (zone)':''}</option>`).join('');
  if($('edPick').innerHTML!==opts) $('edPick').innerHTML=opts;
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
  data=await r.json(); render(); note('Saved the faders into "'+s.name+'".');
}

// ---- the faders ----
let shown='';
function renderFaders(){
  const key=JSON.stringify(labels());
  if(key!==built){ strips.build(labels()); built=key; shown=''; }
  const what=mode+(ed?ed.n:'');
  if(what!==shown){ shown=what; fillFaders(); }
  const con=data.mode=='console', lo=lockedOut();
  const edit=mode=='edit'&&ed;
  $('fadersCard').classList.toggle('edit-mode',!!edit);
  $('edOpts').style.display=edit?'':'none';
  if(edit){
    $('fTitle').textContent='Editing: '+data.presets[ed.n-1].name;
    $('fHint').textContent=offOnly()?'Off keeps every channel at 0: only what it does to the house lights can be changed (below).':
      $('prev').checked?'Preview is on: the lights follow these faders.':'The stage doesn\'t change while you edit. Save keeps the changes; Revert goes back to the saved preset.';
    if(data.settings.mgrand&&!offOnly()) $('fHint').textContent+=' Lights −/+ is set to stay: channels above 10 % play at full times the brightness, the rest are off.';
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
  if(mode=='edit'&&ed) ed.vals.forEach((v,i)=>strips.set(i,v));
  else showStage(true);
}
function showStage(all){
  if(!data||!data.stage||mode=='edit') return;
  const now=Date.now();
  data.stage.forEach((v,i)=>{ const ch=data.settings.first+i;
    if(all||(strips.held()!==i&&!(ch in pending)&&!(now-(touched[i]||0)<600))) strips.set(i,v); });
}

// ---- editing a preset ----
function choose(n,quiet){
  if(ed&&ed.n==n) return;
  if(ed&&!quiet&&isDirty()&&!confirm('Discard your unsaved changes to "'+data.presets[ed.n-1].name+'"?')) return;
  if(ed) stopEdit();
  const s=data.presets[n-1];
  ed={n,orig:{name:s.name,fade:s.fade==null?'':String(s.fade),op:s.op,zone:!!s.zone,levels:s.levels.slice(),house:JSON.stringify(s.house||[])},
      vals:s.levels.slice(),house:(s.house||[]).map(x=>x.slice())};
  $('name').value=s.name; $('fadeT').value=ed.orig.fade;
  $('fadeHint').textContent='Blank = default ('+data.settings.fade.toFixed(1)+' s).';
  $('fadeT').placeholder=data.settings.fade.toFixed(1);
  $('opRow').style.display=data.role=='admin'?'':'none'; $('opEdit').checked=s.op;
  $('zoneRow').style.display=data.role=='admin'&&n>1?'':'none'; $('zoneEdit').checked=!!s.zone;
  $('copyFrom').innerHTML='<option value="">'+((data.hdev||[]).length?'Copy levels and house lights from…':'Copy levels from…')+'</option>'+
    data.presets.filter(x=>x.n!=n).map(x=>`<option value="${x.n}">${x.n}. ${esc(x.name)}</option>`).join('');
  $('prev').checked=false; snapshot=null; pending={};
  updateKey();
  if(!quiet) render();
  if(mode=='edit') fillFaders();
}
function stopEdit(){
  if(snapshot) sendLevels(snapshot);    // put the stage back after a preview
  hRestore();
  snapshot=null; $('prev').checked=false; ed=null;
}
// Unsaved = anything differs from the saved preset (moving a fader and back isn't a change).
function isDirty(){
  if(!ed) return false;
  const o=ed.orig;
  return $('name').value!==o.name || $('fadeT').value!==o.fade ||
    (data.role=='admin'&&$('opEdit').checked!==o.op) || (data.role=='admin'&&ed.n>1&&$('zoneEdit').checked!==o.zone) ||
    ed.vals.some((v,i)=>v!==o.levels[i]) ||
    JSON.stringify(ed.house)!==o.house;
}
// Save and Revert only work when something differs from the saved preset.
function checkDirty(){ const d=isDirty(); $('dirty').style.display=d?'':'none'; $('saveBtn').disabled=!d; $('revertBtn').disabled=!d; }
function updateKey(){ $('keyPrev').textContent=$('name').value||' '; }
$('name').oninput=()=>{ updateKey(); checkDirty(); };
$('fadeT').oninput=checkDirty;
function setLevels(lv){ ed.vals=lv.slice(); fillFaders(); checkDirty(); if($('prev').checked) sendLevels(lv); }
function sendLevels(lv){ lv.forEach((v,i)=>pending[data.settings.first+i]=Math.min(v,255)); }
function capture(){ setLevels(data.raw||data.stage); note('Copied the levels on stage now (brightness included).'); }
function copyFrom(){             // levels and house lights (as that preset has them)
  const n=+$('copyFrom').value; if(!n) return;
  const src=data.presets[n-1];
  if(src.house&&src.house.length&&(data.hdev||[]).length){ ed.house=src.house.map(x=>x.slice()); renderHouseEd(); hPreview(); }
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
function revertEdit(){ if(!ed||!isDirty()) return; const n=ed.n; stopEdit(); choose(n,true); render(); note('Back to the saved preset.'); }
async function undoSave(){
  const u=data.presets[data.undo-1]; if(!u) return;
  if(ed&&ed.n==u.n&&isDirty()&&!confirm('Discard your unsaved changes to "'+u.name+'" and undo its last save?')) return;
  const r=await post('/api/presets/undo',{});
  if(!r.ok){ note(await r.text()); return; }
  const n=ed&&ed.n; if(ed) stopEdit();
  data=await r.json(); if(n) choose(n,true); render(); note('Undone: "'+data.presets[u.n-1].name+'" is back as it was before its last save.');
}
async function save(){
  if(!ed) return;
  const d={n:ed.n,name:$('name').value,levels:ed.vals.join(','),fade:$('fadeT').value};
  if(ed.house.length) d.house=ed.house.map(x=>x[0]+':'+x[1]).join(',');
  if($('prev').checked) d.activate='1';      // previewed on stage: it becomes the active preset
  if(data.role=='admin') d.op=$('opEdit').checked?'1':'0';
  if(data.role=='admin'&&ed.n>1) d.zone=$('zoneEdit').checked?'1':'0';
  const r=await post('/api/presets/save',d);
  if(!r.ok){ note(await r.text()); return; }
  const n=ed.n; snapshot=null; hSnap=null; $('prev').checked=false; ed=null;
  data=await r.json(); choose(n,true); render(); note('Preset '+n+' saved.');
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
  $('houseEd').style.display=devs.length&&edit?'':'none';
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
    return `<button class="tile${!ol?' off-line':on?' on':''}"${!ol||lo?' disabled':''} onclick="hTap(${d.s},${on?0:1})">${esc(d.name)}<small>${!ol?'Offline':on?'On':'Off'}</small></button>`;
  }),hTileHtml);
  if(edit) renderHouseEd();
}
// Edit a preset: Leave / Off / On (dimmers: Level, with a fader) for each light.
function renderHouseEd(){
  hEdHtml=morph($('hEdRows'),(data.hdev||[]).map(d=>{
    const h=ed.house[d.s]||[0,0], dim=d.type=='dimmer';
    const seg=['Leave','Off',dim?'Level':'On'].map((t,m)=>`<button class="${h[0]==m?'on':''}" onclick="hSetMode(${d.s},${m})">${t}</button>`).join('');
    const lv=dim&&h[0]==2?`<div class="lvl"><input type="range" min="1" max="255" value="${h[1]||255}" oninput="hSetLevel(${d.s},this.value)"><span class="v" id="hv${d.s}">${Math.round((h[1]||255)/2.55)}</span></div>`:'';
    return `<div class="hrow"><span class="hn">${esc(d.name)}</span><div class="seg">${seg}</div>${lv}</div>`;
  }),hEdHtml);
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
  if(!hSnap||!ed||!$('prev').checked) return;
  (data.hdev||[]).forEach(d=>{
    const h=ed.house[d.s]; if(!h) return;
    if(!(d.s in hSnap)){
      if(h[0]==0) return;                     // Leave: not touched
      const st=hLive(d.s); hSnap[d.s]=st&&st[1]&&st[2]?(d.type=='dimmer'?st[3]:1):0;
    }
    hPending[d.s]=h[0]==0?hSnap[d.s]:h[0]==1?0:d.type=='dimmer'?(h[1]||255):1;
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
async function load(){ try{ data=await (await fetch('/api/presets')).json(); if(ed&&!data.presets[ed.n-1].edit&&!data.presets[ed.n-1].hedit) stopEdit(); render(); }catch(e){} }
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
