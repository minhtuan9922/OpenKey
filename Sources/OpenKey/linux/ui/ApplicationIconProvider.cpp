#include "ApplicationIconProvider.h"
#include "DesktopApplications.h"
#include <QFileInfo>
#include <QUrl>
#include <QIcon>
#include <QPixmap>

QPixmap ApplicationIconProvider::requestPixmap(const QString& id, QSize* size, const QSize& requestedSize) {
    const QSize target = requestedSize.isValid() ? requestedSize : QSize(32, 32);
    QIcon icon;
    const auto name = QUrl::fromPercentEncoding(id.toUtf8());
    if (!name.isEmpty()) {
        if (QIcon::hasThemeIcon(name)) icon = QIcon::fromTheme(name);
        if (icon.isNull()) {
            const auto path = DesktopApplications::pixmapPath(name, DesktopApplications::dataDirectories());
            if (!path.isEmpty()) icon = QIcon(path);
        }
    }
    if (icon.isNull()) icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    QPixmap pixmap = icon.pixmap(target);
    if (pixmap.isNull()) { pixmap = QPixmap(target); pixmap.fill(Qt::transparent); }
    if (size) *size = pixmap.size();
    return pixmap;
}
