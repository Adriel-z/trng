/*
 * chacha20.cpp - ChaCha20 keystream core (RFC 8439).
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include "trng/chacha20.hpp"

#include <cstring>

namespace trng {

namespace {

/* Rotate left by n bits (0 <= n < 32). */
inline uint32_t rotl32(uint32_t v, unsigned n) noexcept {
  return (v << n) | (v >> (32u - n));
}

/* ChaCha quarter round on four state words. */
inline void quarter_round(uint32_t& a, uint32_t& b, uint32_t& c,
                          uint32_t& d) noexcept {
  a += b; d ^= a; d = rotl32(d, 16);
  c += d; b ^= c; b = rotl32(b, 12);
  a += b; d ^= a; d = rotl32(d, 8);
  c += d; b ^= c; b = rotl32(b, 7);
}

/* "expand 32-byte k" constants, little-endian words. */
constexpr uint32_t kConst[4] = {0x61707865u, 0x3320646eu, 0x79622d32u,
                                0x6b206574u};

/* RFC 8439 test vector (Section 2.3.2). */
constexpr uint8_t kTestKey[chacha20::kKeyBytes] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
    0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
    0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f};
/* RFC 8439 test vector (Section 2.3.2): nonce = 00 00 00 09 00 00 00 4a 00 00 00 00. */
constexpr uint8_t kTestNonce[chacha20::kNonceBytes] = {
    0x00, 0x00, 0x00, 0x09, 0x00, 0x00, 0x00, 0x4a,
    0x00, 0x00, 0x00, 0x00};
constexpr uint32_t kTestCounter = 1;
/* Expected first keystream block (RFC 8439, counter = 1). */
constexpr uint8_t kTestBlock[chacha20::kBlockBytes] = {
    0x10, 0xf1, 0xe7, 0xe4, 0xd1, 0x3b, 0x59, 0x15, 0x50, 0x0f, 0xdd,
    0x1f, 0xa3, 0x20, 0x71, 0xc4, 0xc7, 0xd1, 0xf4, 0xc7, 0x33, 0xc0,
    0x68, 0x03, 0x04, 0x22, 0xaa, 0x9a, 0xc3, 0xd4, 0x6c, 0x4e, 0xd2,
    0x82, 0x64, 0x46, 0x07, 0x9f, 0xaa, 0x09, 0x14, 0xc2, 0xd7, 0x05,
    0xd9, 0x8b, 0x02, 0xa2, 0xb5, 0x12, 0x9c, 0xd1, 0xde, 0x16, 0x4e,
    0xb9, 0xcb, 0xd0, 0x83, 0xe8, 0xa2, 0x50, 0x3c, 0x4e};

} /* anonymous namespace */

chacha20::chacha20(chacha20&& other) noexcept {
  std::memcpy(state_, other.state_, sizeof(state_));
  other.zeroize();
}

chacha20& chacha20::operator=(chacha20&& other) noexcept {
  if (this != &other) {
    std::memcpy(state_, other.state_, sizeof(state_));
    other.zeroize();
  }
  return *this;
}

chacha20::~chacha20() noexcept { zeroize(); }

void chacha20::set_key(const uint8_t key[kKeyBytes]) noexcept {
  state_[0] = kConst[0];
  state_[1] = kConst[1];
  state_[2] = kConst[2];
  state_[3] = kConst[3];
  for (size_t i = 0; i < 8; ++i) {
    uint32_t w;
    std::memcpy(&w, key + 4 * i, sizeof(w));
    state_[4 + i] = w;
  }
}

void chacha20::set_nonce(const uint8_t nonce[kNonceBytes]) noexcept {
  for (size_t i = 0; i < 3; ++i) {
    uint32_t w;
    std::memcpy(&w, nonce + 4 * i, sizeof(w));
    state_[13 + i] = w;
  }
}

void chacha20::set_counter(uint32_t counter) noexcept { state_[12] = counter; }

void chacha20::chacha_core(uint32_t out[kStateWords]) const noexcept {
  std::memcpy(out, state_, sizeof(state_));

  /* 20 rounds = 10 double rounds. Unrolled two rounds per iteration. */
  for (int i = 0; i < 10; ++i) {
    /* Column round. */
    quarter_round(out[0], out[4], out[8], out[12]);
    quarter_round(out[1], out[5], out[9], out[13]);
    quarter_round(out[2], out[6], out[10], out[14]);
    quarter_round(out[3], out[7], out[11], out[15]);
    /* Diagonal round. */
    quarter_round(out[0], out[5], out[10], out[15]);
    quarter_round(out[1], out[6], out[11], out[12]);
    quarter_round(out[2], out[7], out[8], out[13]);
    quarter_round(out[3], out[4], out[9], out[14]);
  }

  for (size_t i = 0; i < kStateWords; ++i) {
    out[i] += state_[i];
  }
}

bool chacha20::generate_block(uint8_t out[kBlockBytes]) noexcept {
  /* The block counter is 32-bit; a block is only producible while
   * counter < 0xFFFFFFFF (the increment must stay representable). */
  if (state_[12] == UINT32_MAX) return false;

  uint32_t block[kStateWords];
  chacha_core(block);

  uint8_t* p = out;
  for (size_t i = 0; i < kStateWords; ++i) {
    std::memcpy(p + 4 * i, &block[i], sizeof(block[i]));
  }
  ++state_[12]; /* advance block counter */
  return true;
}

bool chacha20::generate(uint8_t* out, size_t len) noexcept {
  if (len == 0) return true;
  if (out == nullptr) return false;

  /* Guard against counter wrap: number of blocks needed must fit. */
  const uint64_t blocks_needed = (len + kBlockBytes - 1) / kBlockBytes;
  if (static_cast<uint64_t>(state_[12]) + blocks_needed > kMaxBlocks) {
    return false;
  }

  uint8_t block[kBlockBytes];
  size_t pos = 0;
  while (pos < len) {
    if (!generate_block(block)) return false;
    const size_t take = (len - pos < kBlockBytes) ? (len - pos) : kBlockBytes;
    std::memcpy(out + pos, block, take);
    pos += take;
  }
  return true;
}

void chacha20::reseed(const uint8_t seed[44]) noexcept {
  set_key(seed);
  set_nonce(seed + 32);
  set_counter(0);
}

void chacha20::zeroize() noexcept {
  std::memset(state_, 0, sizeof(state_));
}

bool chacha20::self_test() noexcept {
  chacha20 c;
  c.set_key(kTestKey);
  c.set_nonce(kTestNonce);
  c.set_counter(kTestCounter);

  uint8_t block[kBlockBytes];
  if (!c.generate_block(block)) return false;
  if (std::memcmp(block, kTestBlock, sizeof(block)) != 0) return false;

  /* Counter must have advanced to 2 after one block. */
  if (c.counter() != kTestCounter + 1) return false;

  /* Second block must differ from the first (no degenerate state). */
  uint8_t block2[kBlockBytes];
  if (!c.generate_block(block2)) return false;
  if (std::memcmp(block, block2, sizeof(block)) == 0) return false;

  return true;
}

} /* namespace trng */
