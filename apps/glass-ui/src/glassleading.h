#pragma once
#include <QHash>
#include <QObject>
#include <QtQml/qqmlregistration.h>

class QTextDocument;

// Applies proportional line height (leading) to a QML TextEdit's
// document.
//
// Why: Qt Quick Text has lineHeight, TextEdit does NOT -- assigning
// it is fatal and the root object never creates. That one property
// killed Notes, Terminal, Text Editor and Translate at launch
// (video-study 22/10 P0: 4 of 20 shipped apps dead). The intended
// leading (1.3-1.4) is real design, and Terminal's grid math
// (paneRows, PTY cell size, inline-input y, mouse->line) assumes
// 1.35em exactly, so deleting the property would silently drift
// the prompt/cursor off the prompt line. QTextBlockFormat::
// setLineHeight(ProportionalHeight) is the supported route.
//
// apply() formats every block now and keeps formatting blocks that
// arrive later (paste, rich-text load, new paragraphs) via
// contentsChanged, checking only the changed range and only
// touching blocks whose format actually differs -- ordinary typing
// into an already-formatted block is a no-op scan of one block.
class GlassLeading : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Leading)
    QML_SINGLETON
public:
    explicit GlassLeading(QObject* parent = nullptr) : QObject(parent) {}

    // document: a TextEdit's textDocument (QQuickTextDocument).
    // factor: 1.35 = 135% proportional height. Returns false when
    // the object is not a text document (caller bug, loud in logs).
    Q_INVOKABLE bool apply(QObject* document, qreal factor);

private:
    void applyRange(QTextDocument* doc, int from, int to, qreal factor);
    QHash<QTextDocument*, qreal> m_factors;
    bool m_applying = false;
};
