#pragma once
// Vision OS selected font, applied as the application default.
//
// Theme.qml names Inter/JetBrains Mono on (almost) every Text, but
// anything that does NOT name a family -- a missed Text, Qt Quick
// Controls defaults, FileDialog/MessageDialog chrome, the polkit
// dialog, print dialogs -- falls back to QGuiApplication::font(),
// which nobody set, so those areas rendered in the stock system
// font (Pratik, Dec 23: "on some area it is using the stock font
// so I wanted to remove the stock font and add our font").
// Every first-party main() calls this right after constructing the
// application object, before any QML loads: no fallback flash, and
// dialogs/controls inherit Inter like the rest of the system.
// Inter is the project-selected, legally licensed SF-metric
// stand-in (inter-font package); Noto families stay in the chain
// only as per-glyph coverage for scripts Inter lacks
// (Devanagari/CJK/emoji), never as the Latin face.
#include <QFont>
#include <QGuiApplication>
#include <QStringList>

inline void glassApplyVisionFont() {
    QFont font = QGuiApplication::font();
    // Clear the platform face's style name (e.g. Book) before changing
    // family. An unmatched style can win over the requested weight.
    font.setStyleName(QString());
    font.setFamilies(QStringList{
        QStringLiteral("Inter"),
        QStringLiteral("Noto Sans"),
        QStringLiteral("Noto Sans Devanagari"),
        QStringLiteral("Noto Sans CJK SC"),
        QStringLiteral("Noto Color Emoji"),
    });
    QGuiApplication::setFont(font);
}
