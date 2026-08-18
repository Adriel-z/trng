/*
 * trng/generator.hpp
 *
 * trng - True Random Number Generator library
 *
 * High-level per-thread generator facade.
 *
 * Concurrency model (industry standard, lock-free by construction):
 *   - Every thread gets its own generator (thread_local storage).
 *   - The hot path (ChaCha20 keystream + Lemire sampling) touches only
 *     thread-local state, so there are NO locks, NO atomics and NO
 *     false sharing on the generation path — throughput scales linearly
 *     with cores (see trng-bench --threads).
 *   - The OS entropy source is only touched during (re)seeding, and
 *     getrandom(2) itself is thread-safe in the kernel.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_GENERATOR_HPP_
#define TRNG_GENERATOR_HPP_

#include <cstddef>
#include <cstdint>
#include <memory>

#include "trng/engine.hpp"
#include "trng/entropy.hpp"
#include "trng/error.h"

namespace trng {

class generator {
 public:
  /* Create with the default entropy source (OS + RDRAND mixing). */
  generator() noexcept;

  /* Create with a caller-supplied entropy source (extension point). */
  explicit generator(std::unique_ptr<entropy_source> source) noexcept;

  ~generator() noexcept;

  generator(const generator&) = delete;
  generator& operator=(const generator&) = delete;

  generator(generator&& other) noexcept;
  generator& operator=(generator&& other) noexcept;

  /* Fill out with n bytes of CSPRNG output. */
  status fill(void* out, size_t n) noexcept;

  /* Force a reseed from the entropy source. */
  status reseed() noexcept;

  /* Next 64-bit random value (full 2^64 range). Never fails. */
  uint64_t next_u64() noexcept;

  /* Next 32-bit random value. */
  uint32_t next_u32() noexcept;

  /* URBG interface (uniform.hpp templates): full-width random value. */
  uint64_t operator()() noexcept { return next_u64(); }

  /* URBG interface: skip n values cheaply (batch discard). */
  void discard(uint64_t n) noexcept {
    /* Generating n*8 bytes is wasteful; engine reseed logic keeps the
     * per-seed budget in check. Batch in 64 KiB chunks. */
    constexpr uint64_t kChunk = 8192; /* 64 KiB */
    uint8_t scratch[kChunk];
    uint64_t remaining = n;
    while (remaining > 0) {
      const uint64_t take = (remaining < kChunk) ? remaining : kChunk;
      (void)engine_.generate(scratch, static_cast<size_t>(take));
      remaining -= take;
    }
  }

  /*
   * Unbiased uniform integer in [0, bound). Returns invalid_argument for
   * bound == 0. Uses Lemire's multiply-shift rejection sampling (2019),
   * the current industry-standard fast unbiased technique.
   */
  status next_bounded(uint64_t bound, uint64_t* out) noexcept;

  /* Unbiased double in [0, 1) from 53 random bits. */
  status next_uniform(double* out) noexcept;

  /* Name of the entropy source in use. */
  const char* entropy_source_name() const noexcept;

  /* True iff RDRAND mixing is active for this generator. */
  bool uses_rdrand() const noexcept;

  /* Engine statistics (see engine). */
  uint64_t total_bytes_generated() const noexcept;
  uint64_t reseed_count() const noexcept;

 private:
  std::unique_ptr<entropy_source> source_;
  engine engine_;
};

/*
 * The process-wide thread-local default generator. Created lazily on
 * first use with the default entropy source; destroyed at thread exit.
 *
 * This is what the free functions in trng/random.hpp use. It is the
 * recommended way to get randomness in hot code: zero setup cost, no
 * locks, per-thread state.
 */
generator& thread_generator() noexcept;

/* Explicitly destroy the calling thread's generator (frees entropy
 * source resources; next use recreates it). Mostly useful in tests. */
void discard_thread_generator() noexcept;

} /* namespace trng */

#endif /* TRNG_GENERATOR_HPP_ */
