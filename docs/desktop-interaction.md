# Vision desktop interaction checks

## Store catalogue

The package workflow builds a JSON snapshot from the Arch core and extra AppStream XML files and publishes it beside the package database at [store-v1.json](https://gutsofpratik.github.io/Vision-OS/x86_64/store-v1.json). This endpoint starts serving the new data after a successful Pages deployment from main. The same metadata is bundled in the Arch Store package at /usr/share/glass-store/store-v1.json.

Discover and category lists combine the snapshot with local AppStream data. The optional package index includes core, extra and multilib when enabled. Search shows up to 100 cached package matches and prioritizes a live package search when connected. AUR queries remain separate and require an installed helper. Store requests the server copy at startup and metadata refresh when network policy permits. A missing or invalid response leaves the existing list intact. The feed contains display metadata and Arch package identifiers. It carries no package binaries or install commands. Pacman and Flatpak remain responsible for live package operations.

For an isolated test on Arch, install archlinux-appstream-data, Python and the usual build dependencies. From the repository root run these commands.

```sh
python3 scripts/build-store-catalog.py /tmp/vision-feed/x86_64/store-v1.json --sync /var/lib/pacman/sync
python3 -m http.server 18747 --bind 127.0.0.1 --directory /tmp/vision-feed
```

In a second terminal, build a test client with the loopback URL. Production builds use the fixed HTTPS URL. GlassUI must already be installed.

```sh
cmake -S apps/glass-store -B /tmp/vision-store -G Ninja \
  -DGLASS_STORE_TESTS=ON -DCMAKE_CXX_FLAGS=-DVISION_CATALOG_LOCAL_TEST
cmake --build /tmp/vision-store
ctest --test-dir /tmp/vision-store --output-on-failure
/tmp/vision-store/glass-store
```

Confirm a GET for /x86_64/store-v1.json in the server log. Close the client, stop the server and open the installed production client offline to verify the packaged snapshot.

## Keyboard and devices

The Wayland shell registers the following defaults through KGlobalAccel. Existing user bindings or another desktop service may take precedence.

| Keys | Action |
| --- | --- |
| Win+E, Win+I | Files, Settings |
| Win+R, Win+S | Launcher, Search |
| Win+A, Win+N | Control Centre, Notifications |
| Win+Shift+S | Screenshot |
| Ctrl+Shift+Esc | Activity Monitor |
| Win+L | Lock when authentication is available |
| Win+Shift+Left or Right | KWin moves the active window to the previous or next display |

In Settings, use Sound to open qpwgraph for simultaneous PipeWire routes. Connect the left and right application ports to each speaker pair, or connect microphone ports to the desired recording clients. Save the patchbay for reuse. Use pavucontrol for stream levels and device selection. Hardware clocks can drift between independent outputs.

Wi-Fi includes NetworkManager connection editing and hotspot controls. Sharing a Wi-Fi uplink can require a second adapter. Bluetooth pairing uses BlueDevil. Printers use CUPS and system-config-printer. Displays use KScreen logical coordinates. Verify mixed-scale display boundaries, pointer movement, keyboard focus, unplugging, pairing, a print job and audio recording on target hardware before release.

Search keeps a bounded in-memory filename index. Directory changes invalidate it on the next query. The first 256 directories are watched and a 15-second expiry covers other paths. The existing traversal limit is about 8,000 entries and four levels. File contents are outside this index.

## Regression run

Build each shipped app under /b/<name>, with GlassUI installed. Run in a disposable Linux environment with Xvfb, xdotool, Pillow, dbus and Node.js.

```sh
xvfb-run -a -s "-screen 0 1680x1000x24" dbus-run-session -- python3 scripts/desktop-click-smoke.py /b
node shell/tests/dock-pointer-test.cjs
python3 scripts/tile-window-test.py
python3 scripts/font-audit-test.py
bash shell/tests/run-consumer-test.sh
```

The smoke test reports the directory containing screenshots and process logs. Each of the 21 apps must open and dismiss its window menu. Additional checks exercise Files Applications, all Clock tabs and alarm creation, Terminal context menus, Activity Monitor search, Settings navigation, Calculator history and Store categories. This is a sampled interaction test. It does not exercise every control or a complete ISO boot.
