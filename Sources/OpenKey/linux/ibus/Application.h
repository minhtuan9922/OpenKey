#pragma once
#include "../ApplicationMemory.h"
#include "GnomeFocus.h"
#include "Hotkeys.h"
#include "InputSettings.h"
#include <functional>
#include <set>
#include <string>

namespace openkey {

// What the application needs from one IBus engine object.
class EngineView {
public:
    virtual ~EngineView() = default;
    virtual void finishWord() = 0;    // commit the word being typed
    virtual void reconfigure() = 0;   // settings or typing method changed; no word in progress
    virtual void refreshMenu() = 0;
    virtual bool typing() const = 0;
    virtual bool sensitive() const = 0;
    virtual std::string program() const = 0;
    virtual bool placeholder() const = 0; // IBus's stand-in while no text field has focus
};

// State shared by every engine object: settings, English/Vietnamese, hotkeys and
// per-application memory. Runs on the GLib main thread only.
class Application {
public:
    explicit Application(std::string configDirectory);

    const InputSettings& settings() const { return settings_; }
    bool vietnamese() const { return vietnamese_; }
    // The focused application, once known: IBus's client name, or on GNOME the
    // extension's "gnome:<desktop id>".
    const std::string& identity() const { return identity_; }
    // Whether the focused application is typed in without an underline.
    bool direct() const;
    bool engaged() const { return !enabled_.empty(); }
    Hotkeys& hotkeys() { return hotkeys_; }
    GnomeFocus& gnome() { return gnome_; }

    // Engine lifecycle
    void enabled(EngineView* view) { enabled_.insert(view); }
    void disabled(EngineView* view);
    void focusIn(EngineView* view);
    void focusOut(EngineView* view);
    void keyPressed(EngineView* view) { if (view == focused_) ++keys_; }

    // User choices; both are remembered for the focused application.
    void setVietnamese(bool on);
    // A shortcut pressed in GNOME's search field while it is still empty: no engine sees it.
    void searchKey(guint keyval, guint state, bool release);
    bool patchSettings(const KeyValues& changes);

    bool setHotkeys(const std::map<std::string, Hotkeys::Keys>& changes);

    // Management of the per-application table
    std::string memoryEntries() const { return memory_.encode(); }
    std::string memoryApplication() const;
    std::string memoryStatus() const;
    bool replaceMemory(const std::string& expected, const std::string& entries);

private:
    bool save(const char* file, const KeyValues& values) const;
    void finishWords();
    void changed();
    bool remembers() const { return settings_.enabled("RememberInputMethodPerApplication"); }
    bool usesBridge(EngineView* view) const;
    bool remembersBridge() const { return remembers() && settings_.enabled("UseGnomeApplicationIdentity"); }
    bool styled() const; // the style depends on the application
    void identify(bool restore);
    void identifyOverview(); // while no text field has the focus
    void restoreFor(const std::string& key);
    void rememberChoice();
    std::string token() const;

    std::string directory_;
    InputSettings settings_;
    Hotkeys hotkeys_;
    ApplicationMemory memory_;
    bool vietnamese_ = true;
    std::set<EngineView*> enabled_;
    EngineView* focused_ = nullptr;
    std::string identity_;
    std::string key_;     // identified focused application
    std::string lastKey_; // the last one, for a choice made from a panel menu
    bool restorePending_ = false;
    bool choicePending_ = false; // made before the application was identified
    unsigned long keys_ = 0, keysAtFocus_ = 0;
    GnomeFocus gnome_;
};
}
