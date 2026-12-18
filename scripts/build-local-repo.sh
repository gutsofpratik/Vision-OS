#!/usr/bin/env bash
# Build glass-shell with makepkg and publish it into a local pacman repo
# (repo/glassos) that profile/pacman.conf points at via GLASSOS_REPO_URL
# substitution in build.sh. Arch host only; refuses elsewhere, honestly.
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ! -f /etc/arch-release ]]; then
  echo "error: makepkg/repo-add need an Arch host. This machine is not Arch." >&2
  exit 1
fi
for tool in makepkg repo-add; do
  command -v "$tool" >/dev/null || { echo "error: $tool missing (pacman -S base-devel pacman-contrib)" >&2; exit 1; }
done
# makepkg refuses to run as root.
if (( EUID == 0 )); then echo "error: run as a normal user, not root (makepkg rule)." >&2; exit 1; fi
mkdir -p repo/glassos
( cd packaging/glass-shell && makepkg -f --noconfirm )
cp packaging/glass-shell/glass-shell-*.pkg.tar.zst repo/glassos/
repo-add repo/glassos/glassos.db.tar.gz repo/glassos/glass-shell-*.pkg.tar.zst
echo "==> Local repo ready: $PWD/repo/glassos"
echo "    build.sh substitutes file://$PWD/repo/glassos into the profile pacman.conf"
