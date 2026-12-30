// ESP32-DMX-Deck-XL — Stream Deck test for ESP32-P4 boards
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Answers one question: does this board show key pictures on a Stream Deck XL (or
// MK.2)? No Wi-Fi, DMX or web pages. Plug the deck into the USB-A socket and open the
// USB-C port's serial log at 115200 baud. Numbered keys are drawn as soon as a deck is
// found; pressing a key turns it green. Commands (one letter):
//
//   n  numbered keys, timed        s  slow USB on/off (saved; restarts). On = full speed,
//   p  PC-made pictures (XL)          as on the ESP32-S3
//   c  plain colours, no pictures  +  -  brightness (starts at 20 %: the USB-A
//   i  what's connected                  socket's current limit isn't known)
//   u  what the USB port senses       r  switch the USB port's power bit off and on
//   b  USB start-up set A or B, see libTask (saved; restarts)
//   w  version of the Wi-Fi chip's (ESP32-C6) firmware; only reads it
//
// keys.cpp / keys.h: the firmware's key drawing, with the MK.2's 72 px size added so the
// board can be checked with either deck.
#include <Arduino.h>
#include <Preferences.h>
#include <atomic>
#include <esp32-hal-hosted.h>
#include <esp_chip_info.h>
#include <esp_flash.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include "usb/usb_host.h"
#include "soc/usb_dwc_struct.h"
#include "soc/hp_system_struct.h"
#include "keys.h"
#include "testpics.h"

struct Model { uint16_t pid; bool xl; const char *name; };
static const Model MODELS[] = {
  { 0x006C, true,  "Stream Deck XL" },   { 0x008F, true,  "Stream Deck XL" },
  { 0x0080, false, "Stream Deck MK.2" }, { 0x00A5, false, "Stream Deck MK.2" }, { 0x00B9, false, "Stream Deck MK.2" },
};
constexpr int REPORT = 1024, HEADER = 8, IN_MAX = 1024;

static Preferences prefs;
static bool s_slow = false, s_setB = false;
static std::atomic<bool> s_hostUp{false};             // the USB port's registers can only be read once it's running
static int  s_bright = 20;
static usb_host_client_handle_t s_client;
static usb_device_handle_t s_dev;
static const Model *s_model;
static uint8_t s_ifc, s_epIn, s_epOut;
static usb_transfer_t *s_inX, *s_outX, *s_ctlX;
static SemaphoreHandle_t s_outDone, s_ctlDone;
static QueueHandle_t s_events;                      // >0 new device address, 0 gone, -1-k key pressed, -101-k let go
static std::atomic<bool> s_ready{false}, s_inBusy{false};
static uint32_t s_down = 0;
static TaskHandle_t s_clientTask;
static uint8_t s_jpg[16384], s_rep[REPORT];

static int keyCount() { return s_model && s_model->xl ? 32 : 15; }
static void logf(const char *fmt, ...) {
  char b[200]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
  Serial.printf("[%7.2f] %s\r\n", millis() / 1000.0, b);
}
static const char *statusName(int st) {
  static const char *const N[] = { "completed", "error", "timed out", "canceled", "stall", "overflow", "skipped", "no device" };
  return st >= 0 && st < 8 ? N[st] : "?";
}
static void post(int v) { xQueueSend(s_events, &v, 0); }

// ---- USB tasks ----
static void clientCb(const usb_host_client_event_msg_t *m, void *) {
  if (m->event == USB_HOST_CLIENT_EVENT_NEW_DEV) post(m->new_dev.address);
  else if (m->event == USB_HOST_CLIENT_EVENT_DEV_GONE) { s_ready = false; post(0); }
}
// Arduino's USB library is built with the enumeration filter on: without a filter function it
// silently drops every device while identifying it (test program v2 and v3 did that).
static bool acceptAll(const usb_device_desc_t *, uint8_t *config) { *config = 1; return true; }
static void libTask(void *) {
  usb_host_config_t cfg = {};
  cfg.enum_filter_cb = acceptAll;
  // Set B (default): the firmware's own settings, so this tries them out.
  // Set A: a larger picture buffer, and USB on core 1 at a higher priority.
  cfg.intr_flags = s_setB ? ESP_INTR_FLAG_LEVEL1 : ESP_INTR_FLAG_LOWMED;
  cfg.fifo_settings_custom.nptx_fifo_lines = 64;
  cfg.fifo_settings_custom.ptx_fifo_lines  = s_setB ? 320 : 540;
  cfg.fifo_settings_custom.rx_fifo_lines   = s_setB ? 480 : 288;
  esp_err_t e = usb_host_install(&cfg);
  if (e != ESP_OK) {
    logf("the USB buffer sizes were refused (%s): using the standard ones", esp_err_to_name(e));
    cfg.fifo_settings_custom = {};
    e = usb_host_install(&cfg);
  }
  if (e != ESP_OK) { logf("USB host didn't start: %s", esp_err_to_name(e)); vTaskDelete(nullptr); }
  // Arduino core 4.0.0's library refuses cfg.fsls_only, so the bit is set here. The chip
  // uses it from the next port reset, which comes when a device is plugged in.
  if (s_slow) USB_DWC_HS.hcfg_reg.fslssupp = 1;
  s_hostUp = true;
  xTaskNotifyGive(s_clientTask);
  for (;;) {
    uint32_t f = 0;
    usb_host_lib_handle_events(portMAX_DELAY, &f);
    if (f & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) usb_host_device_free_all();
  }
}
static void clientTask(void *) {
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  usb_host_client_config_t cc = {};
  cc.max_num_event_msg = 5;
  cc.async.client_event_callback = clientCb;
  const esp_err_t e = usb_host_client_register(&cc, &s_client);
  if (e != ESP_OK) { logf("USB client didn't start: %s", esp_err_to_name(e)); vTaskDelete(nullptr); }
  logf("USB host ready (%s): plug the deck into the USB-A socket", s_slow ? "SLOW, full speed only" : "normal, high speed allowed");
  for (;;) usb_host_client_handle_events(s_client, portMAX_DELAY);
}

static void doneCb(usb_transfer_t *x) { xSemaphoreGive((SemaphoreHandle_t)x->context); }
static void recoverEp(uint8_t ep) {
  usb_host_endpoint_halt(s_dev, ep); usb_host_endpoint_flush(s_dev, ep); usb_host_endpoint_clear(s_dev, ep);
}
static void inCb(usb_transfer_t *x) {
  if (x->status == USB_TRANSFER_STATUS_COMPLETED) {
    const uint8_t *d = x->data_buffer;
    if (x->actual_num_bytes >= 4 + keyCount() && d[0] == 0x01) {
      uint32_t now = 0;
      for (int k = 0; k < keyCount(); k++) if (d[4 + k]) now |= 1u << k;
      const uint32_t ch = now ^ s_down; s_down = now;
      for (int k = 0; k < keyCount(); k++) if (ch & (1u << k)) post((now & (1u << k)) ? -1 - k : -101 - k);
    }
    if (s_ready && usb_host_transfer_submit(x) == ESP_OK) return;
  } else if (s_ready) logf("reading keys stopped: %s", statusName(x->status));
  s_inBusy = false;
}
static bool control(uint8_t type, uint8_t req, uint16_t value, uint8_t *data, uint16_t len) {
  usb_setup_packet_t *sp = (usb_setup_packet_t *)s_ctlX->data_buffer;
  sp->bmRequestType = type; sp->bRequest = req; sp->wValue = value; sp->wIndex = s_ifc; sp->wLength = len;
  if (!(type & 0x80)) memcpy(s_ctlX->data_buffer + sizeof(*sp), data, len);
  s_ctlX->num_bytes = sizeof(*sp) + len; s_ctlX->device_handle = s_dev; s_ctlX->bEndpointAddress = 0;
  s_ctlX->callback = doneCb; s_ctlX->context = s_ctlDone; s_ctlX->timeout_ms = 1000;
  xSemaphoreTake(s_ctlDone, 0);
  if (usb_host_transfer_submit_control(s_client, s_ctlX) != ESP_OK) return false;
  if (xSemaphoreTake(s_ctlDone, pdMS_TO_TICKS(1000)) != pdTRUE || s_ctlX->status != USB_TRANSFER_STATUS_COMPLETED) return false;
  if (type & 0x80) {
    const int got = s_ctlX->actual_num_bytes - (int)sizeof(*sp);
    if (got > 0) memcpy(data, s_ctlX->data_buffer + sizeof(*sp), min(got, (int)len));
  }
  return true;
}
static bool feature(uint8_t *b) { return control(0x21, 0x09, 0x0300 | b[0], b, 32); }
static bool brightness(int pct) { uint8_t b[32] = { 0x03, 0x08, (uint8_t)pct }; return feature(b); }

static bool sendJpeg(int key, const uint8_t *jpg, size_t len) {
  for (size_t sent = 0, page = 0; sent < len; page++) {
    const size_t n = min(len - sent, (size_t)(REPORT - HEADER));
    memset(s_rep, 0, sizeof(s_rep));
    s_rep[0] = 0x02; s_rep[1] = 0x07; s_rep[2] = key; s_rep[3] = sent + n == len;
    s_rep[4] = n & 0xFF; s_rep[5] = n >> 8; s_rep[6] = page & 0xFF; s_rep[7] = page >> 8;
    memcpy(s_rep + HEADER, jpg + sent, n);
    memcpy(s_outX->data_buffer, s_rep, REPORT);
    s_outX->num_bytes = REPORT; s_outX->device_handle = s_dev; s_outX->bEndpointAddress = s_epOut;
    s_outX->callback = doneCb; s_outX->context = s_outDone; s_outX->timeout_ms = 1000;
    xSemaphoreTake(s_outDone, 0);
    const esp_err_t e = usb_host_transfer_submit(s_outX);
    if (e != ESP_OK) { logf("key %d: couldn't send (%s)", key + 1, esp_err_to_name(e)); return false; }
    if (xSemaphoreTake(s_outDone, pdMS_TO_TICKS(1000)) != pdTRUE) {
      logf("key %d: no answer from the deck in 1 s", key + 1);
      recoverEp(s_epOut); xSemaphoreTake(s_outDone, pdMS_TO_TICKS(100));
      return false;
    }
    if (s_outX->status != USB_TRANSFER_STATUS_COMPLETED) {
      logf("key %d: %s", key + 1, statusName(s_outX->status)); recoverEp(s_epOut); return false;
    }
    sent += n;
  }
  return true;
}
static bool drawKey(int k, bool pressed) {
  static const uint32_t ROW[4] = { 0x8E2B22, 0x1E7A46, 0x1F4E8C, 0x5B3F8C };
  char t[16]; snprintf(t, sizeof(t), "Key\n%d", k + 1);
  const size_t n = keys::draw(t, pressed ? 0x2ECC71 : ROW[k / (s_model->xl ? 8 : 5)], pressed ? 0x000000 : 0xFFFFFF, true, s_jpg, sizeof(s_jpg),
                              nullptr, 0, 0, s_model->xl ? keys::SIZE_XL : keys::SIZE_MK2);
  if (!n) { logf("key %d: the picture couldn't be made", k + 1); return false; }
  return sendJpeg(k, s_jpg, n);
}

// ---- tests ----
static void numbered() {
  const uint32_t t0 = millis(); int ok = 0;
  for (int k = 0; k < keyCount() && s_ready; k++) if (drawKey(k, false)) ok++;
  logf("NUMBERED KEYS: %d of %d sent in %lu ms. Rows red, green, blue, purple, numbered from the top left?", ok, keyCount(),
       (unsigned long)(millis() - t0));
}
static void pcPictures() {
  if (!s_model->xl) { logf("these pictures are for the XL"); return; }
  int ok = 0;
  for (int k = 0; k < 32 && s_ready; k++) {
    const bool big = k % 8 >= 4;
    if (sendJpeg(k, big ? TESTPIC_BIG : TESTPIC_SMALL, big ? sizeof(TESTPIC_BIG) : sizeof(TESTPIC_SMALL))) ok++;
  }
  logf("PC-MADE PICTURES: %d of 32 sent. UP on the left four columns, BIG on the right four?", ok);
}
static void colours() {
  static const uint8_t C[4][3] = { {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 255} };
  int ok = 0;
  for (int k = 0; k < keyCount() && s_ready; k++) {
    const uint8_t *c = C[k / (s_model->xl ? 8 : 5)];
    uint8_t b[32] = { 0x03, 0x06, (uint8_t)k, c[0], c[1], c[2] };
    if (feature(b)) ok++;
  }
  logf("PLAIN COLOURS: %d of %d accepted. Rows red, green, blue, white?", ok, keyCount());
}

// ---- the USB port itself, read straight from the chip ----
static void portState(const char *why) {
  if (!s_hostUp) { logf("USB PORT: not running"); return; }
  usb_dwc_hprt_reg_t p; p.val = USB_DWC_HS.hprt_reg.val;
  static const char *const SPEED[] = { "high", "full", "low", "?" };
  logf("USB PORT (%s): power bit %s, device %s, port %s, speed %s, overcurrent %s, lines D+ %d D- %d", why, p.prtpwr ? "on" : "OFF",
       p.prtconnsts ? "SENSED" : "not sensed", p.prtena ? "enabled" : "not enabled", p.prtconnsts && p.prtena ? SPEED[p.prtspd] : "-",
       p.prtovrcurract ? "YES" : "no", (int)(p.prtlnsts & 1), (int)(p.prtlnsts >> 1));
  logf("  raw: HPRT %08lx HCFG %08lx GOTGCTL %08lx GINTSTS %08lx GINTMSK %08lx GRXFSIZ %08lx", (unsigned long)p.val,
       (unsigned long)USB_DWC_HS.hcfg_reg.val, (unsigned long)USB_DWC_HS.gotgctl_reg.val, (unsigned long)USB_DWC_HS.gintsts_reg.val,
       (unsigned long)USB_DWC_HS.gintmsk_reg.val, (unsigned long)USB_DWC_HS.grxfsiz_reg.val);
#if CONFIG_ESP32P4_REV_MIN_FULL >= 300
  logf("  raw: USB transceiver status %08lx", (unsigned long)HP_SYSTEM.usb_otghs_phy_st.val);
#endif
}
// Logs every change in what the port senses, so plugging something in shows up even when
// the USB library says nothing about it.
static void watchPort() {
  static uint32_t last = UINT32_MAX, at = 0;
  if (!s_hostUp || millis() - at < 20) return;
  at = millis();
  usb_dwc_hprt_reg_t p; p.val = USB_DWC_HS.hprt_reg.val;
  const uint32_t now = p.prtconnsts | p.prtena << 1 | p.prtovrcurract << 2 | p.prtpwr << 3;
  if (now == last) return;
  const bool first = last == UINT32_MAX;
  last = now;
  portState(first ? "at start" : "changed");
}
// Clears and sets the port's power bit. Bits 1, 2, 3 and 5 act when written as 1, so they're left at 0.
static void portPower() {
  if (!s_hostUp) { logf("USB PORT: not running"); return; }
  constexpr uint32_t ACT = 1u << 1 | 1u << 2 | 1u << 3 | 1u << 5, PWR = 1u << 12;
  logf("USB PORT: power bit off for 1 s, then on");
  USB_DWC_HS.hprt_reg.val = USB_DWC_HS.hprt_reg.val & ~(ACT | PWR);
  delay(1000);
  USB_DWC_HS.hprt_reg.val = (USB_DWC_HS.hprt_reg.val & ~ACT) | PWR;
  delay(500);
  portState("after power bit off/on");
}

static void info() {
  esp_chip_info_t ci; esp_chip_info(&ci);
  uint32_t flash = 0; esp_flash_get_physical_size(NULL, &flash);
  logf("chip revision v%d.%d, flash %lu MB, extra memory %lu MB, version %s", ci.revision / 100, ci.revision % 100,
       (unsigned long)(flash >> 20), (unsigned long)(ESP.getPsramSize() >> 20), FW_VERSION);
  logf("USB setting: %s, start-up set %s, brightness %d %%", s_slow ? "SLOW (full speed only)" : "normal", s_setB ? "B (the firmware's)" : "A", s_bright);
  if (!s_ready) { logf("no deck connected"); return; }
  usb_device_info_t di = {}; usb_host_device_info(s_dev, &di);
  logf("%s connected at %s", s_model->name, di.speed == USB_SPEED_HIGH ? "HIGH speed (480 Mbit/s)" : "FULL speed (12 Mbit/s)");
}

// Starts the link to the ESP32-C6 and asks its firmware version. Nothing is written to it.
// ESP-Hosted can restart the board when the C6 doesn't answer, so a note is kept until it has.
static void wifiChip() {
  uint32_t a = 0, b = 0, c = 0;
  hostedGetHostVersion(&a, &b, &c);
  logf("WI-FI CHIP: asking the ESP32-C6 (the board may restart if it doesn't answer)...");
  Serial.flush();
  prefs.putBool("c6ask", true);
  const bool up = hostedInitWiFi();
  uint32_t x = 0, y = 0, z = 0;
  if (up) hostedGetSlaveVersion(&x, &y, &z);
  prefs.remove("c6ask");
  if (!up) logf("WI-FI CHIP: no link to the ESP32-C6");
  else if (!x && !y && !z) logf("WI-FI CHIP: the link works, but it didn't give a version (old firmware?). This program expects %lu.%lu.%lu",
                                (unsigned long)a, (unsigned long)b, (unsigned long)c);
  else logf("WI-FI CHIP: ESP-Hosted %lu.%lu.%lu, this program expects %lu.%lu.%lu: %s", (unsigned long)x, (unsigned long)y, (unsigned long)z,
            (unsigned long)a, (unsigned long)b, (unsigned long)c, x == a && y == b && z == c ? "same" : "DIFFERENT");
}

static void closeDeck() {
  s_ready = false;
  if (!s_dev) return;
  if (s_epIn) recoverEp(s_epIn);
  if (s_epOut) recoverEp(s_epOut);
  for (int i = 0; i < 50 && s_inBusy; i++) delay(10);
  usb_host_interface_release(s_client, s_dev, s_ifc);
  usb_host_device_close(s_client, s_dev);
  s_dev = nullptr; s_epIn = s_epOut = 0; s_down = 0;
  logf("deck unplugged");
}
static void openDeck(uint8_t addr) {
  if (s_dev) return;
  const esp_err_t oe = usb_host_device_open(s_client, addr, &s_dev);
  if (oe != ESP_OK) { logf("a USB device was found but couldn't be opened: %s", esp_err_to_name(oe)); s_dev = nullptr; return; }
  const usb_device_desc_t *dd; usb_host_get_device_descriptor(s_dev, &dd);
  usb_device_info_t di = {}; usb_host_device_info(s_dev, &di);
  const bool hs = di.speed == USB_SPEED_HIGH;
  logf("USB device %04x:%04x at %s speed", dd->idVendor, dd->idProduct, hs ? "HIGH" : di.speed == USB_SPEED_FULL ? "FULL" : "low");
  s_model = nullptr;
  if (dd->idVendor == 0x0FD9) for (const Model &m : MODELS) if (m.pid == dd->idProduct) s_model = &m;
  auto giveUp = [](const char *why) { logf("%s", why); usb_host_device_close(s_client, s_dev); s_dev = nullptr; s_epIn = s_epOut = 0; };
  if (!s_model) return giveUp("not a Stream Deck XL or MK.2: ignored");
  const usb_config_desc_t *cd; usb_host_get_active_config_descriptor(s_dev, &cd);
  const usb_intf_desc_t *intf = nullptr;
  for (int i = 0; i < cd->bNumInterfaces && !intf; i++) {
    int off = 0; const usb_intf_desc_t *d = usb_parse_interface_descriptor(cd, i, 0, &off);
    if (d && d->bInterfaceClass == 0x03) intf = d;
  }
  if (!intf) return giveUp("no HID interface found");
  s_ifc = intf->bInterfaceNumber;
  int inMps = 64;
  for (int i = 0; i < intf->bNumEndpoints; i++) {
    int off = 0; const usb_ep_desc_t *ep = usb_parse_endpoint_descriptor_by_index(intf, i, cd->wTotalLength, &off);
    if (!ep || (ep->bmAttributes & 3) != 3) continue;
    const int mps = ep->wMaxPacketSize & 0x7FF;
    logf("endpoint 0x%02x (%s): %d-byte packets, interval %d", ep->bEndpointAddress, ep->bEndpointAddress & 0x80 ? "keys" : "pictures", mps, ep->bInterval);
    if (ep->bEndpointAddress & 0x80) { s_epIn = ep->bEndpointAddress; inMps = mps; }
    else {
      s_epOut = ep->bEndpointAddress;
      if (!hs && mps > 64) { logf("  full speed: pictures go out in 64-byte packets, as on the S3"); ((usb_ep_desc_t *)ep)->wMaxPacketSize = 64; }
    }
  }
  if (!s_epIn || !s_epOut) return giveUp("expected one endpoint each way");
  const esp_err_t e = usb_host_interface_claim(s_client, s_dev, s_ifc, 0);
  if (e != ESP_OK) { logf("claiming the deck failed: %s", esp_err_to_name(e)); return giveUp("(that's the USB buffer sizes, or the port)"); }
  uint8_t b[32] = { 0x05 }; char fw[27] = "?";
  if (control(0xA1, 0x01, 0x0305, b, 32)) { memcpy(fw, b + 6, 26); fw[26] = 0; for (char *c = fw; *c; c++) if (*c < 32 || *c > 126) { *c = 0; break; } }
  logf("%s, deck firmware %s", s_model->name, fw);
  s_ready = true;
  s_inX->num_bytes = min((512 + inMps - 1) / inMps * inMps, IN_MAX);
  s_inX->device_handle = s_dev; s_inX->bEndpointAddress = s_epIn; s_inX->callback = inCb; s_inX->timeout_ms = 0;
  s_inBusy = usb_host_transfer_submit(s_inX) == ESP_OK;
  if (!s_inBusy) logf("couldn't start reading the keys");
  if (!brightness(s_bright)) logf("setting the brightness failed");
  numbered();
}

void setup() {
  Serial.begin(115200);
  delay(500);
  prefs.begin("decktest", false);
  s_slow = prefs.getBool("slow", false);
  s_setB = prefs.getBool("setb", true);
  Serial.printf("\r\n\r\nStream Deck test. Commands: n numbered keys, p PC-made pictures, c colours, s slow USB on/off, + - brightness, i info, u USB port state, r port power off/on, b USB start-up set A/B, w Wi-Fi chip version\r\n");
  info();
  if (prefs.getBool("c6ask", false)) {
    prefs.remove("c6ask");
    logf("WI-FI CHIP: the board restarted while asking the ESP32-C6, so it probably didn't answer");
  }
  s_events = xQueueCreate(64, sizeof(int));
  s_outDone = xSemaphoreCreateBinary(); s_ctlDone = xSemaphoreCreateBinary();
  if (usb_host_transfer_alloc(IN_MAX, 0, &s_inX) != ESP_OK || usb_host_transfer_alloc(REPORT, 0, &s_outX) != ESP_OK ||
      usb_host_transfer_alloc(sizeof(usb_setup_packet_t) + 64, 0, &s_ctlX) != ESP_OK) { logf("out of memory for USB"); return; }
  const BaseType_t core = s_setB ? tskNO_AFFINITY : 1;
  xTaskCreatePinnedToCore(clientTask, "usb-client", 4096, nullptr, s_setB ? 3 : 9, &s_clientTask, core);
  xTaskCreatePinnedToCore(libTask, "usb-lib", 4096, nullptr, s_setB ? 3 : 10, nullptr, core);
}

void loop() {
  int ev;
  if (s_events && xQueueReceive(s_events, &ev, pdMS_TO_TICKS(20)) == pdTRUE) {
    if (ev > 0) openDeck(ev);
    else if (ev == 0) closeDeck();
    else if (s_ready) {
      const bool down = ev > -100; const int k = down ? -1 - ev : -101 - ev;
      if (down) logf("key %d pressed", k + 1);
      drawKey(k, down);
    }
  }
  watchPort();
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == 'i') info();
    else if (c == 'w') wifiChip();
    else if (c == 'u') portState("now");
    else if (c == 'r') portPower();
    else if (c == 'b') {
      prefs.putBool("setb", !s_setB);
      logf("USB start-up set %s: restarting", s_setB ? "A" : "B (the firmware's)"); delay(300); ESP.restart();
    }
    else if (c == 's') {
      prefs.putBool("slow", !s_slow);
      logf("slow USB %s: restarting", s_slow ? "off" : "on"); delay(300); ESP.restart();
    }
    else if (!strchr("npc+-", c) || !c) continue;
    else if (!s_ready) logf("no deck connected");
    else if (c == 'n') numbered();
    else if (c == 'p') pcPictures();
    else if (c == 'c') colours();
    else { s_bright = constrain(s_bright + (c == '+' ? 10 : -10), 0, 100); logf("brightness %d %%%s", s_bright, brightness(s_bright) ? "" : " (refused)"); }
  }
}
