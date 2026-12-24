#pragma once
#include "InputSettings.h"
#include <cstdint>
#include <string>

namespace openkey {

struct TypingKey {
    enum class Kind { Text, Space, Enter, Escape, BackSpace, Other };
    Kind kind = Kind::Other;
    char32_t symbol = 0;
    bool shortcut = false; // Ctrl/Alt/Super/Meta held
};

// One underlined word: the same key flow as the Fcitx5 addon's Preedit style.
// The caller shows text(), sends commit before the key, and delivers the key to
// the application itself unless handled.
class PreeditSession {
public:
    struct Result {
        bool handled = false;
        bool changed = false; // redraw text()
        std::string commit;
    };
    void configure(const InputSettings& settings) {
        composition_ = Composition(settings.method().mode, settings.compositionOptions());
    }
    const std::string& text() const { return composition_.text(); }
    bool empty() const { return composition_.empty(); }
    void clear() { composition_.clear(); }
    Result finish() {
        Result result;
        result.changed = !composition_.empty();
        result.commit = composition_.text();
        composition_.clear();
        return result;
    }
    // Presses only; releases and lone modifiers must not reach this.
    Result press(const TypingKey& key, const InputSettings& settings) {
        if (key.shortcut) return finish();
        if (key.kind == TypingKey::Kind::Escape && !empty()) {
            composition_.clear();
            return {true, true, {}};
        }
        if ((key.kind == TypingKey::Kind::Space || key.kind == TypingKey::Kind::Enter) && !empty())
            return boundary(settings);
        // A full replay buffer takes no further event, Backspace included.
        Result result;
        if (composition_.full()) result = finish();
        if (key.kind == TypingKey::Kind::BackSpace) {
            if (composition_.backspace()) result.handled = result.changed = true;
            return result;
        }
        if (key.kind == TypingKey::Kind::Text && key.symbol < 128 &&
            composition_.append(static_cast<char>(key.symbol))) {
            result.handled = result.changed = true;
            return result;
        }
        return empty() ? result : finish();
    }
private:
    // Macros, quick consonants and spelling restore apply at Space and Enter.
    // The key itself stays native, including the Enter that sends a message.
    Result boundary(const InputSettings& settings) {
        const auto macro = settings.macros().find(composition_.text());
        const bool finishes = settings.enabled("QuickStartConsonant") || settings.enabled("QuickEndConsonant") ||
            settings.enabled("RestoreWrongSpelling");
        std::string text = macro != settings.macros().end() ? macro->second :
            finishes ? composition_.finishedText() : composition_.text();
        composition_.clear();
        return {false, true, std::move(text)};
    }
    Composition composition_;
};
}
