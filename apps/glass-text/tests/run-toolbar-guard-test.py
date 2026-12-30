#!/usr/bin/env python3
"""Guards: Text Editor toolbar / Untitled grammar (Dec 26, 2026).

Pratik photos: undo/redo top-right, sidebar toggle circle on the
"Untitled" title, + spawning untitled.txt/-2/-3 tabs over a ruler
with an "Untitled - not saved yet" pill, old dark slab look.
Roots pinned here: title margin 76 == toggle x 78; isUntitled
regex required the -N suffix so untitled.txt was unrecognised
(silent save, raw filename in sidebar); untitledPath used
docs.length+1 (collides after a close); ruler + path pill on the
face; editor hardcoded #1e1e1e instead of the content surface.
"""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
fails, checks = [], 0
def read(p): return (ROOT / p).read_text()
def has(p, needle, why):
    global checks; checks += 1
    if needle not in read(p): fails.append(f"{p}: missing {needle!r} ({why})")
def lacks(p, needle, why):
    global checks; checks += 1
    if needle in read(p): fails.append(f"{p}: still has {needle!r} ({why})")

M = "apps/glass-text/qml/Main.qml"
T = "apps/glass-text/qml/TextAreaLike.qml"
main = read(M)

# Toggle/title never collide: toggle capsule 78..116, left row >=124.
has(M, "GlassGroup { x: 78; y: 5", "fixed toggle cluster")
has(M, "anchors.leftMargin: Math.max(124, sidebarItem.width + 16)",
    "left row clears toggle closed, rides sidebar open")
lacks(M, "Math.max(76, sidebarItem.width", "old title-under-toggle margin")

# Undo/redo LEFT of the title, inside toolbarLeft; trailing row has
# open/save + new/tools and no undo/redo. No appMenus (shell top bar
# strips Undo/Redo; nothing re-adds them there).
left = main[main.index("id: toolbarLeft"):main.index("id: toolbarRight")]
right = main[main.index("id: toolbarRight"):main.index("// ---- Integrated documents sidebar")]
checks += 1
if not (left.index('icon: "undo"') < left.index('icon: "redo"')
        < left.index("win.displayName(win.doc.path)")):
    fails.append("undo/redo must sit left of the title")
checks += 1
if 'icon: "undo"' in right or 'icon: "redo"' in right:
    fails.append("undo/redo leaked into the trailing row")
for icon in ['icon: "folder"', 'icon: "save"', 'icon: "plus"', 'icon: "more"']:
    checks += 1
    if icon not in right: fails.append(f"trailing row missing {icon}")
lacks(M, "appMenus:", "no top-bar menu undo/redo buttons")
has(M, "glassControls: false", "no injected floating undo capsule")

# Clean Untitled: human names, first-unused numbering, no spawn pileup.
has(M, r"untitled(-\d+)?\.txt", "untitled.txt recognised as untitled")
has(M, 'qsTr("Untitled %1")', "Untitled N display name")
has(M, "function displayName(path)", "one naming function")
lacks(M, '"~/Documents/untitled-" + (win.docs.length + 1)',
      "length+1 numbering collides after close")
has(M, "function newDocument()", "+ reuses an empty Untitled")
has(M, "onClicked: win.newDocument()", "+ uses newDocument")
checks += 1
if not re.search(r'sequence: "Ctrl\+T"\s+onActivated: win\.newDocument\(\)', main):
    fails.append("Ctrl+T uses newDocument")
for where in ["label: win.displayName(docItem.modelData.path)",
              "text: win.displayName(pill.modelData.path)"]:
    has(M, where, "sidebar/tabs show human name")

# No clutter: ruler, path pill, typed-path field gone; tabs only >1.
lacks(M, "id: ruler", "no ruler on plain text")
lacks(M, "id: pathField", "no path field on the face")
lacks(M, "not saved yet\")", "no not-saved pill")
has(M, "visible: win.docs.length > 1", "single document has no tab row")

# Clear save flow: toolbar Save lit only when dirty; Untitled save
# asks where, seeded with the shown name.
has(M, "enabled: win.doc !== null", "save enablement")
has(M, 'win.displayName(win.doc.path) + ".txt"',
    "Save As seeds Untitled N.txt")
has(M, "if (win.currentPath.length === 0) { win.saveAsDialogFor(); return }",
    "untitled Save asks, never silent-writes")

# Modern material: content surface token, no hardcoded slab, margins.
has(T, "color: Theme.contentSurface", "pure content surface")
lacks(T, "color: Theme.dark ? \"#1e1e1e\"", "no hardcoded near-black slab")
has(T, "x: 28", "generous page margin")
has(M, "GlassSidebar { width: Theme.sidebarWidth",
    "frosted integrated sidebar (Theme.sidebarGlass)")

print(f"{checks} checks, {len(fails)} failures")
for f in fails: print("FAIL", f)
sys.exit(1 if fails else 0)
