#pragma once
#include <QQuickImageProvider>

// image://appicon/<Icon= value from a .desktop file>: a theme icon name or an
// absolute image path. Unknown icons fall back to a generic one, never an error.
class ApplicationIconProvider : public QQuickImageProvider {
public:
    ApplicationIconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
    QPixmap requestPixmap(const QString& id, QSize* size, const QSize& requestedSize) override;
};
