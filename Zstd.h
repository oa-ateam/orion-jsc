// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 2026 Orion Arcade
// Reads Zstandard frames (RFC 8878) with a trained dictionary. The language data of JavaScriptCore comes like that, an item a frame.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <vector>

namespace orion::zstd {
struct Bad {};
inline void need(bool ok) { if (!ok) throw Bad(); }
inline int log2of(uint32_t v) { return 31 - __builtin_clz(v); }

struct In { // Bytes, forward.
  const uint8_t *p, *end;
  uint64_t le(int n) { need(end - p >= n); uint64_t v = 0; for (int i = 0; i < n; i++) v |= (uint64_t)p[i] << (8 * i); p += n; return v; }
  In take(size_t n) { need((size_t)(end - p) >= n); In r{p, p + n}; p += n; return r; }
};
struct Back { // Bits, from the end. Those before the start read as 0, and `left` goes below 0.
  const uint8_t *start; int64_t size, left;
  explicit Back(In in) : start(in.p) { need(in.end > in.p && in.end[-1]); size = (in.end - in.p) * 8; left = size - 8 + log2of(in.end[-1]); }
  uint32_t at(int64_t from, int n) const { uint64_t v = 0; int64_t b = from >> 3; for (int i = 4; i >= 0; i--) { int64_t k = b + i; v = v << 8 | (k >= 0 && k * 8 < size ? start[k] : 0); } return (uint32_t)(v >> (from & 7) & ((1ull << n) - 1)); }
  uint32_t peek(int n) const { return n ? at(left - n, n) : 0; }
  uint32_t bits(int n) { uint32_t v = peek(n); left -= n; return v; }
};

struct Fse {
  struct Cell { uint8_t symbol, bits; uint16_t base; };
  std::vector<Cell> cells; int log = 0;
  static Fse one(uint8_t symbol) { Fse f; f.cells = {{symbol, 0, 0}}; return f; }
  static Fse of(const std::vector<int16_t> &probs, int log) {
    Fse f; f.log = log; const uint32_t size = 1u << log, step = (size >> 1) + (size >> 3) + 3; f.cells.resize(size); std::vector<uint32_t> next(probs.size()); uint32_t high = size, pos = 0;
    for (size_t s = 0; s < probs.size(); s++) if (probs[s] == -1) { need(high); f.cells[--high].symbol = (uint8_t)s; next[s] = 1; }
    for (size_t s = 0; s < probs.size(); s++) if (probs[s] > 0) { next[s] = probs[s]; for (int i = 0; i < probs[s]; i++) { f.cells[pos].symbol = (uint8_t)s; do pos = (pos + step) & (size - 1); while (pos >= high); } }
    need(!pos); for (auto &c : f.cells) { uint32_t n = next[c.symbol]++; c.bits = (uint8_t)(log - log2of(n)); c.base = (uint16_t)((n << c.bits) - size); } return f;
  }
  static Fse read(In &in, int maxLog, size_t maxSymbols) {
    int64_t at = 0; const int64_t total = (in.end - in.p) * 8; auto bits = [&](int n) { need(at + n <= total + 32); uint32_t v = 0; for (int i = 0; i < n; i++, at++) if (at < total) v |= (uint32_t)(in.p[at >> 3] >> (at & 7) & 1) << i; return v; };
    int log = (int)bits(4) + 5; need(log <= maxLog); int left = 1 << log; std::vector<int16_t> probs;
    while (left > 0) {
      need(probs.size() < maxSymbols); const int n = log2of(left + 1) + 1; const uint32_t low = (1u << (n - 1)) - 1, spare = (1u << n) - 1 - (left + 1); uint32_t v = bits(n);
      if ((v & low) < spare) { at--; v &= low; } else if (v > low) v -= spare;
      const int p = (int)v - 1; probs.push_back((int16_t)p); left -= p < 0 ? 1 : p;
      if (!p) for (uint32_t again = 3; again == 3;) { again = bits(2); for (uint32_t i = 0; i < again; i++) probs.push_back(0); }
    }
    need(!left && probs.size() <= maxSymbols && at <= total); in.p += (at + 7) >> 3; return of(probs, log);
  }
};
struct State { const Fse *f; uint32_t s; State(const Fse &t, Back &b) : f(&t), s(b.bits(t.log)) {} uint8_t symbol() const { return f->cells[s].symbol; } void next(Back &b) { auto &c = f->cells[s]; s = c.base + b.bits(c.bits); } };

struct Huffman {
  struct Cell { uint8_t symbol, bits; }; std::vector<Cell> cells; int log = 0;
  static Huffman read(In &in) {
    std::vector<uint8_t> w; const uint32_t head = (uint32_t)in.le(1);
    if (head >= 128) { const int n = (int)head - 127; In b = in.take((n + 1) / 2); for (int i = 0; i < n; i++) w.push_back(i & 1 ? b.p[i / 2] & 15 : b.p[i / 2] >> 4); }
    else {
      In b = in.take(head); Fse f = Fse::read(b, 6, 256); Back r(b); State x(f, r), y(f, r);
      for (State *a = &x, *o = &y;; std::swap(a, o)) { need(w.size() < 255); w.push_back(a->symbol()); a->next(r); if (r.left < 0) { w.push_back(o->symbol()); break; } }
    }
    uint32_t sum = 0; for (uint8_t v : w) { need(v <= 12); sum += v ? 1u << (v - 1) : 0; } need(sum); Huffman h; h.log = log2of(sum) + 1; const uint32_t rest = (1u << h.log) - sum; need(!(rest & (rest - 1)) && h.log <= 11); w.push_back((uint8_t)(log2of(rest) + 1));
    h.cells.reserve(1u << h.log); for (int v = 1; v <= h.log; v++) for (size_t s = 0; s < w.size(); s++) if (w[s] == v) h.cells.insert(h.cells.end(), 1u << (v - 1), Cell{(uint8_t)s, (uint8_t)(h.log + 1 - v)});
    need(h.cells.size() == 1u << h.log); return h;
  }
  void decode(In in, uint8_t *out, size_t n) const { Back b(in); for (size_t i = 0; i < n; i++) { auto &c = cells[b.peek(log)]; out[i] = c.symbol; b.left -= c.bits; } need(!b.left); }
};

struct Tables { std::optional<Huffman> literals; std::optional<Fse> length, offset, match; std::array<uint32_t, 3> last{1, 4, 8}; };

class Dictionary {
public:
  Tables tables; In content;
  Dictionary(const uint8_t *p, size_t n) : content{p, p + n} {
    if (n < 8 || content.le(4) != 0xEC30A437) { content.p = p; return; }
    content.le(4); tables.literals = Huffman::read(content); tables.offset = Fse::read(content, 8, 32); tables.match = Fse::read(content, 9, 53); tables.length = Fse::read(content, 9, 36); for (auto &r : tables.last) r = (uint32_t)content.le(4);
  }
};

struct Header { uint64_t size = 0; };
inline Header header(In &in) {
  need(in.le(4) == 0xFD2FB528); const uint32_t d = (uint32_t)in.le(1); const bool single = d >> 5 & 1; if (!single) in.le(1); in.le((d & 3) == 3 ? 4 : d & 3);
  const int flag = d >> 6; need(single || flag); return {flag == 0 ? in.le(1) : flag == 1 ? in.le(2) + 256 : in.le(flag == 2 ? 4 : 8)}; // The size is always known here.
}

/// The content of the frame at `in`. Throws Bad.
inline void decode(In in, const Dictionary &dictionary, uint8_t *out, size_t size) {
  static const Fse lengths = Fse::of({4, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 2, 1, 1, 1, 1, 1, -1, -1, -1, -1}, 6);
  static const Fse matches = Fse::of({1, 4, 3, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, -1}, 6);
  static const Fse offsets = Fse::of({1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1}, 5);
  static const uint8_t moreLength[36] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 4, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  static const uint8_t moreMatch[53] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 4, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  static const auto bases = [](const uint8_t *more, int n, uint32_t from) { std::array<uint32_t, 53> b{}; for (int i = 0; i < n; i++) { b[i] = from; from += 1u << more[i]; } return b; };
  static const auto baseLength = bases(moreLength, 36, 0), baseMatch = bases(moreMatch, 53, 3);
  header(in); Tables t = dictionary.tables; uint8_t *const start = out, *const end = out + size; std::vector<uint8_t> literals; const size_t before = dictionary.content.end - dictionary.content.p;
  for (bool last = false; !last;) {
    const uint32_t h = (uint32_t)in.le(3); last = h & 1; const uint32_t kind = h >> 1 & 3, n = h >> 3;
    if (kind == 0) { In b = in.take(n); need((size_t)(end - out) >= n); memcpy(out, b.p, n); out += n; continue; }
    if (kind == 1) { need((size_t)(end - out) >= n); memset(out, (int)in.le(1), n); out += n; continue; }
    need(kind == 2); In b = in.take(n); need(n); const uint32_t type = b.p[0] & 3, form = b.p[0] >> 2 & 3;
    if (type < 2) {
      const size_t count = form == 1 ? b.le(2) >> 4 : form == 3 ? b.le(3) >> 4 : b.le(1) >> 3; need(count <= 1 << 17);
      if (type) literals.assign(count, (uint8_t)b.le(1)); else { In l = b.take(count); literals.assign(l.p, l.end); }
    } else {
      const int width = form < 2 ? 10 : form == 2 ? 14 : 18; const uint64_t v = b.le(form < 2 ? 3 : (int)form + 2) >> 4; const size_t count = v & ((1u << width) - 1); In l = b.take(v >> width & ((1u << width) - 1)); need(count <= 1 << 17);
      if (type == 2) t.literals = Huffman::read(l); need(t.literals.has_value()); literals.resize(count);
      if (!form) t.literals->decode(l, literals.data(), count);
      else { const size_t a = l.le(2), c = l.le(2), d = l.le(2), each = (count + 3) / 4; need(each * 3 <= count); In parts[4] = {l.take(a), l.take(c), l.take(d), l}; for (int i = 0; i < 4; i++) t.literals->decode(parts[i], literals.data() + each * i, i < 3 ? each : count - each * 3); }
    }
    uint32_t count = (uint32_t)b.le(1); if (count == 255) count = (uint32_t)b.le(2) + 0x7F00; else if (count >= 128) count = (count - 128) << 8 | (uint32_t)b.le(1);
    const uint8_t *lit = literals.data(), *litEnd = lit + literals.size();
    if (count) {
      const uint32_t modes = (uint32_t)b.le(1);
      auto table = [&](std::optional<Fse> &f, uint32_t mode, const Fse &usual, int maxLog, size_t symbols) { if (mode == 0) f = usual; else if (mode == 1) { f = Fse::one((uint8_t)b.le(1)); need(f->cells[0].symbol < symbols); } else if (mode == 2) f = Fse::read(b, maxLog, symbols); need(f.has_value()); };
      table(t.length, modes >> 6, lengths, 9, 36); table(t.offset, modes >> 4 & 3, offsets, 8, 32); table(t.match, modes >> 2 & 3, matches, 9, 53);
      Back r(b); State l(*t.length, r), o(*t.offset, r), m(*t.match, r);
      for (uint32_t i = 0; i < count; i++) {
        const int oc = o.symbol(); uint64_t from = (1ull << oc) + r.bits(oc); size_t match = baseMatch[m.symbol()] + r.bits(moreMatch[m.symbol()]), run = baseLength[l.symbol()] + r.bits(moreLength[l.symbol()]);
        auto &k = t.last; if (from > 3) { from -= 3; k = {(uint32_t)from, k[0], k[1]}; } else { const int which = (int)from + !run; from = which == 1 ? k[0] : which == 2 ? k[1] : which == 3 ? k[2] : k[0] - 1; if (which == 2) k = {k[1], k[0], k[2]}; else if (which > 2) k = {(uint32_t)from, k[0], k[1]}; }
        if (i + 1 < count) { l.next(r); m.next(r); o.next(r); }
        need((size_t)(litEnd - lit) >= run && (size_t)(end - out) >= run + match); memcpy(out, lit, run); out += run; lit += run; need(from && from <= (size_t)(out - start) + before);
        for (; match && from > (size_t)(out - start); match--, out++) *out = dictionary.content.end[-(ptrdiff_t)(from - (out - start))];
        for (; match; match--, out++) *out = out[-(ptrdiff_t)from];
      }
      need(!r.left);
    }
    const size_t rest = litEnd - lit; need((size_t)(end - out) >= rest); if (rest) memcpy(out, lit, rest); out += rest;
  }
  need(out == end);
}
} // namespace orion::zstd
