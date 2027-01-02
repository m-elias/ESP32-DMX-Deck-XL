# Changelog

Updates over Wi-Fi keep all settings unless a version says otherwise.

## Unreleased
- ESP32-P4 support: Waveshare ESP32-P4-WIFI6-POE-ETH (boards `p4` and `p4-old`, by chip
  revision). The deck goes in the USB-A socket at high speed; wired Ethernet and Wi-Fi.
  DMX on GPIO 20 (RX), 21 (TX), 23 (EN) through an isolated RS-485 module. Runs on
  the board (chip v3.2): the XL draws all 32 keys in 0.17 s. Wi-Fi takes over when Ethernet
  drops. DMX output not tested yet.
- P4 boards: the Update page shows the separate Wi-Fi chip's firmware version and can update it
  (Wi-Fi is unreliable or dead with the version these boards ship with).
- Fix: restoring a backup left out what Off does to the house lights.
- Fix: saving a zone on the Lights page turned it into a scene, so it left the deck's zone row.
  Its Zone switch in the preset editor puts it back.
- Fix: backups didn't include which presets are zones.
- Fix: plugging Ethernet back in left the device on Wi-Fi when Wi-Fi's fixed address is the one
  the router gives Ethernet.
- Fix: a dimmer turned on from its deck key could stay at 0 %, and Lights −/+ didn't change it. It
  now comes on at the Lights −/+ brightness (at least 10 %) and follows it.
- Hold a house light's key for 2 s to pin it (blue frame and a pin): recalling a preset, Off included,
  then leaves it as it is, and saving a preset doesn't change what it has for it. Hold again to unpin; a restart clears the pins. A quick press still switches it.
- Off's key is only green while no unpinned house light is on.
- When Zones off, House off or turning lights off by their keys leaves everything off, Off is what's
  playing: its key turns green and the scene's key goes out.
- A scene remembers the zones it was saved with: their keys light up with it, and a tap takes that
  zone's lights out of it (or puts them back). Save a scene again to have it know its zones.
- Fix: holding a preset key to save what's playing kept house lights from the preset's old settings.
  They're now saved as they are: a light the preset turned on goes in as off if it's off. Lights the
  preset is set to Leave stay that way; a blank scene takes in any house light that's on.
- Zones leave house lights alone: playing one no longer changes them, saving one doesn't store them, and the
  preset editor grays them out. A light a scene leaves alone keeps following Lights −/+.
- Fix: with the grand master below 100 %, house dimmers jumped to a scene's level instead of fading.
- Hold a scene's key: the house light keys show what the scene does with each one (On, Off, a level or
  Leave). Tapping one switches it between Leave and how the light is now.
- Fix: holding a zone's key and pressing Lights −/+ dimmed everything, and went on to save, when the
  zone was lit as part of a scene. It now changes that zone only, up to its brightest light at
  full on stage. With a scene's key held, Lights −/+ does nothing.
- Hold the house dimmers' key and press Lights −/+ to change only them, up to 100 % whatever Lights is at.
- Page 2: a single light's key turns it on at the Lights −/+ brightness, like the presets (it came on at full).
- All keys use the thinner font (it was bold where it fitted): sharper on the XL.
- P4: DMX enable moved from GPIO22 to GPIO23 (header pin 8) and the recovery button from GPIO23 to GPIO22
  (pin 11), so one 7-way connector takes all the DMX wires. Move the wire when installing this version.
- Fix: updating from v0.16.0-20 or older to -21 erased every setting after 30 s. The old version left GPIO22 held
  low, and -21 took that for the recovery button. A button that's down at start-up is now ignored until
  it's let go, and the P4 leaves no pin held low for the next version, so going back to an older one is safe too.
  Going from -21 back to -20 or older is not: go to this version first, or unplug the power within 30 s of the restart.
- P4: the web pages call the optional button on GPIO22 the recovery button (it was "reset"; it doesn't restart the chip).
- A preset keeps its key when its Zone setting changes: 1 to 8 are on row 1 and 9 to 16 on row 2, and
  one that isn't a zone acts as a scene there too. (It used to leave the deck when the other row was full.)
- Settings > Stream Deck: choose the key colours of scenes, zones and house lights (inactive and active) and
  of the command keys, shown on the deck while choosing; the text turns black or white to suit. By default zones are now a lighter
  grey and house lights teal.
- Lights page, Edit a key: any key of rows 1-3 but Off can be a scene, a zone or house lights. Scenes and zones
  can move between keys, stay saved without one, and can be deleted. Lights on the same key switch together.
  30 presets (was 17). The layout is in backups; without one, today's layout is used.
- Settings > House lights: a Demo switch per light. It then acts as a connected light and nothing is sent to
  the real one; its address can be left empty until Demo is off.
- Name suggestions: after a save on the deck, the key offers a name made from what's on ("Sermon+Choir",
  "Zones 1-5", "Center+Brick Wall") for 3 seconds. A tap takes it; another key, or no tap, keeps the old name.
  Edit a key has a Suggest button. Settings > Stream Deck turns both off.
  A name only says what's on: a scene called "Choir+2 House" with its house lights off gives "Choir".
  A scene with everything off gives "All Off".
- Keyboard on the deck: after a save, hold the blue name key for 1 second to type a name on the keys. A new scene
  saved to a blank key offers its name on blue too. (Undoing a save works once the blue is gone.)
- After every save on the deck the key offers a name on blue: the preset's own when there's no new one to suggest.
- A blank key on the deck: hold it 3 s to save what's playing there as a new scene, with a name filled in.
  Undoing that save makes the key blank again, and the lights stay on.
- Fix: after a save, changing a house light and holding the same key again undid the save. It now saves again.
- Fix: with Lights −/+ set to stay, a house dimmer brighter than the Lights level came back too dim with a
  saved scene. Scenes now store dimmers past 100 %, as they do stage lights.
- The Off key plays when it's let go. Hold it and tap a house light to switch that light between Off and
  Leave in Off. A house light you add starts as Off in Off (Leave in every other preset).
- Edit a key: a new scene or zone is called "New Scene" or "New Zone" until you name it (was "Preset 25").
- Fix: a tap on a zone that was the only thing playing didn't turn it off. That, and Zones off, now leave the
  house lights as they are.
- Lights page: scene and zone keys keep their own colours while editing.
- Preset names can be up to 24 characters (was 14): up to three lines on a key.
- The pinned "In use" chip shows Ethernet, or Wi-Fi with the network it's on (also on backup) and
  its signal.
- A fixed IP address can have a blank gateway, for a device that needs no internet.
- Network page: the password fields show a faded "Unchanged" when a password is saved, like Settings.
- Deck −/+: every 10 % step now changes the XL's backlight (50 to 80 % looked the same). Settings
  below 100 % are a little dimmer than before at the same number; the maximum is in Settings.
- Kasa switches work over wired Ethernet too (they were only checked while Wi-Fi was connected).
- Shorter build file names, version first: `xl-0.16.0-4-ota.bin` (P4), `xl-0.16.0-4-feather-s3-ota.bin`.
- Power-up brings back the Lights −/+ brightness (it always came back at 100 %). With the grand
  master on, it's also remembered across presets and on Off.
- The Stream Deck XL needs the P4: on the ESP32-S3 (full-speed USB) its keys, brightness
  and plain colours work, but it shows no pictures.
- Backups from the 15-key DMX Deck restore here, with its Wi-Fi and passwords (if the
  backup has them). Its device name gets "-xl" added (`dmx-deck` becomes `dmx-deck-xl`);
  its fixed IP addresses are left out.
- `tools/deck-test`: a small program to check a deck's key pictures on a P4 board.
- Fix: house light names on two lines showed side by side on the Lights page.
- Stream Deck XL support (USB IDs 0x006C and 0x008F, 32 keys). Two pages: presets
  (Off + 7 scenes, 8 zones, house lights) and each light on its own key (16 DMX
  channels, house lights). Row 4, page 1: Lights −/+, Fade, Zones off, House off,
  Lock, Status, Lights >; page 2: Lights −/+, Revert, Undo save, Deck −/+, Status,
  < Presets.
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
- Merged from the 15-key DMX Deck: everything in v0.14.1 and v0.15.0 below.

## v0.15.0
The web pages, sign-in, network and updates now come from the shared web UI
(esp-webui-core, in `dmx-deck-xl/src/webui`), the same as the other devices.
Everyone signs in again once after this update. Wi-Fi, the device name, the
admin and operator passwords, the accent colour, an uploaded icon, presets and
settings carry over. Backups from earlier versions still restore.
- Network: a backup Wi-Fi network, and a fixed IP address per network (checked
  for clashes first; falls back to automatic if the gateway doesn't answer).
- Update page: a record of restarts with crash reports, and the device log.
- Pin any info tile (Network, Update) as a chip under the tabs.
- Settings and other pages: cards fill the shortest column; Save buttons stay grey
  until there's a change; messages float at the bottom, so pages never jump.
- Tabs in the shared order: Lights, Settings, Users, Network, Update, Diagnostics.
- The House lights settings are three cards (lights; ESPHome; Kasa account).
- The board's BOOT button is named in the admins' recovery note (held 10 s it
  clears the admin password). The deck's Lock + More reset now clears the admin
  password only; the operator password stays.
- Factory reset now also erases the presets.
- House lights a playing preset sets (On or Off, not Leave): changing one by hand,
  on the Lights page or at the light itself (wall switch, Kasa app), shows the
  preset as changed (purple key). Saving what's playing stores each such light as
  it is now, on or off and its dimmer level.
- Fix: on a board without extra memory (ESP32 Thing Plus), streaming the preset
  list and dropping stalled live pages keeps free memory from running out.
- Fix: the first page load after an update fetched the shared style and script
  files (about 60 KB) at once, which dipped free memory by about 35 KB on the
  Thing Plus. They now go out gzipped (about 20 KB), and browsers keep them until
  the next update. The Deck's own pages (Lights, Settings, Diagnostics, Users) go
  out gzipped too: the Lights page is about 10 KB instead of 31 KB.
- Kasa switches are checked every 5 s instead of 2 s, spread out when there are
  several (up to 9 planned), with less memory per check.
- Fix: a burst of Wi-Fi traffic could take nearly all free memory on a board without
  extra memory (ESP32 Thing Plus). Wi-Fi's buffers are now capped there. Memory notes in the device log list the web requests going on,
  and the house lights no longer log "held up" during a firmware update.

## v0.14.1
- Lights page, Edit a preset: Preview on stage now stays on until it's turned off
  (switching presets, Save and Revert keep it on) and sits in the card with the
  Save / Revert buttons.
- Grand master ("Lights −/+ between presets: Stays") no longer plays every channel
  above 10 % at full: presets play at their saved levels times the brightness, which
  stays from preset to preset. New button in Settings > DMX: "Scale presets so the
  brightest light is 100 %" (once, keeps each preset's balance, house dimmers too).
- Deck: hold a playing preset's key and press Lights −/+ to change just that preset
  (e.g. one zone in a combination); both Lights keys together put it back as saved.
  The held key shows its level and won't save or play when let go. It lasts until
  the preset is played alone again; holding a key to save keeps it.
- Deck Lock key: holding it fills the key red towards locking, or drains the red
  towards unlocking, then it flashes (like hold-to-save).
- Deck key text can break after a hyphen, so the address key shows
  "dmx-" / "deck" / ".local" instead of splitting the name mid-word.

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
