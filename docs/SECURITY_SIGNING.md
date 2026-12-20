# Package signing (security C1) — fail-closed Dec 20, 2026

Key: Vision OS Packages <packages@openhorizonlab.org>
Fingerprint: 756C1E5EE276672E7F7893DCB25CA2FA0C531761
Public key ships in glass-keyring (/usr/share/pacman/keyrings/visionos.*,
populated by alpm hook + pacman-init). Private key: GitHub Actions
secret VISIONOS_SIGNING_KEY only; never commit it.

packages.yml: build (repo code, no key) -> sign (no checkout/repo
code, holds key, signs every package + repo database) -> publish
(write token, no repo code) -> deploy Pages.

State: secret set Dec 20, 2026, but the first fail-closed run
(Packages 397) failed in the sign job (exit 2, not the absent-
secret exit 1): the stored secret value does not import/sign as
the key above, so it must be re-pasted in full. Nothing published;
the last unsigned generation stays live and v0.2.2 installs keep
updating under Optional. The sign job is fail-closed in
code: a missing secret fails the publish, so no unsigned
generation can ever ship again. No repo variable is needed.

Clients: [visionos] SigLevel = Optional in profile/pacman.conf,
profile/airootfs/etc/pacman.conf, installer safety.h and README
UNTIL a signed generation is verified live (.sig on Pages +
pacman verify). Required before that locks fresh/live installs
out (live gen 391 unsigned, .sig 404, verified Dec 20, 2026).
glass-keyring scriptlet flips to Required TrustedOnly only when
the sync db carries %PGPSIG%; installer rewrites any live
Required [visionos] line to Optional for the target.

v0.2.2 transition (installed systems keep updating): v0.2.2
shipped [visionos] SigLevel = Optional AND glass-keyring with the
trusted fingerprint, so the first signed generation verifies
under Optional (present signatures are checked). That update
carries glass-keyring, whose install scriptlet populates the
keyring and, only if the sync db carries %PGPSIG%, rewrites the
[visionos] SigLevel to Required TrustedOnly. From then on every generation is signed (fail-closed
above), so Required can never strand a v0.2.2 install. Store
pacman --noconfirm never auto-imports keys: the Vision key is
already trusted via glass-keyring, so no import prompt occurs;
an unknown key under TrustedOnly fails instead of importing.
