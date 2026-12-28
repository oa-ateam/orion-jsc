// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 2026 Orion Arcade
// What this build of JavaScriptCore (WebKit as the Bun project builds it) takes from the program around it. Part of libjsc.so.
//  - Memory: it asks for mimalloc. Here it is the malloc of Android. The heaps inside reserved ranges, which only mimalloc
//    has, are not used: WebKit manages those ranges itself when its own malloc is off, as in its debugging mode ("Malloc").
//  - Bun can cut parts out of the engine, and compile programs ahead of time. Nothing is cut here and nothing is compiled.
#include <android/log.h>
#include <malloc.h>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <span>
#include <unordered_map>
#include "Zstd.h"

__attribute__((constructor(101))) static void useSystemMalloc() { setenv("Malloc", "1", 1); }
[[noreturn]] static void unused(const char *what) { __android_log_assert(nullptr, "orion-jsc", "%s is not part of this engine", what); }

// Android marks the top byte of what malloc gives, the same mark for the whole process, and wants it back in free. A value of
// JavaScript keeps its type in those bits, so the engine only sees plain addresses.
static uintptr_t mark() { static uintptr_t m = [] { void *p = malloc(16); uintptr_t top = (uintptr_t)p >> 56 << 56; free(p); return top; }(); return m; }
static void *plain(void *p) { return (void *)((uintptr_t)p & ~mark()); }
static void *marked(void *p) { return p ? (void *)((uintptr_t)p | mark()) : p; }

extern "C" {
/// The ends that WebKit chooses, called through --wrap: the reason goes to the report of the crash.
#define ENDED(name, ...) [[noreturn]] void name(int line, const char *, const char *__VA_OPT__(,) __VA_ARGS__) { __android_log_assert(nullptr, "orion-jsc", "JavaScriptCore ended at line %d (%llx)", line, (unsigned long long)VALUE); }
#define VALUE 0
ENDED(__wrap__Z16WTFCrashWithInfoiPKcS0_)
#undef VALUE
#define VALUE v
ENDED(__wrap__Z20WTFCrashWithInfoImpliPKcS0_m, uint64_t v) ENDED(__wrap__Z20WTFCrashWithInfoImpliPKcS0_mm, uint64_t v, uint64_t) ENDED(__wrap__Z20WTFCrashWithInfoImpliPKcS0_mmm, uint64_t v, uint64_t, uint64_t) ENDED(__wrap__Z20WTFCrashWithInfoImpliPKcS0_mmmm, uint64_t v, uint64_t, uint64_t, uint64_t) ENDED(__wrap__Z20WTFCrashWithInfoImpliPKcS0_mmmmm, uint64_t v, uint64_t, uint64_t, uint64_t, uint64_t) ENDED(__wrap__Z20WTFCrashWithInfoImpliPKcS0_mmmmmm, uint64_t v, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) ENDED(__wrap__Z20WTFCrashWithInfoImpliPKcS0_mmmmmmm, uint64_t v, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t)
#undef VALUE

void *mi_malloc(size_t n) { return plain(malloc(n)); }
void *mi_zalloc(size_t n) { return plain(calloc(1, n)); }
void *mi_realloc(void *p, size_t n) { return plain(realloc(marked(p), n ? n : 1)); } // Of 0 bytes: realloc would free, mimalloc does not.
void mi_free(void *p) { free(marked(p)); }
void *mi_malloc_aligned(size_t n, size_t to) { void *p = nullptr; return posix_memalign(&p, to < sizeof(void *) ? sizeof(void *) : to, n) ? nullptr : plain(p); }
size_t mi_usable_size(const void *p) { return malloc_usable_size(marked((void *)p)); }
void *mi_theap_get_default() { return nullptr; }
void mi_theap_collect(void *, bool) {}
void mi_on_thread_idle() {}
void mi_heap_collect(void *, bool) {}
long mi_option_get_size(int) { return 0; }
void mi_option_set(int, long) {}

#define NONE(name) void *name(...) { unused(#name); }
NONE(mi_manage_os_memory_ex) NONE(mi_heap_new_in_arena) NONE(mi_heap_new) NONE(mi_heap_destroy) NONE(mi_heap_malloc) NONE(mi_heap_malloc_aligned) NONE(mi_heap_realloc)
NONE(Bun__abortForRemovedFeature) NONE(Bun__throwForRemovedFeature) NONE(Bun__throwForRemovedFunction) NONE(Bun__throwForRemovedBuiltin) NONE(Bun__removableFeatureName)
void Bun__didFinishFirstCollectionOfCompiledProgram() {}

/// RemovableFeatureState of AOTRemovableFeature.h: nothing removed.
extern const struct { uint8_t magic[8]; uint32_t trimmed, ranges; int64_t offset; uint8_t removal[512]; } Bun__removableFeatureState;
decltype(Bun__removableFeatureState) Bun__removableFeatureState = {};
static_assert(sizeof Bun__removableFeatureState == 536);

// SHA-1 of WebAssembly modules. The context has 128 bytes.
struct Sha1 { uint32_t h[5]; uint32_t used; uint64_t size; uint8_t block[64]; };
static_assert(sizeof(Sha1) <= 128);
static uint32_t rol(uint32_t v, int n) { return v << n | v >> (32 - n); }
static void sha1Block(Sha1 &s, const uint8_t *p) {
  uint32_t w[80]; for (int i = 0; i < 16; i++) { memcpy(&w[i], p + i * 4, 4); w[i] = __builtin_bswap32(w[i]); } for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  uint32_t a = s.h[0], b = s.h[1], c = s.h[2], d = s.h[3], e = s.h[4];
  for (int i = 0; i < 80; i++) {
    uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 || i >= 60 ? b ^ c ^ d : (b & c) | (b & d) | (c & d), k = i < 20 ? 0x5a827999 : i < 40 ? 0x6ed9eba1 : i < 60 ? 0x8f1bbcdc : 0xca62c1d6;
    uint32_t t = rol(a, 5) + f + e + k + w[i]; e = d; d = c; c = rol(b, 30); b = a; a = t;
  }
  s.h[0] += a; s.h[1] += b; s.h[2] += c; s.h[3] += d; s.h[4] += e;
}
void Bun__initializeSHA1(void *c) { *(Sha1 *)c = {{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0}, 0, 0, {}}; }
void Bun__updateSHA1(void *c, std::span<const uint8_t> in) {
  Sha1 &s = *(Sha1 *)c; const uint8_t *p = in.data(); size_t n = in.size(); s.size += n;
  while (n) { if (!s.used && n >= 64) { sha1Block(s, p); p += 64; n -= 64; continue; } size_t take = 64 - s.used < n ? 64 - s.used : n; memcpy(s.block + s.used, p, take); s.used += take; p += take; n -= take; if (s.used == 64) { sha1Block(s, s.block); s.used = 0; } }
}
void Bun__finishSHA1(void *c, std::array<uint8_t, 20> &out) {
  Sha1 &s = *(Sha1 *)c; uint64_t bits = __builtin_bswap64(s.size * 8); s.block[s.used++] = 0x80;
  if (s.used > 56) { memset(s.block + s.used, 0, 64 - s.used); sha1Block(s, s.block); s.used = 0; }
  memset(s.block + s.used, 0, 56 - s.used); memcpy(s.block + 56, &bits, 8); sha1Block(s, s.block); for (int i = 0; i < 5; i++) { uint32_t v = __builtin_bswap32(s.h[i]); memcpy(&out[i * 4], &v, 4); }
}
} // extern "C"

// Bun holds the lock of the engine all the time and took it out of some functions of the C interface: those of typed arrays and
// JSGlobalContextRelease. Whoever calls them takes it here (js::Lock).
namespace JSC { class JSGlobalObject; class JSLockHolder { public: explicit JSLockHolder(JSGlobalObject *); ~JSLockHolder(); void *vm; }; }
extern "C" void JSOrionLock(const void *context, void **slot) { new (slot) JSC::JSLockHolder((JSC::JSGlobalObject *)context); }
extern "C" void JSOrionUnlock(void **slot) { ((JSC::JSLockHolder *)slot)->~JSLockHolder(); }

// The language of toLocaleString() and Intl without arguments. WebKit asks the C library, which only knows English on Android.
extern "C" char *__real_setlocale(int category, const char *name);
extern "C" char *__wrap_setlocale(int category, const char *name) { char *own = name ? nullptr : getenv("ORION_LOCALE"); return own && *own ? own : __real_setlocale(category, name); }

// The data of the languages: ICU passes here each item that it opens. Those of English are plain, the others compressed.
extern "C" const uint8_t bun_icu_zstd_dict[]; extern "C" const uint32_t bun_icu_zstd_dict_size;
extern "C" const void *bun_icu_maybe_decompress(const void *item, int32_t *length) {
  uint32_t magic; if (!item || (memcpy(&magic, item, 4), magic != 0xFD2FB528)) return item;
  static std::mutex lock; static std::unordered_map<const void *, std::vector<uint8_t>> open; static const orion::zstd::Dictionary dictionary(bun_icu_zstd_dict, bun_icu_zstd_dict_size);
  std::lock_guard<std::mutex> l(lock); auto it = open.find(item);
  if (it == open.end()) {
    try { const orion::zstd::In in{(const uint8_t *)item, (const uint8_t *)item + (*length > 0 ? *length : 1 << 20)}; auto h = in; std::vector<uint8_t> out(orion::zstd::header(h).size); orion::zstd::decode(in, dictionary, out.data(), out.size()); it = open.emplace(item, std::move(out)).first; }
    catch (const orion::zstd::Bad &) { return item; }
  }
  *length = (int32_t)it->second.size(); return it->second.data();
}

// The tables that Bun generates for programs compiled ahead of time. Empty: there are none. More room than any of them takes.
#define EMPTY(name) __asm__(".pushsection .rodata." name ",\"a\",%progbits\n.balign 16\n.globl " name "\n.type " name ",%object\n.size " name ",65536\n" name ":\n.zero 65536\n.popsection\n");
EMPTY("_ZN3JSC3AOT16builtinTableDataE") EMPTY("_ZN3JSC3AOT23builtinTableFeatureUsesE") EMPTY("_ZN3JSC3AOT25builtinTableMemberClassesE") EMPTY("_ZN3JSC3AOT27builtinTableCalledFunctionsE")
EMPTY("_ZN3JSC3AOT31builtinTableClassesByMemberNameE") EMPTY("_ZN3JSC3AOT27EngineList_474b1cbd5bf2103522builtinTableNamedNamesE")
EMPTY("_ZN3JSC3AOT27EngineList_474b1cbd5bf2103524builtinTableNamedClassesE") EMPTY("_ZN3JSC3AOT27EngineList_474b1cbd5bf2103525builtinTableNamedBuiltinsE")
