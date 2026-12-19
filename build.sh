#!/usr/bin/env bash
# Build the Vision OS v0.1 live ISO with mkarchiso.
# Arch host only, root required. Produces out/visionos-*.iso + .sha256
# (profile iso_name=visionos; glassos-*.iso accepted as legacy fallback).
# VM-FIRST: test per docs/TESTING_VM.md. Never install to a main drive
# from an unverified build; v0.1 has no installer by design.
set -euo pipefail
cd "$(dirname "$0")"

if [[ ! -f /etc/arch-release ]]; then
  echo "error: mkarchiso requires an Arch Linux host (or Arch VM/container)." >&2
  echo "This machine is not Arch. See README.md prerequisites." >&2
  exit 1
fi
if (( EUID != 0 )); then
  echo "error: run with sudo — mkarchiso needs root for pacstrap/chroot." >&2
  exit 1
fi
for tool in mkarchiso pacstrap xorriso mksquashfs; do
  command -v "$tool" >/dev/null 2>&1 || {
    echo "error: $tool missing. Install: sudo pacman -S archiso" >&2; exit 1; }
done

if [[ ! -f "$PWD/repo/glassos/glassos.db.tar.gz" ]]; then
  echo "error: local [glassos] repo missing — glass-shell is not built yet." >&2
  echo "Run as a normal user first: ./scripts/build-local-repo.sh" >&2
  exit 1
fi
# mkarchiso reads profile/pacman.conf verbatim; substitute the repo path
# into a throwaway profile copy so the checked-in file stays portable.
PROFILE_COPY="$(mktemp -d)/profile"
cp -r "$PWD/profile" "$PROFILE_COPY"
sed -i "s|@GLASSOS_REPO@|file://$PWD/repo/glassos|" "$PROFILE_COPY/pacman.conf"

WORK="${WORK:-$PWD/work}"
OUT="${OUT:-$PWD/out}"
mkdir -p "$WORK" "$OUT"

echo "==> Building Vision OS ISO (profile: $PWD/profile)"
echo "    work: $WORK"
echo "    out:  $OUT"
mkarchiso -v -w "$WORK" -o "$OUT" "$PROFILE_COPY"

iso="$(ls -t "$OUT"/visionos-*.iso "$OUT"/glassos-*.iso 2>/dev/null | head -1 || true)"
[[ -n "$iso" && -f "$iso" ]] || { echo "error: mkarchiso produced no visionos-*.iso (or legacy glassos-*.iso) in $OUT" >&2; ls -la "$OUT" >&2 || true; exit 1; }
echo "==> Built: $iso"
( cd "$OUT" && sha256sum "$(basename "$iso")" > "$(basename "$iso").sha256" )
echo "==> Checksum: $iso.sha256"
echo "Next: VM test only — docs/TESTING_VM.md"
