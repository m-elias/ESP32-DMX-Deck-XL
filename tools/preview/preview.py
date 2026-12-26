#!/usr/bin/env python3
"""Screenshot the firmware's web pages with made-up device data.

usage: preview.py [page ...]   (page = home network firmware users dmx settings presets login setup)
Writes shots/<page>-desktop.png and shots/<page>-phone.png.
Options via env: MODE=console|presets  ROLE=admin|operator
"""
import json, os, sys, pathlib
from playwright.sync_api import sync_playwright

HERE = pathlib.Path(__file__).parent
OUT = HERE / "out"
SHOTS = HERE / "shots"
MODE = os.environ.get("MODE", "presets")
ROLE = os.environ.get("ROLE", "admin")

CH = int(os.environ.get("CH", "16"))      # channels in use (1-48)
NAMES = (["Stage 1L", "Stage 2L", "Pulpit 3L", "Stage 4L", "Stage 5L", "Rear L", "Ceiling N", "Ceiling NE",
         "Ceiling SE", "Ceiling S", "Stage 1R", "Stage 2R", "Pulpit 3R", "Stage 4R", "Stage 5R", "Rear R",
         "Track L", "Track R"] + [""] * 30)[:48]
LEVELS = ([216, 156, 139, 98, 76, 58, 38, 15, 0, 41, 66, 105, 144, 166, 202, 228] * 3)[:CH]
RAW = ([259, 187, 167, 118, 91, 70, 46, 18, 0, 49, 79, 126, 173, 199, 242, 274] * 3)[:CH]   # stage at 120 %
SETTINGS = {"first": 1, "count": CH, "pwron": 1, "maxCount": 48, "fade": 1.5, "fast": 0.5, "slow": 4.0, "mstep": 10, "mgrand": int(os.environ.get("GRAND", "0")), "hback": 0, "blinks": 2,
            "max": ([100]*6 + [90, 90] + [100]*40)[:48], "names": NAMES}
# House lights: 2 dimmers and 7 switches (slots as the device numbers them)
HDEV = [{"s": 0, "name": "Track Left", "node": "feit-dimmer-1", "type": "dimmer", "min": 31},
        {"s": 1, "name": "Track Right", "node": "feit-dimmer-2", "type": "dimmer", "min": 31}] + \
       [{"s": i + 2, "name": nm, "node": "192.168.12.%d" % (217 + i), "type": "kasa", "min": 0} for i, nm in enumerate(
        ["Under balcony", "Above balcony", "East inner", "East outer", "West inner", "West outer", "Stage wall"])]
HS = [[0, 1, 1, 178], [1, 1, 1, 115], [2, 1, 1, 0], [3, 1, 0, 0], [4, 1, 1, 0], [5, 1, 1, 0], [6, 1, 1, 0], [7, 1, 1, 0], [8, 0, 0, 0]]
HLOOK = [[2, 178], [1, 0], [2, 0], [0, 0], [2, 0], [2, 0], [2, 0], [2, 0], [1, 0]] + [[0, 0]] * 7
PRESET_NAMES = ["Off", "Sunday band", "Full Stage", "Pulpit only", "Pulpit w/ceil", "Preset 6", "Preset 7", "Preset 8",
                "Preset 9", "Preset 10", "Choir", "Narrator", "Manger", "Angels", "Shep-\nherds", "Candle\nlight", "Finale"]
PAGE = int(os.environ.get("PAGE", "0"))   # preset page shown on the deck (0: 2-10, 1: 11-17)
PRESETS = [{"n": i + 1, "name": nm, "levels": [0] * CH if i == 0 else (RAW if i == 2 else LEVELS), "fade": None,
           "op": i >= 2, "zone": 9 <= i + 1 <= 16, "edit": i > 0 and (ROLE == "admin" or i >= 2),
            "house": HLOOK if i == 2 else [[0, 0]] * 16, **({"hedit": True} if i == 0 and ROLE == "admin" else {})} for i, nm in enumerate(PRESET_NAMES)]

CONSOLE = MODE == "console"
LOCKED = os.environ.get("LOCKED") == "1"

# The deck's key faces, as the device sends them: text, background, text colour,
# role and its argument (preset, channel index or house key).
ZONES = set(range(9, 17))
def faces_mk2():
    fn = lambda t, r, bg="#1f2a38", fg="#ffffff": [t, bg, fg, r, 0]
    def preset(n):
        on = n == 3
        return [PRESET_NAMES[n - 1], "#2ecc71" if on else "#000000", "#000000" if on else "#ffffff", "s", n]
    lights = [fn("Lights -\n(120%)", "m-"), fn("Lights +\n(120%)", "m+"), fn("Fade\nPreset", "fade")]
    if PAGE:
        return [preset(1)] + [preset(n) for n in range(11, 18)] + [fn("Keys -\n50%", "b-"), fn("Keys +\n50%", "b+")] + \
               lights + [fn("dmx-deck-xl\n.local", "addr"), fn("< Back", "pg", "#2ecc71", "#000000")]
    return [preset(n) for n in range(1, 11)] + lights + [fn("Lock", "lock"), fn("More >", "pg")]


MK2 = os.environ.get("DECK") == "mk2"      # DECK=mk2: the 15-key layout
def faces():
    if MK2:
        return faces_mk2()
    dim = "#4a4f57" if CONSOLE or LOCKED else "#ffffff"
    fn = lambda t, r, fg=None: [t, "#1f2a38", fg or "#ffffff", r, 0]
    def preset(n):
        nm, z = PRESET_NAMES[n - 1], n in ZONES
        if CONSOLE or LOCKED: return [nm, "#101010", "#5a5a5a", "s", n]
        if n == 3: return [nm, "#2ecc71", "#000000", "s", n]
        if n in (9, 10, 14): return [nm, "#f0b429", "#000000", "s", n]
        return [nm, "#262626" if z else "#000000", "#b8b8b8" if z else "#ffffff", "s", n]
    if PAGE:
        f = [["Ch %d" % (i + 1), "#f0b429" if LEVELS[i] else "#262626", "#000000" if LEVELS[i] else "#b8b8b8", "c", i] for i in range(16)]
    else:
        f = [preset(n) for n in range(1, 9)] + [preset(n) for n in range(9, 17)]
    f += [["Under\nbalcony", "#fff1cc", "#2a2000", "h", 0], ["Above\nbalcony", "#262626", "#b8b8b8", "h", 1],
          ["East inner", "#262626", "#b8b8b8", "h", 2], ["East outer", "#262626", "#b8b8b8", "h", 3],
          ["West inner", "#262626", "#b8b8b8", "h", 4], ["West outer", "#262626", "#b8b8b8", "h", 5],
          ["Stage wall", "#fff1cc", "#2a2000", "h", 6], ["Track\n60%", "#fff1cc", "#2a2000", "h", 7]]
    lights = [fn("Lights -\n(120%)", "m-", dim), fn("Lights +\n(120%)", "m+", dim)]
    status = fn("Status", "st")
    if PAGE:
        f += lights + [fn("Revert", "rv", "#4a4f57"), fn("Undo\nsave", "un")] + [fn("Deck -\n50%", "b-"), fn("Deck +\n50%", "b+"), status,
              ["< Presets", "#2f4a6b", "#ffffff", "pg", 0]]
    else:
        f += lights + [fn("Fade\nPreset", "fade", dim), fn("Zones\noff", "zo"), fn("House\noff", "ho")] + \
             [["Locked", "#9c2a1e", "#ffffff", "lock", 0] if LOCKED else fn("Lock", "lock"), status,
              ["Lights >", "#2f4a6b", "#ffffff", "pg", 0]]
    return f

API = {
    "/api/status": {"fw": "v0.10.3", "mode": "connected", "ssid": "example-wifi", "hotspot": "DMX-Deck-XL-8B48",
                    "host": "dmx-deck-xl", "ip": "192.168.12.214", "linked": True, "rssi": -62, "closesIn": 0,
                    "uptime": 3725, "heap": 190000, "bssid": "4E:D9:E7:F3:43:EE", "channel": 11},
    "/api/me": {"role": "user" if ROLE == "operator" else ROLE, "adminSet": True, "button": True, "operatorPassword": False, "sessions": 3,
                **({"user": {"name": "Operator"}} if ROLE == "operator" else {})},
    "/api/settings/dmx": SETTINGS,
    "/api/settings/ui": {"accent": "#4a8fcc", "default": "#4a8fcc"},
    "/api/settings/deck": {"maxBright": 50},
    "/api/settings/recovery": {"deckReset": False},
    "/api/presets": {"role": ROLE, "output": not CONSOLE, "forced": False, "active": 0 if CONSOLE else 3, "sv": 1,
                    "master": 100, "fmode": "Normal", "mode": MODE, "held": False, "hb": 0,
                    "settings": SETTINGS, "stage": LEVELS, "raw": RAW, "undo": 3, "presets": PRESETS, "faces": faces(), "page": PAGE, "locked": LOCKED,
                    "hdev": HDEV, "hs": HS},
    "/api/house/config": {"on": True, "user": "house", "passSet": True, "kasaSet": True, "step": 200, "devices": HDEV, "hs": HS},
    "/api/fw": {"version": "preview", "built": "Dec 2 2026 20:00:00", "chip": "ESP32-D0WD", "pendingVerify": False,
                "running": {"label": "app0", "version": "preview", "state": "valid"},
                "other": {"label": "app1", "size": 6553600, "hasImage": True, "version": "v0.7.1",
                          "built": "Dec 2 2026 18:00:00", "state": "valid"}},
    "/api/scan": {"scanning": False, "networks": [
        {"ssid": "example-wifi", "rssi": -59, "ch": 11, "aps": 2, "open": False},
        {"ssid": "guest", "rssi": -60, "ch": 11, "aps": 2, "open": False}]},
}
WS_STATE = {"on": not CONSOLE, "forced": False, "mode": MODE, "held": False, "hb": 0, "start": 1, "walk": 0,
            "slots": 48, "fps": 33.3,
            "in": {"fps": 28.4 if CONSOLE else 0, "slots": 48 if CONSOLE else 0, "age": 20 if CONSOLE else -1,
                   "bad": 1, "err": 0},
            "active": 0 if CONSOLE else 3, "sv": 1, "master": 100, "fmode": "Normal", "fading": False,
            "stage": LEVELS, "faces": faces(), "page": PAGE, "locked": LOCKED, "hs": HS,
            "deck": {"sup": True, "on": True, "st": "ready", "br": 60, "keys": 4, "presses": 12, "last": 2,
                     "keyMs": 41, "fullMs": 690, "jpg": 2150, "err": 0, "model": "Stream Deck MK.2",
                     "pid": "0080", "speed": "high", "n": 15 if MK2 else 32, "serial": "A00SA0000000", "fw": "1.01.000", "msg": ""}}
PAGES = {"network": "/network", "firmware": "/update", "users": "/users", "dmx": "/diagnostics",
         "settings": "/settings", "presets": "/", "login": "/login", "setup": "/setup"}
FILES = {**{v: k + ".html" for k, v in PAGES.items()}, "/lights": "presets.html",
         "/touch.css": "touch.css", "/deck.css": "deck.css", "/faders.js": "faders.js", "/restore.js": "restore.js",
         "/nav.js": "nav.js", "/webui.js": "webui.js"}


def handle(route):
    path = "/" + route.request.url.split("/", 3)[3].split("?")[0].split("#")[0]
    if path in API:
        return route.fulfill(status=200, content_type="application/json", body=json.dumps(API[path]))
    if path in FILES:
        name = FILES[path]
        ctype = "text/css" if name.endswith(".css") else "text/javascript" if name.endswith(".js") else "text/html"
        return route.fulfill(status=200, content_type=ctype, body=(OUT / name).read_text())
    if path.startswith("/tab-"):
        icon = HERE / "tab.png"
        return route.fulfill(status=200, content_type="image/png", body=icon.read_bytes() if icon.exists() else b"")
    if path.startswith("/icon-") or path == "/favicon.ico":
        icon = HERE / "icon.png"
        return route.fulfill(status=200, content_type="image/png", body=icon.read_bytes() if icon.exists() else b"")
    if path == "/theme.css":
        return route.fulfill(status=200, content_type="text/css", body="")
    return route.fulfill(status=404, body="")


def main():
    pages = sys.argv[1:] or list(PAGES)
    SHOTS.mkdir(exist_ok=True)
    with sync_playwright() as p:
        browser = p.chromium.launch(executable_path="/usr/bin/google-chrome")
        for label, vp, dpr in (("desktop", {"width": 1280, "height": 900}, 1), ("phone", {"width": 390, "height": 844}, 2)):
            ctx = browser.new_context(viewport=vp, device_scale_factor=dpr)
            ctx.route("http://dmx-deck-xl.local/**", handle)
            for name in pages:
                page = ctx.new_page()
                if os.environ.get("PIN") == "1":
                    page.add_init_script("localStorage.setItem('pinWifi','1')")
                if os.environ.get("EDIT") == "1":
                    page.add_init_script("window.__edit=1")
                if os.environ.get("LAYOUT"):
                    page.add_init_script("localStorage.setItem('faderLayout','%s')" % os.environ["LAYOUT"])
                page.route_web_socket("**/ws", lambda ws: ws.send(json.dumps(WS_STATE)))
                page.goto("http://dmx-deck-xl.local" + PAGES[name])
                if os.environ.get("EXTRA_CSS"):            # try out a style change without rebuilding
                    page.add_style_tag(content=os.environ["EXTRA_CSS"])
                page.wait_for_timeout(700)
                if os.environ.get("EXTRA_JS"):             # try out a page change without rebuilding
                    page.add_style_tag(path=os.environ["EXTRA_JS"].replace(".js", ".css"))
                    page.add_script_tag(path=os.environ["EXTRA_JS"]); page.wait_for_timeout(200)
                if os.environ.get("EDIT") == "1" and name == "presets":
                    page.evaluate("setMode('edit')"); page.wait_for_timeout(200)
                out = SHOTS / f"{name}-{label}{os.environ.get('SUFFIX', '')}.png"
                page.screenshot(path=str(out), full_page=True)
                print(out)
                page.close()
            ctx.close()
        browser.close()


if __name__ == "__main__":
    main()
