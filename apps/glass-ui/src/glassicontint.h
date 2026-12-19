#pragma once
#include <QHash>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// Recolours a vendored MacTahoe symbolic SVG (placeholder #ffffff) to an exact
// tint and returns a data URI for QML Image.
//
// Why C++: the old IconMap.js route read the qrc: SVG with a
// synchronous XMLHttpRequest. QML XHR goes through
// QNetworkAccessManager, which has no qrc: scheme handler, so the
// read always failed and the JS fell back to the WHITE glyph --
// invisible on every light surface (video-study 09 P0, the single
// biggest light-mode defect). QFile reads Qt resources natively.
//
// Failure is LOUD, never white: an unreadable icon or a missing
// placeholder returns a magenta "?" SVG, same grammar as GlassIcon's
// unknown-name fallback, so a broken tint can never again pass as a
// quiet blank pill.
class GlassIconTint : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(IconTint)
    QML_SINGLETON
public:
    explicit GlassIconTint(QObject* parent = nullptr) : QObject(parent) {}

    // url: "qrc:/glass-ui/system-icons/<weight>/<glyph>.svg"
    // hex: "#rrggbb". Returns a data: URI (cached per url+hex).
    Q_INVOKABLE QString tintedSource(const QString& url,
                                     const QString& hex);

private:
    QHash<QString, QString> m_cache;
};
