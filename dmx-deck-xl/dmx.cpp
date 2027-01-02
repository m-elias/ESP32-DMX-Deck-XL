// ESP32-DMX-Deck-XL — DMX512 output, input and console hand-off (Stage 2a-2d)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Frame: BREAK (line low >= 88 us) + MARK AFTER BREAK (high >= 8 us) +
// start code 0 + channel bytes, at 250 kbit/s 8N2. The break is made by
// inverting the UART's TX line for a moment, so the whole frame uses the
// hardware UART and needs no bit-banging.
#include "dmx.h"
#include "board.h"
#include <driver/gpio.h>
#include <esp_system.h>
#include <HardwareSerial.h>
#include <driver/uart.h>

namespace dmx {

// SparkFun Thing Plus DMX shield wiring (see README / spec)
#if CONFIG_IDF_TARGET_ESP32S3
static constexpr int PIN_RX = 38, PIN_TX = 39, PIN_EN = 43;   // Adafruit ESP32-S3 Feather
#elif CONFIG_IDF_TARGET_ESP32P4
static constexpr int PIN_RX = 20, PIN_TX = 21, PIN_EN = 23;   // Waveshare ESP32-P4-WIFI6-POE-ETH header, to an isolated RS-485 module (EN = DE + /RE)
#else
static constexpr int PIN_RX = 16, PIN_TX = 17, PIN_EN = 21;   // SparkFun ESP32 Thing Plus
#endif
static constexpr uart_port_t PORT        = UART_NUM_2;
static constexpr uint32_t    BREAK_US    = 120;   // spec min 88
static constexpr uint32_t    MAB_US      = 16;    // spec min 8
static constexpr uint32_t    PERIOD_MS   = 30;    // Presets: a short frame, then listen until the next
static constexpr uint32_t    CONSOLE_GAP_MS = 200;   // 2 console frames this close together = console
static constexpr uint32_t    RETURN_MS   = 1000;  // no DMX this long (~28 console frames) in Console = back to Presets
static constexpr uint32_t    STARTUP_LISTEN_MS = 1000;
static constexpr int         MIN_CONSOLE_SLOTS = 8;
static constexpr int         AUTO_SLOTS  = 48;    // normal frame: same length as the console's, since
                                                  // some fixtures time effects (strobe) from the data

static HardwareSerial uart(2);
static portMUX_TYPE   mux = portMUX_INITIALIZER_UNLOCKED;
static uint8_t        s_levels[UNIVERSE + 1];   // [0] = start code (always 0)
static volatile bool  s_forcedOff = false;
static volatile Mode  s_mode = Mode::Presets;
static volatile bool  s_txing = false;          // driving the line right now
static uint32_t       s_txFrom = 0;             // don't transmit before (start-up listen)
static volatile uint32_t s_handbacks = 0;
static void (*s_modeHook)(Mode, Mode) = nullptr;
// Frame length: up to the highest channel that isn't 0 (at least AUTO_SLOTS). When
// that drops, the longer frame keeps going for SHRINK_HOLD_MS so fixtures up there
// receive the 0s (most keep their last value for a channel no longer sent), then it
// shrinks. Short frames leave the line free to listen for a console between them.
static constexpr uint32_t SHRINK_HOLD_MS = 2000;
static volatile int   s_slots = AUTO_SLOTS;     // channels in the frame now
static uint32_t       s_slotsHeld = 0;          // millis() the frame last needed its length
// DMX Test page, for fixtures that behave differently with other frame shapes
// (not saved; back to automatic after a restart).
static volatile float s_fps = 0;
static void (*s_hook)(uint32_t) = nullptr;

// ---- input ----
// A BREAK marks the start of each frame, so bytes collected up to the next
// BREAK are one complete frame: start code, then the channel levels.
static uint8_t           s_rx[UNIVERSE + 8];
static int               s_rxIdx = 0;
static uint8_t           s_in[UNIVERSE + 1];
static volatile int      s_inSlots = 0;
static volatile uint32_t s_inFrames = 0, s_inLastMs = 0, s_inPrevMs = 0, s_inBad = 0, s_inErr = 0;
static volatile bool     s_inEver = false;
static volatile float    s_inFps = 0;

static void rxDrain() {
  while (uart.available()) {
    int c = uart.read();
    if (s_rxIdx < (int)sizeof(s_rx)) s_rx[s_rxIdx++] = (uint8_t)c;
  }
}
static void rxError(hardwareSerial_error_t e) {
  if (s_txing) { s_rxIdx = 0; return; }         // our own frame: not listening
  if (e != UART_BREAK_ERROR) { s_inErr++; return; }
  rxDrain();                                    // the rest of the frame that just ended
  // The BREAK itself arrives as one 0x00 byte at the start of the buffer, so
  // the start code is s_rx[1] and channel 1 is s_rx[2]. (Seen with a real
  // console: its channel 1 showed up as channel 2, 48 channels as 49.)
  if (s_rxIdx > 2) {
    if (s_rx[1] == 0) {
      int slots = s_rxIdx - 2;
      if (slots > UNIVERSE) slots = UNIVERSE;
      portENTER_CRITICAL(&mux);
      memcpy(s_in + 1, s_rx + 2, slots);
      portEXIT_CRITICAL(&mux);
      s_inSlots = slots; s_inFrames++; s_inPrevMs = s_inLastMs; s_inLastMs = millis(); s_inEver = true;
    } else {
      s_inBad++;
    }
  }
  s_rxIdx = 0;
}

static void logf(const char *fmt, ...) {
  char buf[128];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] dmx: %s\r\n", millis() / 1000.0, buf);
}

// Highest channel that isn't 0 (0 if none).
static int highestLit() {
  int hi = UNIVERSE;
  portENTER_CRITICAL(&mux);
  while (hi > 0 && !s_levels[hi]) hi--;
  portEXIT_CRITICAL(&mux);
  return hi;
}
static int frameLength(uint32_t now) {
  const int want = max(highestLit(), AUTO_SLOTS);
  if (want >= s_slots) { s_slots = want; s_slotsHeld = now; }
  else if ((int32_t)(now - s_slotsHeld) >= (int32_t)SHRINK_HOLD_MS) {
    logf("frame back to %d channels (was %d)", want, (int)s_slots);
    s_slots = want; s_slotsHeld = now;
  }
  return s_slots;
}

static void sendFrame(int slots) {
  static uint8_t frame[UNIVERSE + 1];
  portENTER_CRITICAL(&mux);
  memcpy(frame, s_levels, slots + 1);
  portEXIT_CRITICAL(&mux);
  frame[0] = 0;

  s_txing = true;
  digitalWrite(PIN_EN, HIGH);                         // drive the line
  uart_set_line_inverse(PORT, UART_SIGNAL_TXD_INV);   // BREAK
  delayMicroseconds(BREAK_US);
  uart_set_line_inverse(PORT, 0);                     // MARK AFTER BREAK
  delayMicroseconds(MAB_US);
  uart.write(frame, slots + 1);
  uart.flush(false);                                  // wait for the last stop bit; drop RX junk
  digitalWrite(PIN_EN, LOW);                          // release the line: listen in the gap
  s_rxIdx = 0;
  s_txing = false;
}

// ---- Keeping the shield's transmitter off ---------------------------------
// The shield's EN pin lights an optocoupler LED to the 3.3 V rail: the
// transmitter is OFF only while the pin is actively driven LOW. Not driven
// (from reset until our code runs) or high = transmitting. So:
//  - drive it low as early as possible after reset (constructor below);
//  - before a planned restart, drive it low and latch ("hold") it, so it stays
//    low right through the reset and boot (OTA, settings, factory reset);
//  - while the console is in control (we never send), keep it latched low too,
//    so even an unexpected reset can't disturb the console's DMX.
// Not latched on the P4: the latch outlives an update or a switch to another version, and up to
// v0.16.0-20 this pin was the recovery button, so an older version would take the latch for the button
// held down and erase every setting after 30 s. (-21 did that with -20's latch on GPIO22.) There the
// transmitter can be on for the moment between a restart and enEarlyLow().
#if CONFIG_IDF_TARGET_ESP32P4
static constexpr bool LATCH = false;
static constexpr int  OLD_EN = 22;             // EN up to v0.16.0-20, maybe still latched low; the recovery button now
#else
static constexpr bool LATCH = true;
static constexpr int  OLD_EN = -1;
#endif
static_assert(BUTTON_PIN != PIN_EN, "the recovery button needs a pin of its own");
static void enHoldLow() {
  gpio_hold_dis((gpio_num_t)PIN_EN);
  gpio_set_level((gpio_num_t)PIN_EN, 0);
  gpio_set_direction((gpio_num_t)PIN_EN, GPIO_MODE_OUTPUT);
  if (LATCH) gpio_hold_en((gpio_num_t)PIN_EN);
}
static void enRelease() { gpio_hold_dis((gpio_num_t)PIN_EN); }

__attribute__((constructor)) static void enEarlyLow() {
  // Before setup(). If the pin is still latched from before a restart, this
  // just confirms the level; begin() releases the latch.
  gpio_set_level((gpio_num_t)PIN_EN, 0);
  gpio_set_direction((gpio_num_t)PIN_EN, GPIO_MODE_OUTPUT);
}

static void setMode(Mode m) {
  const Mode from = s_mode;
  if (m == from) return;
  s_mode = m;
  if (m == Mode::Console) enHoldLow(); else enRelease();
  if (m == Mode::Console) logf("CONSOLE: DMX from another source; stopped sending, listening only");
  else { s_handbacks++; logf("PRESETS: no console DMX for %.1f s; sending again", RETURN_MS / 1000.0); }
  if (s_modeHook) s_modeHook(from, m);
}

static void txTask(void *) {
  TickType_t last = xTaskGetTickCount();
  uint32_t frames = 0, windowStart = millis();
  for (;;) {
    if (s_hook) s_hook(millis());            // fades, master level

    // Console hand-off
    uint32_t now = millis();
    // Signed differences: a frame can arrive (and move s_inLastMs past `now`)
    // between reading the clock and comparing. Unsigned, that wrapped to a huge
    // age and handed back while the console was still sending.
    if (s_mode == Mode::Console) {
      if ((int32_t)(now - s_inLastMs) > (int32_t)RETURN_MS) setMode(Mode::Presets);
    } else if (s_inEver && s_inSlots >= MIN_CONSOLE_SLOTS && (int32_t)(now - s_inPrevMs) < (int32_t)CONSOLE_GAP_MS) {
      setMode(Mode::Console);
    }

    const int slots = frameLength(now);
    if (output()) {
      sendFrame(slots);
      frames++;
    }
    now = millis();
    if (now - windowStart >= 1000) {
      static uint32_t lastIn = 0;
      s_fps = frames * 1000.0f / (now - windowStart);
      s_inFps = (s_inFrames - lastIn) * 1000.0f / (now - windowStart);
      lastIn = s_inFrames;
      frames = 0; windowStart = now;
    }
    // A full 512-channel frame takes ~23 ms; never start the next one early.
    const uint32_t needMs = (uint32_t)(slots + 1) * 44 / 1000 + 1;   // plus the listening gap
    vTaskDelayUntil(&last, pdMS_TO_TICKS(needMs + 2 > PERIOD_MS ? needMs + 2 : PERIOD_MS));
  }
}

void begin() {
  pinMode(PIN_EN, OUTPUT);
  digitalWrite(PIN_EN, LOW);                  // receive mode: not driving the line
  enRelease();                                // latched low across the restart, if it was planned
  if (OLD_EN >= 0) gpio_hold_dis((gpio_num_t)OLD_EN);   // before webui::begin() reads the button
  esp_register_shutdown_handler(enHoldLow);   // every planned restart: stay off through boot
  memset(s_levels, 0, sizeof(s_levels));
  uart.setTxBufferSize(UNIVERSE + 64);
  uart.setRxBufferSize(2048);
  uart.begin(250000, SERIAL_8N2, PIN_RX, PIN_TX);
  uart.onReceive([]() { rxDrain(); });          // bytes as they arrive
  uart.onReceiveError(rxError);                 // BREAK = frame boundary
  s_txFrom = millis() + STARTUP_LISTEN_MS;
  xTaskCreatePinnedToCore(txTask, "dmx_tx", 4096, nullptr, 5, nullptr, 1);
  logf("ready on RX %d / TX %d / EN %d; listening %lu ms before sending", PIN_RX, PIN_TX, PIN_EN,
       (unsigned long)STARTUP_LISTEN_MS);
}

Mode mode() { return s_mode; }
const char *modeName() {
  return s_mode == Mode::Console ? "console" : s_forcedOff ? "off" : "presets";
}
void setModeHook(void (*hook)(Mode, Mode)) { s_modeHook = hook; }
uint32_t handbacks() { return s_handbacks; }

void copyInputToOutput() {
  const int n = s_inSlots;
  portENTER_CRITICAL(&mux);
  memcpy(s_levels + 1, s_in + 1, n);
  portEXIT_CRITICAL(&mux);
}

void setOutput(bool on) {
  if (on == !s_forcedOff) return;
  s_forcedOff = !on;
  logf("output %s", on ? "automatic" : "FORCED OFF (listening only)");
}
bool forcedOff() { return s_forcedOff; }
bool output() {
  return s_mode == Mode::Presets && !s_forcedOff && (int32_t)(millis() - s_txFrom) >= 0;
}

void set(int ch, uint8_t v) {
  if (ch < 1 || ch > UNIVERSE) return;
  portENTER_CRITICAL(&mux);
  s_levels[ch] = v;
  portEXIT_CRITICAL(&mux);
}
uint8_t get(int ch) { return (ch < 1 || ch > UNIVERSE) ? 0 : s_levels[ch]; }


void setFrameHook(void (*hook)(uint32_t)) { s_hook = hook; }

uint8_t  inputLevel(int ch)  { return (ch < 1 || ch > UNIVERSE) ? 0 : s_in[ch]; }
int      inputSlots()        { return s_inSlots; }
float    inputFps()          { return inputAgeMs() > 1000 ? 0 : s_inFps; }
uint32_t inputAgeMs() {
  if (!s_inEver) return UINT32_MAX;
  int32_t age = (int32_t)(millis() - s_inLastMs);
  return age < 0 ? 0 : (uint32_t)age;
}
uint32_t inputBadFrames()    { return s_inBad; }
uint32_t inputErrors()       { return s_inErr; }

int   frameSlots()      { return s_slots; }
float framesPerSecond() { return output() ? s_fps : 0; }

}  // namespace dmx
