/*
 * trng/trng.h
 *
 * trng - True Random Number Generator library
 *
 * Public C API. C89/C99/C11 compatible; also usable from C++.
 *
 * Concurrency: every function is thread-safe. State is kept in
 * thread-local storage, so concurrent calls from different threads
 * never contend (lock-free hot path).
 *
 * Error handling: every function returns a trng_error_code
 * (TRNG_OK == 0 on success). There are no exceptions across this
 * boundary. See trng_strerror() for descriptions.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_TRNG_H_
#define TRNG_TRNG_H_

#include <stddef.h>
#include <stdint.h>

#include "trng/error.h"
#include "trng/version.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Version ---------------------------------------------------------- */

/* Semantic version string, e.g. "1.0.0". Static storage, never NULL. */
const char* trng_version_string(void);

/* ---- Generation ------------------------------------------------------- */

/*
 * Fill buf with n bytes of cryptographically secure random output from
 * the calling thread's CSPRNG. Thread-safe.
 * Returns TRNG_ERR_INVALID_ARGUMENT if buf == NULL && n > 0.
 */
int trng_generate(void* buf, size_t n);

/* One 64-bit random value (full 2^64 range). out must be non-NULL. */
int trng_rand_u64(uint64_t* out);

/*
 * Unbiased random integer in [0, bound). bound == 0 is an error
 * (TRNG_ERR_INVALID_ARGUMENT). Uses Lemire's rejection sampling.
 */
int trng_rand_bounded(uint64_t bound, uint64_t* out);

/* Unbiased double in [0, 1) from 53 random bits. out must be non-NULL. */
int trng_rand_uniform(double* out);

/* Fill arr with n unbiased doubles in [0, 1). */
int trng_fill_uniform_double(double* arr, size_t n);

/* Fill arr with n unbiased floats in [0, 1). */
int trng_fill_uniform_float(float* arr, size_t n);

/*
 * Force an immediate reseed of the calling thread's generator from the
 * OS entropy source (with RDRAND mixing when available).
 */
int trng_reseed(void);

/* ---- Entropy & diagnostics -------------------------------------------- */

/*
 * Fill buf with n bytes taken DIRECTLY from the OS entropy source
 * (bypassing the user-space DRBG). Slower than trng_generate for bulk
 * data, but useful for seeding external RNGs or key material.
 */
int trng_system_entropy(void* buf, size_t n);

/* True iff the calling CPU supports the RDRAND instruction. */
int trng_rdrand_supported(void);

/* True iff RDRAND mixing is active for the calling thread's generator. */
int trng_rdrand_active(void);

/*
 * Run the built-in self-tests:
 *   - RFC 8439 ChaCha20 test vector
 *   - DRBG round-trip sanity (generate + reseed + generate)
 * Returns TRNG_OK iff everything passes.
 */
int trng_self_test(void);

/* Per-thread statistics (see trng::engine). */
uint64_t trng_total_bytes_generated(void);
uint64_t trng_reseed_count(void);

/* ---- Security helpers ------------------------------------------------- */

/*
 * Securely zero n bytes at buf (cannot be optimized away).
 * buf may be NULL only when n == 0.
 */
int trng_secure_wipe(void* buf, size_t n);

#ifdef __cplusplus
}
#endif

#endif /* TRNG_TRNG_H_ */
