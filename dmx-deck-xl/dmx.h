// ESP32-DMX-Deck-XL — DMX512 output (Stage 2a)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Sends DMX512 through the shield's RS-485 transceiver from its own task, so
// Wi-Fi, scans and web pages can't make the output stutter.
//
// Automatic hand-off with a console on the same line (Stage 2c/2d):
//  - Presets: short frames (24+ channels, ~1.3 ms) every 30 ms; between
//    frames the transceiver listens.
//  - Console: as soon as DMX from another source is heard (2 frames within
//    200 ms) the device stops sending and only listens.
//  - Back to Presets after 1 s without DMX (the mode hook decides what goes
//    on stage: e.g. hold the console's last look).
// After start-up it listens for 1 s before sending anything, so a console
// that is already running is never fought.
#pragma once
#include <Arduino.h>

namespace dmx {

constexpr int UNIVERSE = 512;

void begin();

enum class Mode : uint8_t { Presets, Console };
Mode mode();
const char *modeName();                  // "presets", "console", "off" (forced off)
void setModeHook(void (*hook)(Mode from, Mode to));   // runs on the DMX task
uint32_t handbacks();                    // Console -> Presets changes so far
void copyInputToOutput();                // take over the console's last levels

// Admin override: never transmit (still listens). Not saved.
void setOutput(bool on);                 // on = automatic, off = forced off
bool forcedOff();
bool output();                           // transmitting right now

void    set(int ch, uint8_t v);          // ch 1-512
uint8_t get(int ch);

// Called by the DMX task before every frame (~40 times a second), e.g. to
// step a fade. Keep it short; it runs on the DMX task.
void setFrameHook(void (*hook)(uint32_t nowMs));

// ---- Input (listen) ----
// While output is off, frames arriving on the DMX line (e.g. from a console)
// are received. Levels hold their last values when the signal stops.
uint8_t  inputLevel(int ch);             // ch 1-512
int      inputSlots();                   // channels in the last frame
float    inputFps();                     // frames per second (0 = no signal)
uint32_t inputAgeMs();                   // since the last good frame (UINT32_MAX = never)
uint32_t inputBadFrames();               // frames with a non-zero start code (e.g. RDM, text)
uint32_t inputErrors();                  // framing/parity/overflow errors

int   frameSlots();                      // channels sent per frame
float framesPerSecond();

}  // namespace dmx
