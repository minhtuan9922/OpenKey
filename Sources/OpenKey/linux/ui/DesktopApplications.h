#pragma once
#include <QString>
#include <QStringList>

// Read-only lookup of display data for a remembered application ID. Only opens
// <data dir>/applications/<id>.desktop; never runs anything from the file.
namespace DesktopApplications {
struct Info {
    bool found = false;   // A matching .desktop file exists in one of the data dirs.
    QString name, icon;   // Localized Name= and Icon= (empty when absent).
};
// "gnome:org.gnome.Nautilus.desktop" -> "org.gnome.Nautilus"; other IDs unchanged.
QString displayId(const QString& application);
// Only "gnome:" IDs are desktop-file IDs; for others a missing file proves nothing.
bool isDesktopId(const QString& application);
// XDG data dirs plus flatpak/snap export dirs that GUI sessions often omit.
QStringList dataDirectories();
Info lookup(const QString& application, const QStringList& dataDirs, const QString& locale);
// Case- and diacritic-insensitive key for sorting and matching ("Đồ họa" -> "do hoa").
QString foldedKey(const QString& text);
// Resolve Icon= to a file: an absolute path, or a loose file in <data dir>/pixmaps
// (and /icons). Theme names are left to QIcon::fromTheme; this is the pixmap fallback.
QString pixmapPath(const QString& icon, const QStringList& dataDirs);
}
