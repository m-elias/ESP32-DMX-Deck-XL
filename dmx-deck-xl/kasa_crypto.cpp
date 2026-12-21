// ESP32-DMX-Deck-XL — small SHA-1 / SHA-256 / AES-128-CBC for the Kasa KLAP protocol
// SPDX-License-Identifier: GPL-3.0-or-later
#include "kasa_crypto.h"
#include <string.h>

namespace kcrypto {

static inline uint32_t rol(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
static inline uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

// Pads and feeds 64-byte blocks to fn.
template <typename F>
static void blocks(const uint8_t *data, size_t len, F fn) {
  size_t i = 0;
  for (; i + 64 <= len; i += 64) fn(data + i);
  uint8_t tail[128] = {0};
  const size_t rest = len - i;
  memcpy(tail, data + i, rest);
  tail[rest] = 0x80;
  const size_t total = rest + 9 <= 64 ? 64 : 128;
  const uint64_t bits = (uint64_t)len * 8;
  for (int k = 0; k < 8; k++) tail[total - 1 - k] = (uint8_t)(bits >> (8 * k));
  fn(tail);
  if (total == 128) fn(tail + 64);
}

void sha1(const uint8_t *data, size_t len, uint8_t out[20]) {
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  blocks(data, len, [&](const uint8_t *b) {
    uint32_t w[80];
    for (int t = 0; t < 16; t++) w[t] = (uint32_t)b[4 * t] << 24 | b[4 * t + 1] << 16 | b[4 * t + 2] << 8 | b[4 * t + 3];
    for (int t = 16; t < 80; t++) w[t] = rol(w[t - 3] ^ w[t - 8] ^ w[t - 14] ^ w[t - 16], 1);
    uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4];
    for (int t = 0; t < 80; t++) {
      uint32_t f, k;
      if (t < 20) { f = (bb & c) | (~bb & d); k = 0x5A827999; }
      else if (t < 40) { f = bb ^ c ^ d; k = 0x6ED9EBA1; }
      else if (t < 60) { f = (bb & c) | (bb & d) | (c & d); k = 0x8F1BBCDC; }
      else { f = bb ^ c ^ d; k = 0xCA62C1D6; }
      const uint32_t tmp = rol(a, 5) + f + e + k + w[t];
      e = d; d = c; c = rol(bb, 30); bb = a; a = tmp;
    }
    h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e;
  });
  for (int i = 0; i < 5; i++) for (int k = 0; k < 4; k++) out[4 * i + k] = (uint8_t)(h[i] >> (24 - 8 * k));
}

static const uint32_t K256[64] = {
  0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
  0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
  0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
  0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
  0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
  0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
  0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
  0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

void sha256(const uint8_t *data, size_t len, uint8_t out[32]) {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  blocks(data, len, [&](const uint8_t *b) {
    uint32_t w[64];
    for (int t = 0; t < 16; t++) w[t] = (uint32_t)b[4 * t] << 24 | b[4 * t + 1] << 16 | b[4 * t + 2] << 8 | b[4 * t + 3];
    for (int t = 16; t < 64; t++) {
      const uint32_t s0 = ror(w[t - 15], 7) ^ ror(w[t - 15], 18) ^ (w[t - 15] >> 3);
      const uint32_t s1 = ror(w[t - 2], 17) ^ ror(w[t - 2], 19) ^ (w[t - 2] >> 10);
      w[t] = w[t - 16] + s0 + w[t - 7] + s1;
    }
    uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int t = 0; t < 64; t++) {
      const uint32_t S1 = ror(e, 6) ^ ror(e, 11) ^ ror(e, 25);
      const uint32_t ch = (e & f) ^ (~e & g);
      const uint32_t t1 = hh + S1 + ch + K256[t] + w[t];
      const uint32_t S0 = ror(a, 2) ^ ror(a, 13) ^ ror(a, 22);
      const uint32_t mj = (a & bb) ^ (a & c) ^ (bb & c);
      const uint32_t t2 = S0 + mj;
      hh = g; g = f; f = e; e = d + t1; d = c; c = bb; bb = a; a = t1 + t2;
    }
    h[0] += a; h[1] += bb; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  });
  for (int i = 0; i < 8; i++) for (int k = 0; k < 4; k++) out[4 * i + k] = (uint8_t)(h[i] >> (24 - 8 * k));
}

// ---- AES-128 ----
static uint8_t SBOX[256], INV[256];
static bool s_tables = false;
static inline uint8_t xt(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }
static uint8_t mul(uint8_t a, uint8_t b) {
  uint8_t r = 0;
  while (b) { if (b & 1) r ^= a; a = xt(a); b >>= 1; }
  return r;
}
static void tables() {
  if (s_tables) return;
  uint8_t p = 1, q = 1;
  do {                                      // standard generation of the S-box
    p = p ^ (uint8_t)(p << 1) ^ (p & 0x80 ? 0x1B : 0);
    q ^= q << 1; q ^= q << 2; q ^= q << 4; if (q & 0x80) q ^= 0x09;
    const uint8_t x = q ^ (uint8_t)((q << 1) | (q >> 7)) ^ (uint8_t)((q << 2) | (q >> 6)) ^
                      (uint8_t)((q << 3) | (q >> 5)) ^ (uint8_t)((q << 4) | (q >> 4));
    SBOX[p] = x ^ 0x63;
  } while (p != 1);
  SBOX[0] = 0x63;
  for (int i = 0; i < 256; i++) INV[SBOX[i]] = (uint8_t)i;
  s_tables = true;
}
static void expand(const uint8_t key[16], uint8_t rk[176]) {
  tables();
  memcpy(rk, key, 16);
  uint8_t rcon = 1;
  for (int i = 16; i < 176; i += 4) {
    uint8_t t[4] = {rk[i - 4], rk[i - 3], rk[i - 2], rk[i - 1]};
    if (i % 16 == 0) {
      const uint8_t u = t[0];
      t[0] = SBOX[t[1]] ^ rcon; t[1] = SBOX[t[2]]; t[2] = SBOX[t[3]]; t[3] = SBOX[u];
      rcon = xt(rcon);
    }
    for (int k = 0; k < 4; k++) rk[i + k] = rk[i - 16 + k] ^ t[k];
  }
}
static void encBlock(const uint8_t rk[176], uint8_t s[16]) {
  for (int i = 0; i < 16; i++) s[i] ^= rk[i];
  for (int r = 1; r <= 10; r++) {
    uint8_t t[16];
    for (int i = 0; i < 16; i++) t[i] = SBOX[s[(i + 4 * (i % 4)) % 16]];   // sub + shift rows
    if (r < 10)
      for (int c = 0; c < 4; c++) {
        uint8_t *m = t + 4 * c; const uint8_t a0 = m[0], a1 = m[1], a2 = m[2], a3 = m[3];
        m[0] = xt(a0) ^ xt(a1) ^ a1 ^ a2 ^ a3; m[1] = a0 ^ xt(a1) ^ xt(a2) ^ a2 ^ a3;
        m[2] = a0 ^ a1 ^ xt(a2) ^ xt(a3) ^ a3; m[3] = xt(a0) ^ a0 ^ a1 ^ a2 ^ xt(a3);
      }
    for (int i = 0; i < 16; i++) s[i] = t[i] ^ rk[16 * r + i];
  }
}
static void decBlock(const uint8_t rk[176], uint8_t s[16]) {
  for (int i = 0; i < 16; i++) s[i] ^= rk[160 + i];
  for (int r = 9; r >= 0; r--) {
    uint8_t t[16];
    for (int i = 0; i < 16; i++) t[(i + 4 * (i % 4)) % 16] = INV[s[i]];   // inverse shift + sub
    for (int i = 0; i < 16; i++) t[i] ^= rk[16 * r + i];
    if (r > 0)
      for (int c = 0; c < 4; c++) {
        uint8_t *m = t + 4 * c; const uint8_t a0 = m[0], a1 = m[1], a2 = m[2], a3 = m[3];
        m[0] = mul(a0, 14) ^ mul(a1, 11) ^ mul(a2, 13) ^ mul(a3, 9);
        m[1] = mul(a0, 9) ^ mul(a1, 14) ^ mul(a2, 11) ^ mul(a3, 13);
        m[2] = mul(a0, 13) ^ mul(a1, 9) ^ mul(a2, 14) ^ mul(a3, 11);
        m[3] = mul(a0, 11) ^ mul(a1, 13) ^ mul(a2, 9) ^ mul(a3, 14);
      }
    memcpy(s, t, 16);
  }
}

std::string aes128cbcEncrypt(const uint8_t key[16], const uint8_t iv[16], const std::string &plain) {
  uint8_t rk[176]; expand(key, rk);
  const size_t pad = 16 - plain.size() % 16;
  std::string in = plain + std::string(pad, (char)pad), out(in.size(), '\0');
  uint8_t prev[16]; memcpy(prev, iv, 16);
  for (size_t i = 0; i < in.size(); i += 16) {
    uint8_t b[16];
    for (int k = 0; k < 16; k++) b[k] = (uint8_t)in[i + k] ^ prev[k];
    encBlock(rk, b);
    memcpy(&out[i], b, 16); memcpy(prev, b, 16);
  }
  return out;
}

bool aes128cbcDecrypt(const uint8_t key[16], const uint8_t iv[16], const std::string &cipher, std::string &plain) {
  if (cipher.empty() || cipher.size() % 16) return false;
  uint8_t rk[176]; expand(key, rk);
  std::string out(cipher.size(), '\0');
  uint8_t prev[16]; memcpy(prev, iv, 16);
  for (size_t i = 0; i < cipher.size(); i += 16) {
    uint8_t b[16]; memcpy(b, &cipher[i], 16);
    decBlock(rk, b);
    for (int k = 0; k < 16; k++) out[i + k] = (char)(b[k] ^ prev[k]);
    memcpy(prev, &cipher[i], 16);
  }
  const uint8_t pad = (uint8_t)out.back();
  if (pad < 1 || pad > 16) return false;
  for (size_t k = out.size() - pad; k < out.size(); k++) if ((uint8_t)out[k] != pad) return false;
  out.resize(out.size() - pad);
  plain = out;
  return true;
}

}  // namespace kcrypto

namespace klap {

using kcrypto::sha256;

void authHash(const std::string &user, const std::string &pass, uint8_t out[32]) {
  uint8_t buf[40];
  kcrypto::sha1((const uint8_t *)user.data(), user.size(), buf);
  kcrypto::sha1((const uint8_t *)pass.data(), pass.size(), buf + 20);
  sha256(buf, 40, out);
}

static std::string cat(std::initializer_list<std::pair<const void *, size_t>> parts) {
  std::string s;
  for (auto &p : parts) s.append((const char *)p.first, p.second);
  return s;
}

bool Session::begin(const uint8_t local[16], const uint8_t remote[16], const uint8_t serverHash[32], const uint8_t auth[32]) {
  uint8_t h[32];
  sha256(cat({{local, 16}, {remote, 16}, {auth, 32}}), h);         // v2: sha256(local + remote + auth)
  if (memcmp(h, serverHash, 32)) return false;
  sha256(cat({{"lsk", 3}, {local, 16}, {remote, 16}, {auth, 32}}), h);
  memcpy(key, h, 16);
  sha256(cat({{"iv", 2}, {local, 16}, {remote, 16}, {auth, 32}}), h);
  memcpy(ivBase, h, 12);
  seq = (int32_t)((uint32_t)h[28] << 24 | (uint32_t)h[29] << 16 | (uint32_t)h[30] << 8 | h[31]);
  sha256(cat({{"ldk", 3}, {local, 16}, {remote, 16}, {auth, 32}}), h);
  memcpy(sig, h, 28);
  return true;
}

void Session::handshake2(const uint8_t local[16], const uint8_t remote[16], const uint8_t auth[32], uint8_t out[32]) {
  sha256(cat({{remote, 16}, {local, 16}, {auth, 32}}), out);       // v2: sha256(remote + local + auth)
}

static void be32(int32_t v, uint8_t out[4]) {
  const uint32_t u = (uint32_t)v;
  out[0] = u >> 24; out[1] = u >> 16; out[2] = u >> 8; out[3] = u;
}

std::string Session::encrypt(const std::string &json, int32_t &seqOut) {
  seq = (int32_t)((uint32_t)seq + 1);
  uint8_t iv[16]; memcpy(iv, ivBase, 12); be32(seq, iv + 12);
  const std::string ct = kcrypto::aes128cbcEncrypt(key, iv, json);
  uint8_t s4[4]; be32(seq, s4);
  uint8_t h[32]; sha256(cat({{sig, 28}, {s4, 4}}) + ct, h);
  seqOut = seq;
  return std::string((const char *)h, 32) + ct;
}

bool Session::decrypt(const std::string &body, int32_t s, std::string &json) {
  if (body.size() < 48 || (body.size() - 32) % 16) return false;
  uint8_t s4[4]; be32(s, s4);
  uint8_t h[32]; sha256(cat({{sig, 28}, {s4, 4}}) + body.substr(32), h);
  if (memcmp(h, body.data(), 32)) return false;
  uint8_t iv[16]; memcpy(iv, ivBase, 12); be32(s, iv + 12);
  return kcrypto::aes128cbcDecrypt(key, iv, body.substr(32), json);
}

static const char DISCOVERY_PAYLOAD[] = "{\"params\":{\"rsa_key\":\"-----BEGIN PUBLIC KEY-----\\nMIIBIjANBgkqhkiG9w0BAQEFAAOCAQ8AMIIBCgKCAQEA7ePzPIZ8qFCosQERdeBx\\n1cYT4p6sQxoxVwZskSHR0khTRNC7giWTyXA5gbGYaR66o+dImZ7qnKkRMjtZXVEx\\nw2hhalBsJRwBuUjioGjG3lMVA30LEr10aCtaujXGSwDpDJpnszcDJ6PkThDneKQw\\nJohFNc9ydSFoJSu/Oy/qSR1Di0IwyqAQffyOfT0m0iu9haRrA0b9lE636igUoyrl\\ne3l1tGRuDtAepyxVAUHG9FrVWpmRpxEWG5iwAi8X9x14gQc2IKbI5GCYz1JnY1Up\\neqeBA6ZKgVzmSG/iwaa5aJ4ysUOE+v1QfY0Wz7ufElYhLHswPhn87AP2pfhBtwTs\\n6wIDAQAB\\n-----END PUBLIC KEY-----\\n\\n\"}}";

uint32_t crc32(const uint8_t *data, size_t len) {
  uint32_t c = 0xFFFFFFFF;
  for (size_t i = 0; i < len; i++) {
    c ^= data[i];
    for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320 & (0 - (c & 1)));
  }
  return ~c;
}

std::string discoveryQuery(uint32_t serial) {
  const size_t n = sizeof(DISCOVERY_PAYLOAD) - 1;
  uint8_t hdr[16] = {2, 0, 0, 1, (uint8_t)(n >> 8), (uint8_t)n, 17, 0,
                     (uint8_t)(serial >> 24), (uint8_t)(serial >> 16), (uint8_t)(serial >> 8), (uint8_t)serial,
                     0x5A, 0x6B, 0x7C, 0x8D};
  std::string q((const char *)hdr, 16);
  q.append(DISCOVERY_PAYLOAD, n);
  const uint32_t crc = crc32((const uint8_t *)q.data(), q.size());
  q[12] = (char)(crc >> 24); q[13] = (char)(crc >> 16); q[14] = (char)(crc >> 8); q[15] = (char)crc;
  return q;
}

}  // namespace klap
