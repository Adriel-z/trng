/*
 * test_c_api.c - pure C99 compilation and linkage test for trng.h.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 *
 * Compiled by the C compiler (gcc -std=c99), not g++, to prove the
 * public C header is usable from C.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "trng/trng.h"

int main(void) {
  int failures = 0;

  if (strcmp(trng_version_string(), TRNG_VERSION_STRING) != 0) {
    fprintf(stderr, "FAIL: version string mismatch\n");
    ++failures;
  }

  uint8_t buf[64];
  if (trng_generate(buf, sizeof(buf)) != TRNG_OK) {
    fprintf(stderr, "FAIL: trng_generate\n");
    ++failures;
  }
  uint64_t acc = 0;
  for (size_t i = 0; i < sizeof(buf); ++i) acc |= buf[i];
  if (acc == 0) {
    fprintf(stderr, "FAIL: all-zero output\n");
    ++failures;
  }

  uint64_t v = 0;
  if (trng_rand_bounded(1000, &v) != TRNG_OK || v >= 1000) {
    fprintf(stderr, "FAIL: trng_rand_bounded\n");
    ++failures;
  }

  double d = -1.0;
  if (trng_rand_uniform(&d) != TRNG_OK || d < 0.0 || d >= 1.0) {
    fprintf(stderr, "FAIL: trng_rand_uniform\n");
    ++failures;
  }

  if (trng_self_test() != TRNG_OK) {
    fprintf(stderr, "FAIL: trng_self_test\n");
    ++failures;
  }

  if (trng_generate(NULL, 16) != TRNG_ERR_INVALID_ARGUMENT) {
    fprintf(stderr, "FAIL: NULL argument handling\n");
    ++failures;
  }

  memset(buf, 0xAB, sizeof(buf));
  if (trng_secure_wipe(buf, sizeof(buf)) != TRNG_OK) {
    fprintf(stderr, "FAIL: trng_secure_wipe\n");
    ++failures;
  }
  for (size_t i = 0; i < sizeof(buf); ++i) {
    if (buf[i] != 0) {
      fprintf(stderr, "FAIL: wipe left residue\n");
      ++failures;
      break;
    }
  }

  printf("test_c_api: %s (%d failures)\n",
         failures == 0 ? "PASS" : "FAIL", failures);
  return failures == 0 ? 0 : 1;
}
