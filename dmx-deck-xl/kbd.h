// ESP32-DMX-Deck-XL — a keyboard on the deck's 32 keys, for naming a preset
// SPDX-License-Identifier: GPL-3.0-or-later
//
//   W(Q)  E    R    T     Y     U    I        O(P)
//   A     S    D    F     G     H    K(J)     L
//   Z     X    C    V     B     N    M        Delete
//   Cancel 123 Space Space +   name  Suggest  Save
//
// A letter in brackets: hold the key KEY_ALT_MS. The first letter of each word is a capital.
// Plain C++, so it can be tried on a PC (no Arduino types).
#pragma once
#include <stdint.h>
#include <string.h>

namespace kbd {

constexpr int NAME_MAX_LEN = 24;              // as presets::PRESET_NAME_MAX
constexpr uint32_t KEY_ALT_MS = 500;          // held: the letter in brackets
constexpr uint32_t REPEAT_MS = 150;           // Delete held: one more, this often (after KEY_ALT_MS)
constexpr uint32_t IDLE_MS = 30000;           // no key for this long: closed, the name stays

enum class Act : uint8_t { None, Save, Cancel };
enum Key : uint8_t { K_CHAR, K_DEL, K_CANCEL, K_MODE, K_SPACE, K_PLUS, K_NAME, K_SUGGEST, K_SAVE };

struct Board {
  bool open = false, digits = false;
  char name[NAME_MAX_LEN + 1] = "";
  char suggest[NAME_MAX_LEN + 1] = "";
  uint32_t lastAt = 0, downAt = 0;            // the last press; when the key below went down
  int  wait = -1;                             // a key with a second letter, or Delete, that's still down

  static Key keyAt(int k) {
    static const Key ROW4[8] = { K_CANCEL, K_MODE, K_SPACE, K_SPACE, K_PLUS, K_NAME, K_SUGGEST, K_SAVE };
    return k == 23 ? K_DEL : k >= 24 ? ROW4[k - 24] : K_CHAR;
  }
  char mainOf(int k) const { return (digits ? "12345678" "90-/&()." "',:#!?%" : "WERTYUIO" "ASDFGHKL" "ZXCVBNM")[k]; }
  char altOf(int k) const { return digits ? 0 : k == 0 ? 'Q' : k == 7 ? 'P' : k == 14 ? 'J' : 0; }

  void begin(const char *suggestion, uint32_t now) {
    *this = Board(); open = true; lastAt = now;
    strncpy(suggest, suggestion, NAME_MAX_LEN);
  }
  void put(char c) {
    const size_t n = strlen(name);
    if (n >= NAME_MAX_LEN) return;
    const char p = n ? name[n - 1] : ' ';
    if (c == ' ' && p == ' ') return;         // none at the start, and no two
    if (c >= 'A' && c <= 'Z' && !strchr(" +-/&(.", p)) c += 'a' - 'A';
    name[n] = c; name[n + 1] = 0;
  }
  void del() { if (const size_t n = strlen(name)) name[n - 1] = 0; }
  bool full() const { return strlen(name) >= (size_t)NAME_MAX_LEN; }
  bool blank() const { return !name[0]; }     // (it can't be only a space)

  void settle() { if (wait >= 0 && keyAt(wait) == K_CHAR) put(mainOf(wait)); wait = -1; }
  Act press(int k, uint32_t now) {
    settle();                                 // typing fast: the next key is down before the last one is up
    lastAt = now;
    switch (keyAt(k)) {
      case K_CHAR: if (altOf(k)) { wait = k; downAt = now; } else put(mainOf(k)); break;
      case K_DEL: del(); wait = k; downAt = now; break;
      case K_MODE: digits = !digits; break;
      case K_SPACE: put(' '); break;
      case K_PLUS: put('+'); break;
      case K_SUGGEST: strcpy(name, suggest); break;
      case K_SAVE: if (!blank()) return close(Act::Save); break;
      case K_CANCEL: return close(Act::Cancel);
      case K_NAME: break;
    }
    return Act::None;
  }
  // keys: the ones that are down, as bits.
  Act poll(uint32_t keys, uint32_t now) {
    if (!open) return Act::None;
    if (wait >= 0) {
      if (!(keys >> wait & 1)) { settle(); return Act::None; }
      lastAt = now;
      if (now - downAt < KEY_ALT_MS) return Act::None;
      if (keyAt(wait) == K_DEL) { del(); downAt = now - KEY_ALT_MS + REPEAT_MS; }
      else { put(altOf(wait)); wait = -1; }
      return Act::None;
    }
    return now - lastAt >= IDLE_MS ? close(Act::Cancel) : Act::None;
  }
  Act close(Act a) {
    open = false; wait = -1;
    for (size_t n = strlen(name); n && name[n - 1] == ' '; n--) name[n - 1] = 0;
    return a;
  }
};

}  // namespace kbd
