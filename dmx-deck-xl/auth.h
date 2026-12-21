// ESP32-DMX-Deck-XL — web login (Stage 1c)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Roles:
//   Admin    — password always required. Network, firmware, users.
//   Operator — password (if the admin set one) OR approval by a press of the
//              deck's Status key (shows "Auth sign-in") or the device's approve button (BOOT).
//   None     — login page only, unless the admin turns on
//              "Status visible without login".
//
// Sessions are random tokens in a cookie, kept across restarts, and expire
// after 30 days unused (once the clock is set from the internet).
#pragma once
#include <Arduino.h>

class AsyncWebServerRequest;
class AsyncWebServerResponse;

namespace auth {

enum class Role : uint8_t { None = 0, Operator = 1, Admin = 2 };
const char *roleName(Role r);

void begin();
void loop();                       // approve button, approval timeouts, saving

bool adminSet();                   // false until first-run setup is done
bool operatorPasswordSet();

// Role of the browser that sent this request (from its session cookie).
Role roleOf(AsyncWebServerRequest *r);

// Each returns "" on success or a message for the user. On success the
// response gets the session cookie.
String setupAdmin(const String &pw, AsyncWebServerResponse *res);
String loginPassword(const String &pw, AsyncWebServerResponse *res, Role &roleOut);

// Approval at the device: start returns a request id (secret, kept by the
// browser); poll reports "pending", "approved" or "expired". On "approved",
// cookieOut is the Set-Cookie header value to send back.
String approvalStart(String &idOut);
String approvalPoll(const String &id, String &cookieOut);
bool   approvalPending();          // for the LED / deck key
// Approve the waiting sign-in (BOOT button or the deck's Status key).
// `where` is for the log. Returns false if nothing was waiting.
bool   approve(const char *where);
// Forgot the admin password: clear both passwords and sign everyone out
// (Wi-Fi and other settings stay). Physical access only: BOOT held 10-30 s,
// or the deck's Lock + Status keys held together for 10 s.
void   clearPasswords(const char *where);

// Approve button hold, for the LED: 0 not held, 1 held (<10 s),
// 2 held 10-30 s (let go = clear passwords; keep holding = full reset).
int buttonStage();

void logout(AsyncWebServerRequest *r, AsyncWebServerResponse *res);
void signOutAll();                 // every device, including this one
int  sessionCount();

// Admin settings. Return "" or an error message.
String changeAdminPassword(const String &current, const String &next);
String setOperatorPassword(const String &pw);   // "" clears it

// Backup / restore: the stored password hashes ("salt$hash", never the
// passwords themselves). Import returns "" or an error.
String adminHash();
String operatorHash();
String importHashes(const String &admin, const String &oper);
// First run only (no admin password yet): take the passwords from a backup
// and sign this browser in as admin, so the rest of the restore can follow.
String setupFromBackup(const String &admin, const String &oper, AsyncWebServerResponse *res);

}  // namespace auth
