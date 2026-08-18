/*
 * trng/version.h
 *
 * trng - True Random Number Generator library
 *
 * Version macros for the trng library. This header is C and C++ compatible
 * and is included by both the public C API (trng.h) and the C++ API.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef TRNG_VERSION_H_
#define TRNG_VERSION_H_

#define TRNG_VERSION_MAJOR 1
#define TRNG_VERSION_MINOR 0
#define TRNG_VERSION_PATCH 0

/* Helper to stringify a macro value (double expansion). */
#define TRNG_VERSION_STRINGIFY_IMPL(x) #x
#define TRNG_VERSION_STRINGIFY(x) TRNG_VERSION_STRINGIFY_IMPL(x)

/* Full semantic version as a string, e.g. "1.0.0". */
#define TRNG_VERSION_STRING \
  TRNG_VERSION_STRINGIFY(TRNG_VERSION_MAJOR) "." \
  TRNG_VERSION_STRINGIFY(TRNG_VERSION_MINOR) "." \
  TRNG_VERSION_STRINGIFY(TRNG_VERSION_PATCH)

/* ABI compatibility guard: bump when the public ABI changes. */
#define TRNG_ABI_VERSION 1

#endif /* TRNG_VERSION_H_ */
