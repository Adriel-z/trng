/*
 * engine.cpp - ChaCha20 DRBG engine.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include "trng/engine.hpp"

#include <cstring>

#include "trng/wipe.hpp"

namespace trng {

engine::engine(entropy_source& source) noexcept
    : source_(source),
      bytes_since_reseed_(0),
      total_bytes_(0),
      reseed_count_(0),
      seeded_(false) {
  /* State (including the ChaCha key) starts zeroed; the constructor
   * performs the first seeding lazily on the first generate() call so
   * that cheap generator construction never blocks on entropy. */
}

engine::~engine() noexcept {
  chacha_.zeroize();
  seeded_ = false;
}

engine::engine(engine&& other) noexcept
    : source_(other.source_),
      chacha_(std::move(other.chacha_)),
      bytes_since_reseed_(other.bytes_since_reseed_),
      total_bytes_(other.total_bytes_),
      reseed_count_(other.reseed_count_),
      seeded_(other.seeded_) {
  other.bytes_since_reseed_ = 0;
  other.total_bytes_ = 0;
  other.reseed_count_ = 0;
  other.seeded_ = false;
}

engine& engine::operator=(engine&& other) noexcept {
  if (this != &other) {
    chacha_.zeroize();
    source_ = other.source_;
    chacha_ = std::move(other.chacha_);
    bytes_since_reseed_ = other.bytes_since_reseed_;
    total_bytes_ = other.total_bytes_;
    reseed_count_ = other.reseed_count_;
    seeded_ = other.seeded_;
    other.bytes_since_reseed_ = 0;
    other.total_bytes_ = 0;
    other.reseed_count_ = 0;
    other.seeded_ = false;
  }
  return *this;
}

status engine::seed_from_source() noexcept {
  /* One 44-byte read = key (32 B) + nonce (12 B). The entropy source
   * (composite) already mixes RDRAND when available. */
  uint8_t seed[kSeedBytes];
  status s = source_.fill(seed, sizeof(seed));
  if (failed(s)) {
    secure_wipe(seed, sizeof(seed));
    return s;
  }
  chacha_.reseed(seed);
  secure_wipe(seed, sizeof(seed));
  bytes_since_reseed_ = 0;
  seeded_ = true;
  return status::ok;
}

status engine::reseed() noexcept {
  status s = seed_from_source();
  if (succeeded(s)) ++reseed_count_;
  return s;
}

status engine::generate(void* out, size_t n) noexcept {
  if (out == nullptr && n > 0) return status::invalid_argument;
  if (n == 0) return status::ok;

  /* First use: seed now. */
  if (!seeded_) {
    status s = seed_from_source();
    if (failed(s)) return s;
    ++reseed_count_;
  }

  /* Auto-reseed: keep the per-seed output budget bounded (backward
   * secrecy) and never let the 32-bit block counter approach wrap. */
  const uint64_t blocks_needed = (n + chacha20::kBlockBytes - 1) / chacha20::kBlockBytes;
  if (bytes_since_reseed_ >= kMaxBytesBetweenReseeds ||
      static_cast<uint64_t>(chacha_.counter()) >= chacha20::kMaxBlocks - blocks_needed) {
    status s = seed_from_source();
    if (failed(s)) return s;
    ++reseed_count_;
  }

  if (!chacha_.generate(static_cast<uint8_t*>(out), n)) {
    return status::internal; /* counter wrap should have been avoided above */
  }

  bytes_since_reseed_ += n;
  total_bytes_ += n;
  return status::ok;
}

const char* engine::entropy_source_name() const noexcept {
  return source_.name();
}

} /* namespace trng */
