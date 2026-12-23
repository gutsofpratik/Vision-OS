#!/usr/bin/env python3
"""Font audit guard (Pratik, Dec 23 2026): zero stock-font areas.

The selected Vision faces are Inter (sans) + JetBrains Mono (mono)
-- Theme.qml names them, glassfont.h makes Inter the application
default in every first-party main(), and the system defaults
(fontconfig/kdeglobals/GTK/Firefox) point foreign/compat chrome
at the same faces. This guard fails if any of those layers
regresses: a main() without the default, a QML text element
without font.family, a stock family named as a UI face, or a
missing system default. Run: python3 scripts/font-audit-test.py
"""
import pathlib, re, sys
import xml.etree.ElementTree as ET

ROOT = pathlib.Path(__file__).resolve().parent.parent
fails = []
checks = 0

def check(name, ok):
    global checks
    checks += 1
    if not ok:
        fails.append(name)
        print(f"FAIL {name}")

def read(rel):
    return (ROOT / rel).read_text(errors="ignore")

# 1. Selected faces are Inter/JetBrains Mono in both Themes, and
#    no Apple SF font is shipped/named as a face anywhere in QML.
for theme in ("apps/glass-ui/qml/Theme.qml", "shell/qml/Theme.qml"):
    s = read(theme)
    check(f"{theme} font is Inter", 'property string font: "Inter"' in s)
check("glass-ui monoFont is JetBrains Mono",
      'property string monoFont: "JetBrains Mono"' in read("apps/glass-ui/qml/Theme.qml"))

# 2. Every first-party entry point applies the selected default
#    before QML loads (dialogs/controls/missed Text inherit it).
mains = sorted(ROOT.glob("apps/*/src/main.cpp")) + [
    ROOT / "shell/src/main.cpp",
    ROOT / "shell/src/lockguard.cpp",
    ROOT / "shell/src/polkitagent.cpp",
]
check("42 entry points audited", len(mains) == 42)
for m in mains:
    s = m.read_text(errors="ignore")
    check(f"{m.relative_to(ROOT)} applies vision font",
          '#include "glassfont.h"' in s and "glassApplyVisionFont();" in s)
hdr = read("common/glassfont.h")
check("glassfont sets Inter first", '"Inter"' in hdr and "setFamilies" in hdr)
check("glassfont uses QGuiApplication::setFont", "QGuiApplication::setFont" in hdr)

# 3. QML audit: every Text/TextInput/TextEdit/... element names a
#    font.family directly (was 11 missing: 9 installer, EmptyState,
#    GlassIcon). Length-preserving strip keeps line numbers true.
def strip(s):
    def blank(m):
        return "".join("\n" if c == "\n" else " " for c in m.group(0))
    s = re.sub(r"//[^\n]*", blank, s)
    s = re.sub(r"/\*.*?\*/", blank, s, flags=re.S)
    s = re.sub(r'"(?:\\.|[^"\\\n])*"', blank, s)
    s = re.sub(r"'(?:\\.|[^'\\\n])*'", blank, s)
    return s

missing, total = [], 0
for p in sorted(ROOT.rglob("*.qml")):
    if ".git" in str(p):
        continue
    raw = p.read_text(errors="ignore")
    s = strip(raw)
    for m in re.finditer(
            r"(?<![\w.])(Text|Label|TextInput|TextEdit|TextField|TextArea|"
            r"Button|MenuItem|ToolTip|CheckBox|RadioButton|Switch|"
            r"ComboBox|TabButton|SpinBox)\s*\{", s):
        total += 1
        i, depth, direct, j = m.end() - 1, 0, [], m.end() - 1
        while j < len(s):
            c = s[j]
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    break
            elif depth == 1:
                direct.append(c)
            j += 1
        if "font.family" not in "".join(direct):
            missing.append(f"{p.relative_to(ROOT)}:{raw[:m.start()].count(chr(10)) + 1}")
check(f"QML text elements audited ({total})", total > 1500)
check(f"zero QML text elements missing font.family {missing}", not missing)

# 4. No stock family named as a UI face in QML/C++ (fallback
#    coverage names in glassfont.h/fontconfig are the exception).
stock = re.compile(r'font\.family:\s*"(DejaVu|Liberation|Cantarell|Ubuntu|'
                   r'Roboto|Noto Sans|SF Pro|Helvetica|Arial)')
bad = [str(p.relative_to(ROOT)) for p in ROOT.rglob("*.qml")
       if ".git" not in str(p) and stock.search(p.read_text(errors="ignore"))]
check(f"no stock font.family in QML {bad}", not bad)

# 5. System defaults for foreign/compat chrome.
fc = read("shell/data/fonts/60-vision-fonts.conf")
check("fontconfig sans alias Inter", "<family>sans-serif</family>" in fc
      and "<family>Inter</family>" in fc)
check("fontconfig mono alias JetBrains", "<family>JetBrains Mono</family>" in fc)
for fam in ("DejaVu Sans", "Noto Sans", "Cantarell", "SF Pro", "Helvetica"):
    check(f"fontconfig stock {fam} -> Inter", f"<string>{fam}</string>" in fc)
try:
    ET.fromstring(fc)
    xml_ok = True
except ET.ParseError:
    xml_ok = False
check("fontconfig XML well-formed (no -- in comments)", xml_ok)
check("profile local.conf matches shipped fontconfig",
      read("profile/airootfs/etc/fonts/local.conf") == fc)
kde = read("profile/airootfs/etc/xdg/kdeglobals")
for key in ("font=Inter,", "fixed=JetBrains Mono,", "menuFont=Inter,",
            "toolBarFont=Inter,", "activeFont=Inter,"):
    check(f"kdeglobals {key}", key in kde)
for d in ("gtk-3.0", "gtk-4.0"):
    check(f"{d} gtk-font-name Inter",
          "gtk-font-name=Inter 10" in read(f"profile/airootfs/etc/xdg/{d}/settings.ini"))
ff = read("profile/airootfs/etc/firefox/policies/policies.json")
check("firefox sans Inter", '"font.name.sans-serif.x-western"' in ff and '"Inter"' in ff)
check("firefox mono JetBrains", '"JetBrains Mono"' in ff)
sddm = read("shell/data/sddm/themes/vision/Main.qml")
check("sddm greeter Inter", sddm.count('font.family: "Inter"') >= 5)

# 6. Packaging: fontconfig ships in glass-shell (installed systems
#    get it via update), installer depends on the fonts it names.
shell_pkg = read("packaging/glass-shell/PKGBUILD")
check("glass-shell ships fontconfig conf.d",
      "etc/fonts/conf.d/60-vision-fonts.conf" in shell_pkg)
check("glass-shell asserts kdeglobals Inter", "kdeglobals Inter font missing" in shell_pkg)
inst_pkg = read("packaging/glass-installer/PKGBUILD")
check("installer depends inter-font", "'inter-font'" in inst_pkg)
check("installer depends jetbrains", "'ttf-jetbrains-mono'" in inst_pkg)
ui_pkg = read("packaging/glass-ui/PKGBUILD")
check("glass-ui depends inter+jetbrains",
      "'inter-font'" in ui_pkg and "'ttf-jetbrains-mono'" in ui_pkg)

print(f"font-audit: {checks - len(fails)}/{checks} checks ok, "
      f"{total} QML text elements, {len(missing)} missing family")
sys.exit(1 if fails else 0)
