#include "mimeiconprovider.h"
#include <QIcon>

QPixmap MimeIconProvider::requestPixmap(const QString& id,
                                        QSize* size,
                                        const QSize& requestedSize) {
    // Icon names are [a-z0-9._+-]; anything else is not a name
    // FilesModel issued, so serve nothing rather than letting a
    // crafted URL probe the theme search paths.
    for (const QChar c : id) {
        if (!(c.isLower() || c.isDigit() || c == QLatin1Char('-')
              || c == QLatin1Char('_') || c == QLatin1Char('.')
              || c == QLatin1Char('+')))
            return QPixmap();
    }
    if (id.isEmpty()) return QPixmap();
    const QIcon icon = QIcon::fromTheme(id);
    if (icon.isNull()) return QPixmap();
    const int side = requestedSize.width() > 0
        ? requestedSize.width() : 64;
    const QPixmap pix = icon.pixmap(QSize(side, side));
    if (size) *size = pix.size();
    return pix;
}
