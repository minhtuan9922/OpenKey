#pragma once
#include "PreeditSession.h"
#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace openkey {

// Typing without an underline. Every letter goes through the input method, so
// letters and corrections stay in order; shown_ is what the application has of
// the words being typed and target_ what it should have.
//
// A correction deletes text. GNOME turns the character count into bytes with
// the last text the application reported, so a deletion waits until that report
// contains the previous edit. Letters typed meanwhile join the same edit.
// A deletion can still be lost on the way; its report then shows the old
// text with the new one after it, and the correction is repeated.
class DirectSession {
public:
    struct Edit {
        std::size_t erase = 0; // characters before the cursor
        std::string insert;
        explicit operator bool() const { return erase || !insert.empty(); }
    };
    void configure(const InputSettings& settings) { clear(); word_.configure(settings); }
    bool empty() const { return word_.empty() && settled(); }
    const std::string& shown() const { return shown_; }
    bool settled() const { return shown_ == target(); }
    bool confirmed() const { return confirmed_; }
    bool deletes() const { return target().compare(0, shown_.size(), shown_) != 0; } // the next edit does
    // Nothing follows a deletion until its report tells whether it was lost.
    bool blocked() const { return !confirmed_ && (deletes() || !undeleted_.empty()); }
    void clear() {
        word_.clear();
        finished_.clear();
        shown_.clear();
        earlier_.clear();
        undeleted_.clear();
        repairs_ = 0;
        confirmed_ = true;
        selection_ = detour_ = false;
    }
    // Returns whether the key is consumed; the text then follows from next().
    bool press(const TypingKey& key, const InputSettings& settings) {
        if (key.shortcut || key.kind == TypingKey::Kind::Escape) { stop(); return false; }
        const bool typing = !empty();
        const auto result = word_.press(key, settings);
        finished_ += result.commit;
        if (result.handled) return true;
        if (typing && key.symbol >= 32 && key.symbol != 127 &&
            (key.kind == TypingKey::Kind::Text || key.kind == TypingKey::Kind::Space)) {
            finished_ += utf8(key.symbol);
            return true;
        }
        return false;
    }
    // The edit to send now. Without force, a deletion waits for confirmation.
    Edit next(bool force = false) {
        const auto wanted = target();
        std::size_t same = 0;
        while (same < shown_.size() && same < wanted.size() && shown_[same] == wanted[same]) ++same;
        while (same && ((same < shown_.size() && continuation(shown_[same])) ||
                        (same < wanted.size() && continuation(wanted[same])))) --same;
        Edit edit{characters(shown_.substr(same)), wanted.substr(same)};
        if (blocked() && !force) return {};
        if (edit.erase && selection_) {
            // An address bar selected its completion after the cursor and would
            // refuse the deletion. A plain insertion replaces that selection;
            // the correction follows from there. Once per word.
            if (detour_) return {};
            detour_ = true;
            if (edit.insert.empty()) edit.insert = lastCharacter(shown_);
            edit.erase = 0;
            sent(shown_ + edit.insert);
            return edit;
        }
        if (edit.erase) {
            earlier_.push_back(shown_.substr(0, same)); // some clients report the deletion alone
            undeleted_ = confirmed_ ? shown_ + edit.insert : std::string();
        } else if (!undeleted_.empty()) undeleted_ += edit.insert;
        if (edit) sent(wanted);
        // Until its report, a finished word may still need a repair.
        if (settled() && word_.empty() && (confirmed_ || force)) forget();
        return edit;
    }
    // Terminals report nothing back.
    void confirm() {
        confirmed_ = true;
        undeleted_.clear();
        if (settled() && word_.empty() && !shown_.empty()) forget();
        // VS Code's editor reports the new text, the old one, then the new one.
        if (earlier_.size() > 2) earlier_.erase(earlier_.begin(), earlier_.end() - 2);
    }
    // The key just pressed also goes to the application itself.
    void typedNatively(char32_t symbol) { sent(shown_ + utf8(symbol)); }
    // An editor was taken for a terminal and shows everything sent to it as text,
    // DEL characters included. The next edit replaces that with what was meant.
    bool replaceRaw(const std::string& raw) {
        std::string meant;
        for (const char ch : raw) {
            if (ch != '\x7f') { meant += ch; continue; }
            while (!meant.empty() && continuation(meant.back())) meant.pop_back();
            if (!meant.empty()) meant.pop_back();
        }
        if (!ends(meant, shown_)) return false;
        finished_.insert(0, meant, 0, meant.size() - shown_.size());
        shown_ = raw;
        earlier_.clear();
        undeleted_.clear();
        repairs_ = 0;
        confirmed_ = true;
        selection_ = false;
        return true;
    }
    // The application's text before the cursor. False: the cursor moved, and the
    // word no longer belongs to this session.
    bool report(const std::string& before, bool selection) {
        if (!undeleted_.empty() && ends(before, preceding_ + undeleted_)) {
            // An application that never deletes must not collect repeated words.
            if (++repairs_ > maximumRepairs) { clear(); return false; }
            earlier_.push_back(shown_);
            shown_ = std::exchange(undeleted_, {});
            confirmed_ = true;
            selection_ = selection;
            return true;
        }
        if (ends(before, tail())) {
            confirm();
            repairs_ = 0;
            selection_ = selection;
            const auto end = before.size() - shown_.size();
            const auto start = end - std::min(end, precedingBytes);
            preceding_ = before.substr(start, end - start);
            return true;
        }
        for (const auto& old : earlier_) {
            if (!ends(before, old)) continue;
            confirmed_ = false; // out of date; the current text follows
            return true;
        }
        clear();
        return false;
    }
private:
    static bool continuation(char ch) { return (static_cast<unsigned char>(ch) & 0xC0) == 0x80; }
    static bool ends(const std::string& text, const std::string& tail) {
        return text.size() >= tail.size() && !text.compare(text.size() - tail.size(), tail.size(), tail);
    }
    static std::size_t characters(const std::string& text) {
        return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), [](char ch) { return !continuation(ch); }));
    }
    static std::string lastCharacter(const std::string& text) {
        auto start = text.size();
        while (start && continuation(text[--start])) {}
        return text.substr(start);
    }
    static std::string utf8(char32_t symbol) { return wideStringToUtf8(std::wstring(1, static_cast<wchar_t>(symbol))); }
    std::string target() const { return finished_ + word_.text(); }
    const std::string& tail() const { return shown_.empty() ? last_ : shown_; }
    void sent(std::string text) {
        earlier_.push_back(shown_);
        shown_ = std::move(text);
        confirmed_ = false;
    }
    // The finished word is complete in the application; only its report is due.
    void forget() {
        last_ = shown_;
        finished_.clear();
        shown_.clear();
        undeleted_.clear();
        detour_ = false;
    }
    void stop() { clear(); }
    PreeditSession word_;
    std::string finished_; // words completed since the last forget()
    std::string shown_;
    std::string last_;
    std::vector<std::string> earlier_;
    static constexpr std::size_t precedingBytes = 64;
    static constexpr int maximumRepairs = 3;
    std::string preceding_; // the application's text before shown_
    std::string undeleted_; // what it has instead of shown_ if the deletion was lost
    int repairs_ = 0;
    bool confirmed_ = true;
    bool selection_ = false;
    bool detour_ = false;
};
}
