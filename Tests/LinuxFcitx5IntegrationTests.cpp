// Test discovery and event routing through a real initialized Fcitx instance.
// Paths are isolated by Fcitx's test helper; no real display/frontend is loaded.
#include "DirectInput.h"
#include "../Sources/OpenKey/linux/ApplicationMemory.h"
#include "../Sources/OpenKey/linux/MacroTable.h"
#include "GnomeFocusBridge.h"
#include <fcitx-config/iniparser.h>
#include <fcitx-utils/testing.h>
#include <fcitx-utils/event.h>
#include <fcitx-utils/misc.h>
#include <fcitx/action.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextmanager.h>
#include <fcitx/inputmethodgroup.h>
#include <fcitx/inputmethodmanager.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputpanel.h>
#include <fcitx/instance.h>
#include <fcitx/menu.h>
#include <fcitx/statusarea.h>
#include <fcitx/userinterfacemanager.h>
#include <algorithm>
#include <vector>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <coroutine>
#include <exception>
#include <stdexcept>

namespace {
void require(bool value, const char* label) {
    if (!value) throw std::runtime_error(label);
}
// One event-loop execution for the asynchronous bridge scenarios. sd-event
// loops cannot be restarted after exit(), so each wait resumes this coroutine.
struct LoopTask {
    struct promise_type {
        fcitx::EventLoop* loop = nullptr;
        std::exception_ptr error;
        LoopTask get_return_object() { return {std::coroutine_handle<promise_type>::from_promise(*this)}; }
        std::suspend_always initial_suspend() noexcept { return {}; }
        struct Final {
            bool await_ready() noexcept { return false; }
            void await_suspend(std::coroutine_handle<promise_type> task) noexcept { task.promise().loop->exit(); }
            void await_resume() noexcept {}
        };
        Final final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { error = std::current_exception(); }
    };
    std::coroutine_handle<promise_type> handle;
    ~LoopTask() { handle.destroy(); }
};
struct LoopWait {
    fcitx::EventLoop& loop;
    std::vector<std::unique_ptr<fcitx::EventSourceTime>>& timers;
    unsigned milliseconds;
    bool await_ready() const noexcept { return false; }
    void await_suspend(std::coroutine_handle<> handle) {
        timers.push_back(loop.addTimeEvent(CLOCK_MONOTONIC, fcitx::now(CLOCK_MONOTONIC) + milliseconds * 1000, 0,
            [handle](fcitx::EventSourceTime*, uint64_t) { handle.resume(); return false; }));
    }
    void await_resume() const noexcept {}
};
class Editor : public fcitx::InputContext {
public:
    explicit Editor(fcitx::InputContextManager& manager, const std::string& program = {}) : InputContext(manager, program) {
        created();
        setCapabilityFlags(fcitx::CapabilityFlag::Preedit);
    }
    ~Editor() override { destroy(); }
    const char* frontendName = "openkey-integration-test";
    const char* frontend() const override { return frontendName; }
    std::string committed;
    bool directDocument = false;
    std::string preedit() { return inputPanel().clientPreedit().toString(); }
    void report() {
        if (!directDocument) return;
        const auto count = static_cast<unsigned>(openkey::codepoints(committed).size());
        surroundingText().setText(committed, count, count);
        updateSurroundingText();
    }
    bool send(fcitx::Key key) {
        fcitx::KeyEvent event(this, key);
        if (keyEvent(event)) return true;
        // Unaccepted keys reach the client (Preedit Space, Direct boundary keys).
        if (!directDocument || key.isModifier() ||
            (key.states() & fcitx::KeyStates{fcitx::KeyState::Ctrl, fcitx::KeyState::Alt,
                                             fcitx::KeyState::Super}))
            return false;
        const auto ch = fcitx::Key::keySymToUnicode(key.sym());
        if (ch < 32 || ch >= 127) return false;
        committed += fcitx::utf8::UCS4ToUTF8(ch);
        report();
        return true;
    }
    void type(const std::string& text) {
        for (unsigned char ch : text) {
            require(send(fcitx::Key(fcitx::Key::keySymFromUnicode(ch))), "Letter bypassed addon");
        }
    }
private:
    void commitStringImpl(const std::string& text) override { committed += text; report(); }
    void deleteSurroundingTextImpl(int offset, unsigned int size) override {
        if (!directDocument) throw std::runtime_error("Unexpected surrounding text deletion");
        auto value = openkey::codepoints(committed);
        require(offset == -static_cast<int>(size) && size <= value.size(), "Invalid Direct edit range");
        value.resize(value.size() - size);
        committed = openkey::utf8(value);
        report();
    }
    void forwardKeyImpl(const fcitx::ForwardKeyEvent&) override {
        throw std::runtime_error("Unexpected synthesized key");
    }
    void updatePreeditImpl() override {}
};
// VS Code/Cursor integrated terminal (xterm.js, screen reader off) behind GNOME's
// ibus bridge: native a-z go to the PTY only, Space/A-Z also land in the helper
// textarea the IM sees. Commits land in both; the PTY applies DEL as erase.
class XtermClient : public fcitx::InputContext {
public:
    explicit XtermClient(fcitx::InputContextManager& manager) : InputContext(manager, "gnome-shell") {
        created();
        setCapabilityFlags(fcitx::CapabilityFlags{fcitx::CapabilityFlag::Preedit,
            fcitx::CapabilityFlag::FormattedPreedit, fcitx::CapabilityFlag::SurroundingText});
        report();
    }
    ~XtermClient() override { destroy(); }
    const char* frontend() const override { return "ibus"; }
    std::u32string pty, textarea;
    unsigned dels = 0, deletions = 0;
    void tap(char ch) {
        const fcitx::Key key(fcitx::Key::keySymFromUnicode(static_cast<unsigned char>(ch)), fcitx::KeyStates{}, 10 + ch);
        fcitx::KeyEvent press(this, key);
        if (!keyEvent(press)) {
            pty.push_back(static_cast<char32_t>(ch));
            if (ch == ' ' || (ch >= 'A' && ch <= 'Z')) { textarea.push_back(static_cast<char32_t>(ch)); report(); }
        }
        fcitx::KeyEvent release(this, key, true);
        keyEvent(release);
    }
    void type(const std::string& text) { for (const char ch : text) tap(ch); }
    std::string text() const { return openkey::utf8(pty); }
private:
    void report() {
        const auto size = static_cast<unsigned>(textarea.size());
        surroundingText().setText(openkey::utf8(textarea), size, size);
        updateSurroundingText();
    }
    void commitStringImpl(const std::string& value) override {
        for (const auto ch : openkey::codepoints(value)) {
            if (ch == U'\x7f') { ++dels; if (!pty.empty()) pty.pop_back(); }
            else pty.push_back(ch);
        }
        textarea += openkey::codepoints(value);
        report();
    }
    // Only the textarea changes; the PTY never sees a surrounding deletion.
    void deleteSurroundingTextImpl(int offset, unsigned int size) override {
        ++deletions;
        if (offset <= 0 && static_cast<unsigned>(-offset) <= textarea.size() && size <= static_cast<unsigned>(-offset))
            textarea.erase(textarea.size() + offset, size);
        report();
    }
    void forwardKeyImpl(const fcitx::ForwardKeyEvent&) override {}
    void updatePreeditImpl() override {}
};
} // namespace

int main(int argc, char** args) {
    require(argc == 3, "Expected install prefix and relative library directory");
    // Unlike setupTestingEnvironment (which disables all config writes), this
    // fixture needs persistence. All paths are owned temporary directories;
    // no installed addon/data/configuration is modified.
    struct Paths {
        std::filesystem::path root;
        Paths() {
            char pattern[] = "/tmp/openkey-fcitx-test-XXXXXX";
            const auto* directory = mkdtemp(pattern);
            require(directory, "Cannot create private test paths");
            root = directory;
        }
        ~Paths() { std::filesystem::remove_all(root); }
    } paths;
    std::filesystem::create_directories(paths.root / "config");
    std::filesystem::create_directories(paths.root / "data/inputmethod");
    // Test descriptor for the English slot; no real keyboard frontend needed.
    std::ofstream(paths.root / "data/inputmethod/keyboard-us.conf") <<
        "[InputMethod]\nName=English fixture\nUniqueName=keyboard-us\nAddon=openkey\n";
    // The package installs only the unified "openkey" descriptor (0.2.52+).
    // Pre-0.2.52 per-method descriptors are private fixtures here, so the older
    // routing/memory coverage below keeps exercising hand-kept legacy entries.
    {
        std::vector<std::string> installed;
        for (const auto& item : std::filesystem::directory_iterator(std::filesystem::path(args[1]) / "share/fcitx5/inputmethod"))
            installed.push_back(item.path().filename().string());
        require(installed == std::vector<std::string>{"openkey.conf"}, "Package must install exactly one OpenKey input method");
    }
    for (const auto* legacy : {"openkey-telex", "openkey-vni", "openkey-simple-telex1", "openkey-simple-telex2"})
        std::ofstream(paths.root / "data/inputmethod" / (std::string(legacy) + ".conf")) <<
            "[InputMethod]\nName=Legacy fixture\nLangCode=vi\nAddon=openkey\n";
    setenv("SKIP_FCITX_PATH", "1", 1);
    unsetenv("SKIP_FCITX_USER_PATH");
    setenv("FCITX_CONFIG_HOME", (paths.root / "config").c_str(), 1);
    setenv("FCITX_DATA_HOME", (paths.root / "user-data").c_str(), 1);
    setenv("FCITX_CACHE_HOME", (paths.root / "cache").c_str(), 1);
    setenv("FCITX_ADDON_DIRS", (std::filesystem::path(args[1]) / args[2] / "fcitx5").c_str(), 1);
    const auto dataDirs = (paths.root / "data").string() + ":" + (std::filesystem::path(args[1]) / "share/fcitx5").string();
    setenv("FCITX_DATA_DIRS", dataDirs.c_str(), 1);
    char name[] = "openkey-integration-test";
    char disable[] = "--disable=all";
    char enable[] = "--enable=openkey";
    char* argv[] = {name, disable, enable, nullptr};
    fcitx::Instance instance(3, argv);
    instance.addonManager().registerDefaultLoader(nullptr);
    instance.initialize();
    auto& manager = instance.inputMethodManager();
    require(manager.entry("openkey") && manager.entry("openkey")->name() == "OpenKey" &&
            manager.entry("openkey")->languageCode() == "vi", "Unified OpenKey descriptor not discovered");
    require(manager.entry("openkey-telex"), "Telex fixture not discovered");
    require(manager.entry("openkey-vni"), "VNI fixture not discovered");
    require(instance.addonManager().addon("openkey", false), "Memory addon must load at startup before selecting a Vietnamese method");

    auto group = manager.currentGroup();
    group.inputMethodList().clear();
    group.inputMethodList().emplace_back("openkey-telex");
    group.inputMethodList().emplace_back("openkey-vni");
    for (const auto* name : {"openkey-simple-telex1", "openkey-simple-telex2"}) {
        require(manager.entry(name), "Simple Telex descriptor not discovered");
        group.inputMethodList().emplace_back(name);
    }
    group.inputMethodList().emplace_back("openkey");
    group.inputMethodList().emplace_back("keyboard-us");
    group.setDefaultInputMethod("openkey-telex");
    manager.setGroup(std::move(group));

    // ---- Unified input method: typing method is the InputType setting ----
    {
        auto* unifiedEngine = dynamic_cast<fcitx::InputMethodEngine*>(instance.addonManager().addon("openkey", true));
        require(unifiedEngine, "Unified engine missing");
        auto& ui = instance.userInterfaceManager();
        auto* typeAction = ui.lookupAction("openkey-input-type");
        auto* styleAction = ui.lookupAction("openkey-input-style");
        auto* telexItem = ui.lookupAction("openkey-input-type-telex");
        auto* vniItem = ui.lookupAction("openkey-input-type-vni");
        auto* simple1Item = ui.lookupAction("openkey-input-type-simple-telex1");
        auto* simple2Item = ui.lookupAction("openkey-input-type-simple-telex2");
        require(typeAction && styleAction && telexItem && vniItem && simple1Item && simple2Item, "Typing method actions not registered");
        require(typeAction->menu() && typeAction->menu()->actions().size() == 4 &&
                styleAction->menu() && styleAction->menu()->actions().size() == 4, "Menus must list every method and style");
        require(ui.lookupAction("openkey-input-style-NativeDirect") && ui.lookupAction("openkey-input-style-Preedit"), "Style actions");
        Editor unified(instance.inputContextManager());
        unified.focusIn();
        instance.setCurrentInputMethod(&unified, "openkey", false);
        require(instance.inputMethod(&unified) == "openkey", "Unified method not activated");
        const auto statusActions = unified.statusArea().actions(fcitx::StatusGroup::InputMethod);
        require(std::count(statusActions.begin(), statusActions.end(), typeAction) == 1 &&
                std::count(statusActions.begin(), statusActions.end(), styleAction) == 1, "Status area must show OpenKey menus once");
        require(typeAction->shortText(&unified) == "Telex" && telexItem->isChecked(&unified) && !vniItem->isChecked(&unified),
                "Default typing method must be Telex");
        require(unifiedEngine->subModeLabel(*manager.entry("openkey"), unified) == "T", "Indicator label for Telex");
        unified.type("tieengs");
        require(unified.preedit() == "tiếng", "Unified Telex preedit");
        // Switching mid-word from the tray menu finishes the word once, cleanly.
        vniItem->activate(&unified);
        require(unified.committed == "tiếng" && unified.preedit().empty(), "Mid-word switch must commit the old word exactly once");
        require(typeAction->shortText(&unified) == "VNI" && vniItem->isChecked(&unified) && !telexItem->isChecked(&unified),
                "Menu must show the new typing method");
        require(unifiedEngine->subModeLabel(*manager.entry("openkey"), unified) == "N", "Indicator label for VNI");
        unified.type("vie6t5");
        require(unified.preedit() == "việt", "Switch must apply immediately");
        require(!unified.send(fcitx::Key(FcitxKey_space)) && unified.committed == "tiếngviệt", "VNI commit after switch");
        fcitx::RawConfig saved;
        fcitx::readAsIni(saved, "conf/openkey.conf");
        require(saved.valueByPath("InputType") && *saved.valueByPath("InputType") == "VNI", "Menu choice must be saved");
        // fcitx5-configtool / OpenKey settings / service: a partial config patch.
        fcitx::RawConfig patch;
        patch.setValueByPath("InputType", "SimpleTelex1");
        unifiedEngine->setConfig(patch);
        require(typeAction->shortText(&unified) == "Simple Telex 1" && simple1Item->isChecked(&unified), "Config patch updates menu");
        unified.type("w");
        require(unified.preedit() == "w", "Simple Telex 1 semantics after config switch");
        simple2Item->activate(&unified);
        require(unified.committed == "tiếngviệtw" && unified.preedit().empty(), "Second mid-word switch");
        unified.type("w");
        require(unified.preedit() == "ư", "Simple Telex 2 semantics after menu switch");
        {   // Hand-edited file + reload (fcitx5-remote -r) also switches cleanly.
            fcitx::RawConfig file;
            fcitx::readAsIni(file, "conf/openkey.conf");
            file.setValueByPath("InputType", "VNI");
            require(fcitx::safeSaveAsIni(file, "conf/openkey.conf"), "Reload fixture");
            unifiedEngine->reloadConfig();
            require(unified.committed == "tiếngviệtwư" && unified.preedit().empty(), "Reload must finish the word");
            require(typeAction->shortText(&unified) == "VNI" && vniItem->isChecked(&unified), "Reload updates menu");
            unified.type("u7");
            require(unified.preedit() == "ư", "VNI after reload");
            simple2Item->activate(&unified);
            require(unified.committed == "tiếngviệtwưư", "Switch after reload");
            unified.committed = "tiếngviệtw"; // keep the expectations below independent of this block
            unified.type("w");
            require(unified.preedit() == "ư", "Simple Telex 2 after reload block");
        }
        patch.setValueByPath("InputType", "NotAMethod");
        unifiedEngine->setConfig(patch);
        require(typeAction->shortText(&unified) == "Simple Telex 2", "Invalid typing method must be ignored");
        telexItem->activate(&unified);
        require(unified.committed == "tiếngviệtwư" && unified.preedit().empty(), "Third mid-word switch");
        unified.type("hoas");
        require(unified.preedit() == "hoá", "Back to Telex");
        // English: OpenKey menus leave the status area with the method.
        instance.setCurrentInputMethod(&unified, "keyboard-us", false);
        const auto englishActions = unified.statusArea().actions(fcitx::StatusGroup::InputMethod);
        require(std::count(englishActions.begin(), englishActions.end(), typeAction) == 0, "Menus must not stay on another IM");
        require(unified.committed == "tiếngviệtwưhoá", "Switch to English commits the word");
        unified.focusOut();
        // A legacy descriptor keeps its own fixed method regardless of InputType.
        Editor legacy(instance.inputContextManager());
        legacy.focusIn();
        instance.setCurrentInputMethod(&legacy, "openkey-vni", false);
        legacy.type("vie6t5");
        require(legacy.preedit() == "việt", "Legacy VNI descriptor must not follow InputType");
        legacy.focusOut();
        fcitx::readAsIni(saved, "conf/openkey.conf");
        require(*saved.valueByPath("InputType") == "Telex", "Fixture restored to Telex");
    }

    for (const auto* name : {"openkey-simple-telex1", "openkey-simple-telex2"}) {
        Editor simple(instance.inputContextManager());
        simple.focusIn();
        instance.setCurrentInputMethod(&simple, name, false);
        simple.type("tieengs");
        require(simple.preedit() == "tiếng", "Simple Telex pipeline preedit");
        require(simple.send(fcitx::Key(FcitxKey_BackSpace)), "Simple Backspace not consumed");
        require(simple.preedit() == "tiến", "Simple Backspace result");
        simple.type("g");
        simple.send(fcitx::Key(FcitxKey_space));
        require(simple.committed == "tiếng", "Simple Telex commit");
        simple.type("w");
        require(simple.preedit() == (std::string(name) == "openkey-simple-telex1" ? "w" : "ư"),
                "Simple Telex standalone W semantics");
        simple.focusOut();
    }
    Editor first(instance.inputContextManager());
    first.focusIn();
    instance.setCurrentInputMethod(&first, "openkey-telex", false);
    require(instance.inputMethod(&first) == "openkey-telex", "Telex not activated");
    first.type("tieengs");
    require(first.preedit() == "tiếng", "Telex pipeline preedit");
    first.focusOut();
    require(first.preedit().empty() && first.committed == "tiếng", "Focus-out lost composition");

    Editor second(instance.inputContextManager());
    second.focusIn();
    instance.setCurrentInputMethod(&second, "openkey-vni", false);
    second.type("vie6t5");
    require(second.preedit() == "việt", "VNI pipeline preedit");
    require(second.send(fcitx::Key(FcitxKey_BackSpace)), "Pipeline Backspace not consumed");
    require(second.preedit() == "việ", "Pipeline Backspace result");
    second.type("t");
    require(!second.send(fcitx::Key(FcitxKey_space)), "Space should reach the application");
    require(second.committed == "việt" && second.preedit().empty(), "VNI pipeline commit");
    second.type("tie6ng1");
    instance.setCurrentInputMethod(&second, "openkey-telex", false);
    require(second.committed == "việttiếng" && second.preedit().empty(), "Method switch lost composition");
    second.type("hoas");
    require(second.preedit() == "hoá", "Mode switch retained old VNI engine state");
    second.focusOut();
    first.focusIn();
    instance.setCurrentInputMethod(&first, "openkey-telex", false);
    first.type("dduowngf");
    require(first.preedit() == "đường", "Focus return did not start a new composition");
    first.focusOut();
    require(first.committed == "tiếngđường", "Focus return duplicated a word");

    // Some frontends commit preedit themselves. The engine/core must not send
    // another commitString; the frontend's own insertion is outside this mock.
    Editor clientCommit(instance.inputContextManager());
    clientCommit.setCapabilityFlags(fcitx::CapabilityFlags{
        fcitx::CapabilityFlag::Preedit, fcitx::CapabilityFlag::ClientUnfocusCommit});
    clientCommit.focusIn();
    instance.setCurrentInputMethod(&clientCommit, "openkey-telex", false);
    clientCommit.type("tieengs");
    require(clientCommit.preedit() == "tiếng", "Client commit preedit missing");
    clientCommit.focusOut();
    require(clientCommit.committed.empty() && clientCommit.preedit().empty(),
            "Server duplicated a client-owned focus-out commit");

    // Without client preedit, the addon owns the server-side composition.
    Editor serverPreedit(instance.inputContextManager());
    serverPreedit.setCapabilityFlags(fcitx::CapabilityFlags{});
    serverPreedit.focusIn();
    instance.setCurrentInputMethod(&serverPreedit, "openkey-telex", false);
    serverPreedit.type("vieetj");
    require(serverPreedit.inputPanel().preedit().toString() == "việt", "Server preedit missing");
    serverPreedit.focusOut();
    require(serverPreedit.committed == "việt" && serverPreedit.inputPanel().preedit().toString().empty(),
            "Server preedit focus-out lost or duplicated a word");

    auto* addon = instance.addonManager().addon("openkey", true);
    fcitx::RawConfig directSettings;
    directSettings.setValueByPath("InputStyle", "Direct");
    addon->setConfig(directSettings);
    Editor direct(instance.inputContextManager());
    direct.directDocument = true;
    direct.setCapabilityFlags(fcitx::CapabilityFlags{
        fcitx::CapabilityFlag::Preedit, fcitx::CapabilityFlag::SurroundingText});
    direct.report();
    direct.focusIn();
    instance.setCurrentInputMethod(&direct, "openkey-telex", false);
    direct.type("print");
    require(direct.committed == "print" && direct.preedit().empty(), "Direct identifier pipeline");
    require(direct.send(fcitx::Key(FcitxKey_space)), "Direct Space must be serialized");
    direct.type("tieengs");
    require(direct.committed == "print tiếng" && direct.preedit().empty(), "Direct Telex pipeline");
    instance.setCurrentInputMethod(&direct, "openkey-vni", false);
    direct.type("vie6t5");
    require(direct.committed == "print tiếngviệt" && direct.preedit().empty(), "Direct VNI pipeline");
    direct.focusOut();
    require(direct.committed == "print tiếngviệt", "Direct pipeline focus-out duplicated text");

    fcitx::RawConfig bufferedSettings;
    bufferedSettings.setValueByPath("InputStyle", "CommitOnly");
    addon->setConfig(bufferedSettings);
    Editor buffered(instance.inputContextManager());
    buffered.setCapabilityFlags(fcitx::CapabilityFlags{
        fcitx::CapabilityFlag::Preedit, fcitx::CapabilityFlag::ClientUnfocusCommit});
    buffered.focusIn();
    instance.setCurrentInputMethod(&buffered, "openkey-telex", false);
    buffered.type("tieengs");
    require(buffered.committed.empty() && buffered.preedit().empty() &&
        buffered.inputPanel().preedit().toString() == "tiếng", "CommitOnly pipeline leaked incremental text");
    buffered.focusOut();
    require(buffered.committed == "tiếng" && buffered.inputPanel().preedit().toString().empty(),
        "CommitOnly focus-out lost or duplicated server-owned text");
    buffered.focusIn();
    instance.setCurrentInputMethod(&buffered, "openkey-telex", false);
    buffered.type("tieengs");
    instance.setCurrentInputMethod(&buffered, "openkey-vni", false);
    require(buffered.committed == "tiếngtiếng", "CommitOnly method switch lost word");
    buffered.type("vie6t5");
    require(!buffered.send(fcitx::Key(FcitxKey_Return)), "CommitOnly Enter must remain native");
    require(buffered.committed == "tiếngtiếngviệt" && buffered.preedit().empty(), "CommitOnly VNI pipeline commit");
    buffered.type("tie6ng1");
    bufferedSettings.setValueByPath("InputStyle", "Preedit");
    addon->setConfig(bufferedSettings);
    require(buffered.committed == "tiếngtiếngviệttiếng" && buffered.preedit().empty(),
        "Leaving CommitOnly must finish the word once");
    buffered.type("vie6t5");
    require(buffered.preedit() == "việt", "Leaving CommitOnly did not restore client preedit");
    buffered.focusOut();
    fcitx::RawConfig nativeSettings;
    nativeSettings.setValueByPath("InputStyle", "NativeDirect");
    addon->setConfig(nativeSettings);
    Editor native(instance.inputContextManager());
    native.directDocument = true;
    native.setCapabilityFlags(fcitx::CapabilityFlags{
        fcitx::CapabilityFlag::Preedit, fcitx::CapabilityFlag::SurroundingText,
        fcitx::CapabilityFlag::ClientUnfocusCommit});
    native.report();
    native.focusIn();
    instance.setCurrentInputMethod(&native, "openkey-telex", false);
    native.type("print tieengs vieetj");
    require(native.committed == "print tiếng việt" && native.preedit().empty() &&
        native.inputPanel().preedit().toString().empty(), "NativeDirect real pipeline lost text or displayed a popup");
    native.focusOut();
    require(native.committed == "print tiếng việt", "NativeDirect pipeline focus-out duplicated a word");
    Editor nativeUrl(instance.inputContextManager());
    nativeUrl.directDocument = true;
    nativeUrl.setCapabilityFlags(fcitx::CapabilityFlags{fcitx::CapabilityFlag::Preedit,
        fcitx::CapabilityFlag::FormattedPreedit, fcitx::CapabilityFlag::SurroundingText,
        fcitx::CapabilityFlag::Url});
    nativeUrl.report(); nativeUrl.focusIn();
    instance.setCurrentInputMethod(&nativeUrl, "openkey-telex", false);
    nativeUrl.type("tieengs vieetj");
    require(nativeUrl.committed == "tiếng việt" && nativeUrl.preedit().empty(),
        "URL capability must not disable NativeDirect conversion in the key pipeline");
    nativeUrl.focusOut();
    require(nativeUrl.committed == "tiếng việt", "NativeDirect URL focus-out duplicated text");

    // Real focus/switch pipeline, including English when OpenKey is inactive.
    // No desktop process or user's input-method group is involved.
    openkey::ApplicationMemory model;
    require(!model.remember("gnome-shell", "openkey-telex") &&
            !model.remember("gtk:unknown", "keyboard-us"), "Bridge ID must not be remembered");
    for (unsigned i = 0; i < openkey::ApplicationMemory::MaxApplications; ++i)
        require(model.remember("app-" + std::to_string(i), "openkey-vni"), "Memory capacity fixture");
    require(!model.remember("over-limit", "keyboard-us"), "Memory must be bounded");
    const auto encoded = model.encode();
    require(!model.load("not-encoded") && model.encode() == encoded, "Malformed memory must not replace valid state");
    openkey::ApplicationMemory loaded;
    require(loaded.load(encoded) && loaded.lookup("app-0") == "openkey-vni", "Memory persistence roundtrip");
    require(loaded.remember("app-0", "unsupported-ime") && loaded.lookup("app-0").empty(),
            "Explicit unsupported method must discard the prior preference");

    auto memoryGroup = manager.currentGroup();
    memoryGroup.inputMethodList().insert(memoryGroup.inputMethodList().begin(), fcitx::InputMethodGroupItem("keyboard-us"));
    manager.setGroup(std::move(memoryGroup));
    auto* engine = dynamic_cast<fcitx::InputMethodEngine*>(instance.addonManager().addon("openkey", true));
    require(engine, "Memory engine missing");
    fcitx::RawConfig remember;
    remember.setValueByPath("RememberInputMethodPerApplication", "True");
    remember.setValueByPath("InputStyle", "Preedit");
    engine->setConfig(remember);
    Editor browser(instance.inputContextManager(), "test-browser");
    Editor code(instance.inputContextManager(), "test-code");
    for (const auto* desired : {"openkey-telex", "openkey-vni", "openkey-simple-telex1", "openkey-simple-telex2", "keyboard-us"}) {
        browser.focusIn();
        instance.setCurrentInputMethod(&browser, desired, false);
        if (instance.inputMethod(&browser) != desired) throw std::runtime_error(std::string("User-selected method: ") + desired + " actual: " + instance.inputMethod(&browser));
        browser.focusOut();
        code.focusIn();
        instance.setCurrentInputMethod(&code, std::string(desired) == "openkey-vni" ? "openkey-telex" : "openkey-vni", false);
        code.focusOut();
        const auto defaultBefore = manager.currentGroup().defaultInputMethod();
        Editor nextWindow(instance.inputContextManager(), "test-browser");
        nextWindow.focusIn();
        require(instance.inputMethod(&nextWindow) == desired, "New context must restore the application's remembered method");
        require(manager.currentGroup().defaultInputMethod() == defaultBefore, "Restore must not change global group default");
        nextWindow.focusOut();
    }
    fcitx::RawConfig savedMemory;
    fcitx::readAsIni(savedMemory, "conf/openkey-app-memory.conf");
    const auto* entries = savedMemory.valueByPath("Entries");
    require(entries && loaded.load(*entries) && loaded.lookup("test-browser") == "keyboard-us",
            "English selection must persist while OpenKey is inactive");
    require(loaded.lookup("test-code") == "openkey-vni", "Applications must have separate remembered methods");
    // Change the fixture file independently: reload must actually read it,
    // not just preserve a previously cached preference.
    loaded.remember("test-code", "openkey-simple-telex2");
    savedMemory.setValueByPath("Entries", loaded.encode());
    require(fcitx::safeSaveAsIni(savedMemory, "conf/openkey-app-memory.conf"), "Cannot save private memory fixture");
    engine->reloadConfig();
    code.focusIn();
    require(instance.inputMethod(&code) == "openkey-simple-telex2", "Changed file must load on config reload");
    instance.setCurrentInputMethod(&code, "openkey-vni", false);
    code.type("vie6t5");
    code.focusOut();
    require(code.committed == "việt", "Focus restore must preserve normal composition/focus-out commit");
    // Shared bridge and password contexts must neither learn nor restore.
    Editor bridge(instance.inputContextManager(), "gnome-shell");
    bridge.focusIn(); instance.setCurrentInputMethod(&bridge, "openkey-telex", false); bridge.focusOut();
    Editor secret(instance.inputContextManager(), "test-private");
    secret.setCapabilityFlags(fcitx::CapabilityFlag::Password);
    secret.focusIn(); instance.setCurrentInputMethod(&secret, "openkey-vni", false); secret.focusOut();
    Editor knownSecret(instance.inputContextManager(), "test-code");
    knownSecret.setCapabilityFlags(fcitx::CapabilityFlag::Password);
    knownSecret.focusIn(); knownSecret.focusOut();
    fcitx::readAsIni(savedMemory, "conf/openkey-app-memory.conf");
    entries = savedMemory.valueByPath("Entries");
    require(entries && loaded.load(*entries) && loaded.lookup("gnome-shell").empty() && loaded.lookup("test-private").empty() &&
            loaded.lookup("test-code") == "openkey-vni",
            "Bridge and sensitive contexts must never be stored");
    const auto completeGroup = manager.currentGroup();
    auto reducedGroup = completeGroup;
    auto& list = reducedGroup.inputMethodList();
    list.erase(std::remove_if(list.begin(), list.end(), [](const auto& item) { return item.name() == "openkey-vni"; }), list.end());
    reducedGroup.setDefaultInputMethod("openkey-telex");
    manager.setGroup(std::move(reducedGroup));
    Editor missingMethod(instance.inputContextManager(), "test-code");
    missingMethod.focusIn();
    require(instance.inputMethod(&missingMethod) != "openkey-vni", "Absent method must not be restored or added");
    missingMethod.focusOut();
    fcitx::readAsIni(savedMemory, "conf/openkey-app-memory.conf");
    require(savedMemory.valueByPath("Entries") && loaded.load(*savedMemory.valueByPath("Entries")) &&
            loaded.lookup("test-code") == "openkey-vni", "Missing group entry must not overwrite the saved preference");
    manager.setGroup(completeGroup);
    remember.setValueByPath("RememberInputMethodPerApplication", "False"); engine->setConfig(remember);
    code.focusIn(); instance.setCurrentInputMethod(&code, "openkey-telex", false); code.focusOut();
    fcitx::readAsIni(savedMemory, "conf/openkey-app-memory.conf");
    require(savedMemory.valueByPath("Entries") && loaded.load(*savedMemory.valueByPath("Entries")) &&
            loaded.lookup("test-code") == "openkey-vni", "Disabled feature must not learn new selections");
    Editor disabled(instance.inputContextManager(), "test-browser");
    instance.setCurrentInputMethod(&disabled, "openkey-telex", true);
    disabled.focusIn();
    require(instance.inputMethod(&disabled) == "openkey-telex", "Disabled feature must not restore saved English preference");
    disabled.focusOut();

    // Management endpoint: edits are persisted, compare-and-set is atomic,
    // and changing a preference never switches a currently focused editor.
    auto memorySnapshot = [&] {
        fcitx::RawConfig view;
        const auto* config = engine->getSubConfig("application-memory");
        require(config, "Application memory management endpoint missing");
        config->save(view);
        return view;
    };
    require(!engine->getSubConfig("unknown"), "Unknown subconfig must not expose memory");
    const auto beforeManagement = memorySnapshot();
    const auto originalMemory = *beforeManagement.valueByPath("Entries");
    require(*beforeManagement.valueByPath("IdentityStatus") == "disabled", "Disabled identity status");
    openkey::ApplicationMemory edited;
    require(edited.load(originalMemory), "Management snapshot parse");
    edited.remember("test-code", "openkey-simple-telex1");
    fcitx::RawConfig patch;
    patch.setValueByPath("ExpectedEntries", originalMemory);
    patch.setValueByPath("Entries", edited.encode());
    code.focusIn();
    const auto activeBeforeEdit = instance.inputMethod(&code);
    engine->setSubConfig("application-memory", patch);
    require(instance.inputMethod(&code) == activeBeforeEdit, "Management must not switch the active method");
    require(*memorySnapshot().valueByPath("Entries") == edited.encode(), "Management edit readback");
    code.focusOut();
    fcitx::readAsIni(savedMemory, "conf/openkey-app-memory.conf");
    require(*savedMemory.valueByPath("Entries") == edited.encode(), "Management edit must persist");
    patch.setValueByPath("Entries", originalMemory); // Stale expected baseline.
    engine->setSubConfig("application-memory", patch);
    require(*memorySnapshot().valueByPath("Entries") == edited.encode(), "Stale edit must not overwrite new memory");
    patch.setValueByPath("ExpectedEntries", edited.encode());
    patch.setValueByPath("Entries", "invalid");
    engine->setSubConfig("application-memory", patch);
    require(*memorySnapshot().valueByPath("Entries") == edited.encode(), "Malformed memory must be rejected");
    patch.setValueByPath("Entries", originalMemory);
    patch.setValueByPath("CurrentApplication", "forged-app");
    engine->setSubConfig("application-memory", patch);
    require(*memorySnapshot().valueByPath("Entries") == edited.encode(), "Read-only management fields must reject write");
    fcitx::RawConfig restoreMemory;
    restoreMemory.setValueByPath("ExpectedEntries", edited.encode());
    restoreMemory.setValueByPath("Entries", originalMemory);
    engine->setSubConfig("application-memory", restoreMemory);
    require(*memorySnapshot().valueByPath("Entries") == originalMemory, "Management fixture restore");

    const auto memoryFile = paths.root / "config/conf/openkey-app-memory.conf";
    const auto memoryBackup = paths.root / "config/conf/openkey-app-memory.conf.backup";
    std::filesystem::rename(memoryFile, memoryBackup);
    std::filesystem::create_directory(memoryFile); // Make atomic publish fail.
    patch = fcitx::RawConfig();
    patch.setValueByPath("ExpectedEntries", originalMemory);
    patch.setValueByPath("Entries", edited.encode());
    engine->setSubConfig("application-memory", patch);
    require(*memorySnapshot().valueByPath("Entries") == originalMemory, "Failed persistence must not publish edited runtime");
    std::filesystem::remove_all(memoryFile);
    std::filesystem::rename(memoryBackup, memoryFile);
    openkey::ApplicationMemory deleted;
    require(deleted.load(originalMemory), "Delete fixture parse");
    deleted.remember("test-code", "");
    patch.setValueByPath("Entries", deleted.encode());
    engine->setSubConfig("application-memory", patch);
    require(*memorySnapshot().valueByPath("Entries") == deleted.encode(), "Management must delete an entry");
    restoreMemory.setValueByPath("ExpectedEntries", deleted.encode());
    engine->setSubConfig("application-memory", restoreMemory);
    require(*memorySnapshot().valueByPath("Entries") == originalMemory, "Delete fixture restore");

    // The test launcher supplies a private D-Bus. Claiming the Shell name
    // without replacement also prevents accidentally impersonating a live Shell.
    auto& loop = instance.eventLoop();
    fcitx::dbus::Bus shell(fcitx::dbus::BusType::Session);
    require(shell.isOpen() && shell.requestName("org.gnome.Shell", fcitx::dbus::RequestNameFlag::None), "Private Shell fixture name unavailable");
    shell.attachEventLoop(&loop);
    std::string app = "google-chrome.desktop", session = "12345678-1234-1234-1234-123456789abc";
    uint32_t serial = 1;
    bool malformed = false, hold = false, changing = false, sessionChanging = false;
    auto endpoint = shell.addObject("/org/openkey/FocusedApplication", [&](fcitx::dbus::Message& message) {
        if (message.member() != "GetFocus") return false;
        if (hold) return true;
        auto reply = message.createReply();
        if (changing) ++serial;
        if (sessionChanging) session.back() = session.back() == 'a' ? 'b' : 'a';
        if (malformed) reply << app;
        else reply << app << session << serial;
        reply.send(); return true;
    });
    require(static_cast<bool>(endpoint), "Cannot export private identity fixture");
    std::vector<std::unique_ptr<fcitx::EventSourceTime>> timers;
    const auto pump = [&](unsigned ms = 40) { return LoopWait{loop, timers, ms}; };
    const auto changed = [&] {
        auto signal = shell.createSignal("/org/openkey/FocusedApplication", "org.openkey.FocusedApplication1", "Changed");
        signal.send();
    };
    auto bridgeTests = [&]() -> LoopTask {
    remember.setValueByPath("RememberInputMethodPerApplication", "True");
    remember.setValueByPath("UseGnomeApplicationIdentity", "True");
    engine->setConfig(remember);
    Editor gnome(instance.inputContextManager(), "gnome-shell"); gnome.frontendName = "ibus";
    gnome.focusIn(); co_await pump();
    require(*memorySnapshot().valueByPath("IdentityStatus") == "connected" &&
            *memorySnapshot().valueByPath("CurrentApplication") == "gnome:google-chrome.desktop", "Management must expose a confirmed GNOME context");
    const auto regularCapabilities = gnome.capabilityFlags();
    gnome.setCapabilityFlags(fcitx::CapabilityFlag::Password);
    require(memorySnapshot().valueByPath("CurrentApplication")->empty(), "Management must hide sensitive context identities");
    gnome.setCapabilityFlags(regularCapabilities);
    instance.setCurrentInputMethod(&gnome, "openkey-simple-telex1", false); co_await pump(); gnome.focusOut();
    app = "code.desktop"; ++serial; changed(); co_await pump(10);
    gnome.focusIn(); co_await pump();
    instance.setCurrentInputMethod(&gnome, "openkey-vni", false); co_await pump(); gnome.focusOut();
    app = "google-chrome.desktop"; ++serial; changed(); co_await pump(10);
    gnome.focusIn(); co_await pump();
    require(instance.inputMethod(&gnome) == "openkey-simple-telex1", "GNOME app identity must restore Chrome separately from Code");
    gnome.focusOut();
    fcitx::readAsIni(savedMemory, "conf/openkey-app-memory.conf");
    require(savedMemory.valueByPath("Entries") && loaded.load(*savedMemory.valueByPath("Entries")) &&
        loaded.lookup("gnome:google-chrome.desktop") == "openkey-simple-telex1" &&
        loaded.lookup("gnome:code.desktop") == "openkey-vni" && loaded.lookup("gnome-shell").empty(),
        "Only namespaced desktop IDs may persist from the Shell bridge");
    app = "code.desktop"; ++serial; changed(); co_await pump(10);
    gnome.focusIn(); co_await pump(); gnome.focusOut();
    app = "google-chrome.desktop"; ++serial; changed(); co_await pump(10);
    gnome.focusIn();
    {
        fcitx::dbus::Bus unrelated(fcitx::dbus::BusType::Session);
        auto spoof = unrelated.createSignal("/org/openkey/FocusedApplication", "org.openkey.FocusedApplication1", "Changed");
        spoof.send(); co_await pump();
        require(instance.inputMethod(&gnome) == "openkey-simple-telex1", "Signal from an unrelated bus peer must not invalidate the Shell binding");
    }
    gnome.focusOut();
    app = "code.desktop"; ++serial; changed(); co_await pump(10);
    gnome.focusIn(); co_await pump(); gnome.focusOut();
    app = "google-chrome.desktop"; ++serial; changed(); co_await pump(10);
    gnome.focusIn();
    gnome.send(fcitx::Key(FcitxKey_a)); co_await pump();
    require(instance.inputMethod(&gnome) == "openkey-vni", "Late bridge reply must not switch method after typing started");
    gnome.focusOut();
    for (int failure = 0; failure < 5; ++failure) {
        app = failure == 0 ? "../private.desktop" : "google-chrome.desktop";
        malformed = failure == 1; changing = failure == 2; sessionChanging = failure == 3; hold = failure == 4;
        ++serial; changed(); co_await pump(10);
        gnome.focusIn(); co_await pump(220);
        require(instance.inputMethod(&gnome) == "openkey-vni", "Invalid, changing, malformed or timed-out identity must not restore");
        gnome.focusOut();
    }
    hold = false; changing = false; malformed = false; sessionChanging = false;
    app = "google-chrome.desktop"; ++serial; changed(); co_await pump(10);
    gnome.focusIn(); gnome.focusOut(); co_await pump();
    require(instance.inputMethod(&gnome) == "openkey-vni", "Reply after focus-out must not apply");
    app.clear(); ++serial; changed(); co_await pump(10);
    gnome.focusIn(); co_await pump();
    require(*memorySnapshot().valueByPath("IdentityStatus") == "connected" && memorySnapshot().valueByPath("CurrentApplication")->empty(),
        "Empty valid focus is connected but must not identify an application");
    gnome.focusOut();
    // TerminalDeleteFix: the GNOME identity names VS Code, and the textarea
    // pattern proves the terminal; Chrome with the same pattern gets no DEL.
    {
        fcitx::RawConfig terminalOn;
        terminalOn.setValueByPath("InputStyle", "NativeDirect");
        terminalOn.setValueByPath("TerminalDeleteFix", "True");
        engine->setConfig(terminalOn);
        for (const auto* desktop : {"com.microsoft.VSCode.desktop", "google-chrome.desktop"}) {
            app = desktop; ++serial; changed(); co_await pump(10);
            XtermClient terminal(instance.inputContextManager());
            terminal.focusIn(); co_await pump();
            instance.setCurrentInputMethod(&terminal, "openkey-telex", false); co_await pump();
            terminal.type("ls ddaay laf tieengs vieetj");
            const bool code = std::string(desktop) == "com.microsoft.VSCode.desktop";
            require(code ? terminal.text() == "ls đây là tiếng việt" && terminal.dels > 0 && terminal.deletions == 0
                         : terminal.dels == 0,
                "VS Code terminal behind the GNOME bridge must type through DEL; Chrome never");
            terminal.focusOut();
        }
        fcitx::RawConfig terminalOff;
        terminalOff.setValueByPath("InputStyle", "Preedit");
        terminalOff.setValueByPath("TerminalDeleteFix", "False");
        engine->setConfig(terminalOff);
        app = "google-chrome.desktop"; ++serial; changed(); co_await pump(10);
    }
    // Android Studio (JetBrains Runtime, native Wayland) offers no surrounding
    // text: NativeDirect leaves words raw there, so the JetBrains identity uses
    // Preedit. Rules also match the bridge key and win over that default.
    {
        const fcitx::CapabilityFlags jbr{fcitx::CapabilityFlag::Preedit, fcitx::CapabilityFlag::FormattedPreedit};
        auto surrounding = jbr; surrounding |= fcitx::CapabilityFlag::SurroundingText;
        // After "ddang": what the document holds and the client preedit.
        struct Case { const char* desktop; std::string rules; fcitx::CapabilityFlags caps;
                      const char* midWord; const char* preedit; const char* text; const char* why; };
        const std::vector<Case> cases{
            {"android-studio_android-studio.desktop", "", jbr, "", "đang", "đang gõ ", "Android Studio without surrounding text must type through Preedit"},
            {"jetbrains-idea.desktop", "", jbr, "", "đang", "đang gõ ", "JetBrains IDE without surrounding text must type through Preedit"},
            {"android-studio_android-studio.desktop", "", surrounding, nullptr, "", nullptr, "JetBrains with surrounding text keeps NativeDirect"},
            {"google-chrome.desktop", "", jbr, "ddang", "", "ddang gox ", "Other applications keep the configured NativeDirect style"},
            {"google-chrome.desktop", openkey::MacroTable::encode({{"gnome:google-chrome.desktop", "Preedit"}}), jbr, "", "đang", "đang gõ ",
             "A rule must match the GNOME bridge identity"},
            {"android-studio_android-studio.desktop",
             openkey::MacroTable::encode({{"gnome:android-studio_android-studio.desktop", "CommitOnly"}}), jbr, "", "", "đang gõ ",
             "An explicit rule must win over the JetBrains default"},
        };
        for (const auto& test : cases) {
            fcitx::RawConfig style;
            style.setValueByPath("InputStyle", "NativeDirect");
            style.setValueByPath("ApplicationRules", test.rules);
            engine->setConfig(style);
            app = test.desktop; ++serial; changed(); co_await pump(10);
            Editor studio(instance.inputContextManager(), "gnome-shell"); studio.frontendName = "ibus";
            studio.directDocument = true;
            studio.setCapabilityFlags(test.caps);
            studio.focusIn(); co_await pump();
            instance.setCurrentInputMethod(&studio, "openkey-telex", false); co_await pump();
            studio.type("ddang");
            require(studio.preedit() == test.preedit && (!test.midWord || studio.committed == test.midWord), test.why);
            studio.type(" gox ");
            if (test.text) require(studio.committed == test.text, test.why);
            studio.focusOut();
        }
        // GNOME can announce the window change after the context's focus-in;
        // that Changed voids the first request and identity must be asked again.
        {
            fcitx::RawConfig style;
            style.setValueByPath("InputStyle", "NativeDirect");
            style.setValueByPath("ApplicationRules", "");
            engine->setConfig(style);
            app = "google-chrome.desktop"; ++serial; changed(); co_await pump(10);
            Editor studio(instance.inputContextManager(), "gnome-shell"); studio.frontendName = "ibus";
            studio.directDocument = true;
            studio.setCapabilityFlags(jbr);
            // Method chosen before focus: a switch while focused re-reads identity by itself.
            instance.setCurrentInputMethod(&studio, "openkey-telex", false); co_await pump();
            app = "android-studio_android-studio.desktop"; ++serial;
            studio.focusIn(); changed(); co_await pump();
            require(instance.inputMethod(&studio) == "openkey-telex", "Late-change fixture must keep OpenKey active");
            studio.type("ddang gox ");
            require(studio.committed == "đang gõ ", "Identity must be re-read after a late Shell focus change");
            studio.focusOut();
        }
        fcitx::RawConfig styleBack;
        styleBack.setValueByPath("InputStyle", "Preedit");
        styleBack.setValueByPath("ApplicationRules", "");
        engine->setConfig(styleBack);
        app = "google-chrome.desktop"; ++serial; changed(); co_await pump(10);
    }
    shell.releaseName("org.gnome.Shell"); co_await pump();
    gnome.focusIn(); co_await pump();
    require(instance.inputMethod(&gnome) == "openkey-vni", "Absent extension owner must not restore stale identity");
    require(*memorySnapshot().valueByPath("IdentityStatus") == "unavailable" && memorySnapshot().valueByPath("CurrentApplication")->empty(),
        "Missing owner must report unavailable without stale identity");
    gnome.focusOut();
    };
    // ---- Unified per-application memory: stores typing-method tokens ----
    {
        fcitx::RawConfig before;
        engine->getConfig()->save(before);
        fcitx::RawConfig on;
        on.setValueByPath("RememberInputMethodPerApplication", "True");
        on.setValueByPath("UseGnomeApplicationIdentity", "False");
        engine->setConfig(on);
        // Real 0.2.52 group: English + the unified method, no per-method entries.
        auto list = manager.currentGroup();
        const auto fullGroup = list;
        auto& items = list.inputMethodList();
        items.erase(std::remove_if(items.begin(), items.end(), [](const auto& item) {
            return item.name().rfind("openkey-", 0) == 0; }), items.end());
        list.setDefaultInputMethod("openkey");
        manager.setGroup(std::move(list));
        auto& ui = instance.userInterfaceManager();
        auto* typeAction = ui.lookupAction("openkey-input-type");
        auto* telexItem = ui.lookupAction("openkey-input-type-telex");
        auto* vniItem = ui.lookupAction("openkey-input-type-vni");
        auto* simple2Item = ui.lookupAction("openkey-input-type-simple-telex2");
        auto lookup = [&](const std::string& program) {
            fcitx::RawConfig file;
            fcitx::readAsIni(file, "conf/openkey-app-memory.conf");
            openkey::ApplicationMemory memory;
            const auto* value = file.valueByPath("Entries");
            return value && memory.load(*value) ? memory.lookup(program) : std::string("<invalid>");
        };
        Editor appA(instance.inputContextManager(), "test-unified-a");
        Editor appB(instance.inputContextManager(), "test-unified-b");
        appA.focusIn(); instance.setCurrentInputMethod(&appA, "openkey", false);
        vniItem->activate(&appA);
        appA.focusOut();
        require(lookup("test-unified-a") == "openkey-vni", "Menu choice must be remembered as a typing-method token");
        appB.focusIn(); instance.setCurrentInputMethod(&appB, "openkey", false);
        telexItem->activate(&appB);
        appB.focusOut();
        require(lookup("test-unified-b") == "openkey-telex", "Second application keeps its own method");
        appA.focusIn();
        require(instance.inputMethod(&appA) == "openkey" && typeAction->shortText(&appA) == "VNI", "Focus restores VNI for A");
        appA.type("vie6t5");
        require(appA.preedit() == "việt", "Restored method types immediately");
        appA.focusOut();
        require(appA.committed == "việt", "Restore must not lose the word");
        appB.focusIn();
        require(typeAction->shortText(&appB) == "Telex", "Focus restores Telex for B");
        appB.focusOut();
        // Panel menus can take focus first: the choice belongs to the last app.
        simple2Item->activate(&appB);
        require(lookup("test-unified-b") == "openkey-simple-telex2", "Choice after focus-out must update the last application");
        appA.focusIn();
        require(typeAction->shortText(&appA) == "VNI" && lookup("test-unified-a") == "openkey-vni", "Restore is not a new choice");
        instance.setCurrentInputMethod(&appA, "keyboard-us", false);
        appA.focusOut();
        require(lookup("test-unified-a") == "keyboard-us", "English stays an IM-level preference");
        appA.focusIn();
        require(instance.inputMethod(&appA) == "keyboard-us", "English restored");
        appA.focusOut();
        // Old memory files with per-method names restore the unified method.
        appB.focusIn(); instance.setCurrentInputMethod(&appB, "keyboard-us", false); appB.focusOut();
        {
            openkey::ApplicationMemory legacyMemory;
            legacyMemory.remember("test-unified-b", "openkey-vni");
            fcitx::RawConfig file;
            file.setValueByPath("Entries", legacyMemory.encode());
            require(fcitx::safeSaveAsIni(file, "conf/openkey-app-memory.conf"), "Legacy memory fixture");
            engine->reloadConfig();
        }
        appB.focusIn();
        require(instance.inputMethod(&appB) == "openkey" && typeAction->shortText(&appB) == "VNI",
                "Legacy token must restore the unified method with that typing method");
        appB.focusOut();
        manager.setGroup(fullGroup);
        telexItem->activate(nullptr);
        engine->setConfig(before);
    }
    auto task = bridgeTests();
    task.handle.promise().loop = &loop;
    task.handle.resume();
    if (!task.handle.done()) loop.exec();
    if (task.handle.promise().error) std::rethrow_exception(task.handle.promise().error);
    std::cout << "Fcitx5 integration: installed descriptors, addon loading, key pipeline, focus and method switching passed\n";
}
