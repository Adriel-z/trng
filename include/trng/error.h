/*
 * trng/error.h
 *
 * trng - True Random Number Generator library
 *
 * Error codes shared by the C API (trng.h) and the C++ API.
 * All API functions report failures through these codes instead of
 * exceptions or errno, which keeps the C API exception-free and makes
 * error propagation explicit in C++ as well.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_ERROR_H_
#define TRNG_ERROR_H_

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Error / status codes returned by every trng function.
 *
 * TRNG_OK is the only success value; every other code is a failure.
 * Codes are stable ABI: do not renumber existing entries.
 */
typedef enum trng_error_code {
  TRNG_OK = 0,                      /* Success. */
  TRNG_ERR_INVALID_ARGUMENT = 1,    /* NULL buffer, zero size with NULL, bad flags. */
  TRNG_ERR_ENTROPY_UNAVAILABLE = 2, /* OS entropy source failed or exhausted. */
  TRNG_ERR_RDRAND_UNAVAILABLE = 3,  /* RDRAND requested but not supported/failed. */
  TRNG_ERR_RESOURCE = 4,            /* System resource limit (e.g. file open) hit. */
  TRNG_ERR_INTERNAL = 5,            /* Internal invariant violated (bug). */
  TRNG_ERR_OS = 6                   /* Underlying OS call failed (see last errno). */
} trng_error_code;

/*
 * Human-readable description of a trng error code.
 * Returns a static, thread-safe string; never NULL.
 */
const char* trng_strerror(int code);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
namespace trng {

/* C++ typed mirror of trng_error_code. Values match the C enum exactly. */
enum class status : int {
  ok = TRNG_OK,
  invalid_argument = TRNG_ERR_INVALID_ARGUMENT,
  entropy_unavailable = TRNG_ERR_ENTROPY_UNAVAILABLE,
  rdrand_unavailable = TRNG_ERR_RDRAND_UNAVAILABLE,
  resource = TRNG_ERR_RESOURCE,
  internal = TRNG_ERR_INTERNAL,
  os_error = TRNG_ERR_OS
};

/* Returns true iff s is a success status. */
constexpr bool succeeded(status s) noexcept { return s == status::ok; }

/* Returns true iff s is a failure status. */
constexpr bool failed(status s) noexcept { return s != status::ok; }

/* String description of a status (same strings as trng_strerror). */
const char* status_string(status s) noexcept;

} /* namespace trng */
#endif /* __cplusplus */

#endif /* TRNG_ERROR_H_ */
