/*
 * error.cpp - error code string descriptions.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include "trng/error.h"

#include <cstddef>

#ifdef __cplusplus
namespace trng {
const char* status_string(status s) noexcept {
  switch (s) {
    case status::ok:
      return "success";
    case status::invalid_argument:
      return "invalid argument (NULL buffer or bad parameter)";
    case status::entropy_unavailable:
      return "entropy source unavailable or failed";
    case status::rdrand_unavailable:
      return "RDRAND unavailable or failed";
    case status::resource:
      return "system resource limit reached";
    case status::internal:
      return "internal invariant violated (bug)";
    case status::os_error:
      return "underlying OS call failed";
  }
  return "unknown error code";
}
} /* namespace trng */
#endif /* __cplusplus */

extern "C" const char* trng_strerror(int code) {
  return trng::status_string(static_cast<trng::status>(code));
}
