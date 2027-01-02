// ESP32-DMX-Deck-XL — names that make this firmware "this project".
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Everything else in the Wi-Fi / firmware-update / sign-in core is generic.
// To reuse it in another project, change these.
#pragma once

#define APP_NAME            "DMX Deck XL"         // page titles and headings
#define APP_BANNER          "ESP32-DMX-Deck-XL"   // serial start-up banner
#define APP_HOSTNAME        "dmx-deck-xl"         // default <name>.local
#define APP_HOTSPOT_PREFIX  "DMX-Deck-XL-"        // + last 4 hex digits of the MAC
#define APP_FW_MARKER       "DMXDECK-FW-VERSION"  // must be in every firmware image
#define APP_COOKIE          "dmxdeck"             // sign-in cookie name

// ---- the shared web UI (src/webui, esp-webui-core): see its webui_config.h ----

#define WEBUI_TABS "[['/','Lights','Lights'],['/settings','Settings','Settings'],['/users','Users','Users']," \
                   "['/network','Network','Net'],['/update','Update','Update'],['/diagnostics','Diagnostics','Diag']]"
// Factory reset also erases these (the Deck's own settings).
#define WEBUI_APP_NAMESPACES "sys", "dmx", "scenes", "presets", "deck", "house"
// The Deck's own styles (deck keys, fader strips, house lights), after the shared ones.
#define WEBUI_HEAD_EXTRA "<link rel='stylesheet' href='/deck.css?v=" FW_VERSION "'>"
#define WEBUI_SHORT_NAME "DMX Deck"

// Low memory: below these, web requests get a short "busy" (503) and the page retries.
// Sized for the Thing Plus (no extra memory): about 65 KB free when idle, and a normal
// page load starts its requests with 33 KB or more free (dips to 13-25 KB come between
// requests). One answer needs a send buffer of about 6 KB in one piece plus headers and
// its text, so 16 KB / 6 KB keeps a margin without turning away ordinary page loads.
// The Feather S3 has far more free, so it only gets here if something is really wrong.
#define WEBUI_LOW_FREE  16384
#define WEBUI_LOW_BLOCK 6144

// Sign-in: the password alone decides (admin, or the operator password), and
// operators can also ask for approval at the deck.
#define WEBUI_SIGNIN_BY_PASSWORD 1
#define WEBUI_SIGNIN_HINT "The admin or operator password."
#define WEBUI_APPROVAL 1
#define WEBUI_APPROVAL_ACCOUNT 0                       // the operator (users.cpp)
#define WEBUI_APPROVAL_TEXT "Press this, then press the flashing key on the deck within 20 seconds."
#define WEBUI_APPROVAL_WAITING "Waiting for a press on the deck\u2026"
#define WEBUI_USER_PASSWORD 0                          // operators don't change the shared password

// ESP32-P4 boards: the separate Wi-Fi chip's firmware (wifichip.cpp).
#if CONFIG_IDF_TARGET_ESP32P4
#define WEBUI_UPDATE_CARDS R"html(  <div class="card" id="c6Card">
    <h2 style="color:#2c3e50;border-color:#ecf0f1">Wi-Fi chip</h2>
    <div class="status-item"><span>Its firmware</span><span id="c6Have">…</span></div>
    <div class="status-item"><span>Needed</span><span id="c6Want">…</span></div>
    <div class="progress" id="c6Prog" style="display:none"><div class="bar" id="c6Bar"></div></div>
    <p class="hint" id="c6Text">Wi-Fi runs on its own chip, with its own firmware.</p>
    <button class="touch-button" id="c6Btn" style="display:none" onclick="c6Update()">Update the Wi-Fi chip</button>
  </div>
<script>
let c6Down=0, c6Asked=false;
function c6Draw(c){
  const old=c.checked&&c.link&&c.have!=c.want, busy=c.state!='idle';
  $('c6Want').textContent=c.want;
  $('c6Have').innerHTML=!c.checked?'checking…':!c.link?'<span class="badge warn">no answer</span>':
    old?'<span class="badge warn">'+(c.have||'too old to say')+'</span>':'<span class="badge ok">'+c.have+'</span>';
  $('c6Btn').style.display=old&&c.known&&!busy?'':'none';
  $('c6Prog').style.display=c.state=='downloading'||c.state=='writing'?'':'none';
  $('c6Bar').style.width=c.pct+'%';
  $('c6Text').textContent=c.state=='downloading'?'Downloading… '+c.pct+' %':
    c.state=='writing'?'Writing to the chip… '+c.pct+' %. Keep the power on.':
    c.state=='restarting'?'Written. Restarting…':
    c.err?c.err:
    !c.checked?'Wi-Fi runs on its own chip, with its own firmware.':
    !c.link?'The Wi-Fi chip doesn\'t answer. Turn the power off and on, then look again.':
    old?'Wi-Fi may be slow or not work until this is updated. The device downloads the file over the network cable, checks it, writes it to the chip and restarts.':
    'Up to date.';
}
async function c6Tick(){
  let c=null;
  try{ const r=await fetch('/api/wifichip',{cache:'no-store'}); if(r.ok) c=await r.json(); }catch(e){}
  if(!c){ c6Down++; if(c6Down<90) setTimeout(c6Tick,1500); return; }
  if(c6Down&&c.state=='idle') c6Asked=false;
  c6Down=0; c6Draw(c);
  if(!c.checked&&c.state=='idle'&&!c6Asked){ c6Asked=true; try{ await fetch('/api/wifichip/check',{method:'POST'}); }catch(e){} setTimeout(c6Tick,800); return; }
  if(c.state!='idle'||!c.checked) setTimeout(c6Tick,1000);
}
async function c6Update(){
  if(!confirm('Update the Wi-Fi chip?\n\nKeep the power on until it has restarted. The lights go off for a moment during the restart.')) return;
  $('c6Btn').style.display='none';
  let r=null; try{ r=await fetch('/api/wifichip/update',{method:'POST'}); }catch(e){}
  if(!r||!r.ok){ $('c6Text').textContent=r?await r.text():'The device didn\'t answer.'; $('c6Btn').style.display=''; return; }
  c6Tick();
}
window.addEventListener('load',c6Tick);
</script>
)html"
#endif

// Backup & restore: the Deck's part (web.cpp appBackup writes it, this script
// replays it). Same file layout as before the shared web UI, so older backups restore.
#define WEBUI_BACKUP_WHAT "One file with the presets, channel names, house lights, deck and DMX settings."
#define WEBUI_BACKUP_FORMAT "1"
// Backups from the 15-key DMX Deck restore here too, with their Wi-Fi and passwords. The
// device name gets "-xl" added, so both can be on the network. Fixed IP addresses are left
// out: two devices on one address break both.
#define WEBUI_RESTORE_PREP_JS R"js(
    if(b.app==='DMX Deck'){ b.app='DMX Deck XL'; delete b.ip;
      if(b.host&&!/-xl$/i.test(b.host)) b.host=b.host.slice(0,28).replace(/-+$/,'')+'-xl'; })js"
#define WEBUI_RESTORE_APP_JS R"js(
    if(!Array.isArray(b.presets)||!b.settings) throw 'That file isn\'t a backup from this kind of device.';
    let r;
    // What's on each deck key (before that could be chosen: presets 1-16, then house lights).
    r=await post('/api/deck/keys',{house:b.deckHouseKeys!=null?b.deckHouseKeys:0xFF0000,map:(b.deckKeys||[...Array(24)].map((x,i)=>i+1)).join(',')}); if(!r.ok) throw r.text;
    if(b.house){                                          // house lights first: presets refer to them
      note('Restoring house lights…');
      const h=b.house, devs=(h.devices||[]).map(x=>[x.s,x.type,x.node,(x.min||0)+','+(x.key!=null?x.key:-1)+','+(x.demo?1:0),x.name].join('|')).join('\n');
      r=await post('/api/house/config',{on:h.on&&h.pass?'1':'0',user:h.user||'house',pass:h.pass||'',devs,step:h.step||'',
        ...(h.kauth?{kuser:h.kuser||'',khash:h.kauth}:{})});
      if(!r.ok) throw 'House lights: '+r.text;
    }
    note('Restoring settings…');
    const s=b.settings, d={first:s.first,count:s.count||16,fade:s.fade,fast:s.fast,slow:s.slow,mstep:s.mstep,hback:s.hback,blinks:s.blinks};
    if(s.pwron!=null) d.pwron=s.pwron; if(s.mgrand!=null) d.mgrand=s.mgrand;   // count: 16 before v0.13
    s.names.forEach((n,i)=>d['n'+i]=n);
    r=await post('/api/settings/dmx',d); if(!r.ok) throw r.text;
    if(s.max){ const mx={}; s.max.forEach((m,i)=>mx['m'+i]=m); r=await post('/api/settings/limits',mx); if(!r.ok) throw r.text; }
    for(const sc of b.presets){
      if(sc.n<2){                                           // preset 1 (Off): only its house lights
        if(sc.house){ r=await post('/api/presets/save',{n:1,house:sc.house.map(x=>x[0]+':'+x[1]).join(',')}); if(!r.ok) throw 'Preset 1: '+r.text; }
        continue;
      }
      note('Restoring preset '+sc.n+'…');
      r=await post('/api/presets/save',{n:sc.n,name:sc.name,levels:sc.levels.join(','),fade:sc.fade==null?'':sc.fade,op:sc.op?'1':'0',
        ...(sc.zone!=null?{zone:sc.zone?'1':'0'}:{}),...(sc.zones!=null?{zones:sc.zones}:{}),
        ...(sc.house?{house:sc.house.map(x=>x[0]+':'+x[1]).join(',')}:{})});
      if(!r.ok) throw 'Preset '+sc.n+': '+r.text;
    }
    if(b.deckMaxBright){ const dk={maxBright:b.deckMaxBright}; if(b.deckCorner!=null) dk.corner=b.deckCorner; if(b.deckNames!=null) dk.names=b.deckNames?1:0;
      (b.deckColours||[]).forEach((c,i)=>dk['c'+i]=c);
      r=await post('/api/settings/deck',dk); if(!r.ok) throw r.text; }
    const oh=(b.secrets&&b.secrets.oper)||b.oper;         // the operator password (hash), with the passwords
    if(oh){ r=await post('/api/users/operator',{hash:oh}); if(!r.ok) throw r.text; }
)js"
