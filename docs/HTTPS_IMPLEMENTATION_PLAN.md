# HTTPS implementation: status and remaining validation

## What is now implemented

The kernel/browser code now has an HTTPS transport path in addition to plain HTTP. It uses the lwIP `altcp_tls` mbedTLS backend with **mbedTLS 2.28.9**, pinned to commit `5e146adef63b326b04282252639bebc2730939c6` in `Makefile` and fetched by `make deps`. The Mbed TLS license is copied to `docs/MBEDTLS-COPYING`.

Security gates in the current implementation:

- HTTPS selects port 443 by default and remains TLS; it never retries the same request as plaintext.
- The client requests **TLS 1.2 only** with an explicit ECDHE + AES-GCM cipher-suite list.
- lwIP's TLS client auth mode is `MBEDTLS_SSL_VERIFY_REQUIRED`.
- The TLS session hostname is set before connecting, enabling SNI and mbedTLS hostname verification. HTTPS IP literals and IPv6 are rejected rather than weakening identity checks.
- The bundled trust anchors are **ISRG Root X1 and Root X2**, in `assets/certs/` and embedded for the client. This supports only chains terminating at those roots; it is not a general CA store. X1 expires 2035-06-04 and X2 expires 2040-09-17.
- mbedTLS entropy uses the CPU RDRAND instruction only. If CPUID says it is unavailable or the instruction repeatedly fails, TLS setup fails closed; there is no RDTSC/fixed-seed fallback.
- RTC dates are validated before HTTPS is allowed. The RTC is treated as UTC for certificate validity. Invalid/untrusted RTC readings are still available to the desktop as a fallback clock, but not to TLS.
- mbedTLS heap allocations use the kernel pool, and the RTC-derived calendar time advances across midnight for certificate checks.

The browser can consequently request an HTTPS text page or its first eligible absolute HTTP(S) PNG through the same HTTP parser. It remains a narrow preview rather than a modern browser.

## Build and runtime status

- A clean `make clean && make -j2 elf` passed after adding mbedTLS and the TLS backend. The output still has warnings in vendored LVGL/lwIP code; there were no TLS compile/link errors.
- `git diff --check` passed at the last check.
- **Runtime HTTPS is not yet verified.** `qemu-system-x86_64` is not installed in the environment, so the current kernel's lwIP/altcp TLS path, GUI request, successful certificate validation, and rejection behavior have not been exercised end-to-end. A DHCP lease alone would not prove any of those.

## Remaining acceptance work (required before calling HTTPS validated)

1. Run the kernel under QEMU with an e1000 user-mode or bridged network backend and a CPU model exposing RDRAND. Confirm the RTC date is valid and the DNS/network route works.
2. Load known HTTPS endpoints whose served chains terminate at ISRG Root X1 and Root X2, and confirm the TLS callback completes before the HTTP GET is sent.
3. Confirm a wrong-host certificate, an untrusted root, and an expired certificate all fail with no plaintext retry. Check serial diagnostics include certificate verification flags.
4. Confirm plain HTTP still works and request cancellation releases the TLS PCB/session buffers.
5. Add a broader maintained CA bundle and a trust-store update procedure before presenting this as general-purpose Internet HTTPS. The current root-only store intentionally rejects most otherwise-valid HTTPS sites.

Until those runtime checks pass, describe the code as **HTTPS implemented, runtime unverified, and limited to ISRG Root X1/X2 chains**, not as broadly working web access.
