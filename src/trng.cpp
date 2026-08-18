/*
 * trng.cpp - public C API implementation.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include "trng/trng.h"

#include <cstring>

#include "trng/chacha20.hpp"
#include "trng/entropy.hpp"
#include "trng/error.h"
#include "trng/generator.hpp"
#include "trng/random.hpp"
#include "trng/wipe.hpp"

/* ---- Version ---------------------------------------------------------- */

const char* trng_version_string(void) { return TRNG_VERSION_STRING; }

/* ---- Generation ------------------------------------------------------- */

int trng_generate(void* buf, size_t n) {
  return static_cast<int>(trng::random_bytes(buf, n));
}

int trng_rand_u64(uint64_t* out) {
  if (out == nullptr) return TRNG_ERR_INVALID_ARGUMENT;
  *out = trng::thread_generator().next_u64();
  return TRNG_OK;
}

int trng_rand_bounded(uint64_t bound, uint64_t* out) {
  return static_cast<int>(trng::thread_generator().next_bounded(bound, out));
}

int trng_rand_uniform(double* out) {
  return static_cast<int>(trng::thread_generator().next_uniform(out));
}

int trng_fill_uniform_double(double* arr, size_t n) {
  return static_cast<int>(trng::fill_uniform_double(arr, n));
}

int trng_fill_uniform_float(float* arr, size_t n) {
  return static_cast<int>(trng::fill_uniform_float(arr, n));
}

int trng_reseed(void) {
  return static_cast<int>(trng::thread_generator().reseed());
}

/* ---- Entropy & diagnostics -------------------------------------------- */

int trng_system_entropy(void* buf, size_t n) {
  if (buf == nullptr && n > 0) return TRNG_ERR_INVALID_ARGUMENT;
  trng::os_entropy os;
  return static_cast<int>(os.fill(buf, n));
}

int trng_rdrand_supported(void) {
  return trng::rdrand_supported() ? 1 : 0;
}

int trng_rdrand_active(void) {
  return trng::thread_generator().uses_rdrand() ? 1 : 0;
}

int trng_self_test(void) {
  /* 1. RFC 8439 ChaCha20 vector. */
  if (!trng::chacha20::self_test()) return TRNG_ERR_INTERNAL;

  /* 2. DRBG round trip: generate, reseed, generate; outputs must differ
   *    and the reseed counter must advance. */
  trng::os_entropy os;
  trng::engine e(os);
  uint8_t a[64];
  uint8_t b[64];
  if (trng::failed(e.generate(a, sizeof(a)))) return TRNG_ERR_ENTROPY_UNAVAILABLE;
  if (trng::failed(e.reseed())) return TRNG_ERR_ENTROPY_UNAVAILABLE;
  if (trng::failed(e.generate(b, sizeof(b)))) return TRNG_ERR_ENTROPY_UNAVAILABLE;
  if (e.reseed_count() < 2) return TRNG_ERR_INTERNAL;
  if (std::memcmp(a, b, sizeof(a)) == 0) return TRNG_ERR_INTERNAL;

  /* 3. RDRAND sanity (only when advertised). RDRAND is best-effort
   *    defense-in-depth, never load-bearing: environments where RDRAND
   *    misbehaves (broken firmware, some VMs) must not fail the
   *    self-test. We only fail if reads *succeed* but produce
   *    degenerate words (a real implementation bug). */
  if (trng::rdrand_supported()) {
    trng::rdrand_entropy rd;
    uint64_t words[4];
    if (trng::succeeded(rd.fill(words, sizeof(words)))) {
      uint64_t acc = 0;
      for (size_t i = 0; i < 4; ++i) acc |= words[i];
      if (acc == 0 || acc == UINT64_MAX) return TRNG_ERR_INTERNAL;
    }
  }

  return TRNG_OK;
}

uint64_t trng_total_bytes_generated(void) {
  return trng::thread_generator().total_bytes_generated();
}

uint64_t trng_reseed_count(void) {
  return trng::thread_generator().reseed_count();
}

/* ---- Security helpers ------------------------------------------------- */

int trng_secure_wipe(void* buf, size_t n) {
  if (buf == nullptr && n > 0) return TRNG_ERR_INVALID_ARGUMENT;
  trng::secure_wipe(buf, n);
  return TRNG_OK;
}
