/*
 * trng/random.hpp
 *
 * trng - True Random Number Generator library
 *
 * High-level C++ convenience API. All free functions use the calling
 * thread's thread-local generator (see generator.hpp), so they are
 * safe to call concurrently from many threads with no shared state.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_RANDOM_HPP_
#define TRNG_RANDOM_HPP_

#include <cstddef>
#include <cstdint>
#include <vector>

#include "trng/error.h"
#include "trng/generator.hpp"
#include "trng/uniform.hpp"
#include "trng/wipe.hpp"

namespace trng {

/* ---- Raw bytes ------------------------------------------------------- */

/* Fill out with n bytes from the thread-local CSPRNG. */
status random_bytes(void* out, size_t n) noexcept;

/* n random bytes as a std::vector (throwing allocation, like std APIs). */
std::vector<uint8_t> random_vector(size_t n);

/* ---- Integers -------------------------------------------------------- */

/* Full-range 64-bit random value. Never fails, never blocks. */
inline uint64_t rand_u64() noexcept { return thread_generator().next_u64(); }

/* Full-range 32-bit random value. */
inline uint32_t rand_u32() noexcept { return thread_generator().next_u32(); }

/* Unbiased integer in [0, bound). bound == 0 returns 0 (documented). */
inline uint64_t rand_bounded(uint64_t bound) noexcept {
  return bounded(thread_generator(), bound);
}

/* Unbiased integer in [lo, hi] inclusive. */
inline uint64_t rand_range(uint64_t lo, uint64_t hi) noexcept {
  return uniform_int(thread_generator(), lo, hi);
}

/* ---- Floating point -------------------------------------------------- */

/* Unbiased double in [0, 1). */
inline double rand_uniform() noexcept {
  double v = 0.0;
  (void)thread_generator().next_uniform(&v);
  return v;
}

/* Unbiased double in [lo, hi). */
inline double rand_real(double lo, double hi) noexcept {
  return uniform_real(thread_generator(), lo, hi);
}

/* Unbiased float in [0, 1). */
inline float rand_uniform_f() noexcept {
  return uniform01f(thread_generator());
}

/* Fill arr with n unbiased doubles in [0, 1). */
status fill_uniform_double(double* arr, size_t n) noexcept;

/* Fill arr with n unbiased floats in [0, 1). */
status fill_uniform_float(float* arr, size_t n) noexcept;

/* ---- Utilities ------------------------------------------------------- */

/* True with probability p (p clamped to [0, 1]). */
inline bool rand_bool(double p = 0.5) noexcept {
  return bernoulli(thread_generator(), p);
}

/*
 * Fisher-Yates shuffle of a random-access container using the
 * thread-local generator (unbiased; O(n)).
 */
template <typename Container>
inline void shuffle(Container& c) noexcept {
  const size_t n = c.size();
  for (size_t i = n; i > 1; --i) {
    const size_t j = static_cast<size_t>(bounded(thread_generator(), i));
    using std::swap;
    swap(c[i - 1], c[j]);
  }
}

/* Force a reseed of the calling thread's generator. */
inline status reseed_thread_generator() noexcept {
  return thread_generator().reseed();
}

/* Alias of secure_wipe for convenience. */
inline void wipe(void* buf, size_t n) noexcept { secure_wipe(buf, n); }

} /* namespace trng */

#endif /* TRNG_RANDOM_HPP_ */
