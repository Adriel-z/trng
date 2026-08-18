/*
 * generator.cpp - per-thread generator facade + thread-local default.
 *
 * trng - True Random Number Generator library
 * SPDX-License-Identifier: MIT
 */

#include "trng/generator.hpp"

#include "trng/uniform.hpp"

namespace trng {

generator::generator() noexcept
    : source_(make_default_entropy()), engine_(*source_) {}

generator::generator(std::unique_ptr<entropy_source> source) noexcept
    : source_(std::move(source)), engine_(*source_) {
  /* A null source would crash the engine; fall back to the default. */
  if (!source_) {
    source_ = make_default_entropy();
    engine_ = engine(*source_);
  }
}

generator::~generator() noexcept = default;

generator::generator(generator&& other) noexcept = default;
generator& generator::operator=(generator&& other) noexcept = default;

status generator::fill(void* out, size_t n) noexcept {
  return engine_.generate(out, n);
}

status generator::reseed() noexcept { return engine_.reseed(); }

uint64_t generator::next_u64() noexcept {
  uint64_t v = 0;
  /* The engine never fails after a successful seed; on the astronomically
   * unlikely entropy failure we return 0 rather than throwing. */
  (void)engine_.generate(&v, sizeof(v));
  return v;
}

uint32_t generator::next_u32() noexcept {
  uint32_t v = 0;
  (void)engine_.generate(&v, sizeof(v));
  return v;
}

status generator::next_bounded(uint64_t bound, uint64_t* out) noexcept {
  if (out == nullptr) return status::invalid_argument;
  if (bound == 0) return status::invalid_argument;
  *out = bounded(*this, bound);
  return status::ok;
}

status generator::next_uniform(double* out) noexcept {
  if (out == nullptr) return status::invalid_argument;
  *out = uniform01(*this);
  return status::ok;
}

const char* generator::entropy_source_name() const noexcept {
  return engine_.entropy_source_name();
}

bool generator::uses_rdrand() const noexcept {
  const auto* c = dynamic_cast<const composite_entropy*>(source_.get());
  return c != nullptr && c->uses_rdrand();
}

uint64_t generator::total_bytes_generated() const noexcept {
  return engine_.total_bytes_generated();
}

uint64_t generator::reseed_count() const noexcept {
  return engine_.reseed_count();
}

/* ---- Thread-local default generator ---------------------------------- */

namespace {

/* Deferred construction: thread_local object with lazy init via a
 * function-local static in thread_generator() would re-enter during
 * destruction; instead we use a plain thread_local unique_ptr. */
thread_local std::unique_ptr<generator> tls_generator;

} /* anonymous namespace */

generator& thread_generator() noexcept {
  if (!tls_generator) {
    tls_generator.reset(new (std::nothrow) generator());
    if (!tls_generator) {
      /* new(std::nothrow) failing is unrecoverable; provide a static
       * emergency generator so we never crash the caller. */
      static generator fallback;
      return fallback;
    }
  }
  return *tls_generator;
}

void discard_thread_generator() noexcept { tls_generator.reset(); }

} /* namespace trng */
