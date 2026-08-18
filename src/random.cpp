/*
 * random.cpp - C++ convenience API (free functions).
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include "trng/random.hpp"

#include <vector>

namespace trng {

status random_bytes(void* out, size_t n) noexcept {
  return thread_generator().fill(out, n);
}

std::vector<uint8_t> random_vector(size_t n) {
  std::vector<uint8_t> v(n);
  (void)thread_generator().fill(v.data(), v.size());
  return v;
}

status fill_uniform_double(double* arr, size_t n) noexcept {
  if (arr == nullptr && n > 0) return status::invalid_argument;
  generator& g = thread_generator();
  for (size_t i = 0; i < n; ++i) {
    (void)g.next_uniform(&arr[i]);
  }
  return status::ok;
}

status fill_uniform_float(float* arr, size_t n) noexcept {
  if (arr == nullptr && n > 0) return status::invalid_argument;
  generator& g = thread_generator();
  for (size_t i = 0; i < n; ++i) {
    arr[i] = uniform01f(g);
  }
  return status::ok;
}

} /* namespace trng */
