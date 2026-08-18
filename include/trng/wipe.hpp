/*
 * trng/wipe.hpp
 *
 * trng - True Random Number Generator library
 *
 * Secure memory wiping: guaranteed zeroization of sensitive buffers
 * (keys, DRBG state, produced randomness when required).
 *
 * A plain memset(ptr, 0, n) can be optimized away by the compiler when
 * the buffer is never read afterwards; secure_wipe uses a volatile
 * pointer plus a compiler barrier so the store cannot be eliminated.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_WIPE_HPP_
#define TRNG_WIPE_HPP_

#include <cstddef>

namespace trng {

/*
 * Overwrite n bytes at buf with zeros in a way the compiler cannot elide.
 * buf may be NULL only when n == 0 (no-op).
 */
void secure_wipe(void* buf, size_t n) noexcept;

} /* namespace trng */

#endif /* TRNG_WIPE_HPP_ */
