# Security Policy

## Supported Versions

| Version | Supported          |
| ------- | ------------------ |
| 1.0.x   | :white_check_mark: |

## Reporting a Vulnerability

This project is maintained by a single maintainer. Please report
vulnerabilities privately by opening a GitHub issue with the
"security" label, or by direct e-mail if you have the maintainer's
contact. Do **not** open a public issue for security problems that
could be exploited before a fix ships.

Please include:

- affected version(s),
- a minimal reproducer,
- the impact you observed (information disclosure, predictability,
  crash, ...).

You should receive an acknowledgment within 3 business days.

## Security properties of trng (v1.0.0)

- **Entropy chain**: hardware/OS entropy -> kernel CSPRNG
  (`getrandom(2)`) -> user-space ChaCha20 DRBG (RFC 8439). RDRAND is
  XOR-mixed for defense-in-depth, never used as the sole seed.
- **Forward secrecy**: ChaCha20 keystream does not reveal the key or
  past/future output.
- **Backward secrecy**: automatic reseed from the OS entropy source
  every 1 MiB of output.
- **Concurrency**: per-thread generators; no shared secret state on the
  hot path (no locks to exploit, no cross-thread state leaks by design).
- **Zeroization**: key material is wiped on reseed and destruction
  (`trng::secure_wipe`).
- **Known limits (by design)**:
  - A single `trng::engine`/generator is not thread-safe; use the
    thread-local API (`trng_generate`, `trng::thread_generator`) for
    concurrent use.
  - After `fork()`, call `trng_reseed()` (or `generator::reseed()`) in
    the child before generating.
  - Statistical tests (`trng-stats`) are necessary, not sufficient,
    checks; they do not certify randomness.
