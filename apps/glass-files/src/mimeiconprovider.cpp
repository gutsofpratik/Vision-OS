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
    for (const QChar c : name) {
        if (!((c.isLetterOrNumber() && c.unicode() < 128)
              || c == QLatin1Char('-') || c == QLatin1Char('_')
              || c == QLatin1Char('.') || c == QLatin1Char('+')))
            return QPixmap();
    }
    if (name.isEmpty()) return QPixmap();
    const QIcon icon = QIcon::fromTheme(name);
    if (icon.isNull()) return QPixmap();
    const int side = requestedSize.width() > 0
        ? requestedSize.width() : 64;
    const QPixmap pix = icon.pixmap(QSize(side, side));
    if (size) *size = pix.size();
    return pix;
}
