// ESP32-DMX-Deck-XL — a name for a preset from what's on
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Scenes first, then zones, then house lights: "Pulpit only+Choir", "Zones 1-5", "Center+Brick Wall",
// "East" (every light whose name starts with East), "Center+Choir+2 House" when it gets too long.
// Plain C++, so it can be tried on a PC (no Arduino types).
#pragma once
#include <string>
#include <vector>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>

namespace autoname {

struct Item { std::string name; bool on; };     // all of them, in page order: on = goes in the name
using Parts = std::vector<std::string>;

// "Zone 3 Center" -> 3 and "Center" ("Zone 3" -> 3 and "Zone 3"); 0 = not numbered.
inline int zoneNo(const std::string &s, std::string &rest) {
  if (strncasecmp(s.c_str(), "zone ", 5) || s.size() < 6 || s[5] < '1' || s[5] > '9') return 0;
  char *end; const long n = strtol(s.c_str() + 5, &end, 10);
  if (*end && *end != ' ') return 0;
  while (*end == ' ') end++;
  rest = *end ? std::string(end) : s;
  return (int)n;
}
inline std::string firstWord(const std::string &s) { return s.substr(0, s.find(' ')); }

// The names to show: three or more zones in a row as "Zones 1-5", and all the ones starting with
// the same word as that word.
inline Parts group(const std::vector<Item> &v) {
  Parts out;
  const int n = v.size();
  std::vector<bool> done(n, false);
  for (int i = 0; i < n; i++) {
    if (!v[i].on || done[i]) continue;
    std::string rest, r2;
    if (const int no = zoneNo(v[i].name, rest)) {
      int j = i;
      while (j + 1 < n && v[j + 1].on && !done[j + 1] && zoneNo(v[j + 1].name, r2) == no + (j + 1 - i)) j++;
      if (j - i >= 2) {
        out.push_back("Zones " + std::to_string(no) + "-" + std::to_string(no + j - i));
        for (int k = i; k <= j; k++) done[k] = true;
      } else out.push_back(rest);
      continue;
    }
    const std::string w = firstWord(v[i].name);
    int same = 0; bool all = true;
    for (const Item &x : v) if (firstWord(x.name) == w) { same++; all &= x.on; }
    if (same >= 2 && all && w.size() >= 2) {
      out.push_back(w);
      for (int k = i; k < n; k++) if (firstWord(v[k].name) == w) done[k] = true;
    } else out.push_back(v[i].name);
  }
  return out;
}
inline int onCount(const std::vector<Item> &v) { int n = 0; for (const Item &x : v) n += x.on; return n; }
inline std::string join(const Parts &p) { std::string s; for (const auto &x : p) { if (!s.empty()) s += '+'; s += x; } return s; }

// At most max bytes, at a space or + if there is one far enough in, never inside a character.
inline std::string cut(std::string s, size_t max) {
  if (s.size() <= max) return s;
  size_t at = s.find_last_of(" +", max);
  if (at == std::string::npos || at < max / 2) { at = max; while (at && ((uint8_t)s[at] & 0xC0) == 0x80) at--; }
  s.resize(at);
  while (!s.empty() && (s.back() == ' ' || s.back() == '+')) s.pop_back();
  return s;
}

// A name's parts, and whether one is a count as made below ("2 House", "3 Zones"; "3 zones" up to v0.16.0-22) or a run ("Zones 1-5").
inline Parts split(const std::string &s) {
  Parts p; size_t from = 0;
  while (from <= s.size()) { size_t at = s.find('+', from); if (at == std::string::npos) at = s.size(); p.push_back(s.substr(from, at - from)); from = at + 1; }
  return p;
}
inline bool counted(const std::string &s, const char *what) {
  size_t i = 0; while (i < s.size() && isdigit((uint8_t)s[i])) i++;
  return i && s[i] == ' ' && !strcasecmp(s.c_str() + i + 1, what);
}
inline bool isRun(const std::string &s) { int a, b, n = 0; return sscanf(s.c_str(), "Zones %d-%d%n", &a, &b, &n) == 2 && n == (int)s.size(); }
// s names one of these, alone, by its short name or with others ("East").
inline bool names(const std::vector<Item> &v, const std::string &s) {
  std::string rest;
  for (const Item &x : v) if (s == x.name || s == firstWord(x.name) || (zoneNo(x.name, rest) && s == rest)) return true;
  return false;
}

// many: what the zones are called when they're only counted ("2 Zones").
inline std::string make(const Parts &scenes, const std::vector<Item> &zones, const std::vector<Item> &lights, size_t max,
                        const char *many = "Zones") {
  const int nl = onCount(lights), nz = onCount(zones);
  Parts z = group(zones), h = group(lights);
  if (nl >= 3 && nl == (int)lights.size()) h = {"House"};
  auto name = [&](const Parts &zz, const Parts &hh) {
    Parts p = scenes; p.insert(p.end(), zz.begin(), zz.end()); p.insert(p.end(), hh.begin(), hh.end());
    return join(p);
  };
  std::string s = name(z, h);
  if (s.size() <= max) return s;
  // Too long: the house lights as a count, then the zones too, then no house lights.
  const Parts hc = nl && h[0] != "House" ? Parts{std::to_string(nl) + " House"} : h;
  const Parts zc = nz > 1 ? Parts{std::to_string(nz) + " " + many} : z;
  for (const auto &t : {name(z, hc), name(zc, hc), name(z, {}), name(zc, {})}) if (!t.empty() && t.size() <= max) return t;
  return cut(name(zc, {}).empty() ? s : name(zc, {}), max);
}

}  // namespace autoname
