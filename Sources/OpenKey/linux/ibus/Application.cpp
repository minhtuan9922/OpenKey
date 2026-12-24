#include "Application.h"
#include <glib/gstdio.h>

namespace openkey {
namespace {
constexpr const char* settingsFile = "ibus.conf";
constexpr const char* hotkeysFile = "ibus-hotkeys.conf";
constexpr const char* memoryFile = "ibus-app-memory.conf";
}

Application::Application(std::string configDirectory)
    : directory_(std::move(configDirectory)), gnome_([this] {
          // Focus moved while a context stays focused, or the signal of the last
          // move arrived after focus-in and voided that request. Ask again;
          // restore only if the first request never completed.
          key_.clear();
          if (focused_ && usesBridge(focused_)) identify(restorePending_);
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
    return remembers() && settings_.enabled("UseGnomeApplicationIdentity") && !view->sensitive() &&
        view->program() == "gnome-shell";
}
void Application::focusIn(EngineView* view) {
    gnome_.cancel();
    key_.clear();
    keysAtFocus_ = keys_;
    restorePending_ = choicePending_ = false;
    // No text field: the application left behind keeps its claim on a choice.
    focused_ = view->placeholder() ? nullptr : view;
    if (!focused_) return;
    if (!remembers() || view->sensitive()) return;
    if (ApplicationRules::identifiable(view->program())) {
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
    restorePending_ = choicePending_ = false;
}
void Application::identify(bool restore) {
    gnome_.resolve([this, restore](const std::string& key) {
        if (!focused_ || key.empty()) return;
        key_ = lastKey_ = key;
        const bool first = restore && restorePending_;
        restorePending_ = false;
        // The user chose before the application had a name: keep that choice.
        if (choicePending_) { choicePending_ = false; rememberChoice(); return; }
        // Never switch under a word, or once typing began while waiting.
        if (first && keys_ == keysAtFocus_ && !focused_->typing()) restoreFor(key);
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
    choicePending_ = key.empty() && focused_ && usesBridge(focused_);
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
bool Application::patchSettings(const KeyValues& changes) {
    auto next = settings_;
    if (!next.patch(changes)) return false;
    if (next.values() == settings_.values()) return true;
    if (!save(settingsFile, next.values())) return false;
    const bool typeChanged = next.value("InputType") != settings_.value("InputType");
    const auto identity = [](const InputSettings& s) {
        return s.value("RememberInputMethodPerApplication") + s.value("UseGnomeApplicationIdentity");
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
    return remembers() && settings_.enabled("UseGnomeApplicationIdentity") ? gnome_.status() : "disabled";
}
bool Application::replaceMemory(const std::string& expected, const std::string& entries) {
    ApplicationMemory next;
    if (expected != memory_.encode() || !next.load(entries) ||
        !save(memoryFile, {{"Entries", next.encode()}})) return false;
    memory_ = std::move(next);
    return true;
}
}
