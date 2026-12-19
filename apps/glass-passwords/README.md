# glass-passwords — Passwords

Status: **written 2026-12-18 (round-4 batch, apps 20–27 of 57); compile+qmllint(0)+offscreen-smoke verified in the Arch chroot (check-compile.sh logic, targeted at this batch; full-script run still owed); wired into `profile/packages.x86_64` and the `glass-apps` metapackage. ISO not rebuilt in this batch; Arch/VM session test still pending.**

macOS-first: unified toolbar + traffic lights, 13px density, glass chrome
via `glass-ui`, original icon. Scope: a local vault file with a lock screen; encryption is NOT built yet and the UI says so plainly.

Real local data only; nothing seeded or faked. Honest stubs are labelled in the UI where a backend is missing.

Build order: `glass-ui` first, then this package
(`packaging/glass-passwords/PKGBUILD`).

Verification codes: entries can carry a TOTP secret (base32
or a full otpauth://totp/ URL with digits/period/algorithm);
the detail view shows the current code with a per-second
countdown. RFC 4226/6238 core in src/totp.{h,cpp}, verified
by tests/run-totp-test.sh (31/31, RFC Appendix vectors).
The secret is stored in the same plain-JSON vault as the
password — the not-encrypted warning covers it too. HOTP
(counter) URLs are refused, not faked.
