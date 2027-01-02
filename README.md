# ESP32-DMX-Deck-XL

A volunteer-friendly DMX lighting preset controller. An ESP32-P4 board with an
isolated RS-485 module sits in the DMX line next to an existing lighting
console. An Elgato Stream Deck XL (32 keys) gives one-touch presets plus
direct control of every stage zone and house light, and a phone-friendly web
page mirrors the deck and handles setup.

> **Work in progress:** runs on the Waveshare ESP32-P4 board with the Stream Deck XL.
> Its DMX output hasn't been tested yet. The ESP32-S3 can't show the XL's key pictures:
> its USB is too slow.
> For the 15-key Stream Deck MK.2, use [ESP32-DMX-Deck](https://github.com/m-elias/ESP32-DMX-Deck).

When the console is switched on, the box detects its DMX at once and steps
aside (listen-only). When the console goes quiet, the box takes over again,
holding the console's last look by default.

<p align="center">
  <img src="docs/xl-page1-mockup.png" alt="Mock-up of the Stream Deck XL's page 1: presets, stage zones, house lights and controls" width="640">
</p>
<p align="center"><em>Mock-up of page 1 (not a photo of the device), drawn with the firmware's key font and sizes.</em></p>

What changed in each version: [CHANGELOG.md](CHANGELOG.md).

## Hardware

| Part | Notes |
|---|---|
| Waveshare ESP32-P4-WIFI6-POE-ETH | Runs everything; the deck plugs into its USB-A socket. Wired Ethernet, and Wi-Fi on a second chip (attach the antenna) |
| Isolated 3.3 V RS-485 module with a DE/RE pin | For the P4: RX GPIO20, TX GPIO21, DE + /RE GPIO23 with a 10K pull-down. Not tested yet |
| Elgato Stream Deck XL | 32 LCD keys (8 × 4, 96 px). Needs the ESP32-P4 board |
| Recovery button (optional) | A push button from GPIO22 (pin 11) to GND. It doesn't restart the chip like the board's RESET button does. A tap approves a waiting sign-in, holding it 10–30 s clears the admin password, and 30 s erases every setting (see [Sign-in](#sign-in)). It does the job BOOT does on other boards: on the P4, BOOT shares a pin with Ethernet |

**The P4 with the SparkFun DMX to LED Shield** ([DEV-15110](https://www.sparkfun.com/sparkfun-esp32-thing-plus-dmx-to-led-shield.html)),
by jumper wires instead of a plain RS-485 module, with no Feather on the shield. Worked out from
both schematics, **not tested yet**; check the pin positions against your boards before powering up:

| P4 header (P6) | Shield |
|---|---|
| GPIO20 (pin 14) | 16-pin header, position 14 (RX) |
| GPIO21 (pin 12) | 16-pin header, position 15 (TX) |
| GPIO23 (pin 8) | 16-pin header, position 16 (EN) |
| 3V3 (pin 2) | 16-pin header, position 2 (3.3 V, for the optocouplers) |
| GND (pin 10) | 16-pin header, position 4 |

Power: USB-C for the P4 and a 5 V supply on the shield's screw terminal, with no 5 V wire between the
boards. Turn the P4 on first and the shield off first: with the P4 off, a powered shield drives the
DMX line. All five wires fit one 7-way connector on pins 2 to 14. GPIO6 (pin 16) isn't free: the
board ties it to the Wi-Fi chip.

The 10K pull-down is for a plain module: leave it out with this shield.

**ESP32-S3, for testing only:** the `feather-s3` build runs on the
[Adafruit ESP32-S3 Feather (#5477)](https://www.adafruit.com/product/5477) with the
[SparkFun DMX to LED Shield (DEV-15110)](https://www.sparkfun.com/sparkfun-esp32-thing-plus-dmx-to-led-shield.html)
(isolated half-duplex RS-485, XLR-3 in and out wired in parallel). The XL's keys, brightness and
plain colours work, but it shows no pictures. It needs a 5 V supply of 2 A or more
(3 A recommended) on the shield's 5 V screw terminal, which powers the board and the deck.

**Without a Stream Deck:** the `esp32` build runs on any original ESP32 board
with 4 MB or more flash, wired to the shield like the
[SparkFun ESP32 Thing Plus (micro-USB, WRL-15663)](https://www.sparkfun.com/sparkfun-thing-plus-esp32-wroom-micro-b.html)
(DMX RX GPIO16, TX GPIO17, EN GPIO21; status LED GPIO13). Everything works except the deck:
presets run from the web page.

> ⚠️ Feather S3: never connect a computer to the Feather's USB-C while the 5 V supply is
> connected. Do the first flash with the supply disconnected; after that,
> update over Wi-Fi. Once the firmware runs, the USB-C port belongs to the
> deck and the USB serial log stops about 0.3 s after start-up.

> On the Feather S3 the shield's EN pin lands on GPIO43 (the chip's boot
> serial output). The firmware drives it low first thing, and keeps it
> latched low through planned restarts and while the console is in
> control, so the only possible glitch is a fraction of a second at cold
> power-up.

## Repository layout

```
dmx-deck-xl/  The firmware (one Arduino sketch; project names are in app_config.h)
  src/webui/  The shared web UI, sign-in, network and updates: a git submodule of
              esp-webui-core (clone with --recurse-submodules)
build/        Build output from scripts/build.sh (not in git)
docs/         Mock-up images for this README
tools/preview    Screenshot the web pages with sample data (see its README)
tools/deck-test  A small program to check a deck's key pictures on a P4 board
scripts/      build.sh, pinned core version, library list
.github/      CI: builds every board, publishes releases on v* tags
```

## Building

Requires [arduino-cli](https://arduino.github.io/arduino-cli/) with the
ESP32 core version in `scripts/core-version.txt` and the libraries in
`scripts/libraries.txt`.

```
scripts/build.sh p4 v0.16.0
```

Boards: `p4` (chip revision 3 and up), `p4-old` (earlier P4 chips), `feather-s3` and
`esp32` (no deck).

Outputs in `build/`, version first (`xl-0.16.0-ota.bin` for the P4, `xl-0.16.0-feather-s3-ota.bin` for the others):

- `*-ota.bin`: app only, for updating over Wi-Fi on the Update page. Keeps all settings.
- `*-usb.bin`: complete flash image (bootloader + partition table + app) to
  write at address `0x0` over USB. Resets all settings.

The P4 build is laid out for 16 MB of flash, with two 6.25 MB app slots. The Feather S3 build uses the `min_spiffs` partitions (two 1.9 MB app
slots, so updates over Wi-Fi work) and Hardware CDC USB mode (the USB OTG
controller is left free to host the deck).

## First flash / full reset over USB

> USB flashing the `-usb.bin` writes the whole flash, so it **resets all
> settings**. For normal updates use the Update page.

Use Chrome or Edge on a computer (Feather S3 and Thing Plus: with the 5 V supply disconnected):

1. **Feather S3:** hold **BOOT**, tap **RESET**, release BOOT to put it in download mode.
   Most ESP32 boards with a USB-serial chip (e.g. the Thing Plus) switch by themselves, so skip this step there.
2. Open [ESP Tool (esptool-js)](https://espressif.github.io/esptool-js/), click **Connect** and pick the board's port.
   The log should say **ESP32-P4** (Waveshare), **ESP32-S3** (Feather) or **ESP32** (e.g. ESP32-D0WD on the Thing Plus).
3. Add the `*-usb.bin` file for that board at address `0x0` and click **Program**.
4. When it finishes, press the board's **RESET** button (or unplug and replug USB) so it
   leaves download mode and starts the new firmware.

## Setup

On first boot (or when no saved network can be reached for 30 s) the
device starts an open setup hotspot named `DMX-Deck-XL-XXXX`. Join it and open
`http://192.168.4.1/`.

- **Create the admin password**, then pick your network on the Network page.
  After that the device is at `http://dmx-deck-xl.local/` (the name can be changed).
- **Wired Ethernet** (P4): plug it in and it's used first; Wi-Fi takes over when the cable is out.
- **Wi-Fi scan finds nothing, or Wi-Fi is unreliable** (P4): attach the antenna, and see the
  **Wi-Fi chip** card on the Update page. These boards ship with old firmware on that chip.
- **Replacing a device?** The setup page can restore a backup file instead.
  If the backup includes the passwords and Wi-Fi, the new device comes up
  ready to use. Backups from the 15-key DMX Deck work too: its device name gets `-xl`
  added, and its fixed IP addresses are left out.

When several access points share the network name, the device joins the
strongest, and moves to a clearly stronger one if its signal gets weak. The
Network page can also give it a backup network (used when the main one is out of
reach) and a fixed IP address for each network and for Ethernet. A fixed address is what the
house lights' ESPHome devices need; its gateway can be blank if the device needs no internet.
On the P4, Ethernet and Wi-Fi have different MAC addresses, so a DHCP reservation covers only one of them.

## Using it

**Stream Deck and Lights page** (same 32 keys, kept in step):

```
Page 1 (Presets):
  Off       Scene     Scene     Scene     Scene     Scene     Scene     Scene      presets 2-8
  Zone      Zone      Zone      Zone      Zone      Zone      Zone      Zone       presets 9-16
  House     House     House     House     House     House     House     Dimmers    house lights
  Lights -  Lights +  Fade      Zones off House off Lock      Status    Lights >

Page 2 (Lights):
  Ch 1  ... Ch 8                                                                   each light on its own key
  Ch 9  ... Ch 16
  House     House     House     House     House     House     House     Dimmers    (same as page 1)
  Lights -  Lights +  Revert    Undo save Deck -    Deck +    Status    < Presets
```

<p align="center">
  <img src="docs/xl-page2-mockup.png" alt="Mock-up of the Stream Deck XL's page 2: each light on its own key" width="480">
</p>

- **Any key of rows 1–3 but Off** can be a scene, a zone or house lights (admin): Lights page, **Edit a
  key**, tap the key, then Scene, Zone or House light at the top. The mock-up is the layout it starts with.
  Something you replace stays saved: pick it under **On this key** on any key to have it back. Picking one
  that's on another key makes the two keys change places. **Delete** (at the bottom) removes a scene or
  zone for good and empties its key. Up to 30 with Off.
- **Scenes and zones:** every preset (except Off) is a scene or a zone. Zones have their own key colour (grey by default, amber
  when playing); house lights are teal by default, cream when on. A tap on
  a scene plays it alone; a tap on a zone adds it to what's playing, or takes it
  out. Combined presets take each channel's highest level, so a zone can bring
  lights up but not dim or turn off what the scene has on.
  A scene remembers the zones it was saved with: their keys light up with it, and a tap takes that
  zone's lights out (or puts them back). Save a scene again if it was made before v0.16. Those that
  aren't on a key can still be edited from the list in **Edit a key**.
- **Each light** (page 2): the DMX channels in use, by their names from Settings
  (or "Ch 1"…). A tap turns the light on over what's playing, at the brightness
  Lights −/+ is at (and it follows them), or off.
- **House lights** (row 3 at first; page 2 shows the same row 3): each key switches the lights chosen
  for it. Several on one key work together, named by what their names start with, e.g. "Track"; dimmers
  show their level when on. A quick press switches them when you let go: all off if any is on, else all on
  (dimmers at the Lights −/+ brightness, at least 10 %, and following it).
- **Demo house lights:** switch on **Demo** for a light in Settings > House lights and it acts as connected
  (deck, web page, presets), but nothing is sent to the real one. Its address can be left empty meanwhile.
  Switch it off and it's the real light again, with its name, key and preset settings.
- **Zones leave house lights alone:** only scenes and Off control them.
- **Which house lights a scene controls:** hold the scene's key and the house light keys show what
  it does with each: On, Off, a level, or Leave (playing it doesn't touch that light). Tap one
  while holding to switch it between Leave and how the light is now. Only that setting changes, and
  the hold then doesn't save or play. Tap within 3 s of pressing the scene's key, or it saves.
  For Off, hold the Off key: a tap switches a light between Off and Leave, and Off then doesn't play.
  A house light you add starts as Off in Off, and as Leave in every other preset.
- **Pin a house light:** hold its key 2 s (also on the Lights page). It gets a blue frame and a pin,
  and playing a preset, Off included, then leaves that light as it is. Its own key, House off and,
  for dimmers, Lights −/+ still work. Saving a preset doesn't change what it has for a pinned light. Hold
  again to unpin; a restart clears all pins.
- **Status:** shows Status, Console or Held. Press it to see how to reach the web
  page for a few seconds (the name, then the IP; without Wi-Fi, the hotspot), or
  to let in someone waiting to sign in (it flashes **Auth sign-in**).
- **Zones off** (page 1): takes every zone out of what's playing and keeps the
  scene (only zones playing: the stage goes off; house lights stay as they are). **House off** (page 1): every house light off, pinned ones too. When these
  (or turning lights off one by one) leave everything off, the scene's key goes out and Off turns green.
- **Revert** (page 2): drops the changes made by hand (single lights, faders) and
  goes back to what the playing presets set. **Undo save** (page 2): undoes the
  last preset save, like the Lights page's button. Both are dimmed when there's
  nothing to do.
- **Lights >** and **< Presets** switch pages. Lights −/+ on the left and Status
  and the page key on the right are in the same place on both pages.

**Key text:** names are drawn in a 12 pt font,
up to 3 lines of about 7 characters, on the 96 px keys. Preset names can be up to
24 characters.

- **Presets:** a tap plays the preset with its fade when you let go (playing ones are green);
  letting go between 0.4 and 3 s does nothing. Preset 1 is Off and plays when you let go, however long it was held;
  its key isn't green while a house light that isn't pinned is on.
  Hold any preset's key (not Off) 3 s to save what's playing into it (brightness, a combination
  and the house lights as they are included: the ones the preset sets, not the ones on Leave;
  a blank scene takes in any that's on); brightness goes back to 100 % with no visible change
  (with Lights −/+ set to stay, the brightness stays and isn't saved into the preset).
  Within 30 s, with nothing changed on stage, holding it again undoes that save
  ("Hold to undo"); the Lights page has "Undo save" until the next save.
  After a save, the key offers a name made from what's on (e.g. "Sermon+Choir",
  "Zones 1-5" or "Center+Brick Wall") on blue that drains over 3 seconds: a tap takes it, another key or no tap keeps
  the old name. Undoing the save brings the old name back. Edit a key has a Suggest button that
  does the same. Settings > Stream Deck > Suggest preset names turns both off.
  With no new name to offer, it shows the preset's own. So to rename one on the deck: play it, hold
  its key 3 s to save it as it is, then hold the blue key.
  Holding the blue key for 1 second instead turns all 32 keys into a keyboard to type a name: hold W
  for Q, O for P and K for J; 123 has digits and punctuation; Suggest puts the offered name back.
  Save keeps the name. Cancel, 30 s without a press, or locking the deck keeps the old one.
  While held, the key fills from the bottom (green) towards the save, or drains
  (orange) towards an undo, then flashes three times ("Saved" / "Undone").
  A blank key held 3 s saves what's playing there as a new scene, named by what's on (or "New
  Scene") and offered on blue the same way; holding it again within 30 s undoes that and the key is blank again. Nothing is saved
  when nothing is on.
  Letting go once the key shows "Hold" cancels: nothing is saved, recalled or undone. Levels are
  stored past full (up to 400 %), so a brightened preset keeps its balance.
- **Combining presets:** hold a preset's key and tap others to add them to what's
  playing (tap one that's lit to take it out); the held preset joins too and its
  save is cancelled. Each channel takes its highest
  level among them; house lights: On wins, dimmers take the highest. Every
  preset in the combination is lit; a plain tap plays one preset alone again;
  Off always plays alone. Lights −/+ act on the whole combination, and a power cut
  brings it back. Holding any preset key 3 s saves the combination into it.
  On the Lights page: long-press (0.5 s) a preset to add or remove it.
- **Soft start:** a channel coming up from dark eases in and takes at least
  0.5 s, even with a 0 s fade, so cold lamps warm gently. Lit channels and fades
  down keep their exact times.
- **Lights −/+:** scale the whole stage by the step setting and show the
  brightness now in brackets (e.g. (120%)). Lights + can go past 100 % until every lit channel
  is at full (then it shows "(max)"). Press both together for 100 %. By default the
  brightness goes back to 100 % at each preset; Settings > DMX can make it stay
  (a grand master: the keys are orange in this mode, and presets play at their saved
  levels times it; Settings > DMX can scale presets saved dimmed so each one's
  brightest light is 100 %).
- **One zone's or the house dimmers' level:** hold its lit key and press Lights −/+ to change just
  that one, up to full whatever Lights is at (a zone lit as part of a scene too). Both Lights keys
  put it back. The hold then doesn't save or pin. A zone's change lasts until a scene or Off is
  played, the dimmers' until a preset is played that sets them (not if pinned); holding a preset's
  key to save keeps it. With a scene's key held, Lights −/+ does nothing. **Fade:** cycles Fast / Normal / Slow.
- **Deck −/+** (page 2): the deck's own backlight, up to the maximum set
  in Settings (default 50 %).
- **Lock** (page 1): hold 2 s to lock or unlock (the key fills red towards locking, drains
  towards unlocking, then flashes). Locked: presets, lights, house lights,
  Lights −/+ and Fade do nothing on the deck and for operators on the web. Admins can unlock from
  the Lights page. Survives a restart.
- When the console stops sending, the deck blinks its backlight as it takes over.

**Settings** (admin): DMX (first channel, number of channels 1–48, default 16;
changing it only shows or hides channels, presets keep their levels), fades, power-up (last preset or Off), console hand-off,
channel names, house lights, accent colour, Stream Deck brightness limit and key colours, factory reset.

**Key colours** (Settings > Stream Deck): an inactive and an active colour for scenes, zones and house
lights, and one colour for the command keys, with a reset per row and for all. The deck shows a colour while you choose it, and the text turns black or white,
whichever reads better.

**Lights page:** the deck's keys, live faders and the preset editor.
**Edit a key**, then tap it.
The editor has name, fade, the channel levels, house lights, **Copy from stage**
and **Copy … from** another preset (levels and house lights). While choosing
a preset, the other function keys are dimmed and do nothing.
Admins get a tab bar: Lights, Settings, Users, Network, Update, Diagnostics
(Net, Update and Diag on phones).

**Diagnostics** (admin): DMX output and console signal, firmware and memory,
Stream Deck status and USB log.

**House lights** (optional): network wall dimmers and switches running
[ESPHome](https://esphome.io/), and TP-Link Kasa "SMART" switches such as the HS200 (hardware 5.x), e.g. a Feit DIM/WIFI dimmer flashed with ESPHome.
The device runs a small MQTT broker (port 1883); each light connects to it.
Turn it on in Settings > House lights, set a login, and list each light with its
ESPHome name. They show on the Lights page under the faders: dimmers as faders
(rows or columns like the stage faders), switches as on/off tiles. A light
that isn't connected shows as offline; nothing waits for it, so the deck and DMX
work the same with Wi-Fi down.

In the preset editor, each scene (and Off) can leave each light alone (the default), turn it off, or turn it
on (dimmers: at a level, with the preset's fade). Lights −/+ also dims the
dimmers the active preset, or their deck key, turned on.

In each light's ESPHome config (the dimmer's light must be named `Dimmer`,
a switch's switch `Switch`):

```yaml
mqtt:
  broker: 192.168.1.50        # the device's IP: some lights (e.g. BK7231) can't look up .local names
  username: house             # the login from Settings > House lights
  password: !secret mqtt_password
  discovery: false
  reboot_timeout: 0s          # don't restart when the deck is off
```

Kasa switches are controlled locally over TP-Link's KLAP protocol with the TP-Link
account they were set up with (Settings > House lights; only a hash of the login is
stored). Turn on Third-Party Compatibility in the app and turn off automatic firmware
updates (e.g. `kasa --host <ip> ... feature auto_update_enabled False` with
[python-kasa](https://github.com/python-kasa/python-kasa)). The deck asks each one
its state every 5 s (several switches are checked in turn, spread out). Enter a switch by its MAC address (on its label) and the deck finds
its IP with TP-Link's discovery broadcast (UDP 20002), every 5 minutes and whenever it
stops answering; or enter a fixed IP.

Give the device a fixed IP (a DHCP reservation in the router is best, outside the
range it hands out). Check nothing else on the network has that address set by
hand: a device that wakes up hourly with the same address cut the lights off for
about a minute each time. Use a password of its own: every light keeps it in plain text. For dimmers, set
**Lowest** in Settings to where the lamps glow steadily; the fader's 1 % starts there
(leave the ESPHome light's `min_value` low).

## Sign-in

| Role | How to sign in | Can do |
|------|----------------|--------|
| Admin | Admin password | Everything |
| Operator | Operator password (optional), or **Ask for approval** and press **Auth sign-in** on the deck within 20 s | Lights page; edit the presets an admin allows |
| Not signed in | — | Sign-in page only |

- The sign-in page asks only for a password: the admin's signs in as admin,
  the operator's as operator (so the two must differ).
- Sign-ins are remembered per browser for 30 days from last use (16 at most).
- Five wrong passwords pause sign-in for 30 s.
- The pages use plain HTTP: keep the device on a staff/AV network, not guest Wi-Fi.

**Forgotten admin password:** hold the board's **BOOT** button (P4: the optional recovery button on GPIO22) 10–30 s and let go
(30 s erases every setting). Or, if an admin turned on **Settings › Password reset
from the deck**: hold **Lock + Status** (page 1) while switching the
device on, for about 15 s. Either clears the admin password and signs everyone
out; Wi-Fi, presets and settings stay. The button also puts fixed IP addresses back to automatic.

## Updates and backups

**Update** page:

- **Install an update:** choose the `-ota.bin` file. The device restarts into
  it and confirms it after 30 s of normal running; if it crashes before
  then, it goes back to the previous version. **Switch back** is also there,
  with a record of restarts (and crash reports) and the device log.
- **Wi-Fi chip** (P4): shows the firmware version of the board's separate Wi-Fi chip and can update
  it. Keep the power on until it has restarted.
- **Backup & restore:** one JSON file with presets (zones and house lights included), channel names and
  settings; optionally Wi-Fi, device name and passwords (the passwords are
  stored scrambled, but the Wi-Fi password is plain text).

Settings are kept in the ESP32's settings storage (NVS). A setting new
firmware doesn't know is ignored; a setting it has never saved uses its default.

## Known issues

- **No automatic "Sign in to network" pop-up on recent Android** for the
  setup hotspot. Open `http://192.168.4.1/` by hand.

## Development stages

0. Toolchain ✅
1. Web UI, Wi-Fi, updates over Wi-Fi, settings, sign-in ✅
2. DMX send/listen, automatic console hand-off, presets and fades ✅
3. Stream Deck over USB host on the ESP32-S3 ✅
4. Lock key, soft start, channel maximums, undo ✅
5. Stream Deck XL on the ESP32-P4 ← **now**: 32 keys, the two-page layout above, wired
   Ethernet and Wi-Fi run on the board; DMX output still to test
6. Venue testing and soak test, then v1.0

## Licence

GPL-3.0-or-later — see [LICENSE](LICENSE). Uses JPEGENC (Apache-2.0),
Adafruit GFX (BSD), ESPAsyncWebServer (LGPL-3.0) and the Arduino-ESP32 core
(LGPL-2.1). The web UI styling is adapted from the AgOpenGPS
[Firmware_Teensy_AiO](https://github.com/m-elias/Firmware_Teensy_AiO_26)
touch-friendly pages (GPLv3, © AOG Group).
