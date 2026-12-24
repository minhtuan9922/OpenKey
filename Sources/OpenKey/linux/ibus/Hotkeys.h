#pragma once
#include "InputSettings.h"
#include <ibus.h>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace openkey {

// The eight actions of the UI's hotkey page, with Fcitx key names. This engine
// has two states (OpenKey and English), so Trigger, AltTrigger and Enumerate
// all toggle. The Group actions are stored but do nothing: there is one group.
class Hotkeys {
public:
    enum class Action { None, Toggle, Activate, Deactivate };
    using Keys = std::vector<std::string>;
    static const std::vector<std::string>& fields() {
        static const std::vector<std::string> names{"TriggerKeys", "AltTriggerKeys", "ActivateKeys", "DeactivateKeys",
            "EnumerateForwardKeys", "EnumerateBackwardKeys", "EnumerateGroupForwardKeys", "EnumerateGroupBackwardKeys"};
        return names;
    }
    Hotkeys() {
        for (const auto& field : fields()) keys_[field] = {};
        keys_["TriggerKeys"] = {"Control+space"};
    }
    const Keys& keys(const std::string& field) const { return keys_.at(field); }
    bool set(const std::string& field, const Keys& keys) {
        if (!keys_.count(field) || keys.size() > 32) return false;
        for (const auto& key : keys) if (!parse(key)) return false;
        keys_[field] = keys;
        return true;
    }
    void load(const KeyValues& stored) {
        *this = Hotkeys();
        for (const auto& [field, text] : stored) {
            std::istringstream stream(text);
            Keys keys;
            for (std::string key; stream >> key;) keys.push_back(key);
            set(field, keys);
        }
    }
    KeyValues stored() const {
        KeyValues out;
        for (const auto& [field, keys] : keys_) {
            std::string text;
            for (const auto& key : keys) text += (text.empty() ? "" : " ") + key;
            out[field] = text;
        }
        return out;
    }
    // Feed every key event. A lone modifier (Shift_L) acts on release, and only
    // if no other key was pressed meanwhile, so Shift+letter never toggles.
    Action event(guint keyval, guint state, bool release) {
        const Chord chord{normalized(keyval), modifiers(state) & ~ownModifier(keyval)};
        if (ownModifier(keyval)) {
            if (!release) { armed_ = chord; return Action::None; }
            const bool alone = armed_ && armed_->keyval == chord.keyval;
            const auto pressed = armed_;
            armed_.reset();
            return alone ? action(*pressed) : Action::None;
        }
        if (release) return Action::None;
        armed_.reset();
        return action(chord);
    }
    void forget() { armed_.reset(); }
private:
    struct Chord {
        guint keyval;
        guint modifiers;
        bool operator==(const Chord& other) const { return keyval == other.keyval && modifiers == other.modifiers; }
    };
    static guint modifiers(guint state) {
        guint out = state & (IBUS_CONTROL_MASK | IBUS_MOD1_MASK | IBUS_SHIFT_MASK);
        if (state & (IBUS_MOD4_MASK | IBUS_SUPER_MASK)) out |= IBUS_SUPER_MASK;
        return out;
    }
    static guint ownModifier(guint keyval) {
        switch (keyval) {
        case IBUS_KEY_Shift_L: case IBUS_KEY_Shift_R: return IBUS_SHIFT_MASK;
        case IBUS_KEY_Control_L: case IBUS_KEY_Control_R: return IBUS_CONTROL_MASK;
        case IBUS_KEY_Alt_L: case IBUS_KEY_Alt_R: case IBUS_KEY_Meta_L: case IBUS_KEY_Meta_R: return IBUS_MOD1_MASK;
        case IBUS_KEY_Super_L: case IBUS_KEY_Super_R: return IBUS_SUPER_MASK;
        default: return 0;
        }
    }
    static guint normalized(guint keyval) {
        return keyval == IBUS_KEY_ISO_Left_Tab ? guint{IBUS_KEY_Tab} : ibus_keyval_to_lower(keyval);
    }
    static std::optional<Chord> parse(const std::string& text) {
        if (text.empty() || text.size() > 128) return std::nullopt;
        guint mods = 0;
        std::size_t start = 0;
        for (auto plus = text.find('+'); plus != std::string::npos; plus = text.find('+', start)) {
            const auto name = text.substr(start, plus - start);
            if (name == "Control") mods |= IBUS_CONTROL_MASK;
            else if (name == "Alt") mods |= IBUS_MOD1_MASK;
            else if (name == "Shift") mods |= IBUS_SHIFT_MASK;
            else if (name == "Super") mods |= IBUS_SUPER_MASK;
            else return std::nullopt;
            start = plus + 1;
        }
        const auto keyval = ibus_keyval_from_name(text.c_str() + start);
        if (!keyval || keyval == IBUS_KEY_VoidSymbol) return std::nullopt;
        return Chord{normalized(keyval), mods & ~ownModifier(keyval)};
    }
    bool matches(const char* field, const Chord& chord) const {
        for (const auto& key : keys_.at(field)) if (parse(key) == chord) return true;
        return false;
    }
    Action action(const Chord& chord) const {
        for (const char* field : {"TriggerKeys", "AltTriggerKeys", "EnumerateForwardKeys", "EnumerateBackwardKeys"})
            if (matches(field, chord)) return Action::Toggle;
        if (matches("ActivateKeys", chord)) return Action::Activate;
        if (matches("DeactivateKeys", chord)) return Action::Deactivate;
        return Action::None;
    }
    std::map<std::string, Keys> keys_;
    std::optional<Chord> armed_;
};
}
