#!/usr/bin/env python3
"""Sidebar-toggle + typing-focus guards (Pratik, Dec 23 2026).

Reminders had no hide/show sidebar button at all. Text Editor
typing was dead on a fresh document (no initial focus; the
empty-page click MouseArea sat behind the Flickable, which ate
every press; TextEdit spanned only its text height; no
selectByMouse), its undo/redo lived in GlassWindow's injected
bottom-right capsule instead of the top toolbar, and the
toolbar title margin assumed a 248px sidebar that does not
exist. These checks pin the fixes so they cannot silently
regress. Run: python3 scripts/sidebar-typing-guard-test.py
"""
import pathlib
import sys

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


rem = read("apps/glass-reminders/qml/Main.qml")
rem_h = read("apps/glass-reminders/src/backend.h")
rem_cpp = read("apps/glass-reminders/src/backend.cpp")
txt = read("apps/glass-text/qml/Main.qml")
area = read("apps/glass-text/qml/TextAreaLike.qml")
calc = read("apps/glass-calculator/qml/Main.qml")

# --- Reminders: toggle present, animated, persisted ---
check("reminders sidebarOpen state", "property bool sidebarOpen: true" in rem)
check("reminders toggle button in toolbar",
      "GlassSidebarToggle" in rem and "onToggled: win.toggleSidebar()" in rem)
check("reminders toggle flips + persists",
      "win.sidebarOpen = !win.sidebarOpen" in rem
      and 'Reminders.setSetting("sidebar"' in rem)
check("reminders sidebar state restored on launch",
      'Reminders.setting("sidebar", "1")' in rem)
check("reminders backend setting API",
      "Q_INVOKABLE QString setting(" in rem_h
      and "Q_INVOKABLE void setSetting(" in rem_h
      and "QSettings" in rem_cpp)
check("reminders sidebar width animated",
      "id: sidebarItem" in rem
      and "width: win.sidebarOpen ? Theme.sidebarWidth : 0" in rem
      and "Behavior on width" in rem)
check("reminders body cutout follows animated width",
      "sidebarPaneWidth: sidebarItem.width" in rem)
check("reminders main column follows sidebar",
      "parent.width - sidebarItem.width - 16" in rem)
check("reminders traffic lights when sidebar hidden",
      "visible: !win.sidebarOpen" in rem)
check("reminders hidden sidebar takes no Tab focus",
      "enabled: win.sidebarOpen" in rem)
check("reminders sidebar shortcut",
      'Shortcut { sequence: "Ctrl+Alt+S"' in rem)

# --- Text Editor: undo/redo at top, no bottom capsule ---
check("text bottom capsule opted out", "glassControls: false" in txt)
check("text undo button in top toolbar",
      'icon: "undo"' in txt and "enabled: win.canUndo" in txt
      and "onClicked: win.undoEdit()" in txt)
check("text redo button in top toolbar",
      'icon: "redo"' in txt and "enabled: win.canRedo" in txt
      and "onClicked: win.redoEdit()" in txt)
check("text toolbar title margin from real sidebar width",
      "Math.max(76, sidebarItem.width + 16)" in txt
      and "sidebarItem.width / 248" not in txt)
check("text no fake title chevron", "⌄" not in txt)
check("text sidebar label is hide/show",
      "GlassSidebarToggle" in txt)

# --- Text Editor: typing focus ---
check("text editor focused on open",
      "Qt.callLater(function() { editor.forceActiveFocus() })" in txt)
check("text editor refocused on document ops",
      txt.count("editor.forceActiveFocus()") >= 5)
check("text unknown --flags are not opened as files",
      'args[i].indexOf("-") !== 0' in txt)
check("text page fills height (empty page clickable)",
      "height: Math.max(flick.height - 16, implicitHeight)" in area)
check("text no dead MouseArea behind Flickable",
      "z: -1" not in area)
check("text select by mouse/keyboard",
      "selectByMouse: true" in area
      and "selectByKeyboard: true" in area)
check("text caret visible + tab focusable",
      "cursorVisible: true" in area
      and "activeFocusOnTab: true" in area)
check("text focus forwarding wrapper kept",
      "onActiveFocusChanged: if (activeFocus) area.forceActiveFocus()"
      in area)

# --- Calculator Math Notes: same dead-below-text pattern ---
check("calculator notes fill pane + selectByMouse",
      "height: Math.max(notesFlick.height," in calc
      and "selectByMouse: true" in calc)

print(f"sidebar-typing guards: {checks - len(fails)}/{checks} ok")
sys.exit(1 if fails else 0)
