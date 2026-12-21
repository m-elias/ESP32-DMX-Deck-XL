// ESP32-DMX-Deck-XL — touch-friendly web UI styles
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Adapted from TouchFriendlyStyles.h in Firmware_Teensy_AiO-New-Dawn
// (https://github.com/m-elias/Firmware_Teensy_AiO_26), which is
// copyright 2025 by the AOG Group and licensed under the GNU GPL v3 or later.
// Additions for this project are marked "DMX-Deck additions".

#pragma once
#include <Arduino.h>

const char TOUCH_CSS[] PROGMEM = R"rawliteral(
/* Reset and base styles */
* {
    box-sizing: border-box;
    -webkit-tap-highlight-color: transparent;
}

body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, sans-serif;
    font-size: 18px; /* Larger base font for readability */
    line-height: 1.6;
    margin: 0;
    padding: 0;
    background: linear-gradient(135deg, #1e3c72 0%, #2a5298 100%);
    background-attachment: fixed;
    color: #ffffff;
    -webkit-text-size-adjust: 100%; /* Prevent font scaling in landscape */
}

.container {
    max-width: 1024px;
    margin: 0 auto;
    padding: 15px;
}

/* Typography */
h1 {
    font-size: 28px;
    margin: 15px 0 10px;
    color: #ffffff;
    text-align: center;
}

h2 {
    font-size: 20px;
    margin: 15px 0 10px;
    color: #ffffff;
    border-bottom: 2px solid rgba(255, 255, 255, 0.3);
    padding-bottom: 8px;
    text-align: center;
}

/* Touch-friendly buttons */
.touch-button {
    display: block;
    padding: 20px 25px;
    background: var(--accent);
    color: white;
    text-decoration: none;
    border-radius: 10px;
    font-size: 20px;
    text-align: center;
    transition: all 0.2s;
    border: none;
    cursor: pointer;
    min-height: 60px; /* Ensure minimum touch target */
    display: flex;
    align-items: center;
    justify-content: center;
}

.touch-button:active {
    background: var(--accent-dk);
    transform: scale(0.98);
}

/* Status indicators */
.status {
    padding: 15px;
    background: #ecf0f1;
    border-radius: 10px;
    margin: 15px 0;
    font-size: 18px;
    text-align: center;
}

.status.success {
    background: #2ecc71;
    color: white;
}

.status.error {
    background: #e74c3c;
    color: white;
}

/* Form elements */
.form-group {
    margin: 15px 0;
    color: #2c3e50;
}

label {
    display: block;
    font-size: 18px;
    margin-bottom: 10px;
    font-weight: 500;
    color: #2c3e50;
}

input[type="text"],
input[type="number"],
input[type="password"],
select {
    width: 100%;
    padding: 15px;
    font-size: 18px;
    border: 2px solid #bdc3c7;
    border-radius: 8px;
    background: white;
    -webkit-appearance: none; /* Remove iOS styling */
}

input[type="text"]:focus,
input[type="number"]:focus,
input[type="password"]:focus,
select:focus {
    outline: none;
    border-color: var(--accent);
}

/* Touch-friendly toggle switches */
.toggle-switch {
    position: relative;
    display: inline-block;
    width: 80px;
    height: 44px;
}

.toggle-switch input {
    opacity: 0;
    width: 0;
    height: 0;
}

.toggle-slider {
    position: absolute;
    cursor: pointer;
    top: 0;
    left: 0;
    right: 0;
    bottom: 0;
    background-color: #ccc;
    border-radius: 34px;
    transition: .3s;
}

.toggle-slider:before {
    position: absolute;
    content: "";
    height: 36px;
    width: 36px;
    left: 4px;
    bottom: 4px;
    background-color: white;
    border-radius: 50%;
    transition: .3s;
}

input:checked + .toggle-slider {
    background-color: #2ecc71;
}

input:checked + .toggle-slider:before {
    transform: translateX(36px);
}

/* Touch-friendly sliders */
input[type="range"] {
    -webkit-appearance: none;
    width: 100%;
    height: 44px;
    background: transparent;
    margin: 10px 0;
}

input[type="range"]::-webkit-slider-track {
    width: 100%;
    height: 8px;
    background: #bdc3c7;
    border-radius: 4px;
}

input[type="range"]::-webkit-slider-thumb {
    -webkit-appearance: none;
    width: 44px;
    height: 44px;
    background: var(--accent);
    border-radius: 50%;
    cursor: pointer;
    margin-top: -18px;
}

/* Grid layout for tablets */
.grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(300px, 1fr));
    gap: 15px;
    margin: 15px 0;
}

.card {
    background: white;
    border-radius: 10px;
    padding: 15px;
    box-shadow: 0 2px 5px rgba(0,0,0,0.1);
    margin-bottom: 15px;
    color: #2c3e50;
}

/* Responsive tables */
.table-container {
    overflow-x: auto;
    -webkit-overflow-scrolling: touch;
}

table {
    width: 100%;
    border-collapse: collapse;
    font-size: 16px;
}

th, td {
    padding: 15px;
    text-align: left;
    border-bottom: 1px solid #ecf0f1;
}

/* Loading spinner */
.spinner {
    display: inline-block;
    width: 40px;
    height: 40px;
    border: 4px solid #f3f3f3;
    border-top: 4px solid var(--accent);
    border-radius: 50%;
    animation: spin 1s linear infinite;
}

@keyframes spin {
    0% { transform: rotate(0deg); }
    100% { transform: rotate(360deg); }
}

/* Status items in cards */
.status-item {
    display: flex;
    justify-content: space-between;
    padding: 10px 0;
    border-bottom: 1px solid #ecf0f1;
    font-size: 18px;
}

.status-item:last-child {
    border-bottom: none;
}

.status-item span:last-child {
    font-weight: 600;
    color: #2c3e50;
}

/* Info section */
.info {
    margin-top: 40px;
    padding: 20px;
    background: rgba(255, 255, 255, 0.15);
    border-radius: 10px;
    text-align: center;
    font-size: 16px;
    color: #ffffff;
    font-weight: 500;
}

.info p {
    margin: 5px 0;
}

.info span {
    color: #ffffff;
    font-weight: 600;
}

/* Media queries for different tablet sizes */
@media (max-width: 768px) {
    body {
        font-size: 16px;
    }
    
    h1 {
        font-size: 28px;
    }
    
    .container {
        padding: 15px;
    }
    
    .touch-button {
        padding: 15px 20px;
        font-size: 18px;
    }
}

/* Disable hover effects on touch devices */
@media (hover: none) {
    .touch-button:hover {
        background: var(--accent);
    }
}
/* ---- DMX-Deck additions ---- */
.badge { display:inline-block; padding:2px 12px; border-radius:12px; font-size:15px; font-weight:600; }
.badge.ok { background:#2ecc71; color:#fff; }
.badge.warn { background:#f39c12; color:#fff; }
.badge.ap { background:#9b59b6; color:#fff; }
.net-list { list-style:none; padding:0; margin:0; }
.net-list li { display:flex; justify-content:space-between; align-items:center; padding:14px 10px;
  border-bottom:1px solid #ecf0f1; cursor:pointer; min-height:52px; }
.net-list li:active { background:#ecf0f1; }
.net-list .rssi { color:#7f8c8d; font-size:15px; white-space:nowrap; margin-left:10px; }
.touch-button.secondary { background:#7f8c8d; }
.touch-button.danger { background:#e74c3c; }
.touch-button:disabled { opacity:.5; }
.row { display:flex; gap:10px; align-items:center; }
.row input { flex:1; }
.hint { color:#7f8c8d; font-size:15px; margin:6px 0 0; }
/* Page header: compact Home button and the title on one line */
#msg { display:none; }
.progress { height:14px; background:#ecf0f1; border-radius:7px; overflow:hidden; margin:10px 0 4px; }
.progress .bar { height:100%; width:0; background:var(--accent); transition:width .2s; }
.sig { display:inline-flex; align-items:center; gap:8px; white-space:nowrap; }
.sigbar { width:80px; height:10px; background:#ecf0f1; border-radius:5px; overflow:hidden; flex:none; }
.sigbar i { display:block; height:100%; border-radius:5px; }
input[type="range"]::-webkit-slider-runnable-track { height:8px; background:#bdc3c7; border-radius:4px; }
input[type="range"]::-moz-range-track { height:8px; background:#bdc3c7; border-radius:4px; }
input[type="range"]::-moz-range-thumb { width:40px; height:40px; border:0; background:var(--accent); border-radius:50%; }
/* Channel strips: label, fader, value. Rows (phone) or columns (tablet/desktop). */
.strip { user-select:none; -webkit-user-select:none; }
.strip .lbl { flex:none; line-height:1.15; min-width:0; }
.strip .lbl .num { display:block; font-size:.75em; color:#7f8c8d; min-height:1.15em; }
.strip .lbl .nm { display:-webkit-box; -webkit-line-clamp:2; -webkit-box-orient:vertical; overflow:hidden;
  font-weight:bold; overflow-wrap:anywhere; }                              /* names wrap to 2 lines */
.strip .v { flex:none; font-variant-numeric:tabular-nums; }
.strip.walk .lbl, .strip.walk .v { color:#e67e22; }
.strip.locked .knob { background:#95a5a6; }
/* --k = handle size, --g = grab area (set by the page script from the strip spacing) */
.strips { --k:40px; --g:52px; }
.fader { position:relative; --f:0; touch-action:pan-y; }
.fader::before, .fader .fill { content:""; position:absolute; background:#bdc3c7; border-radius:4px; }
.fader .fill { background:var(--accent); }
.fader .knob { position:absolute; width:var(--k); height:var(--k); border-radius:50%; background:var(--accent);
  box-shadow:0 1px 3px rgba(0,0,0,.3); touch-action:none; }                  /* only the handle grabs */
.fader .knob::after { content:""; position:absolute; border-radius:50%;
  inset:calc((var(--k) - var(--g)) / 2); }                                     /* grab area, up to 1.5x the handle */
.strip.walk .fill, .strip.walk .knob { background:#e67e22; }
.strips.rows .strip { display:flex; align-items:center; gap:10px; }
.strips.rows .strip .lbl { width:84px; }
.strips.rows .strip .v { width:36px; text-align:right; }
.strips.rows .fader { flex:1; height:calc(var(--k) + 4px); }
.strips.rows .fader::before { left:0; right:0; top:calc(50% - 4px); height:8px; }
.strips.rows .fader .fill { left:0; top:calc(50% - 4px); height:8px; width:calc(var(--k) / 2 + (100% - var(--k)) * var(--f)); }
.strips.rows .fader .knob { top:2px; left:calc((100% - var(--k)) * var(--f)); }
.strips.cols { display:grid; grid-template-columns:repeat(var(--n, 8), minmax(0, 1fr)); gap:14px 4px; }  /* --n per row */
.strips.cols .strip { display:flex; flex-direction:column; align-items:center; gap:6px; font-size:.85em; min-width:0; }
.strips.cols .strip .lbl { width:100%; text-align:center; font-size:clamp(.7em, calc(var(--k) / 3.2), 1em); }
.strips.cols .strip .lbl .nm { height:2.3em; }                             /* same height so faders line up */
.strips.cols .fader { width:calc(var(--k) + 4px); height:clamp(140px, 30vh, 220px); }
.strips.cols.c16 .fader { height:220px; }
.strips.cols .fader::before { top:0; bottom:0; left:calc(50% - 4px); width:8px; }
.strips.cols .fader .fill { left:calc(50% - 4px); width:8px; bottom:0; height:calc(var(--k) / 2 + (100% - var(--k)) * var(--f)); }
.strips.cols .fader .knob { left:2px; bottom:calc((100% - var(--k)) * var(--f)); }
.key { width:72px; height:72px; flex:none; border-radius:8px; background:#000; color:#fff; display:flex;
  align-items:center; justify-content:center; text-align:center; padding:4px; box-sizing:border-box;
  font:bold 15px/1.15 system-ui, sans-serif; overflow-wrap:anywhere; overflow:hidden; }
.key.active { background:#2ecc71; color:#000; }
/* Lights page: a copy of the 32-key deck (8 x 4), scaled to the screen */
.deck-bar { display:flex; align-items:center; justify-content:space-between; gap:10px; flex-wrap:wrap; margin:0 auto 15px; max-width:900px; }
.deck { container-type:inline-size; display:grid; grid-template-columns:repeat(8, 1fr); gap:clamp(3px, 1.2vw, 12px);
  max-width:900px; margin:0 auto 15px; padding:clamp(8px, 3vw, 20px); background:#1b1b1b; border-radius:18px;
  box-shadow:0 4px 12px rgba(0,0,0,.4); }
.dkey { aspect-ratio:1; min-height:0; min-width:0; border:0; border-radius:12%; background:#000; color:#fff; padding:6%;
  display:flex; align-items:center; justify-content:center; text-align:center; text-decoration:none;
  font:bold clamp(7px, 2.3cqw, 17px)/1.15 system-ui, sans-serif; overflow-wrap:anywhere; overflow:hidden;
  position:relative; cursor:pointer; touch-action:manipulation; box-shadow:inset 0 0 0 1px #333; }
.dkey:active { transform:scale(.93); }
.dkey.active { background:#2ecc71; color:#000; }
.dkey.other { color:#777; font-weight:normal; }
.dkey.fn { flex-direction:column; color:#ddd; font-weight:normal; }
.dkey small { display:block; font-weight:bold; color:inherit; font-size:1.15em; margin-top:.2em; }
.deck.editing .dkey.fn { opacity:.35; }
.dkey.other:disabled { cursor:default; }
a.dkey.other { color:#bbb; }
.deck.editing .dkey.other { opacity:.35; }
.deck.editing .dkey.can { box-shadow:inset 0 0 0 3px #f39c12; }
.dkey.addrk { flex-direction:column; font:normal clamp(8px, 3.1cqw, 18px)/1.3 system-ui, sans-serif; padding:0 1px !important; white-space:nowrap; }   /* page 2: name.local */
.deck.editing .dkey.fn.page { opacity:1; box-shadow:inset 0 0 0 3px #f39c12; }   /* More / Back: still usable while choosing */
.deck.editing .dkey.can::after { content:"✎"; position:absolute; top:3%; right:6%; font-size:.85em; color:#f39c12; }
.deck.editing .dkey.no { opacity:.45; }
.deck.editing .dkey.no::after { content:"🔒"; position:absolute; top:3%; right:5%; font-size:.6em; }
.dkey.cur { box-shadow:inset 0 0 0 3px var(--accent) !important; }
.dkey.drawn { padding:0; overflow:hidden; }
.dkey .kimg { width:100%; height:100%; display:block; image-rendering:auto; border-radius:inherit; }  /* smooth scaling: closer to how the real keys look */
.key-btn { border:0; padding:0; background:none; cursor:pointer; border-radius:8px; touch-action:manipulation; }
.key-btn:active .key { transform:scale(.93); }
.key-btn:focus-visible { outline:3px solid var(--accent); outline-offset:2px; }
.preset .touch-button:disabled { opacity:1; cursor:default; }   /* the "admin only" placeholder */
.preset { display:flex; gap:14px; align-items:center; }
.preset-info { flex:1; min-width:0; }
.preset-info b { overflow-wrap:anywhere; }
.dirty { color:#e67e22; font-size:.8em; }
.status.warn-box { display:block; background:#e67e22; color:#fff; }
.names { display:grid; grid-template-columns:repeat(auto-fill, minmax(150px, 1fr)); gap:0 12px; }
.stepper { display:flex; align-items:stretch; gap:6px; flex:1; min-width:0; }
.stepper input { flex:1; min-width:0; text-align:center; -moz-appearance:textfield; }
.stepper input::-webkit-inner-spin-button, .stepper input::-webkit-outer-spin-button { -webkit-appearance:none; margin:0; }
.stepper button { width:56px; flex:none; border:0; border-radius:10px; background:var(--accent); color:#fff;
  font-size:28px; line-height:1; cursor:pointer; touch-action:manipulation; user-select:none; -webkit-user-select:none; }
.stepper button:active { background:var(--accent-dk); }
.ed-note { color:#27ae60; font-weight:bold; min-height:1.3em; margin:6px 0 0; }
.seg { display:flex; border-radius:8px; overflow:hidden; border:1px solid #bdc3c7; }
.seg button { flex:1; border:0; padding:10px; background:#fff; color:#2c3e50; font-size:1em; cursor:pointer; }
.seg button.on { background:var(--accent); color:#fff; }
.btn-row { display:flex; gap:10px; flex-wrap:wrap; }
.btn-row .touch-button { flex:1; min-width:150px; white-space:nowrap; }   /* stack rather than wrap text */
.file-name { margin:8px 0 0; font-weight:bold; overflow-wrap:anywhere; }
.status-item { gap:12px; flex-wrap:wrap; align-items:center; }
.status-item span:last-child { text-align:right; margin-left:auto; }
.status a, .card a.addr { color:inherit; font-weight:600; text-decoration:underline; }
.card a.addr { color:var(--accent-lt); display:block; }

/* ---- Dark theme (DMX-Deck): easier on the eyes in a dim booth ---------- */
/* Accent colour: set by the admin (Settings > Appearance), served as /theme.css */
:root { color-scheme:dark; --accent:#4a8fcc;
  --accent-dk:color-mix(in srgb, var(--accent) 82%, #000);
  --accent-btn:color-mix(in srgb, var(--accent) 70%, #000);   /* deeper for buttons: light text reaches ~5:1 */
  --accent-btn-dk:color-mix(in srgb, var(--accent) 58%, #000);
  --accent-lt:color-mix(in srgb, var(--accent) 65%, #fff);
  --on-color:#d5dbe2; }                                  /* text on coloured buttons/badges: softer than white */
body { background:linear-gradient(135deg, #0b1322 0%, #13213a 100%) fixed; }
.card { background:#1c2533; color:#d5dbe2; box-shadow:0 2px 8px rgba(0,0,0,.45); }
.card h2 { color:#d5dbe2 !important; border-color:#2d3848 !important; }
.form-group, label, .status-item span:last-child { color:#d5dbe2; }
.status-item, th, td, .net-list li { border-color:#2d3848 !important; }
.status { background:#2d3848; }
input[type="text"], input[type="number"], input[type="password"], select {
  background:#121a26; color:#d5dbe2; border-color:#3a4658; }
input::placeholder { color:#6b778a; }
.hint, .strip .lbl .num, .net-list .rssi { color:#93a0b3; }
.touch-button.secondary { background:#4a5567; }
.net-list li:active { background:#2d3848; }
.progress, .sigbar { background:#2d3848; }
.fader::before { background:#3a4658; }
.seg { border-color:#3a4658; }
.seg button { background:#121a26; color:#d5dbe2; }
.seg button.on { background:var(--accent); color:#fff; }
/* Unselected choices still look like buttons: a raised slate tile with dividers */
.seg button { background:#3a4658; color:#e4e8ec; }
.seg button + button { border-left:1px solid #26303f; }
.seg button:not(.on):hover { background:#465468; }
/* Nothing to do: clearly greyed, not just another grey button */
.touch-button:disabled { opacity:.35; cursor:default; box-shadow:none; transform:none; }
.toggle-slider { background-color:#4a5567; }
.info { background:rgba(255,255,255,.08); }
.deck { background:#0e0e0e; }
.ed-note { color:#2ecc71; }
.card { background:#26303f; }
input[type="text"], input[type="number"], input[type="password"], select { background:#1a2230; }
.status-item, th, td, .net-list li { border-color:#36414f !important; }
.touch-button, .stepper button, .seg button.on, .badge, .status.success, .status.error, .status.warn-box { color:var(--on-color); }
.touch-button svg { fill:var(--on-color); }
.badge.ok { background:#1e8449; }
.status.success { background:#1e8449; }
.toggle-slider:before { background-color:#cfd5dd; }
input:checked + .toggle-slider { background-color:#1e8449; }
/* Contrast (WCAG AA, 4.5:1) for text on coloured surfaces */
.touch-button, .stepper button, .seg button.on { background:var(--accent-btn); }
.touch-button:active, .stepper button:active { background:var(--accent-btn-dk); }
.touch-button.secondary { background:#4a5567; }
.touch-button.danger, .status.error { background:#b03a2e; }
.badge.ok, .status.success, input:checked + .toggle-slider { background:#1a7342; }
.badge.ap { background:#7d3c98; }
.badge.warn { background:#f39c12; color:#1a1a1a; }            /* dark text on yellow/orange */
.status.warn-box { background:#a84d0c; color:var(--on-color); }   /* deeper orange, light text 4.7:1 */
.warn-box .touch-button { background:rgba(0,0,0,.3) !important; color:var(--on-color) !important; }
.badge { background:#4a5567; color:var(--on-color); }
.badge.ok { background:#1a7342; }
.badge.warn { background:#f39c12; color:#1a1a1a; }
/* Console hand-off */
.status.console-box { display:block; background:#4a5567; color:var(--on-color); }
.status.held-box { display:block; background:#2d3848; color:var(--on-color); border:1px solid #6b778a; }
.deck.console .dkey { cursor:default; }   /* colours come from the device (same as the deck) */
.dkey.stkey { flex-direction:column; }
.dkey.stkey.on { color:#d5dbe2; font-weight:bold; }
.dkey .sub { display:block; font-size:.7em; font-weight:normal; color:#9aa5b4; margin-top:.2em; }
/* Drop-down lists: a chevron, since the native arrow is hidden */
select { padding-right:48px; cursor:pointer;
  background-image:url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' width='16' height='10' viewBox='0 0 16 10'%3E%3Cpath d='M1 1l7 7 7-7' fill='none' stroke='%23cfd5dd' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'/%3E%3C/svg%3E");
  background-repeat:no-repeat; background-position:right 18px center; background-size:16px 10px; }
/* Settings: cards side by side (300 px+ each). Cards in a row stretch to the
   same height, and a row's cards widen to fill it, so there are no gaps. */
.card-cols { display:flex; flex-wrap:wrap; gap:15px; margin-bottom:15px; }
.card-cols > .card { flex:1 1 300px; margin:0; min-width:0; }
/* A column of cards inside a row (e.g. two short cards beside a tall one) */
.card-cols > .col { flex:1 1 300px; display:flex; flex-direction:column; gap:15px; min-width:0; }
.card-cols > .col > .card { margin:0; flex:1 1 auto; }
/* Cards keep their own height (no stretching to the tallest in the row). */
.card-cols.top { align-items:flex-start; }
.card-cols.top > .col > .card { flex:none; }
/* Phones: the danger card (factory reset) goes last. */
@media (max-width:639px) { .card-cols.top > .col { display:contents; } .card-cols.top > .col > .card { flex:1 1 100%; } .card-cols.top #device { order:9; } }
/* Home: the navigation buttons sit in cards; Configuration gets two columns when wide */
/* Presets: the deck keeps a sensible size; the editor sits beside it when there is room */
.preset-cols { justify-content:center; align-items:flex-start; }
.card-cols > .deck-card { flex:0 1 620px; }
.card-cols > #editor { flex:1 1 380px; }
/* A lone button in a card sits centred under the card's title */
.card > .touch-button { display:flex; width:fit-content; margin-left:auto; margin-right:auto; }
#start-row { justify-content:center; }
.card > .status-item + .touch-button, .card > .hint + .touch-button { margin-top:12px; }   /* e.g. Sign out under "Signed in as" */
/* Info rows as small tiles. Flex-wrap: each row's tiles stretch to fill
   the width, so there are never empty gaps (2 across on a phone). */
.tiles { display:flex; flex-wrap:wrap; gap:8px; margin:4px 0 12px; }
.tiles .status-item { flex:1 1 140px; flex-direction:column; align-items:flex-start; justify-content:flex-start; gap:4px;
  background:#1d2532; border:0 !important; border-radius:10px; padding:8px 12px; margin:0; min-width:0; }
.tiles .status-item > span:first-child { font-size:.8em; color:#93a0b3; }
.tiles .status-item > span:last-child, .tiles .status-item > label { font-size:1em; text-align:left; overflow-wrap:anywhere; }
.tiles .status-item a.addr { display:block; }
.tiles .badge { white-space:nowrap; text-align:left; line-height:1.4; }
.tiles .sig { white-space:normal; flex-wrap:wrap; justify-content:flex-start; }
.tiles .status-item > *:last-child { margin-left:0; text-align:left; }   /* values sit under their label */
.stepper { max-width:380px; }                 /* number fields don't need the full card width */
/* Tab bar: one row, sticks to the top. Short labels on phones. */
.tabbar { position:sticky; top:0; z-index:8; background:#16202e; border-bottom:1px solid #2c3a4e; }
.tabbar .tabs { display:flex; max-width:1024px; margin:0 auto; border:1px solid #3a4658; border-radius:8px; overflow:hidden; }
.tabbar { padding:8px 10px; }
.tabbar .tabs a { flex:1 1 0; text-align:center; padding:11px 2px; color:#d5dbe2; background:#1a2230; text-decoration:none;
  font-size:14px; white-space:nowrap; }
.tabbar .tabs a + a { border-left:1px solid #3a4658; }
.tabbar .tabs a.on { background:var(--accent-btn); color:var(--on-color); }
.tabbar .tabs .lg { display:none; }
.tabbar .tabs .xl { display:none; }
@media (min-width:1000px) { .tabbar .tabs .xl { display:inline; } }
@media (min-width:640px) { .tabbar .tabs .lg { display:inline; } .tabbar .tabs .sm { display:none; } .tabbar .tabs a { font-size:16px; } }
.tabbar .tabs.op { border:0; justify-content:space-between; align-items:center; padding:8px 15px; color:#b8c2cc; font-size:14px; }
.tabbar .tabs.op a { flex:none; padding:6px 0; border:0; color:#dde2e8; text-decoration:underline; }
.pinline { max-width:1024px; margin:6px auto 0; padding:0 10px; font-size:clamp(11px, 3.3vw, 13px); color:#b8c2cc; text-align:center;
  white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
.pinline b { color:#dde2e8; font-weight:600; }
.pinline .dot { display:inline-block; width:8px; height:8px; border-radius:50%; margin-right:6px; vertical-align:1px; }
.dot.ok { background:#2ecc71; } .dot.mid { background:#f0a030; } .dot.bad { background:#e74c3c; }
/* Presets page: deck + live faders on the left, editor on the right when wide */
.container.wide { max-width:1240px; }
.preset-cols > #editor { flex:1 1 360px; }
/* Tabs: on wide screens the labels read like the card titles */
@media (min-width:900px) { .tabbar .tabs a { font-size:18px; font-weight:600; padding:12px 4px; } }
/* Operator bar: same look as the tabs */
.tabbar .tabs.op { border:1px solid #3a4658; padding:0; }
.tabbar .tabs.op span { flex:1; padding:11px 14px; background:#1a2230; text-align:left; }
.tabbar .tabs.op a { flex:none; padding:11px 18px; text-decoration:none; border-left:1px solid #3a4658; }
/* Lights page */
.banner-slot { margin:0 0 15px; height:42px; }   /* fixed: a banner can never move the cards */
.banner-slot .status { height:42px; box-sizing:border-box; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
.banner-slot .status { margin:0; padding:8px 14px; font-size:16px; line-height:1.4; border:1px solid transparent; }
.banner-slot .status.ghost { visibility:hidden; display:block; }
.banner-slot .status + .status { margin-top:8px; }
.bn-btn { margin:-4px 0 -4px 10px; padding:2px 12px; border-radius:6px; border:1px solid currentColor; background:transparent; color:inherit; font-size:15px; cursor:pointer; }
.status.pick-box { display:block; background:#b9770e; color:#fff; }
#deckCard { max-width:640px; margin:0 auto 15px; }
.toolbar { display:flex; flex-wrap:wrap; align-items:center; justify-content:center; gap:12px 16px; padding:14px; }
.toolbar .modeseg { flex:0 1 360px; margin:0; }
.toolbar .tb-row { display:flex; flex-wrap:wrap; align-items:center; justify-content:center; gap:10px; }
.toolbar .touch-button { width:auto; margin:0; min-height:48px; padding:10px 18px; }
.toolbar .tb-what { color:#dde2e8; text-align:center; }
.toolbar .tb-what small { display:block; color:#93a0b3; font-size:.85em; }
.toolbar .ed-note { flex-basis:100%; text-align:center; margin:0; min-height:0; }
.toolbar .ed-note:empty { display:none; }
/* Edit mode: amber accents so it never looks like Live */
.toolbar.edit-mode, #fadersCard.edit-mode, #deckCard.edit-mode { box-shadow:inset 0 0 0 2px #e0a030; }
.toolbar.edit-mode .modeseg button.on { background:#b9770e; }
#fadersCard.edit-mode h2 { color:#f0c27b !important; }
.opt-grid { display:grid; grid-template-columns:repeat(auto-fit,minmax(260px,1fr)); gap:10px 24px; margin-top:16px;
  padding-top:14px; border-top:1px solid #3a4658; align-items:start; }
/* House lights: dimmer faders follow the main faders; switches are on/off tiles */
.hhead { display:flex; align-items:center; justify-content:space-between; }
.hide-btn { border:0; background:none; color:#93a0b3; font-size:.75em; font-weight:600; cursor:pointer; padding:4px 0 4px 12px; }
.house.folded .hbody { display:none; }
.house.folded h2 { margin-bottom:0; border-bottom:0; padding-bottom:0; }
.hbody { margin-top:10px; }
.hrowsl #hdim { margin-bottom:14px; }
.hbody.nodim #hdim { display:none; }
.hcols { display:flex; gap:16px; align-items:stretch; }
.hcols #hdim { display:flex; gap:4px; flex:none; }
.hcols #hdim .strip { width:calc(var(--g) + 30px); }
.tiles { display:grid; grid-template-columns:repeat(auto-fill, minmax(150px, 1fr)); gap:8px; flex:1; align-content:start; }
@media (max-width:600px){ .hrowsl .tiles { grid-template-columns:1fr 1fr; } .hcols .tiles { grid-template-columns:1fr; } }
@media (min-width:900px){ .hcols .tiles { grid-template-columns:repeat(4, 1fr); grid-auto-rows:1fr; align-content:stretch; } }
.tile { border:1px solid #3a4658; background:#121a26; color:#d5dbe2; border-radius:10px; padding:12px 10px; text-align:left;
  font-size:1em; display:flex; flex-direction:column; gap:4px; min-height:64px; cursor:pointer; -webkit-user-select:none; user-select:none; }
.tile small { font-size:.85em; color:#93a0b3; }
.tile.on { background:var(--accent-btn); border-color:var(--accent-btn); color:var(--on-color); }
.tile.on small { color:var(--on-color); }
.tile:disabled { cursor:default; }
.tile.off-line { opacity:.5; border-style:dashed; }
.strip.offline { opacity:.5; }
.hrows .hrow { display:flex; align-items:center; gap:10px; padding:8px 0; border-bottom:1px solid #2d3848; flex-wrap:wrap; }
.hrows .hrow:last-child { border-bottom:0; }
.hrow .hn { flex:1 1 140px; min-width:0; }
.hrow .seg { flex:0 0 auto; }
.hrow .seg button { padding:8px 12px; font-size:.95em; }
.hrow .lvl { flex:1 1 100%; display:flex; align-items:center; gap:12px; }
.hrow .lvl input { flex:1; }
.hrow .lvl input::-webkit-slider-runnable-track { background:#3a4658; }
.hrow .lvl input::-moz-range-track { background:#3a4658; }
.hrow .lvl .v { width:36px; text-align:right; font-variant-numeric:tabular-nums; }
#houseEd { box-shadow:inset 0 0 0 2px #e0a030; }
#houseEd h2 { color:#f0c27b !important; }
/* Logins (house lights): muted, so they read as "set once, leave alone" */
input.cred { background:#161d28; color:#9aa6b5; border-color:#323d4e; font-family:ui-monospace, Menlo, Consolas, monospace; font-size:.95em; }
input.cred:focus { color:#dde2e8; }
input.cred:-webkit-autofill, input.cred:-webkit-autofill:focus { -webkit-box-shadow:0 0 0 1000px #161d28 inset; -webkit-text-fill-color:#9aa6b5; caret-color:#dde2e8; }
.hset input:-webkit-autofill { -webkit-box-shadow:0 0 0 1000px #1b2230 inset; -webkit-text-fill-color:#dde2e8; }
/* Settings > House lights: sections split by a line */
.hsec { margin:22px 0 6px; padding-top:16px; border-top:1px solid #3a4658; }
.status-item + .hsec { border-top:0; padding-top:4px; }
.hsave { margin-top:18px; padding-top:16px; border-top:1px solid #3a4658; }
/* Settings: the house lights list */
.hset { display:grid; grid-template-columns:14px 215px 1fr 1fr 165px auto; gap:8px; align-items:center; padding:8px 0; border-bottom:1px solid #2d3848; }
.hset input, .hset select { margin:0; min-width:0; width:100%; }
.hset select { padding-left:12px; }
@media (max-width:600px){
  .hset { grid-template-columns:14px 1fr 1fr; }
  .hset select { grid-column:2 / 4; grid-row:1; }
  .hset .hn { grid-column:2; grid-row:2; } .hset .hnode { grid-column:3; grid-row:2; }
  .hset .hmin { grid-column:2; grid-row:3; } .hset span.hmin { display:none; }
  .hset .hbtns { grid-column:3; grid-row:3; justify-content:flex-end; }
  .hset .hbtns button { width:40px; }
}
.hset .hbtns { display:flex; gap:4px; }
.hset .hbtns button { width:44px; height:44px; border:1px solid #3a4658; background:#121a26; color:#d5dbe2; border-radius:8px; font-size:1em; }
.hset .hbtns button:disabled { opacity:.35; }
.hset .hmin { display:flex; align-items:center; gap:6px; white-space:nowrap; color:#93a0b3; }
.hset .hmin input { width:78px; flex:none; padding-left:12px; padding-right:8px; }
.hdot { color:#5a6676; font-size:1.1em; cursor:default; } .hdot.on { color:#2ecc71; }
/* Page text a touch below pure white (deck keys stay white, like the real deck) */
body, h1, h2 { color:#dde2e8; }
)rawliteral";
