# Package signing — deferred Dec 20, 2026 (clients Optional)

Pratik's call, Dec 20, 2026: signing chhodo, perfect pehle.
[visionos] packages are UNSIGNED and every client uses
`SigLevel = Optional` so v0.2.2, live and fresh installs always
update. Nothing in the client may require signatures or claim
packages are signed/verified until Pratik reopens signing.

Clients: [visionos] SigLevel = Optional in profile/pacman.conf,
profile/airootfs/etc/pacman.conf, installer safety.h (which also
rewrites any live Required [visionos] line to Optional for the
target, and inserts Optional if the section lacks a SigLevel)
and README. The glass-keyring install scriptlet reverses any
earlier migration: on install/upgrade it rewrites only the
[visionos] SigLevel to Optional. It never migrates a client to
a Required level.

Key (kept for a future signed generation): Vision OS Packages
<packages@openhorizonlab.org>, fingerprint
756C1E5EE276672E7F7893DCB25CA2FA0C531761. Public key ships in
glass-keyring (/usr/share/pacman/keyrings/visionos.*, populated
by alpm hook + pacman-init), so if signing ever resumes, present
signatures would verify under Optional with no import prompt.
Private key: GitHub Actions secret VISIONOS_SIGNING_KEY only;
never commit it. (Dec 20, 2026: the stored secret value failed
to import/sign in Packages run 397 and nothing signed was ever
published; the live generation is unsigned.)

Reopening signing is Pratik's decision only, and only after a
signed generation is verified live end to end may any client
config move off Optional.
