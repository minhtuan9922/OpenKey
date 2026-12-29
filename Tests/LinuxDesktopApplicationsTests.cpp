#include "DesktopApplications.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class LinuxDesktopApplicationsTests : public QObject {
    Q_OBJECT
    QTemporaryDir dir_;
    void write(const QString& relative, const QByteArray& content) {
        const auto path = dir_.filePath(relative);
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(content);
    }
private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }
    void displayIdStripsPrefixAndSuffix() {
        QCOMPARE(DesktopApplications::displayId("gnome:org.gnome.Nautilus.desktop"), QString("org.gnome.Nautilus"));
        QCOMPARE(DesktopApplications::displayId("gnome:plain"), QString("plain"));
        QCOMPARE(DesktopApplications::displayId("code"), QString("code"));
        QCOMPARE(DesktopApplications::displayId("gnome:.desktop"), QString("gnome:.desktop"));
    }
    void namesTheOverviewSearchField() {
        const auto info = DesktopApplications::lookup("gnome:org.gnome.Shell.Overview.desktop", {dir_.path()}, "vi_VN");
        QVERIFY(info.found); // never shown as removed
        QCOMPARE(info.name, QString::fromUtf8("Ô tìm kiếm GNOME (phím Super)"));
    }
    void readsLocalizedNameAndIcon() {
        write("applications/org.example.App.desktop",
              "[Desktop Entry]\nType=Application\nName=Example\nName[vi]=Ví dụ\nName[de]=Beispiel\nIcon=example-icon\n"
              "[Desktop Action new]\nName=Hành động\nIcon=other\n");
        const auto vi = DesktopApplications::lookup("gnome:org.example.App.desktop", {dir_.path()}, "vi_VN");
        QVERIFY(vi.found);
        QCOMPARE(vi.name, QString::fromUtf8("Ví dụ"));
        QCOMPARE(vi.icon, QString("example-icon"));
        QCOMPARE(DesktopApplications::lookup("gnome:org.example.App.desktop", {dir_.path()}, "fr_FR").name, QString("Example"));
        QCOMPARE(DesktopApplications::lookup("gnome:org.example.App", {dir_.path()}, "de_DE").name, QString("Beispiel"));
    }
    void searchesDirectoriesInOrderAndNestedIds() {
        QTemporaryDir other;
        QVERIFY(other.isValid());
        QVERIFY(QDir().mkpath(other.filePath("applications/vendor")));
        QFile nested(other.filePath("applications/vendor/tool.desktop"));
        QVERIFY(nested.open(QIODevice::WriteOnly));
        nested.write("[Desktop Entry]\nName=Nested Tool\n");
        nested.close();
        const auto info = DesktopApplications::lookup("gnome:vendor-tool.desktop", {dir_.path(), other.path()}, "en_US");
        QVERIFY(info.found);
        QCOMPARE(info.name, QString("Nested Tool"));
        QVERIFY(info.icon.isEmpty());
    }
    void missingAndUnverifiableIds() {
        QVERIFY(!DesktopApplications::lookup("gnome:not-installed.desktop", {dir_.path()}, "en_US").found);
        // Non-desktop IDs are never reported as found or missing by lookup alone.
        QVERIFY(!DesktopApplications::isDesktopId("code"));
        QVERIFY(!DesktopApplications::lookup("code", {dir_.path()}, "en_US").found);
        // Path-like desktop IDs are rejected rather than escaping applications/.
        write("secret.desktop", "[Desktop Entry]\nName=Secret\n");
        QVERIFY(!DesktopApplications::lookup("gnome:../secret.desktop", {dir_.path() + "/applications"}, "en_US").found);
    }
    void entryWithoutNameStillCountsAsFound() {
        write("applications/noname.desktop", "[Desktop Entry]\nType=Application\n");
        const auto info = DesktopApplications::lookup("gnome:noname.desktop", {dir_.path()}, "en_US");
        QVERIFY(info.found);
        QVERIFY(info.name.isEmpty());
    }
    void pixmapPathFindsLooseFilesAndRejectsTraversal() {
        QVERIFY(QDir().mkpath(dir_.filePath("pixmaps")));
        QFile file(dir_.filePath("pixmaps/discord.png"));
        QVERIFY(file.open(QIODevice::WriteOnly)); file.write("x"); file.close();
        QCOMPARE(DesktopApplications::pixmapPath("discord", {dir_.path()}), dir_.filePath("pixmaps/discord.png"));
        QCOMPARE(DesktopApplications::pixmapPath("missing", {dir_.path()}), QString());
        QCOMPARE(DesktopApplications::pixmapPath("../secret", {dir_.path()}), QString());
        QCOMPARE(DesktopApplications::pixmapPath("dir/discord", {dir_.path()}), QString());
        const auto abs = dir_.filePath("pixmaps/discord.png");
        QCOMPARE(DesktopApplications::pixmapPath(abs, {dir_.path()}), abs);
    }
    void foldedKeyIgnoresCaseAndDiacritics() {
        QCOMPARE(DesktopApplications::foldedKey(QString::fromUtf8("Đồ Họa")), QString("do hoa"));
        QCOMPARE(DesktopApplications::foldedKey("ZEN"), DesktopApplications::foldedKey("zen"));
        QVERIFY(DesktopApplications::foldedKey("Äpfel") < DesktopApplications::foldedKey("Banana"));
    }
};
QTEST_MAIN(LinuxDesktopApplicationsTests)
#include "LinuxDesktopApplicationsTests.moc"
