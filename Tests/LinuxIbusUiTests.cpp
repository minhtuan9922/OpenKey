// The unmodified settings controllers and tray client against the real IBus
// engine on a private bus (Tests/RunIbusTests.sh): both sides of one contract.
#include "ApplicationMemoryController.h"
#include "FcitxActions.h"
#include "FcitxStatus.h"
#include "HotkeyOverview.h"
#include "InputMethodController.h"
#include "SettingsController.h"
#include <QDBusConnectionInterface>
#include <QProcess>
#include <QtTest>

class IbusUiTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        // Its exit code also covers the X keyboard layout, absent here.
        QProcess::execute("ibus", {"engine", "openkey"});
        auto* bus = QDBusConnection::sessionBus().interface();
        QTRY_VERIFY(bus->isServiceRegistered("org.openkey.IBus"));
    }
    void settings() {
        SettingsController controller(QDBusConnection::sessionBus());
        controller.reload();
        QTRY_COMPARE(controller.result(), "loaded");
        QCOMPARE(controller.runtimeStyle(), "Preedit");
        QVERIFY(controller.directSupported() && !controller.commitOnlySupported() && !controller.nativeDirectSupported());
        QVERIFY(controller.spellingSupported() && controller.quickTelexSupported() && controller.macrosSupported() &&
            controller.applicationRulesSupported());
        QCOMPARE(controller.runtimeAdvanced().size(), 7);
        controller.apply("CommitOnly");
        QCOMPARE(controller.result(), "unsupported");
        for (const char* style : {"Direct", "Preedit"}) {
            controller.reload();
            QTRY_VERIFY(controller.ready());
            controller.apply(style);
            QTRY_COMPARE(controller.result(), "confirmed");
            QCOMPARE(controller.runtimeStyle(), style);
        }
        controller.reload();
        QTRY_VERIFY(controller.ready());
        controller.applyQuickTelex("True");
        QTRY_COMPARE(controller.result(), "confirmed");
        QCOMPARE(controller.runtimeQuickTelex(), "True");
        controller.applyMacroTable("766e:5669e1bb8774;");
        QTRY_VERIFY(controller.ready());
        QCOMPARE(controller.runtimeMacroTable(), "766e:5669e1bb8774;");
        const auto backup = controller.backupJson();
        QVERIFY(controller.inspectBackup(backup).value("ok").toBool());
        controller.applyQuickTelex("False");
        QTRY_VERIFY(controller.ready());
        QVERIFY(controller.inspectBackup(backup).value("ok").toBool());
        controller.restoreBackup(backup);
        QTRY_COMPARE(controller.result(), "confirmed");
        QCOMPARE(controller.runtimeQuickTelex(), "True");
        controller.applyAdvanced("RememberInputMethodPerApplication", "True");
        QTRY_COMPARE(controller.result(), "confirmed");
        // The file the overview page reads.
        QFile file(qEnvironmentVariable("XDG_CONFIG_HOME") + "/openkey/ibus.conf");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto saved = file.readAll();
        QVERIFY(saved.contains("QuickTelex=True\n") && saved.contains("InputStyle=Preedit\n"));
    }
    void inputMethods() {
        InputMethodController controller(QDBusConnection::sessionBus());
        controller.reload();
        QTRY_COMPARE(controller.result(), "loaded");
        for (const char* method : {"openkey-vni", "keyboard-us", "openkey-simple-telex2", "openkey-telex"}) {
            controller.select(method);
            QTRY_COMPARE(controller.result(), "confirmed");
            QVERIFY(controller.backupJson().contains(method));
        }
    }
    void hotkeys() {
        HotkeyOverview overview(QDBusConnection::sessionBus());
        overview.reload();
        QTRY_COMPARE(overview.state(), "ready");
        QCOMPARE(overview.shortcuts().value("TriggerKeys").toStringList(), QStringList{"Control+space"});
        overview.apply("AltTriggerKeys", "Shift_L\nControl+Alt+v");
        QTRY_COMPARE(overview.state(), "ready");
        QCOMPARE(overview.shortcuts().value("AltTriggerKeys").toStringList(), (QStringList{"Shift_L", "Control+Alt+v"}));
        overview.apply("AltTriggerKeys", "");
        QTRY_COMPARE(overview.state(), "ready");
        QVERIFY(overview.shortcuts().value("AltTriggerKeys").toStringList().isEmpty());
    }
    void applicationMemory() {
        ApplicationMemoryController controller(QDBusConnection::sessionBus());
        controller.reload();
        QTRY_COMPARE(controller.result(), "loaded");
        controller.remember("gtk4-im:editor", "openkey-vni");
        QTRY_COMPARE(controller.result(), "confirmed");
        QCOMPARE(controller.entries().size(), 1);
        controller.update("gtk4-im:editor", "openkey-vni", "keyboard-us");
        QTRY_COMPARE(controller.result(), "confirmed");
        controller.removeAll();
        QTRY_COMPARE(controller.result(), "confirmed");
        QVERIFY(controller.entries().isEmpty());
    }
    void tray() {
        using openkey::InputMethod;
        using openkey::InputStatus;
        const std::pair<InputMethod, InputStatus> choices[] = {
            {InputMethod::Vni, InputStatus::Vni}, {InputMethod::English, InputStatus::English},
            {InputMethod::SimpleTelex1, InputStatus::SimpleTelex1}, {InputMethod::Telex, InputStatus::Telex}};
        for (const auto& [method, status] : choices) {
            QVERIFY(openkey::switchFcitxInputMethod(method) == openkey::ActionResult::Changed);
            QVERIFY(openkey::readFcitxStatus() == status);
        }
    }
};
QTEST_GUILESS_MAIN(IbusUiTests)
#include "LinuxIbusUiTests.moc"
