/*
 * trng/uniform.hpp
 *
 * trng - True Random Number Generator library
 *
 * Unbiased integer and floating-point sampling helpers.
 *
 * Integer bounds use Lemire's "Fast Random Integer Generation in an
 * Interval" (ACM TOMS, 2019, DOI 10.1145/3230636): multiply-shift with
 * rejection. This is faster than the classic division-based approach and
 * — unlike `rand() % bound` — is provably unbiased. It is the algorithm
 * used by the Rust rand crate, Abseil, and other first-party RNGs.
 *
 * Floating point uses the standard 53-bit technique for [0, 1) doubles
 * (every double in the result range is equally likely, matching
 * std::uniform_real_distribution semantics without its speed penalty).
 *
 * Templates accept any URBG providing `uint64_t operator()() noexcept`
 * — e.g. trng::generator or a custom engine implementing the concept.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_UNIFORM_HPP_
#define TRNG_UNIFORM_HPP_

#include <cstdint>

namespace trng {

/*
 * Unbiased random integer in [0, bound).
 * Precondition: bound > 0. If bound == 0, returns 0 (documented, safe).
 */
template <typename URBG>
inline uint64_t bounded(URBG& g, uint64_t bound) noexcept {
  if (bound == 0) return 0;
  /* Lemire's multiply-shift with rejection:
   *   m = x * bound in 128-bit; low 64 bits < bound implies bias, retry. */
  uint64_t x = g();
  __uint128_t m = (static_cast<__uint128_t>(x)) * bound;
  uint64_t low = static_cast<uint64_t>(m);
  if (low < bound) {
    const uint64_t threshold = (static_cast<uint64_t>(0) - bound) % bound;
    while (low < threshold) {
      x = g();
      m = (static_cast<__uint128_t>(x)) * bound;
      low = static_cast<uint64_t>(m);
    }
  }
  return static_cast<uint64_t>(m >> 64);
}

/*
 * Unbiased random integer in [lo, hi] inclusive. Requires lo <= hi.
 * On overflow of the range (hi - lo + 1), falls back to (hi - lo) + 1
 * which cannot happen for any valid 64-bit range except [0, UINT64_MAX];
 * for that full range use next_u64() directly.
 */
template <typename URBG>
inline uint64_t uniform_int(URBG& g, uint64_t lo, uint64_t hi) noexcept {
  if (lo >= hi) return lo;
  const uint64_t span = hi - lo; /* exclusive bound */
  return lo + bounded(g, span + 1);
}

/* Unbiased double in [0, 1) from the top 53 bits (2^53 equally spaced). */
template <typename URBG>
inline double uniform01(URBG& g) noexcept {
  return static_cast<double>(g() >> 11) * (1.0 / 9007199254740992.0); /* 0x1.0p-53 */
}

/* Unbiased float in [0, 1) from the top 24 bits (single-precision). */
template <typename URBG>
inline float uniform01f(URBG& g) noexcept {
  return static_cast<float>(g() >> 40) * (1.0f / 16777216.0f); /* 0x1.0p-24 */
}

/* Unbiased double in [lo, hi). Requires lo < hi (lo == hi returns lo). */
template <typename URBG>
inline double uniform_real(URBG& g, double lo, double hi) noexcept {
  if (lo >= hi) return lo;
  return lo + uniform01(g) * (hi - lo);
}

/* True/false with p probability of true (p clamped to [0, 1]). */
template <typename URBG>
inline bool bernoulli(URBG& g, double p) noexcept {
  if (p <= 0.0) return false;
  if (p >= 1.0) return true;
  return uniform01(g) < p;
}

} /* namespace trng */

#endif /* TRNG_UNIFORM_HPP_ */
