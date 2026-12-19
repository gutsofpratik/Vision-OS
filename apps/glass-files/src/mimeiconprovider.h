#pragma once
#include <QQuickImageProvider>

// Serves installed icon-theme artwork to QML as
// image://mimeicon/<theme>/<icon-name> (the theme segment is
// a cache-buster, see the .cpp; a bare <icon-name> also
// works). FilesModel only hands out a URL for a name
// QIcon::hasThemeIcon confirmed, so a request here that still
// comes back empty (theme changed under us) renders nothing
// and the drawn artwork shows through instead.
class MimeIconProvider : public QQuickImageProvider {
public:
    MimeIconProvider()
        : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString& id, QSize* size,
                          const QSize& requestedSize) override;
};
