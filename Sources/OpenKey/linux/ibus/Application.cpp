#include "Application.h"
#include <glib/gstdio.h>

namespace openkey {
namespace {
constexpr const char* settingsFile = "ibus.conf";
constexpr const char* hotkeysFile = "ibus-hotkeys.conf";
constexpr const char* memoryFile = "ibus-app-memory.conf";
// The search field of GNOME's overview, as the extension names it.
constexpr const char* overviewKey = "gnome:org.gnome.Shell.Overview.desktop";
}

Application::Application(std::string configDirectory)
    : directory_(std::move(configDirectory)), gnome_([this] {
          // Focus moved while a context stays focused, or the signal of the last
          // move arrived after focus-in and voided that request. Ask again;
          // restore only if the first request never completed.
          key_.clear();
          identity_.clear();
          if (!focused_) identifyOverview();
          else if (usesBridge(focused_)) identify(restorePending_);
      }) {
    settings_.load(readKeyValues(directory_ + "/" + settingsFile));
    hotkeys_.load(readKeyValues(directory_ + "/" + hotkeysFile));
    const auto stored = readKeyValues(directory_ + "/" + memoryFile);
    const auto entries = stored.find("Entries");
    if (entries != stored.end()) memory_.load(entries->second);
}

bool Application::save(const char* file, const KeyValues& values) const {
    const auto path = directory_ + "/" + file;
    const auto text = formatKeyValues(values);
    GError* error = nullptr;
    if (g_mkdir_with_parents(directory_.c_str(), 0700) == 0 &&
        g_file_set_contents_full(path.c_str(), text.data(), static_cast<gssize>(text.size()),
            G_FILE_SET_CONTENTS_CONSISTENT, 0600, &error)) return true;
    g_warning("OpenKey could not save %s: %s", path.c_str(), error ? error->message : g_strerror(errno));
    g_clear_error(&error);
    return false;
}

void Application::disabled(EngineView* view) {
    focusOut(view);
    enabled_.erase(view);
}

void Application::finishWords() {
    for (auto* view : enabled_) view->finishWord();
}
void Application::changed() {
    for (auto* view : enabled_) { view->reconfigure(); view->refreshMenu(); }
}

bool Application::usesBridge(EngineView* view) const {
    return (remembersBridge() || styled()) && !view->sensitive() && view->program() == "gnome-shell";
}
bool Application::styled() const {
    return settings_.value("InputStyle") == "Direct" || !settings_.value("ApplicationRules").empty();
}
bool Application::direct() const {
    const auto rule = settings_.rules().find(identity_);
    const auto& style = rule == settings_.rules().end() ? settings_.value("InputStyle") : rule->second;
    // Rules shared with the Fcitx5 edition may name its other styles.
    return style == "Direct" || style == "NativeDirect";
}
void Application::focusIn(EngineView* view) {
    gnome_.cancel();
    key_.clear();
    identity_.clear();
    keysAtFocus_ = keys_;
    restorePending_ = choicePending_ = false;
    // No text field: the application left behind keeps its claim on a choice.
    focused_ = view->placeholder() ? nullptr : view;
    if (!focused_) { identifyOverview(); return; }
    if (view->sensitive()) return;
    if (ApplicationRules::identifiable(view->program())) {
        identity_ = view->program();
        if (!remembers()) return;
        key_ = view->program();
        restoreFor(key_);
    } else if (usesBridge(view)) {
        restorePending_ = true;
        identify(true);
    }
}
void Application::focusOut(EngineView* view) {
    if (view != focused_) return;
    gnome_.cancel();
    focused_ = nullptr;
    key_.clear();
    identity_.clear();
    restorePending_ = choicePending_ = false;
}
void Application::identify(bool restore) {
    gnome_.resolve([this, restore](const std::string& key) {
        if (!focused_ || key.empty()) return;
        identity_ = key;
        if (!remembersBridge()) return;
        key_ = lastKey_ = key;
        const bool first = restore && restorePending_;
        restorePending_ = false;
        // The user chose before the application had a name: keep that choice.
        if (choicePending_) { choicePending_ = false; rememberChoice(); return; }
        // Never switch under a word, or once typing began while waiting.
        if (first && keys_ == keysAtFocus_ && !focused_->typing()) restoreFor(key);
    });
}
void Application::identifyOverview() {
    if (!remembersBridge()) return;
    gnome_.resolve([this](const std::string& key) {
        if (focused_) return;
        // The search field gets the focus only with its first key. Take its mode
        // now, so that key is typed in it and a choice made before belongs to it.
        if (key == overviewKey) restoreFor(key);
        // Closed over a window without a text field: the claim ends.
        else if (!key.empty() && lastKey_ == overviewKey) lastKey_ = key;
    });
}
std::string Application::token() const {
    return vietnamese_ ? settings_.method().token : "keyboard-us";
}
void Application::restoreFor(const std::string& key) {
    lastKey_ = key;
    const auto target = memory_.lookup(key);
    if (target.empty()) { rememberChoice(); return; }
    if (target == token()) return;
    finishWords();
    vietnamese_ = target != "keyboard-us";
    for (const auto& method : typingMethods()) {
        if (target != method.token || settings_.value("InputType") == method.value) continue;
        settings_.patch({{"InputType", method.value}});
        save(settingsFile, settings_.values());
    }
    changed();
}
void Application::rememberChoice() {
    if (!remembers()) return;
    // Opening a panel menu can take the focus away first.
    const auto& key = key_.empty() && !focused_ ? lastKey_ : key_;
    choicePending_ = key.empty() && focused_ && remembersBridge() && usesBridge(focused_);
    if (!key.empty() && memory_.remember(key, token())) save(memoryFile, {{"Entries", memory_.encode()}});
}

void Application::setVietnamese(bool on) {
    if (on != vietnamese_) {
        finishWords();
        vietnamese_ = on;
        changed();
    }
    rememberChoice();
}
void Application::searchKey(guint keyval, guint state, bool release) {
    if (focused_ || !engaged()) return;
    // The search field may not be identified yet: switch its mode, not that of the application behind.
    if (remembersBridge() && lastKey_ != overviewKey) { gnome_.cancel(); restoreFor(overviewKey); }
    const auto action = hotkeys_.event(keyval, state, release);
    if (action != Hotkeys::Action::None)
        setVietnamese(action == Hotkeys::Action::Activate || (action == Hotkeys::Action::Toggle && !vietnamese_));
}
bool Application::patchSettings(const KeyValues& changes) {
    auto next = settings_;
    if (!next.patch(changes)) return false;
    if (next.values() == settings_.values()) return true;
    if (!save(settingsFile, next.values())) return false;
    const bool typeChanged = next.value("InputType") != settings_.value("InputType");
    const auto identity = [](const InputSettings& s) {
        return s.value("RememberInputMethodPerApplication") + s.value("UseGnomeApplicationIdentity") +
            s.value("InputStyle") + (s.value("ApplicationRules").empty() ? "" : "rules");
    };
    const bool identityChanged = identity(next) != identity(settings_);
    finishWords(); // with the old rules
    settings_ = std::move(next);
    changed();
    if (typeChanged) rememberChoice();
    if (identityChanged && focused_) focusIn(focused_);
    return true;
}
bool Application::setHotkeys(const std::map<std::string, Hotkeys::Keys>& changes) {
    auto next = hotkeys_;
    for (const auto& [field, keys] : changes) if (!next.set(field, keys)) return false;
    if (!save(hotkeysFile, next.stored())) return false;
    hotkeys_ = std::move(next);
    return true;
}

std::string Application::memoryApplication() const { return remembers() ? key_ : std::string(); }
std::string Application::memoryStatus() const {
    return remembersBridge() ? gnome_.status() : "disabled";
}
bool Application::replaceMemory(const std::string& expected, const std::string& entries) {
    ApplicationMemory next;
    if (expected != memory_.encode() || !next.load(entries) ||
        !save(memoryFile, {{"Entries", next.encode()}})) return false;
    memory_ = std::move(next);
    return true;
}
}
