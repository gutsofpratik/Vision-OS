#pragma once
#include <QQuickImageProvider>

// Serves installed icon-theme artwork to QML as
// image://mimeicon/<icon-name>. FilesModel only hands out a URL
// for a name QIcon::hasThemeIcon confirmed, so a request here
// that still comes back empty (theme changed under us) renders
// nothing and FileIcon's drawn artwork shows through instead.
class MimeIconProvider : public QQuickImageProvider {
public:
    MimeIconProvider()
        : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString& id, QSize* size,
                          const QSize& requestedSize) override;
};
