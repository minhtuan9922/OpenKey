#include "DesktopApplications.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace DesktopApplications {
namespace {
constexpr qint64 MaxDesktopFile = 256 * 1024;
const QString gnomePrefix = QStringLiteral("gnome:");

QString desktopFileId(const QString& application) {
    auto id = application.mid(gnomePrefix.size());
    if (!id.endsWith(QLatin1String(".desktop"))) id += QStringLiteral(".desktop");
    return id;
}
// Desktop Entry spec: "a-b.desktop" may live at applications/a/b.desktop.
QString locate(const QString& dir, const QString& id) {
    const QString path = dir + QStringLiteral("/applications/") + id;
    if (QFileInfo(path).isFile()) return path;
    for (qsizetype dash = id.indexOf('-'); dash > 0; dash = id.indexOf('-', dash + 1)) {
        auto nested = id;
        nested[dash] = '/';
        const auto found = locate(dir, nested);
        if (!found.isEmpty()) return found;
    }
    return {};
}
QString unescape(QString value) {
    value.replace(QStringLiteral("\\s"), QStringLiteral(" ")).replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    QString clean;
    for (const QChar ch : value) if (ch.unicode() >= 0x20 && ch.unicode() != 0x7f) clean += ch;
    return clean.trimmed().left(96);
}
Info parse(const QString& path, const QString& locale) {
    Info info; info.found = true;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return info;
    const auto lines = QString::fromUtf8(file.read(MaxDesktopFile)).split('\n');
    const QString language = locale.section('_', 0, 0);
    int rank = 0; // 3 = Name[ll_CC], 2 = Name[ll], 1 = Name
    bool inEntry = false;
    for (const auto& raw : lines) {
        const auto line = raw.trimmed();
        if (line.startsWith('[')) { inEntry = line == QLatin1String("[Desktop Entry]"); continue; }
        if (!inEntry || line.startsWith('#')) continue;
        const auto eq = line.indexOf('=');
        if (eq <= 0) continue;
        const auto key = line.left(eq).trimmed(), value = line.mid(eq + 1);
        if (key == QLatin1String("Icon") && info.icon.isEmpty()) info.icon = unescape(value);
        const int keyRank = key == QLatin1String("Name") ? 1 :
            key == QStringLiteral("Name[%1]").arg(locale) ? 3 :
            key == QStringLiteral("Name[%1]").arg(language) ? 2 : 0;
        if (keyRank > rank) {
            const auto name = unescape(value);
            if (!name.isEmpty()) { info.name = name; rank = keyRank; }
        }
    }
    return info;
}
}

bool isDesktopId(const QString& application) { return application.startsWith(gnomePrefix); }

QString displayId(const QString& application) {
    if (!isDesktopId(application)) return application;
    auto id = application.mid(gnomePrefix.size());
    if (id.endsWith(QLatin1String(".desktop"))) id.chop(8);
    return id.isEmpty() ? application : id;
}

QStringList dataDirectories() {
    auto dirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    const QStringList extra{QDir::homePath() + QStringLiteral("/.local/share/flatpak/exports/share"),
        QStringLiteral("/var/lib/flatpak/exports/share"), QStringLiteral("/var/lib/snapd/desktop")};
    for (const auto& dir : extra) if (!dirs.contains(dir)) dirs.append(dir);
    return dirs;
}

Info lookup(const QString& application, const QStringList& dataDirs, const QString& locale) {
    if (!isDesktopId(application)) return {};
    // Named by the OpenKey extension; GNOME has no desktop file for it.
    if (application == QLatin1String("gnome:org.gnome.Shell.Overview.desktop"))
        return {true, QStringLiteral("Ô tìm kiếm GNOME (phím Super)"), QStringLiteral("system-search")};
    const auto id = desktopFileId(application);
    if (id.size() <= 8 || id.contains('/') || id.contains(QLatin1String(".."))) return {};
    for (const auto& dir : dataDirs) {
        const auto path = locate(dir, id);
        if (!path.isEmpty()) return parse(path, locale);
    }
    return {};
}

QString pixmapPath(const QString& icon, const QStringList& dataDirs) {
    if (icon.startsWith('/') && !icon.contains(QLatin1String("..")) && QFileInfo(icon).isFile()) return icon;
    // Theme names never contain a slash; reject anything that could escape the pixmap dir.
    if (icon.isEmpty() || icon.contains('/') || icon.contains(QChar(0x5c))) return {};
    static const QStringList suffixes{QStringLiteral(".png"), QStringLiteral(".svg"), QStringLiteral(".svgz"),
        QStringLiteral(".xpm"), QStringLiteral(".jpg"), QStringLiteral(".jpeg")};
    for (const auto& dir : dataDirs) {
        for (const auto& folder : {QStringLiteral("/pixmaps/"), QStringLiteral("/icons/")}) {
            for (const auto& suffix : suffixes) {
                const auto path = dir + folder + icon + suffix;
                if (QFileInfo(path).isFile()) return path;
            }
        }
    }
    return {};
}

QString foldedKey(const QString& text) {
    QString key;
    for (const QChar ch : text.normalized(QString::NormalizationForm_D).toCaseFolded()) {
        if (ch.category() == QChar::Mark_NonSpacing) continue;
        key += ch;
    }
    key.replace(QChar(0x0111), QLatin1Char('d')); // đ has no decomposition.
    return key;
}
}
