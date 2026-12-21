// ESP32-DMX-Deck-XL — catch-all DNS for the setup hotspot (with logging)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Answers every A (IPv4) query with the hotspot IP so phones' "is there
// internet?" checks land on our web server. AAAA and other types get an
// empty NOERROR reply (no IPv6 here), which makes clients fall back to IPv4
// instead of waiting for a timeout. Each name looked up is logged once per
// 10 s to help diagnose captive-portal detection.

#include "captive_dns.h"
#include <AsyncUDP.h>

namespace captive_dns {

static AsyncUDP  udp;
static IPAddress s_ip;
static bool      s_running = false;
#ifndef CAPTIVE_DIAG
#define CAPTIVE_DIAG 0   // 1 = log every DNS lookup / HTTP request on the hotspot
#endif
static bool      s_log = CAPTIVE_DIAG;

// tiny de-dup so a phone retrying the same name doesn't flood the log
static char     s_lastName[64] = "";
static uint32_t s_lastNameAt = 0;

static void handle(AsyncUDPPacket &pkt) {
  const uint8_t *q = pkt.data();
  const size_t len = pkt.length();
  if (len < 12 + 5) return;                       // header + minimal question
  if (q[2] & 0x80) return;                        // it's a response, ignore
  const uint16_t qdcount = (q[4] << 8) | q[5];
  if (qdcount != 1) return;

  // Walk the QNAME labels, building a dotted name for the log
  char name[64]; size_t n = 0;
  size_t i = 12;
  while (i < len && q[i] != 0) {
    uint8_t l = q[i];
    if (l & 0xC0 || i + 1 + l >= len) return;     // no compression in questions; bounds
    if (n && n < sizeof(name) - 1) name[n++] = '.';
    for (uint8_t k = 0; k < l && n < sizeof(name) - 1; k++) name[n++] = (char)q[i + 1 + k];
    i += 1 + l;
  }
  name[n] = 0;
  if (i + 5 > len) return;
  const size_t qEnd = i + 5;                      // zero byte + QTYPE + QCLASS
  const uint16_t qtype = (q[i + 1] << 8) | q[i + 2];

  if (s_log && (strcmp(name, s_lastName) != 0 || millis() - s_lastNameAt > 10000)) {
    strlcpy(s_lastName, name, sizeof(s_lastName));
    s_lastNameAt = millis();
    Serial.printf("[%7.1fs] dns: %s %s from %s\r\n", millis() / 1000.0,
                  qtype == 1 ? "A" : qtype == 28 ? "AAAA" : qtype == 65 ? "HTTPS" : "type",
                  name, pkt.remoteIP().toString().c_str());
  }

  // Build the reply: copy header + question, then (for A/ANY) one answer
  uint8_t r[12 + 64 + 4 + 16 + 64];
  const size_t qLen = qEnd - 12;
  if (12 + qLen + 16 > sizeof(r)) return;
  memcpy(r, q, 12 + qLen);
  r[2] = 0x84 | (q[2] & 0x01);                    // QR=1, AA=1, keep RD
  r[3] = 0x00;                                    // RA=0, RCODE=NOERROR
  r[6] = 0; r[7] = 0;                             // ANCOUNT (set below)
  r[8] = 0; r[9] = 0; r[10] = 0; r[11] = 0;       // NSCOUNT, ARCOUNT
  size_t o = 12 + qLen;

  if (qtype == 1 || qtype == 255) {
    r[7] = 1;
    const uint8_t ans[] = {
      0xC0, 0x0C,             // name: pointer to the question
      0x00, 0x01, 0x00, 0x01, // type A, class IN
      0x00, 0x00, 0x00, 0x3C, // TTL 60 s
      0x00, 0x04,             // 4 bytes of address
      s_ip[0], s_ip[1], s_ip[2], s_ip[3]
    };
    memcpy(r + o, ans, sizeof(ans));
    o += sizeof(ans);
  }
  pkt.write(r, o);
}

bool start(const IPAddress &ip) {
  s_ip = ip;
  if (s_running) return true;
  if (!udp.listen(53)) {
    Serial.printf("[%7.1fs] dns: failed to listen on port 53\r\n", millis() / 1000.0);
    return false;
  }
  udp.onPacket(handle);
  s_running = true;
  return true;
}

void stop() {
  if (!s_running) return;
  udp.close();
  s_running = false;
}

void setLogging(bool on) { s_log = on; }

}  // namespace captive_dns
