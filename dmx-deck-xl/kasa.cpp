// ESP32-DMX-Deck-XL — TP-Link Kasa "SMART" switches over KLAP v2 (see kasa.h)
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kasa.h"
#include "src/webui/eth.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_random.h>
#include <lwip/sockets.h>

namespace kasa {

static constexpr uint32_t TIMEOUT_MS = 1500;

// One HTTP/1.1 POST with Connection: close. Returns the status (0 = no answer).
static int post(const String &host, const String &path, const std::string &body, const String &cookie,
                std::string &resp, String *setCookie) {
  WiFiClient cl;
  cl.setTimeout(TIMEOUT_MS);
  if (!cl.connect(host.c_str(), 80, TIMEOUT_MS)) return 0;
  // Close with a reset, not the normal close: a normal close from our side leaves the
  // connection in TIME_WAIT for 2 minutes, and with a poll every 2 s those used up the
  // 16 network connections the board has (the web page and MQTT need them too).
  { const int fd = cl.fd(); struct linger lg = {1, 0}; if (fd >= 0) setsockopt(fd, SOL_SOCKET, SO_LINGER, &lg, sizeof(lg)); }
  String h = "POST " + path + " HTTP/1.1\r\nHost: " + host + "\r\nContent-Type: application/octet-stream\r\n";
  h += "Content-Length: " + String(body.size()) + "\r\nConnection: close\r\n";
  if (cookie.length()) h += "Cookie: " + cookie + "\r\n";
  h += "\r\n";
  cl.write((const uint8_t *)h.c_str(), h.length());
  if (!body.empty()) cl.write((const uint8_t *)body.data(), body.size());

  const uint32_t t0 = millis();
  auto readLine = [&](String &line) -> bool {
    line = "";
    while (millis() - t0 < TIMEOUT_MS) {
      if (!cl.available()) { if (!cl.connected()) return line.length() > 0; delay(1); continue; }
      const char c = (char)cl.read();
      if (c == '\n') { line.trim(); return true; }
      line += c;
    }
    return false;
  };
  String line;
  if (!readLine(line) || !line.startsWith("HTTP/")) return 0;
  const int status = line.substring(line.indexOf(' ') + 1).toInt();
  long len = -1;
  while (readLine(line) && line.length()) {
    String lower = line; lower.toLowerCase();
    if (lower.startsWith("content-length:")) len = line.substring(15).toInt();
    else if (setCookie && lower.startsWith("set-cookie:")) *setCookie += line.substring(11) + ";";
  }
  resp.clear();
  if (len > 0 && len < 8192) resp.reserve(len);     // one allocation, not repeated growth
  while (millis() - t0 < TIMEOUT_MS && (len < 0 || (long)resp.size() < len)) {
    const int n = cl.available();
    if (n > 0) {
      char buf[256];
      const int r = cl.read((uint8_t *)buf, min(n, (int)sizeof(buf)));
      if (r > 0) resp.append(buf, r);
    } else if (!cl.connected()) break;
    else delay(1);
  }
  cl.stop();
  return status;
}

static String cookieValue(const String &all, const char *name) {
  const int i = all.indexOf(name);
  if (i < 0) return "";
  const int start = i + strlen(name) + 1;
  int end = all.indexOf(';', start);
  if (end < 0) end = all.length();
  String v = all.substring(start, end); v.trim();
  return v;
}

// Reply and decrypted text: kept between calls (only the kasa task calls in here), so a
// check every few seconds reuses the same memory instead of new pieces each time.
static std::string s_resp, s_json;

static bool handshake(Conn &c, const uint8_t auth[32], String &err) {
  c.reset();
  uint8_t local[16];
  esp_fill_random(local, sizeof(local));
  std::string &resp = s_resp; String sc;
  int st = post(c.host, "/app/handshake1", std::string((const char *)local, 16), "", resp, &sc);
  if (st != 200 || resp.size() != 48) { err = st ? "handshake1 HTTP " + String(st) : "no answer"; return false; }
  const uint8_t *remote = (const uint8_t *)resp.data();
  if (!c.s.begin(local, remote, (const uint8_t *)resp.data() + 16, auth)) {
    err = "TP-Link login doesn't match this switch";
    return false;
  }
  const String sid = cookieValue(sc, "TP_SESSIONID");
  long timeout = cookieValue(sc, "TIMEOUT").toInt();
  if (timeout <= 0) timeout = 86400;
  c.cookie = sid.length() ? "TP_SESSIONID=" + sid : "";
  uint8_t h2[32];
  klap::Session::handshake2(local, remote, auth, h2);
  st = post(c.host, "/app/handshake2", std::string((const char *)h2, 32), c.cookie, resp, nullptr);
  if (st != 200) { err = "handshake2 HTTP " + String(st); return false; }
  c.expiresAt = millis() + (uint32_t)max(60L, timeout - 1200) * 1000UL;   // renew 20 min early
  c.ready = true;
  return true;
}

// One SMART request; re-does the handshake if needed (once).
// The reply's text is left in s_json (no copy).
static bool call(Conn &c, const uint8_t auth[32], const String &method, const String &params, String &err) {
  for (int attempt = 0; attempt < 2; attempt++) {
    if (!c.ready || (int32_t)(millis() - c.expiresAt) >= 0) {
      if (!handshake(c, auth, err)) return false;
    }
    String j = "{\"method\":\"" + method + "\"";
    if (params.length()) j += ",\"params\":" + params;
    j += ",\"request_time_milis\":" + String((uint32_t)millis()) + ",\"terminal_uuid\":\"ZG14LWRlY2s=\"}";
    int32_t seq;
    const std::string body = c.s.encrypt(std::string(j.c_str()), seq);
    std::string &resp = s_resp;
    const int st = post(c.host, "/app/request?seq=" + String(seq), body, c.cookie, resp, nullptr);
    if (st == 403 || st == 401) { c.reset(); continue; }          // session ended: new handshake
    if (st != 200) { c.reset(); err = st ? "HTTP " + String(st) : "no answer"; return false; }
    if (!c.s.decrypt(resp, seq, s_json)) { c.reset(); err = "bad reply"; return false; }
    if (s_json.find("\"error_code\":0") == std::string::npos) { err = ("error " + s_json.substr(0, 60)).c_str(); return false; }
    return true;
  }
  err = "session refused";
  return false;
}

bool getOn(Conn &c, const uint8_t auth[32], bool &on, String &err) {
  if (!call(c, auth, "get_device_info", "", err)) return false;
  const size_t i = s_json.find("\"device_on\":");
  if (i == std::string::npos) { err = "no device_on"; return false; }
  on = s_json.compare(i + 12, 4, "true") == 0;
  return true;
}

bool setOn(Conn &c, const uint8_t auth[32], bool on, String &err) {
  return call(c, auth, "set_device_info", on ? "{\"device_on\":true}" : "{\"device_on\":false}", err);
}

String normMac(const String &s) {
  String hex;
  for (char ch : s) {
    if (isxdigit((unsigned char)ch)) hex += (char)toupper((unsigned char)ch);
    else if (ch != ':' && ch != '-' && ch != '.' && ch != ' ') return "";
  }
  if (hex.length() != 12) return "";
  String m;
  for (int i = 0; i < 12; i += 2) { if (i) m += ':'; m += hex.substring(i, i + 2); }
  return m;
}

static String jsonField(const String &j, const char *key) {
  const String k = String("\"") + key + "\":\"";
  const int i = j.indexOf(k);
  if (i < 0) return "";
  const int s = i + k.length(), e = j.indexOf('"', s);
  return e < 0 ? "" : j.substring(s, e);
}

int discover(Found *out, int max, uint32_t waitMs) {
  WiFiUDP udp;
  if (!udp.begin(0)) return 0;
  const std::string q = klap::discoveryQuery(esp_random());
  IPAddress bc = WiFi.broadcastIP();
  if (eth::hasIp()) bc = IPAddress((uint32_t)eth::ip() | ~(uint32_t)eth::subnet());   // wired: that network's
  for (int i = 0; i < 2; i++) {                      // UDP can drop one; send twice
    udp.beginPacket(bc, 20002);
    udp.write((const uint8_t *)q.data(), q.size());
    udp.endPacket();
    delay(30);
  }
  int n = 0;
  const uint32_t t0 = millis();
  static uint8_t buf[2048];
  while (millis() - t0 < waitMs) {
    const int len = udp.parsePacket();
    if (len <= 0) { delay(10); continue; }
    const int r = udp.read(buf, sizeof(buf) - 1);
    if (r <= 16) continue;
    buf[r] = 0;
    const String j((const char *)buf + 16);
    Found f{normMac(jsonField(j, "mac")), jsonField(j, "ip"), jsonField(j, "device_model")};
    if (!f.mac.length()) continue;
    if (!f.ip.length()) f.ip = udp.remoteIP().toString();
    bool dup = false;
    for (int k = 0; k < n; k++) dup |= out[k].mac == f.mac;
    if (!dup && n < max) out[n++] = f;
  }
  udp.stop();
  return n;
}

}  // namespace kasa
