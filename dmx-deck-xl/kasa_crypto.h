// ESP32-DMX-Deck-XL — small SHA-1 / SHA-256 / AES-128-CBC for the Kasa KLAP protocol
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Plain C++ (no Arduino), so it can be tested on a computer against python-kasa.
// The Arduino-ESP32 4.x core doesn't expose mbedtls' low-level hashes and ciphers.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>

namespace kcrypto {

void sha1(const uint8_t *data, size_t len, uint8_t out[20]);
void sha256(const uint8_t *data, size_t len, uint8_t out[32]);
inline void sha256(const std::string &s, uint8_t out[32]) { sha256((const uint8_t *)s.data(), s.size(), out); }

// AES-128-CBC with PKCS#7 padding. decrypt returns false on bad padding.
std::string aes128cbcEncrypt(const uint8_t key[16], const uint8_t iv[16], const std::string &plain);
bool aes128cbcDecrypt(const uint8_t key[16], const uint8_t iv[16], const std::string &cipher, std::string &plain);

}  // namespace kcrypto

// ---- KLAP v2 session (the maths only; HTTP is done by the caller) ----
namespace klap {

// auth hash for KLAP v2: sha256(sha1(username) + sha1(password))
void authHash(const std::string &user, const std::string &pass, uint8_t out[32]);

struct Session {
  uint8_t key[16];
  uint8_t ivBase[12];
  uint8_t sig[28];
  int32_t seq;
  // From handshake1: check the device's hash, then fill the session.
  // Returns false if the device didn't prove it knows the same auth hash.
  bool begin(const uint8_t local[16], const uint8_t remote[16], const uint8_t serverHash[32], const uint8_t auth[32]);
  // Body for handshake2.
  static void handshake2(const uint8_t local[16], const uint8_t remote[16], const uint8_t auth[32], uint8_t out[32]);
  // Encrypt a request: returns signature + ciphertext; seq is the value to send as ?seq=
  std::string encrypt(const std::string &json, int32_t &seqOut);
  // Check and decrypt a response to the request with seq.
  bool decrypt(const std::string &body, int32_t seq, std::string &json);
};

// Discovery broadcast (UDP port 20002), as python-kasa sends it. The switch answers
// with its MAC, IP and model in plain JSON; the part it encrypts with the public key
// below isn't needed (the private half was thrown away).
std::string discoveryQuery(uint32_t serial);
uint32_t crc32(const uint8_t *data, size_t len);

}  // namespace klap
