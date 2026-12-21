# Changelog

Updates over Wi-Fi keep all settings unless a version says otherwise.

## Unreleased
- Stream Deck XL support (USB IDs 0x006C and 0x008F, 32 keys). Two pages: presets
  (Off + 7 scenes, 8 zones, house lights) and each light on its own key (16 DMX
  channels, house lights). Row 4: Lights −/+, Fade, Lock, Status and the page key
  on page 1; Lights −/+, Deck −/+, Status and the page key on page 2 (two keys on
  each still open).
- Presets are scenes or zones (preset editor, admin). A tap on a zone adds it to
  what's playing or takes it out; a scene still plays alone. Presets 9–16 are
  zones by default. Backups include it.
- Status shows the address when pressed (name, then IP); Lock + Status at power-up
  still resets the passwords when allowed.
- Lights page: the same 8 × 4 keys; Edit a preset has a list for presets the deck
  doesn't show.
- Project renamed for the Stream Deck XL: **ESP32-DMX-Deck-XL**. The sketch is now
  `dmx-deck-xl/dmx-deck-xl.ino`, and build files are named `dmx-deck-xl-<board>-<version>`.
- New default device name `dmx-deck-xl` (`http://dmx-deck-xl.local/`), setup hotspot
  `DMX-Deck-XL-XXXX`, page titles "DMX Deck XL". A device that already has a saved
  name keeps it after an update over Wi-Fi.
- Key images are 96 px for the Stream Deck XL (was 72 px), with the text, margins and
  rounded corners 4/3 larger (12 pt instead of 9 pt), so the same number of characters
  fits on a key. The firmware is for the XL only.
- Unchanged on purpose: the firmware-image marker and the sign-in cookie, so builds
  from either project still pass the update check and nobody is signed out.

## v0.14.0
- Combining presets. On the deck, hold a preset's key and tap others to add them
  to what's playing, or tap a lit one to take it out; on the Lights page,
  long-press (0.5 s). Each channel takes its highest level among them (house
  lights: On wins, dimmers the highest). All of them show lit; a plain tap plays
  one alone again, and Off always plays alone. Lights −/+, the power-up return and
  the console hand-back ("back to the last preset") include the combination.
- Deck preset keys (not Off) now play when let go, like the Lights page, so any
  of them can be held: 3 s saves what's playing (a combination too, with the house
  lights it sets) into that preset; letting go between 0.4 and 3 s does nothing.
  Off still plays the moment it's pressed.
- Deck: holding a preset key shows its progress so it's visible round a finger:
  the key fills from the bottom (green) towards a save, or drains (orange) towards
  undoing the save just made; it flashes three times when done ("Saved" /
  "Undone").
- Settings > DMX: **Lights −/+ between presets** — "Back to 100 % at each preset"
  (as before) or "Stays (grand master)": the brightness carries on from preset to
  preset and is the one brightness control. Presets then only choose which lights
  are on: each channel (and house dimmer) saved above 10 % plays at full times the
  brightness, one at 10 % or below is off. Saved levels are kept, so switching
  back to "Back to 100 %" brings them back.
  In this mode the deck's Lights −/+ keys are orange; pressing both
  together (either mode) goes back to 100 %.

## v0.13.0
- Settings: the Presets card is now **DMX**, with a **Channels** setting (1–48,
  default 16). Presets, live faders, channel names, maximums and the preset
  editor follow it. Every preset keeps all 48 levels, so changing the number only
  shows or hides channels (hidden ones send 0). Presets, names and maximums from
  earlier versions carry over; backups include the count (older ones restore as 16).
- Deck: holding the active preset's key now saves after **3 s** (was 2 s), so a
  long press is less likely to save by accident. Lock stays at 2 s.
- Faders in Columns: one row when they all fit, else even rows (16 → 2 × 8,
  18 → 2 × 9).

## v0.12.0
- 17 presets instead of 8, on two deck pages. Page 1: Off and presets 2–10, with
  Lights −/+, Fade, Lock and **More >** along the bottom. Page 2: Off, presets
  11–17 and the deck's Keys −/+; its bottom row has **Address** (the device's
  name.local, a press shows the IP for 5 s, the hotspot's name without Wi-Fi) in
  place of Lock, and ends in **< Back**.
  The page stays until switched, and More/Back turns green when the active preset
  is on the other page. A waiting sign-in still takes that key over ("Auth
  sign-in"); Console, held and locked states show on the preset keys and the
  Lights page as before.
- Lights page, editing a preset: More / Back stays usable (orange outline); the
  dimmed keys (Lights −/+, Keys −/+, Fade, Lock) no longer respond.
- Copy from another preset also copies its house light settings.

## v0.11.1
- DMX: the frame now covers up to the highest channel that isn't 0 (at least 48).
  Before, once anything set a higher channel (a console sending more than 48, a
  higher first channel, a Diagnostics fader) frames stayed that long until a
  restart, leaving less time to listen for the console between them. A frame
  keeps its length for 2 s after those channels go to 0, so fixtures there get the 0.
- Deck: Lights −/+ show the brightness in brackets, e.g. "(120%)", so it doesn't
  read as a target.

## v0.11.0
- House lights: network wall dimmers and switches running ESPHome connect to a
  small MQTT broker on the device (Settings > House lights: on/off, login, the
  list of lights). The Lights page shows dimmers as faders (following the stage
  faders' rows/columns) and switches as on/off tiles; offline lights are marked.
- Presets: each house light can be left alone (default), turned off, or turned
  on (dimmers at a level). Lights −/+ also dims the dimmers the preset turned on.
  Undo and "hold to save" include them.
- Preset 1 (Off): admins can set what it does to the house lights (its DMX
  stays fixed at 0).
- House lights: TP-Link Kasa SMART switches (e.g. HS200 5.x) over KLAP v2, with the
  TP-Link login (only its hash is stored); polled every 2 s. Entered by MAC address
  (found on the network by discovery, so its IP can change) or by IP.
- House dimmers: a Lowest level per dimmer (Settings); the fader's 1 % starts there.
- The MQTT broker and dimmer fades run in their own task. Settings: how often
  dimmers get a new level (default 200 ms; longer if a dimmer stutters).
- House dimmers fade with the preset (the deck steps them; ESPHome only takes
  whole-second transitions).
- Preset editor: Preview on stage also previews the house lights; Revert or
  leaving Edit puts them back as they were.
- Backups include the house lights (their password only with the passwords).

## v0.10.9
- Deck: letting go of a held preset key early (after "Hold" shows) now does
  nothing. Before, it recalled the preset, which also cancelled a pending undo.
- Lights page: the deck keys update in place. Before, the whole key grid was
  redrawn on every change, which made Safari jump to the top while a fader moved.

## v0.10.8
- Firmware moved to `dmx-deck/` (`dmx-deck.ino`); build files are named `dmx-deck-<board>-<version>`.
- The deckless build is now `esp32`: any original ESP32 with 4 MB+ flash (was a
  16 MB Thing Plus build). A Thing Plus already running the old build updates over
  Wi-Fi as usual (it keeps its own storage layout).
- Settings: Accent colour, Home-screen icon and Password reset from the deck each
  get their own card; cards keep their own height; on phones, Factory reset comes last.

## v0.10.7
- Tabs: Network (Net on phones) and Update / Backup (Update on phones).
- Page addresses match the tabs: `/update`, `/diagnostics`, `/lights`.

## v0.10.6
- Browser-tab icon: a single light beam on a transparent background, separate
  from the home-screen icon.

## v0.10.5
- Built-in home-screen icon: three spotlights on navy.

## v0.10.4
- The pinned Wi-Fi line shows the firmware version; its text shrinks a little
  on narrow phones so it fits.

## v0.10.3
- Home-screen icon: built-in icon, web app manifest, and your own icon from
  Settings > Appearance (kept as a 512 px JPEG and a 180 px PNG for Android and
  iPhone shortcuts; Firefox picks up a changed icon).

## v0.10.0 – v0.10.2
- Soft start: channels coming up from dark ease in and take at least 0.5 s.
- Channel maximums: a per-channel cap (10–100 %) with Set all; presets, live
  faders and Lights + respect it; included in backups.
- Undo the last preset save: web button until the next save; on the deck, hold
  the just-saved key again within 30 s with nothing changed.
- Clean-up: view-only status and the old DMX Test tools removed.
- Editor fixes: a fader back at its saved value doesn't count as a change; live
  faders stop cleanly at the channel maximum.

## v0.9.9 and earlier
- Wi-Fi with setup hotspot, updates over Wi-Fi with rollback, admin and
  operator sign-in (password or approval at the deck), backups.
- DMX send and listen with automatic console hand-off, 8 presets with fades,
  Lights −/+ past 100 %, live faders and preset editor on the Lights page.
- Stream Deck MK.2 on the ESP32-S3 Feather: preset keys, hold to save, Lock,
  Status, deck brightness.
