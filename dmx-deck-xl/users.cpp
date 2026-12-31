// ESP32-DMX-Deck-XL — the operator account (besides the built-in admin)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// One account, "Operator" (slot 0). Operators sign in with the operator password,
// if the admin set one, or by approval at the deck (WEBUI_APPROVAL_ACCOUNT 0).
// The password is kept where the Deck always kept it ("auth" / "oper"), so it
// survives the move to the shared web UI.
#include "users.h"
#include "src/webui/accounts.h"
#include "src/webui/auth.h"
#include <Preferences.h>
#include <mutex>

namespace users {

static Preferences prefs;
static std::mutex  mtx;
static String      s_hash;         // "" = no password (approval only)
static uint16_t    s_gen = 1;      // changes when the password is set or removed: operators sign in again

static void logf(const char *fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] users: %s\r\n", millis() / 1000.0, buf);
}

void begin() {
  prefs.begin("auth", false);
  s_hash = prefs.getString("oper", "");
  s_gen = prefs.getUShort("opgen", 1);
}

bool operatorPasswordSet() { std::lock_guard<std::mutex> lk(mtx); return s_hash.length() > 0; }
String operatorHash()      { std::lock_guard<std::mutex> lk(mtx); return s_hash; }

static void store(const String &h, const char *what) {
  {
    std::lock_guard<std::mutex> lk(mtx);
    s_hash = h;
    if (h.length()) prefs.putString("oper", h); else prefs.remove("oper");
    s_gen = s_gen == 0xFFFF ? 1 : s_gen + 1;
    prefs.putUShort("opgen", s_gen);
  }
  auth::signOutUser(0);
  logf("operator password %s; operators sign in again", what);
}

String setOperatorPassword(const String &pw) {
  if (pw.isEmpty()) { store("", "removed"); return String(); }
  if (pw.length() < 4) return "Use at least 4 characters.";
  if (pw.length() > 64) return "Use at most 64 characters.";
  if (auth::hashMatches(pw, auth::adminHash())) return "Use a different password from the admin's.";
  store(auth::makeHash(pw), "changed");
  return String();
}

String importOperatorHash(const String &h) {
  if (h.isEmpty()) return String();
  if (!auth::validHash(h)) return "The backup's operator password isn't valid.";
  store(h, "restored from a backup");
  return String();
}

// ---- accounts.h: what the shared sign-in asks ----------------------------------

int find(const String &name) { return name.equalsIgnoreCase("operator") ? 0 : -1; }

String check(const String &name, const String &pw, int &slotOut) {
  slotOut = -1;
  if (find(name) != 0) return "Wrong password.";
  return checkByPassword(pw, slotOut);
}

String checkByPassword(const String &pw, int &slotOut) {
  slotOut = -1;
  const String h = operatorHash();
  if (h.isEmpty() || !auth::hashMatches(pw, h)) return "Wrong password.";
  slotOut = 0;
  return String();
}

// The operator always exists (approval works without a password).
bool valid(int slot, uint16_t gen) { std::lock_guard<std::mutex> lk(mtx); return slot == 0 && gen == s_gen; }
uint16_t generation(int slot) { std::lock_guard<std::mutex> lk(mtx); return slot == 0 ? s_gen : 0; }
String namesJson() { return "[]"; }   // sign-in by password alone: no list

}  // namespace users
