// ESP32-DMX-Deck-XL — the Deck's own styles (deck keys, fader strips, house lights), served as /deck.css
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Loaded after the shared /touch.css (src/webui/styles.h), which has everything else.
#pragma once
#include <Arduino.h>

const char DECK_CSS[] PROGMEM = R"rawliteral(
.strip.walk .lbl,.strip.walk .v{color:#e67e22;}
.strip.walk .fill,.strip.walk .knob{background:#e67e22;}
.strips.cols.c16 .fader{height:220px;}
.key{width:72px; height:72px; flex:none; border-radius:8px; background:#000; color:#fff; display:flex;
  align-items:center; justify-content:center; text-align:center; padding:4px; box-sizing:border-box;
  font:bold 15px/1.15 system-ui, sans-serif; overflow-wrap:anywhere; overflow:hidden;}
.key.active{background:#2ecc71; color:#000;}
.deck-bar{display:flex; align-items:center; justify-content:space-between; gap:10px; flex-wrap:wrap; margin:0 auto 15px; max-width:900px;}
.deck{container-type:inline-size; display:grid; grid-template-columns:repeat(8, 1fr); gap:clamp(3px, 1.2vw, 12px);
  max-width:900px; margin:0 auto 15px; padding:clamp(8px, 3vw, 20px); background:#1b1b1b; border-radius:18px;
  box-shadow:0 4px 12px rgba(0,0,0,.4);}
.dkey{aspect-ratio:1; min-height:0; min-width:0; border:0; border-radius:12%; background:#000; color:#fff; padding:6%;
  display:flex; align-items:center; justify-content:center; text-align:center; text-decoration:none;
  font:bold clamp(7px, 2.3cqw, 17px)/1.15 system-ui, sans-serif; overflow-wrap:anywhere; overflow:hidden;
  position:relative; cursor:pointer; touch-action:manipulation; box-shadow:inset 0 0 0 1px #333;}
.dkey:active{transform:scale(.93);}
.dkey.active{background:#2ecc71; color:#000;}
.dkey.other{color:#777; font-weight:normal;}
.dkey.light{flex-direction:column;}
.dkey.pinned{box-shadow:inset 0 0 0 3px #4db2ff !important;}
.dkey.pinned::after{content:"📌"; position:absolute; top:3%; right:5%; font-size:.75em;}
.dkey.fn{flex-direction:column; color:#ddd; font-weight:normal;}
.dkey small{display:block; font-weight:bold; color:inherit; font-size:1.15em; margin-top:.2em;}
.deck.editing .dkey.fn{opacity:.35;}
.dkey.other:disabled{cursor:default;}
a.dkey.other{color:#bbb;}
.deck.editing .dkey.other{opacity:.35;}
.deck.editing .dkey.can{box-shadow:inset 0 0 0 3px #f39c12;}
.dkey.addrk{flex-direction:column; font:normal clamp(8px, 3.1cqw, 18px)/1.3 system-ui, sans-serif; padding:0 1px !important; white-space:nowrap;}
.deck.editing .dkey.fn.page{opacity:1; box-shadow:inset 0 0 0 3px #f39c12;}
.deck.editing .dkey.can::after{content:"✎"; position:absolute; top:3%; right:6%; font-size:.85em; color:#f39c12;}
.deck.editing .dkey.lit.can{box-shadow:inset 0 0 0 3px #f39c12, inset 0 0 0 5px rgba(0,0,0,.7);}
.deck.editing .dkey.lit.cur{box-shadow:inset 0 0 0 3px var(--accent), inset 0 0 0 5px rgba(0,0,0,.7) !important;}
.deck.editing .dkey.lit.can::after{color:#000; top:8%; right:9%;}
.deck.editing .dkey.no{opacity:.45;}
.deck.editing .dkey.no::after{content:"🔒"; position:absolute; top:3%; right:5%; font-size:.6em;}
.dkey.cur{box-shadow:inset 0 0 0 3px var(--accent) !important;}
.dkey.drawn{padding:0; overflow:hidden;}
.dkey .kimg{width:100%; height:100%; display:block; image-rendering:auto; border-radius:inherit;}
.key-btn{border:0; padding:0; background:none; cursor:pointer; border-radius:8px; touch-action:manipulation;}
.key-btn:active .key{transform:scale(.93);}
.key-btn:focus-visible{outline:3px solid var(--accent); outline-offset:2px;}
.preset .touch-button:disabled{opacity:1; cursor:default;}
.preset{display:flex; gap:14px; align-items:center;}
.preset-info{flex:1; min-width:0;}
.preset-info b{overflow-wrap:anywhere;}
.dirty{color:#e67e22; font-size:.8em;}
.names{display:grid; grid-template-columns:repeat(auto-fill, minmax(150px, 1fr)); gap:0 12px;}
.deck{background:#0e0e0e;}
.status.console-box{display:block; background:#4a5567; color:var(--on-color);}
.status.held-box{display:block; background:#2d3848; color:var(--on-color); border:1px solid #6b778a;}
.deck.console .dkey{cursor:default;}
.dkey.stkey{flex-direction:column;}
.dkey.stkey.on{color:#d5dbe2; font-weight:bold;}
.dkey .sub{display:block; font-size:.7em; font-weight:normal; color:#9aa5b4; margin-top:.2em;}
.card-cols.top{align-items:flex-start;}
.card-cols.top > .col > .card{flex:none;}
@media (max-width:639px){
  .card-cols.top > .col{display:contents;}
  .card-cols.top > .col > .card{flex:1 1 100%;}
  .card-cols.top #device{order:9;}
}
.preset-cols{justify-content:center; align-items:flex-start;}
.card-cols > .deck-card{flex:0 1 620px;}
.card-cols > #editor{flex:1 1 380px;}
#start-row{justify-content:center;}
.tabbar .tabs .xl{display:none;}
@media (min-width:1000px){
  .tabbar .tabs .xl{display:inline;}
}
.pinline b{color:#dde2e8; font-weight:600;}
.pinline .dot{display:inline-block; width:8px; height:8px; border-radius:50%; margin-right:6px; vertical-align:1px;}
.container.wide{max-width:1240px;}
.preset-cols > #editor{flex:1 1 360px;}
.status.pick-box{display:block; background:#b9770e; color:#fff;}
#deckCard{max-width:900px; margin:0 auto 15px;}
.toolbar{display:flex; flex-wrap:wrap; align-items:center; justify-content:center; gap:12px 16px; padding:14px;}
.toolbar .modeseg{flex:0 1 360px; margin:0;}
.toolbar .tb-row{display:flex; flex-wrap:wrap; align-items:center; justify-content:center; gap:10px;}
.toolbar .tb-prev{flex:1 1 100%; order:9; max-width:460px; margin:4px auto 0;}
#typeSeg{margin:0;}
#typeSeg button{min-height:48px;}
.onkey{display:flex; align-items:center; gap:12px; margin:12px 0 4px;}
.onkey label{flex:none; margin:0;}
.onkey select{flex:1; min-width:0; margin:0;}
.toolbar .tb-prev .hint{margin:4px 0 0; text-align:center;}
.toolbar .touch-button{width:auto; margin:0; min-height:48px; padding:10px 18px;}
.toolbar .tb-what{color:#dde2e8; text-align:center;}
.toolbar .tb-what small{display:block; color:#93a0b3; font-size:.85em;}
.toolbar #tbUndo{flex-basis:100%;}
.toolbar .ed-note{flex-basis:100%; text-align:center; margin:0; min-height:0;}
.toolbar .ed-note:empty{display:none;}
.toolbar.edit-mode,#fadersCard.edit-mode,#deckCard.edit-mode{box-shadow:inset 0 0 0 2px #e0a030;}
.toolbar.edit-mode .modeseg button.on{background:#b9770e;}
#fadersCard.edit-mode h2{color:#f0c27b !important;}
.hhead{display:flex; align-items:center; justify-content:space-between;}
.hide-btn{border:0; background:none; color:#93a0b3; font-size:.75em; font-weight:600; cursor:pointer; padding:4px 0 4px 12px;}
.house.folded .hbody{display:none;}
.house.folded h2{margin-bottom:0; border-bottom:0; padding-bottom:0;}
.hbody{margin-top:10px;}
.hrowsl #hdim{margin-bottom:14px;}
.hbody.nodim #hdim{display:none;}
.hcols{display:flex; gap:16px; align-items:stretch;}
.hcols #hdim{display:flex; gap:4px; flex:none;}
.hcols #hdim .strip{width:calc(var(--g) + 30px);}
@media (max-width:600px){
  .hrowsl .tiles{grid-template-columns:1fr 1fr;}
  .hcols .tiles{grid-template-columns:1fr;}
}
@media (min-width:900px){
  .hcols .tiles{grid-template-columns:repeat(4, 1fr); grid-auto-rows:1fr; align-content:stretch;}
}
.tile{border:1px solid #3a4658; background:#121a26; color:#d5dbe2; border-radius:10px; padding:12px 10px; text-align:left;
  font-size:1em; display:flex; flex-direction:column; gap:4px; min-height:64px; cursor:pointer; -webkit-user-select:none; user-select:none;}
.tile small{font-size:.85em; color:#93a0b3;}
.tile.on{background:var(--accent-btn); border-color:var(--accent-btn); color:var(--on-color);}
.tile.on small{color:var(--on-color);}
.tile:disabled{cursor:default;}
.tile.off-line{opacity:.5; border-style:dashed;}
.strip.offline{opacity:.5;}
.hrows .hrow{display:flex; align-items:center; gap:10px; padding:8px 0; border-bottom:1px solid #2d3848; flex-wrap:wrap;}
.hrows .hrow:last-child{border-bottom:0;}
.hrow .hn{flex:1 1 140px; min-width:0;}
.hrow .seg{flex:0 0 auto;}
.hrow .seg button{padding:8px 12px; font-size:.95em;}
.hrow .lvl{flex:1 1 100%; display:flex; align-items:center; gap:12px;}
.hrow .lvl input{flex:1;}
.hrow .lvl input::-webkit-slider-runnable-track{background:#3a4658;}
.hrow .lvl input::-moz-range-track{background:#3a4658;}
.hrow .lvl .v{width:36px; text-align:right; font-variant-numeric:tabular-nums;}
#houseEd{box-shadow:inset 0 0 0 2px #e0a030;}
#houseEd h2{color:#f0c27b !important;}
input.cred{background:#161d28; color:#9aa6b5; border-color:#323d4e; font-family:ui-monospace, Menlo, Consolas, monospace; font-size:.95em;}
input.cred:focus{color:#dde2e8;}
input.cred:-webkit-autofill,input.cred:-webkit-autofill:focus{-webkit-box-shadow:0 0 0 1000px #161d28 inset; -webkit-text-fill-color:#9aa6b5; caret-color:#dde2e8;}
.hset input:-webkit-autofill{-webkit-box-shadow:0 0 0 1000px #1b2230 inset; -webkit-text-fill-color:#dde2e8;}
.hsec{margin:22px 0 6px; padding-top:16px; border-top:1px solid #3a4658;}
.status-item + .hsec{border-top:0; padding-top:4px;}
.hsave{margin-top:18px; padding-top:16px; border-top:1px solid #3a4658;}
/* The House lights card is one column of the card flow (at most about 600 px), so a
   light's settings take three rows: type; name and address; lowest and buttons. */
.hset{display:grid; grid-template-columns:14px minmax(0,1fr) minmax(0,1fr); gap:8px; align-items:center; padding:8px 0; border-bottom:1px solid #2d3848;}
.hset input,.hset select{margin:0; min-width:0; width:100%;}
.hset select{padding-left:12px;}
@media all{
  .hset .htype{grid-column:2 / 4; grid-row:1; display:flex; gap:12px;}
  .hset .htype select{flex:1;}
  .hset .hn{grid-column:2; grid-row:2;}
  .hset .hnode{grid-column:3; grid-row:2;}
  .hset .hmin{grid-column:2; grid-row:3;}
  .hset span.hmin{display:none;}
  .hset .hbtns{grid-column:3; grid-row:3; justify-content:flex-end;}
  .hset .hbtns button{width:40px;}
}
.hset .hbtns{display:flex; gap:4px;}
.hset .hbtns button{width:44px; height:44px; border:1px solid #3a4658; background:#121a26; color:#d5dbe2; border-radius:8px; font-size:1em;}
.hset .hbtns button:disabled{opacity:.35;}
.hset .hdemo{display:flex; align-items:center; gap:10px; flex:none; margin:0; cursor:pointer;}
.hset .hdemo input{width:26px; height:26px; flex:none;}
.hset .hmin{display:flex; align-items:center; gap:6px; white-space:nowrap; color:#93a0b3;}
.hset .hmin input{width:78px; flex:0 1 78px; min-width:44px; padding-left:8px; padding-right:4px;}
.hdot{color:#5a6676; font-size:1.1em; cursor:default;}
.hdot.on{color:#2ecc71;}
.strips.cols{grid-template-columns:repeat(var(--n,8),minmax(0,1fr))}
)rawliteral";
