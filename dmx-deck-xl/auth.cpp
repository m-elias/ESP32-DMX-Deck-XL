// ESP32-DMX-Deck-XL — web login (Stage 1c)
// SPDX-License-Identifier: GPL-3.0-or-later
#include "auth.h"
#include "app_config.h"
#include "settings.h"
#include <ESPAsyncWebServer.h>
#include <Preferences.h>
#include <SHA2Builder.h>
#include <PBKDF2_HMACBuilder.h>
#include <esp_random.h>
#include <mutex>
#include <time.h>

#ifndef APPROVE_PIN
#define APPROVE_PIN 0          // BOOT button, stand-in for the deck's IP key
#endif

namespace auth {

static constexpr const char *COOKIE        = APP_COOKIE;
static constexpr int      MAX_SESSIONS     = 16;
static constexpr uint32_t SESSION_DAYS     = 30;
static constexpr uint32_t APPROVAL_WAIT_MS = 20000;   // press the button within this
static constexpr uint32_t PICKUP_WAIT_MS   = 30000;   // browser collects its cookie
static constexpr uint32_t RESET_HOLD_MS    = 10000;   // hold to clear passwords
static constexpr uint32_t FACTORY_HOLD_MS  = 30000;   // keep holding: erase everything
static constexpr int      PBKDF2_ITER      = 2000;
static constexpr int      MAX_FAILS        = 5;
static constexpr uint32_t LOCKOUT_MS       = 30000;

struct Session {
  char     tok[33];      // empty = free slot
  uint8_t  role;
  uint32_t lastSeen;     // unix time, 0 = clock not set yet
};

static Preferences prefs;
static std::mutex  mtx;
static Session  s_sess[MAX_SESSIONS];
static bool     s_sessDirty = false;
static String   s_adminHash, s_operHash;
static int      s_fails = 0;
static uint32_t s_lockUntil = 0;

static volatile int s_buttonStage = 0;
static struct {
  char     id[33];
  uint32_t startMs;
  uint8_t  state;        // 0 none, 1 pending, 2 approved (cookie waiting)
  char     tok[33];
} s_appr;

static void logf(const char *fmt, ...) {
  char buf[160];
  va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
  Serial.printf("[%7.1fs] auth: %s\r\n", millis() / 1000.0, buf);
}

const char *roleName(Role r) {
  return r == Role::Admin ? "admin" : r == Role::Operator ? "operator" : "none";
}

// ---- helpers --------------------------------------------------------------

static void randomHex(char *out, size_t bytes) {   // out needs 2*bytes+1
  static const char *hx = "0123456789abcdef";
  for (size_t i = 0; i < bytes; i++) {
    uint8_t b = esp_random() & 0xff;
    out[2 * i] = hx[b >> 4]; out[2 * i + 1] = hx[b & 15];
  }
  out[2 * bytes] = 0;
}

static bool sameText(const char *a, const char *b) {   // constant time for equal lengths
  size_t la = strlen(a), lb = strlen(b);
  uint8_t d = la != lb;
  for (size_t i = 0; i < la && i < lb; i++) d |= a[i] ^ b[i];
  return d == 0;
}

static uint32_t nowUnix() {
  time_t t = time(nullptr);
  return t > 1700000000 ? (uint32_t)t : 0;   // 0 until NTP has set the clock
}

// Stored as "<salt hex>$<hash hex>"
static String hashPassword(const String &pw, const String &saltHex) {
  SHA256Builder sha;
  PBKDF2_HMACBuilder kdf(&sha, pw, saltHex, PBKDF2_ITER);
  kdf.begin();
  kdf.calculate();
  return saltHex + "$" + kdf.toString();
}
static String newHash(const String &pw) {
  char salt[33]; randomHex(salt, 16);
  uint32_t t0 = millis();
  String h = hashPassword(pw, salt);
  logf("password hashed in %lu ms", millis() - t0);
  return h;
}
static bool checkPassword(const String &pw, const String &stored) {
  int d = stored.indexOf('$');
  if (pw.isEmpty() || d <= 0) return false;
  return sameText(hashPassword(pw, stored.substring(0, d)).c_str(), stored.c_str());
}

static String cookieToken(AsyncWebServerRequest *r) {
  if (!r->hasHeader("Cookie")) return String();
  String c = r->getHeader("Cookie")->value();
  String key = String(COOKIE) + "=";
  int i = c.indexOf(key);
  while (i > 0 && c[i - 1] != ' ' && c[i - 1] != ';') i = c.indexOf(key, i + 1);
  if (i < 0) return String();
  int e = c.indexOf(';', i);
  return c.substring(i + key.length(), e < 0 ? c.length() : e);
}

static String cookieFor(const char *tok) {
  return String(COOKIE) + "=" + tok + "; Max-Age=" + String(SESSION_DAYS * 86400UL) +
         "; Path=/; HttpOnly; SameSite=Strict";
}
static void setCookie(AsyncWebServerResponse *res, const char *tok) {
  res->addHeader("Set-Cookie", cookieFor(tok));
}

// ---- sessions (call with mtx held) -----------------------------------------

static void saveSessions() {
  prefs.putBytes("sess", s_sess, sizeof(s_sess));
  s_sessDirty = false;
}

static const char *newSession(Role role) {
  int slot = -1;
  uint32_t oldest = UINT32_MAX;
  for (int i = 0; i < MAX_SESSIONS; i++) {
    if (!s_sess[i].tok[0]) { slot = i; break; }
    if (s_sess[i].lastSeen < oldest) { oldest = s_sess[i].lastSeen; slot = i; }  // replace least recent
  }
  randomHex(s_sess[slot].tok, 16);
  s_sess[slot].role = (uint8_t)role;
  s_sess[slot].lastSeen = nowUnix();
  saveSessions();
  logf("%s signed in (session %d)", roleName(role), slot);
  return s_sess[slot].tok;
}

static void clearSessions() {
  memset(s_sess, 0, sizeof(s_sess));
  saveSessions();
}

// ---- public ---------------------------------------------------------------

void begin() {
  pinMode(APPROVE_PIN, INPUT_PULLUP);
  prefs.begin("auth", false);
  s_adminHash = prefs.getString("admin", "");
  s_operHash  = prefs.getString("oper", "");
  if (prefs.getBytes("sess", s_sess, sizeof(s_sess)) != sizeof(s_sess)) memset(s_sess, 0, sizeof(s_sess));
  for (auto &s : s_sess) s.tok[32] = 0;
  configTime(0, 0, "pool.ntp.org", "time.google.com");   // for session expiry
  logf("%s; operator password %s; %d signed-in device(s)",
       s_adminHash.length() ? "admin password set" : "FIRST RUN: no admin password yet",
       s_operHash.length() ? "set" : "not set", sessionCount());
}

void loop() {
  const uint32_t ms = millis();

  // Approve button. Acts on release, so holding on to the next stage never
  // does the earlier one first:
  //   short press      approve a waiting sign-in
  //   release 10-30 s  clear passwords and sign everyone out
  //   held 30 s        erase every setting (factory reset), right away
  static bool     wasDown = false;
  static uint32_t downAt = 0;
  bool down = digitalRead(APPROVE_PIN) == LOW;
  if (down && !wasDown) {
    downAt = ms;
    logf("BOOT button pressed");
  }
  const uint32_t held = ms - downAt;
  if (down && held >= RESET_HOLD_MS && s_buttonStage != 2)
    logf("held 10 s: let go now to clear passwords, or keep holding to 30 s to erase ALL settings");
  if (down && held >= FACTORY_HOLD_MS) {
    logf("BOOT button held 30 s: factory reset");
    settings::factoryReset();            // does not return
  }
  s_buttonStage = !down ? 0 : held >= RESET_HOLD_MS ? 2 : 1;
  if (!down && wasDown && held >= RESET_HOLD_MS) clearPasswords("with the BOOT button");
  if (!down && wasDown && held > 30 && held < 1500) approve("with the BOOT button");
  wasDown = down;

  std::lock_guard<std::mutex> lk(mtx);
  // Signed, and read under the lock: a request or approval from another task
  // (web, deck) can set startMs after `ms` was taken above. Unsigned, that
  // wrapped to a huge age and cancelled it at once ("not approved in time").
  const int32_t age = (int32_t)(millis() - s_appr.startMs);
  if (s_appr.state == 1 && age > (int32_t)APPROVAL_WAIT_MS) { s_appr.state = 0; logf("approval request expired"); }
  if (s_appr.state == 2 && age > (int32_t)PICKUP_WAIT_MS)  { s_appr.state = 0; }

  // Expire unused sessions and save last-seen dates (at most daily per session).
  static uint32_t lastHousekeep = 0;
  if (ms - lastHousekeep > 60000) {
    lastHousekeep = ms;
    uint32_t now = nowUnix();
    for (auto &s : s_sess) {
      if (s.tok[0] && now && s.lastSeen && now - s.lastSeen > SESSION_DAYS * 86400UL) {
        logf("session expired (unused %lu days)", SESSION_DAYS);
        memset(&s, 0, sizeof(s)); s_sessDirty = true;
      }
    }
    if (s_sessDirty) saveSessions();
  }
}

bool adminSet()            { std::lock_guard<std::mutex> lk(mtx); return s_adminHash.length(); }
bool operatorPasswordSet() { std::lock_guard<std::mutex> lk(mtx); return s_operHash.length(); }
bool approvalPending()     { return s_appr.state == 1; }

void clearPasswords(const char *where) {
  std::lock_guard<std::mutex> lk(mtx);
  prefs.remove("admin"); prefs.remove("oper");
  s_adminHash = ""; s_operHash = "";
  clearSessions();
  s_appr.state = 0;
  logf("passwords cleared %s, everyone signed out. Open the web page to set a new admin password.", where);
}

bool approve(const char *where) {
  std::lock_guard<std::mutex> lk(mtx);
  if (s_appr.state != 1) return false;
  strcpy(s_appr.tok, newSession(Role::Operator));
  s_appr.state = 2;
  s_appr.startMs = millis();
  logf("sign-in approved %s", where);
  return true;
}
int  buttonStage()         { return s_buttonStage; }

int sessionCount() {
  std::lock_guard<std::mutex> lk(mtx);
  int n = 0;
  for (auto &s : s_sess) if (s.tok[0]) n++;
  return n;
}

Role roleOf(AsyncWebServerRequest *r) {
  String tok = cookieToken(r);
  if (tok.length() != 32) return Role::None;
  std::lock_guard<std::mutex> lk(mtx);
  for (auto &s : s_sess) {
    if (s.tok[0] && sameText(s.tok, tok.c_str())) {
      uint32_t now = nowUnix();
      if (now && now - s.lastSeen > 86400) { s.lastSeen = now; s_sessDirty = true; }
      return (Role)s.role;
    }
  }
  return Role::None;
}

static String checkNewPassword(const String &pw, size_t minLen, const char *who) {
  if (pw.length() < minLen) return String(who) + " password must be at least " + String(minLen) + " characters.";
  if (pw.length() > 64) return String(who) + " password must be 64 characters or fewer.";
  return String();
}

String setupAdmin(const String &pw, AsyncWebServerResponse *res) {
  String e = checkNewPassword(pw, 8, "Admin");
  if (e.length()) return e;
  String h = newHash(pw);
  std::lock_guard<std::mutex> lk(mtx);
  if (s_adminHash.length()) return "An admin password is already set. Sign in instead.";
  s_adminHash = h;
  prefs.putString("admin", h);
  logf("admin password created");
  setCookie(res, newSession(Role::Admin));
  return String();
}

String loginPassword(const String &pw, AsyncWebServerResponse *res, Role &roleOut) {
  String admin, oper;
  {
    std::lock_guard<std::mutex> lk(mtx);
    if (s_lockUntil && (int32_t)(millis() - s_lockUntil) < 0)
      return "Too many wrong passwords. Wait " + String((s_lockUntil - millis()) / 1000 + 1) + " s and try again.";
    admin = s_adminHash; oper = s_operHash;
  }
  Role role = Role::None;
  if (admin.length() && checkPassword(pw, admin)) role = Role::Admin;
  else if (oper.length() && checkPassword(pw, oper)) role = Role::Operator;

  std::lock_guard<std::mutex> lk(mtx);
  if (role == Role::None) {
    if (++s_fails >= MAX_FAILS) {
      s_fails = 0;
      s_lockUntil = millis() + LOCKOUT_MS;
      logf("%d wrong passwords: sign-in paused for %lu s", MAX_FAILS, LOCKOUT_MS / 1000);
    }
    return "Wrong password.";
  }
  s_fails = 0; s_lockUntil = 0;
  roleOut = role;
  setCookie(res, newSession(role));
  return String();
}

String approvalStart(String &idOut) {
  std::lock_guard<std::mutex> lk(mtx);
  if (!s_adminHash.length()) return "Set up the admin password first.";
  randomHex(s_appr.id, 16);          // a newer request replaces an older one
  s_appr.startMs = millis();
  s_appr.state = 1;
  idOut = s_appr.id;
  logf("approval requested: press Auth sign-in on the deck or the BOOT button within %lu s", APPROVAL_WAIT_MS / 1000);
  return String();
}

String approvalPoll(const String &id, String &cookieOut) {
  std::lock_guard<std::mutex> lk(mtx);
  if (s_appr.state == 0 || !sameText(s_appr.id, id.c_str())) return "expired";
  if (s_appr.state == 1) return "pending";
  cookieOut = cookieFor(s_appr.tok);  // one-time pickup
  s_appr.state = 0;
  return "approved";
}

void logout(AsyncWebServerRequest *r, AsyncWebServerResponse *res) {
  String tok = cookieToken(r);
  std::lock_guard<std::mutex> lk(mtx);
  for (auto &s : s_sess) {
    if (s.tok[0] && sameText(s.tok, tok.c_str())) { memset(&s, 0, sizeof(s)); saveSessions(); logf("signed out"); }
  }
  res->addHeader("Set-Cookie", String(COOKIE) + "=; Max-Age=0; Path=/; HttpOnly; SameSite=Strict");
}

void signOutAll() {
  std::lock_guard<std::mutex> lk(mtx);
  clearSessions();
  s_appr.state = 0;
  logf("all devices signed out");
}

String changeAdminPassword(const String &current, const String &next) {
  String stored;
  { std::lock_guard<std::mutex> lk(mtx); stored = s_adminHash; }
  if (!checkPassword(current, stored)) return "Current admin password is wrong.";
  String e = checkNewPassword(next, 8, "Admin");
  if (e.length()) return e;
  String oper;
  { std::lock_guard<std::mutex> lk(mtx); oper = s_operHash; }
  if (oper.length() && checkPassword(next, oper)) return "Admin and operator passwords must be different.";
  String h = newHash(next);
  std::lock_guard<std::mutex> lk(mtx);
  s_adminHash = h;
  prefs.putString("admin", h);
  logf("admin password changed");
  return String();
}

String setOperatorPassword(const String &pw) {
  if (pw.isEmpty()) {
    std::lock_guard<std::mutex> lk(mtx);
    s_operHash = ""; prefs.remove("oper");
    logf("operator password removed (approval at the device only)");
    return String();
  }
  String e = checkNewPassword(pw, 4, "Operator");
  if (e.length()) return e;
  String admin;
  { std::lock_guard<std::mutex> lk(mtx); admin = s_adminHash; }
  if (checkPassword(pw, admin)) return "Admin and operator passwords must be different.";
  String h = newHash(pw);
  std::lock_guard<std::mutex> lk(mtx);
  s_operHash = h; prefs.putString("oper", h);
  logf("operator password set");
  return String();
}

String adminHash()    { std::lock_guard<std::mutex> lk(mtx); return s_adminHash; }
String operatorHash() { std::lock_guard<std::mutex> lk(mtx); return s_operHash; }

static bool validHash(const String &h) {
  int d = h.indexOf('$');
  if (d != 32 || h.length() != 32 + 1 + 64) return false;
  for (size_t i = 0; i < h.length(); i++) if (i != 32 && !isxdigit((unsigned char)h[i])) return false;
  return true;
}

String importHashes(const String &admin, const String &oper) {
  if (!validHash(admin)) return "The backup's admin password entry is damaged.";
  if (oper.length() && !validHash(oper)) return "The backup's operator password entry is damaged.";
  std::lock_guard<std::mutex> lk(mtx);
  s_adminHash = admin; prefs.putString("admin", admin);
  s_operHash = oper;
  if (oper.length()) prefs.putString("oper", oper); else prefs.remove("oper");
  logf("passwords restored from a backup");
  return String();
}

String setupFromBackup(const String &admin, const String &oper, AsyncWebServerResponse *res) {
  {
    std::lock_guard<std::mutex> lk(mtx);
    if (s_adminHash.length()) return "An admin password is already set. Sign in instead.";
  }
  String e = importHashes(admin, oper);
  if (e.length()) return e;
  std::lock_guard<std::mutex> lk(mtx);
  setCookie(res, newSession(Role::Admin));
  return String();
}

}  // namespace auth
