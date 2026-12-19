# Package signing (security C1)

Key: Vision OS Packages <packages@openhorizonlab.org>
Fingerprint: 756C1E5EE276672E7F7893DCB25CA2FA0C531761
Public key ships in glass-keyring (/usr/share/pacman/keyrings/visionos.*,
populated by alpm hook + pacman-init). Private key: GitHub Actions
secret VISIONOS_SIGNING_KEY only; never commit it.

packages.yml: build (repo code, no key) -> sign (no checkout/repo
code, holds key, signs every package + repo database) -> publish
(write token, no repo code) -> deploy Pages.

Transition: until the secret is set, sign job warns and publishes
unsigned; clients use SigLevel = Optional (never TrustAll) so signed
generations are verified against glass-keyring. To finish C1:
1. Add secret VISIONOS_SIGNING_KEY (armored private key) in repo
   Settings > Secrets and variables > Actions.
2. Let one signed generation ship; verify .sig assets + db.sig serve.
3. Flip [visionos] SigLevel to `Required TrustedOnly` in
   profile/pacman.conf, profile/airootfs/etc/pacman.conf,
   installer safety.h, README; make sign job fail when secret absent.
