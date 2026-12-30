#!/usr/bin/env bash
# Regression guard for the foreign-window compat chrome (Dec 20
# 2026: Firefox on an installed VM had no close/minimise/maximise
# -- config was live-ISO-only, CSD apps opted out of the server
# decoration, and maximised windows were borderless).
# Asserts the three layers stay wired together:
#   1. kwinrc selects VisionGlass + XIA + focus reporter, and
#      maximised windows keep their titlebar.
#   2. kwinrulesrc forces decorationpolicy=none for org.glassos.*
#      and decorationpolicy=server for every other normal window.
#   3. glass-shell installs those exact files (plus GTK layout +
#      Firefox policy) to /etc on installed systems, pkgrel and
#      .SRCINFO agree.
set -u
cd "$(dirname "$0")/.." || exit 1
fail=0
need() { # file fixed-string label
  if ! grep -qF -- "$2" "$1"; then
    echo "FAIL: $3 ($1 missing: $2)"; fail=1
  fi
}
K=profile/airootfs/etc/xdg/kwinrc
R=profile/airootfs/etc/xdg/kwinrulesrc
P=packaging/glass-shell/PKGBUILD
need "$K" 'library=org.glassos.visionglass' 'native VisionGlass decoration id'
need "$K" 'theme=VisionGlass' 'VisionGlass theme selected'
need "$K" 'ButtonsOnLeft=XIA' 'three traffic lights left'
need "$K" 'ButtonsOnRight=' 'nothing on the right'
need "$K" 'glass-focus-reporterEnabled=true' 'menu bar follows foreign windows'
need "$K" 'glass-tile-managerEnabled=true' 'window tiling manager loaded'
need "$K" 'ElectricBorderTiling=false' 'drag tiling owned by tile manager, no double-tile'
need "$K" 'BorderlessMaximizedWindows=false' 'maximised keeps traffic lights'
need "$R" 'decorationpolicy=none' 'first-party frameless rule'
need "$R" 'decorationpolicy=server' 'foreign server-decoration rule'
# Retired Dec 26: no ACTIVE client-preference rule may return
# (the word survives only in explanatory comments).
if grep -q '^decorationpolicy=client-preference' "$R"; then
  echo "FAIL: retired CSD client-preference rule is active in $R"; fail=1
fi
if grep -q '^\[vision-csd-browser-shadow\]' "$R"; then
  echo "FAIL: retired vision-csd-browser-shadow rule section in $R"; fail=1
fi
# Empty GTK layout: KWin server decoration draws the traffic
# lights; GTK CSD buttons would double the controls.
need profile/airootfs/etc/xdg/gtk-3.0/settings.ini 'gtk-decoration-layout=:' 'GTK3 CSD buttons emptied'
need profile/airootfs/etc/xdg/gtk-4.0/settings.ini 'gtk-decoration-layout=:' 'GTK4 CSD buttons emptied'
need profile/airootfs/etc/firefox/policies/policies.json 'browser.tabs.inTitlebar' 'Firefox integrated tab row'
for f in profile/airootfs/etc/chromium/initial_preferences \
         profile/airootfs/etc/chromium/master_preferences \
         profile/airootfs/etc/opt/chrome/initial_preferences \
         profile/airootfs/etc/opt/chrome/master_preferences; do
  need "$f" '"custom_chrome_frame":false' "system title bar in $f"
done
need shell/decoration/visionglassdecoration.cpp 'clusterHovered' 'cluster hover glyphs'
need shell/decoration/visionglass.json '"shadow"' 'shadow-only style for CSD apps'
need profile/airootfs/usr/local/bin/glass-session 'MOZ_ENABLE_WAYLAND' 'Firefox Wayland default'
need profile/airootfs/usr/local/bin/glass-session 'ELECTRON_OZONE_PLATFORM_HINT' 'Electron Wayland default'
# Dialog compat (Dec 23 2026): foreign dialogs/tool windows in
# the decoration rule, first-party dialogs frameless, Vision
# portal picker preferred for FileChooser, Firefox routed to
# the portal, GTK glass menu tokens shipped.
need "$R" 'types=289' 'foreign normal+dialog+utility decoration rule'
need "$R" 'types=33' 'first-party normal+dialog frameless rule'
need profile/airootfs/etc/xdg/xdg-desktop-portal/glass-portals.conf 'org.freedesktop.impl.portal.FileChooser=glass;kde' 'Vision file-chooser portal preferred, KDE fallback'
need profile/airootfs/etc/firefox/policies/policies.json 'widget.use-xdg-desktop-portal.file-picker' 'Firefox file dialogs via portal picker'
need profile/airootfs/etc/xdg/gtk-3.0/gtk.css 'border-radius: 14px' 'GTK3 glass menu plate'
need profile/airootfs/etc/xdg/gtk-4.0/gtk.css 'border-radius: 14px' 'GTK4 glass menu plate'
need apps/glass-files/data/glass.portal 'org.freedesktop.impl.portal.FileChooser' 'Vision portal registration'
need "$P" 'gtk.css' 'glass-shell installs GTK glass css'
# kwinrc/kwinrulesrc/gtk settings install via loops over the
# profile files; the Firefox policy installs by literal path.
need "$P" 'for f in kwinrc kwinrulesrc' 'glass-shell installs kwinrc+kwinrulesrc'
need "$P" 'for d in gtk-3.0 gtk-4.0' 'glass-shell installs GTK settings'
need "$P" '"$pkgdir/etc/firefox/policies/policies.json"' 'glass-shell installs Firefox policy'
pkgrel=$(sed -n 's/^pkgrel=//p' "$P")
srcrel=$(sed -n 's/^\tpkgrel = //p' packaging/glass-shell/.SRCINFO)
if [ "$pkgrel" != "$srcrel" ]; then
  echo "FAIL: glass-shell pkgrel $pkgrel != .SRCINFO $srcrel"; fail=1
fi
python3 -m json.tool profile/airootfs/etc/firefox/policies/policies.json >/dev/null \
  || { echo "FAIL: Firefox policies.json is not valid JSON"; fail=1; }
if [ "$fail" -eq 0 ]; then
  echo "check-compat-chrome: OK (glass-shell pkgrel $pkgrel)"
fi
exit "$fail"
