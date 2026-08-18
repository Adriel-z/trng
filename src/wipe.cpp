/*
 * wipe.cpp - secure memory zeroization.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include "trng/wipe.hpp"

#include <cstdint>

namespace trng {

void secure_wipe(void* buf, size_t n) noexcept {
  if (buf == nullptr || n == 0) return;
  volatile uint8_t* p = static_cast<volatile uint8_t*>(buf);
  while (n-- > 0) {
    *p++ = 0;
  }
  /* Compiler barrier: the stores above must not be reordered or elided. */
#if defined(__GNUC__) || defined(__clang__)
  __asm__ __volatile__("" ::: "memory");
#else
  /* Portable fallback: read back the volatile pointer (side-effect). */
  (void)*p;
#endif
}

} /* namespace trng */
