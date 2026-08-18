/*
 * trng/chacha20.hpp
 *
 * trng - True Random Number Generator library
 *
 * ChaCha20 keystream generator, implemented to RFC 8439 ("ChaCha20 and
 * Poly1305 for IETF Protocols", December 2018).
 *
 * This is the cryptographic core of the trng DRBG. The Linux kernel
 * itself uses a ChaCha20-based CSPRNG for /dev/urandom and getrandom(2);
 * reusing the same primitive in user space is an industry-standard
 * design (also used by OpenSSL's default DRBG and the Rust rand crate).
 *
 * Properties:
 *  - 256-bit key, 96-bit nonce, 32-bit block counter (RFC 8439 layout).
 *  - Branch-free, constant-time core (no secret-dependent branches).
 *  - Keystream-only API: callers never see or touch the key after seeding.
 *
 * Thread safety: a chacha20 instance is NOT thread-safe; give each
 * thread its own instance (see trng::generator / trng::thread_generator).
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_CHACHA20_HPP_
#define TRNG_CHACHA20_HPP_

#include <cstddef>
#include <cstdint>

namespace trng {

class chacha20 {
 public:
  /* RFC 8439 parameters. */
  static constexpr size_t kKeyBytes = 32;     /* 256-bit key. */
  static constexpr size_t kNonceBytes = 12;   /* 96-bit nonce. */
  static constexpr size_t kBlockBytes = 64;   /* One 64-byte keystream block. */
  static constexpr size_t kStateWords = 16;   /* ChaCha state words. */
  static constexpr size_t kRounds = 20;       /* 20 rounds (10 double rounds). */

  /* Maximum blocks before the 32-bit counter wraps (256 GiB per (key,nonce)). */
  static constexpr uint64_t kMaxBlocks = (uint64_t{1} << 32);

  chacha20() noexcept = default;

  /* Copying would duplicate key material; forbid it. */
  chacha20(const chacha20&) = delete;
  chacha20& operator=(const chacha20&) = delete;

  /* Move steals state; the moved-from object is left zeroized. */
  chacha20(chacha20&& other) noexcept;
  chacha20& operator=(chacha20&& other) noexcept;

  ~chacha20() noexcept;

  /* Set the 256-bit key. Does not touch nonce or counter. */
  void set_key(const uint8_t key[kKeyBytes]) noexcept;

  /* Set the 96-bit nonce. Does not touch key or counter. */
  void set_nonce(const uint8_t nonce[kNonceBytes]) noexcept;

  /* Set the 32-bit block counter (RFC 8439 word 12). */
  void set_counter(uint32_t counter) noexcept;

  /* Current 32-bit block counter. */
  uint32_t counter() const noexcept { return state_[12]; }

  /*
   * Generate one 64-byte keystream block into out and advance the counter.
   * Fails silently if the counter would wrap; callers must reseed first.
   * Returns false if the counter is already at kMaxBlocks.
   */
  bool generate_block(uint8_t out[kBlockBytes]) noexcept;

  /*
   * Generate len bytes of keystream into out (any len; block-aligned
   * internally). Returns false if the counter would wrap mid-way.
   */
  bool generate(uint8_t* out, size_t len) noexcept;

  /*
   * Deterministic reseed: derive key (32 B) + nonce (12 B) from a 44-byte
   * seed and reset the counter to zero. Used by the DRBG engine.
   */
  void reseed(const uint8_t seed[44]) noexcept;

  /* Overwrite all internal state. Call before destruction when possible. */
  void zeroize() noexcept;

  /* Returns true iff the RFC 8439 test vector passes (self-test). */
  static bool self_test() noexcept;

 private:
  /* Run the 20-round core on a copy of the state; state_ is left intact. */
  void chacha_core(uint32_t out[kStateWords]) const noexcept;

  uint32_t state_[kStateWords]; /* constants | key(8) | counter | nonce(3) */
};

} /* namespace trng */

#endif /* TRNG_CHACHA20_HPP_ */
