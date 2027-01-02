# Security Policy

## Supported Versions

| Version | Supported |
| :--- | :--- |
| `1.0.x` (`main`) | Yes |

## Reporting a Vulnerability

Please **do not** open a public GitHub issue for suspected security vulnerabilities (including parser memory safety, cryptographic flaws, SYN-cookie/protocol bypasses, or kernel-bypass privilege bugs).

Instead, report vulnerabilities directly by email to:

- **Contact:** [kbartadev@gmail.com](mailto:kbartadev@gmail.com)

Include:
1. Affected header(s) or component(s) and commit/tag (`v1.0.1`).
2. Minimal proof-of-concept input or reproduction steps.
3. Impact assessment (memory corruption, DoS, authentication/tag forgery, etc.).

## Security Hardening & Verification

See [`docs/SECURITY_HARDENING.md`](./docs/SECURITY_HARDENING.md) for the security architecture and hardening controls. All releases are continuously verified under AddressSanitizer, UndefinedBehaviorSanitizer, and ThreadSanitizer across `tests/core/verify_hot_path.cpp`, `tests/hft/verify_hft_stack.cpp`, and `tests/net/verify_net_exploits.cpp`.
