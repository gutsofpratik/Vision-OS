#!/usr/bin/env python3
"""First-run hello + Vision logo structural tests (50+).

Pins the contract Pratik ordered Dec 21 2026: logo asset +
component, hello once per installed user, marker on finish
only, live session exempt, appearance via existing store,
skip routes, reduce-motion static, installer/lock clean.
"""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
def read(p): return (ROOT / p).read_text(encoding="utf-8")
checks = []
def ck(name, cond): checks.append((name, bool(cond)))

logo = read("assets/logo/vision-logo.svg")
mono = read("assets/logo/vision-logo-mono.svg")
comp = read("apps/glass-ui/qml/VisionLogo.qml")
hello = read("shell/qml/WelcomeHello.qml")
main = read("shell/qml/Main.qml")
prefs = read("shell/src/shellprefs.h")
surfaces = read("shell/src/surfaces.h")
host = read("shell/src/surfacehost.cpp")
about = read("apps/glass-about/qml/Main.qml")
shell_cmake = read("shell/CMakeLists.txt")
ui_cmake = read("apps/glass-ui/CMakeLists.txt")

# Logo assets
ck("logo svg viewBox", 'viewBox="0 0 256 256"' in logo)
ck("logo left blade", "M28 44 L96 44 L128 128 L112 168" in logo)
ck("logo right blade", "M228 44 L160 44 L128 128 L144 168" in logo)
ck("logo aperture dot", 'cx="128" cy="196" r="17"' in logo)
ck("logo gradient L", "#64d2ff" in logo and "#0a84ff" in logo)
ck("logo gradient R", "#bf5af2" in logo and "#5e5ce6" in logo)
ck("mono svg white", "#ffffff" in mono)
ck("mono same geometry", "M28 44" in mono and "M228 44" in mono)
ck("no apple glyph", "apple" not in logo.lower())
# Component
ck("comp canvas", "Canvas {" in comp)
ck("comp mono prop", "property bool mono" in comp)
ck("comp dark prop", "property bool dark" in comp)
ck("comp reveal prop", "property real reveal" in comp)
ck("comp accessible", 'Accessible.name: qsTr("Vision logo")' in comp)
ck("comp geometry sync L", "[28,44, 96,44, 128,128, 112,168]" in comp)
ck("comp geometry sync R", "[228,44, 160,44, 128,128, 144,168]" in comp)
ck("comp dot", "arc(128, 196" in comp)
ck("comp in ui cmake", "qml/VisionLogo.qml" in ui_cmake)
ck("logo hicolor install", "icons/hicolor/scalable/apps" in ui_cmake)
ck("mono symbolic install", "icons/hicolor/symbolic/apps" in ui_cmake)
# Hello overlay
ck("hello objectName", 'objectName: "welcome"' in hello)
ck("hello namaste first", 'text: "नमस्ते"' in hello)
for w in ["Hello", "Hola", "Bonjour", "こんにちは", "Ciao", "Olá", "Hallo"]:
    ck(f"hello word {w}", f'"{w}"' in hello)
ck("hello logo", "GlassUI.VisionLogo" in hello)
ck("hello reveal anim", "NumberAnimation on reveal" in hello)
ck("hello cycle", "helloCycle" in hello and "Animation.Infinite" in hello)
ck("hello fade", '"opacity"' in hello and '"scale"' in hello)
ck("hello welcome text", 'qsTr("Welcome to Vision")' in hello)
ck("hello get started", 'qsTr("Get Started")' in hello)
ck("hello light pick", 'qsTr("Light")' in hello)
ck("hello dark pick", 'qsTr("Dark")' in hello)
ck("hello appearance store", "ShellPrefs.setAppearanceLight" in hello)
ck("hello theme flip", "Theme.light = light" in hello)
ck("hello wallpaper", "ShellPrefs.wallpaperSource" in hello)
ck("hello click skip", "MouseArea" in hello and "onClicked: win.finish()" in hello)
for k in ["Key_Escape", "Key_Return", "Key_Enter", "Key_Space"]:
    ck(f"hello key {k}", k in hello)
ck("hello marker on finish", "ShellPrefs.markWelcomeDone()" in hello)
ck("hello finish guard", "if (win.finished) return" in hello)
ck("hello reduce motion", "Theme.reduceMotion" in hello)
ck("hello cycle gated RM", "running: !win.reduceMotion" in hello)
ck("hello no byline", "Open Horizon" not in hello)
ck("hello in shell cmake", "qml/WelcomeHello.qml" in shell_cmake)
# Wiring
ck("main loader", 'source: "WelcomeHello.qml"' in main)
ck("main once gate", "!ShellPrefs.welcomeDone()" in main)
ck("main not while locked", "!ShellState.locked" in main)
ck("main configure", "welcomeLoader" in main and "SurfaceHost.configure(item)" in main)
ck("keyboard exclusive", 'name == u"welcome"' in surfaces)
ck("host overlay full", '"welcome"' in host and "LayerOverlay" in host)
# Marker
ck("marker path", "/glass/welcome-done" in prefs)
ck("marker state loc", "GenericStateLocation" in prefs)
ck("marker live exempt", "/run/archiso/bootmnt" in prefs)
ck("marker atomic save", "QSaveFile" in prefs)
ck("marker mkpath", "mkpath" in prefs)
# About only byline + logo; installer/lock clean
ck("about logo hero", about.count("VisionLogo") >= 2)
ck("about byline kept", "Vision OS by Open Horizon Lab" in about)
installer = "".join(p.read_text(encoding="utf-8", errors="ignore")
                    for p in (ROOT / "apps/glass-installer").rglob("*.qml"))
ck("installer no logo", "VisionLogo" not in installer)
lock = read("shell/qml/LockScreen.qml")
ck("lock no logo", "VisionLogo" not in lock)
ck("lock no welcome", "WelcomeHello" not in lock)
# pkgrel bumps
for pkg, rel in [("glass-shell", 210), ("glass-ui", 76), ("glass-about", 19)]:
    ck(f"{pkg} pkgrel {rel}",
       re.search(rf"^pkgrel={rel}$", read(f"packaging/{pkg}/PKGBUILD"), re.M))

failed = [n for n, ok in checks if not ok]
print(f"welcome-hello: {len(checks) - len(failed)}/{len(checks)} pass")
for n in failed: print("FAIL", n)
sys.exit(1 if failed else 0)
