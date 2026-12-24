#include "mimeiconprovider.h"
#include <QIcon>

QPixmap MimeIconProvider::requestPixmap(const QString& id,
                                        QSize* size,
                                        const QSize& requestedSize) {
    // Ids are "<name>" or "<theme>/<name>": the theme segment
    // is a cache-buster FilesModel stamps from the theme the
    // name was resolved under, so a mid-session theme switch
    // changes the URL and QML's pixmap cache cannot serve the
    // old theme's artwork for the same name. Rendering always
    // uses the CURRENT theme; the segment is never trusted as
    // a path. Icon names are [A-Za-z0-9._+-] (application icons
    // keep their case, e.g. org.glassos.Files); anything else
    // is not a name FilesModel issued, so serve nothing rather
    // than letting a crafted URL probe the theme search paths.
    const QStringList parts = id.split(QLatin1Char('/'));
    if (parts.isEmpty() || parts.size() > 2) return QPixmap();
    const QString name = parts.last();
    // batch433: "." / ".." pass the charset below yet are path
    // segments, not icon names -- a theme file literally named
    // "...png" was served for "..". A name longer than a
    // filename component (255) cannot exist in a theme either;
    // refuse both before any theme search-path probe.
    if (name.size() > 255 || name == QLatin1String(".")
        || name == QLatin1String(".."))
        return QPixmap();
    for (const QChar c : name) {
        if (!((c.isLetterOrNumber() && c.unicode() < 128)
              || c == QLatin1Char('-') || c == QLatin1Char('_')
              || c == QLatin1Char('.') || c == QLatin1Char('+')))
            return QPixmap();
    }
    if (name.isEmpty()) return QPixmap();
    const QIcon icon = QIcon::fromTheme(name);
    if (icon.isNull()) return QPixmap();
    // batch433: the requested side was unbounded -- a scalable
    // (SVG) theme icon rendered at whatever side was asked
    // (4096 -> a 64 MiB pixmap; larger asks scale as side^2
    // toward OOM on the GUI thread). The only caller asks 192
    // (FileIcon sourceSize); clamp to 512, ample HiDPI headroom
    // over the 16-96px tiles, never an unbounded allocation.
    const int side = requestedSize.width() > 0
        ? qMin(requestedSize.width(), 512) : 64;
    const QPixmap pix = icon.pixmap(QSize(side, side));
    if (size) *size = pix.size();
    return pix;
}
