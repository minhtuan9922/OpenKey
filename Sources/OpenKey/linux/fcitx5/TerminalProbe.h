#pragma once
#include "DirectInput.h"
#include <algorithm>
#include <cstdint>
#include <cctype>
#include <optional>
#include <string>

namespace openkey {

// VS Code / Cursor desktop or program identities whose integrated terminal is
// xterm.js. Identity alone never enables terminal edits: the editor of the same
// application must keep NativeDirect. See TerminalProbe.
inline bool codeTerminalApplication(std::string id) {
    const auto slash = id.find_last_of('/');
    if (slash != std::string::npos) id.erase(0, slash + 1);
    std::transform(id.begin(), id.end(), id.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (id.ends_with(".desktop")) id.resize(id.size() - 8);
    return id == "code" || id == "code-insiders" || id == "code-oss" || id == "codium" ||
        id == "com.microsoft.vscode" || id == "com.microsoft.vscodeinsiders" ||
        id == "com.vscodium.codium" || id == "cursor";
}

// VTE terminals (Ptyxis, GNOME Terminal, Console, Tilix, ...). VTE writes an
// IM commit straight to the PTY and implements no surrounding text, so its
// terminal widget never advertises SurroundingText (Ptyxis 50.1 / VTE 0.84
// GTK4 on GNOME 50: capabilities 18 = Preedit|FormattedPreedit). Identity is
// only half the proof: the caller also requires that missing capability, which
// keeps the application's own text fields (search, preferences) on NativeDirect.
inline bool vteTerminalApplication(std::string id) {
    const auto slash = id.find_last_of('/');
    if (slash != std::string::npos) id.erase(0, slash + 1);
    std::transform(id.begin(), id.end(), id.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (id.ends_with(".desktop")) id.resize(id.size() - 8);
    for (const char* known : {"org.gnome.ptyxis", "org.gnome.ptyxis.devel", "ptyxis", "org.gnome.terminal",
                              "gnome-terminal", "gnome-terminal-server", "org.gnome.console", "kgx",
                              "com.gexperts.tilix", "tilix", "xfce4-terminal", "org.xfce.terminal",
                              "mate-terminal", "terminator", "guake", "lxterminal"})
        if (id == known) return true;
    return false;
}

// Recognizes the xterm.js helper textarea from its surrounding-text reports.
//
// Observed with VS Code 1.148 / xterm.js 6.1 on GNOME Wayland (screen reader
// mode off): xterm cancels the keydown of a-z/0-9/punctuation and writes the key
// straight to the PTY, so those keys never reach the textarea that the IM sees.
// Space and Shift+A-Z go through keypress and DO land in the textarea. An editor
// (EditContext or textarea) echoes every inserted key.
//
// Verdict Terminal requires: only plain a-z/A-Z/0-9/Space keys passed natively
// since the previous report, and the new report equals that report plus ONLY the
// typed spaces/capitals, where a swallowed key precedes a kept one. A partial or
// late editor report is always a prefix of base+typed and therefore cannot match.
//
// Verdict Editor (the opposite proof) requires a report that equals the previous
// one plus EVERY typed key, including a lowercase letter or digit, which the
// xterm.js textarea never receives. Until one verdict is reached the caller must
// not predict unacknowledged edits: in the terminal they would reach the PTY as
// appended text (tieengs -> tieêngếng).
// Navigation, Backspace, shortcuts or IM edits void the window. The verdict is
// sticky for the focus session; reset() on focus in/out.
//
// Kitty keyboard protocol (VS Code 1.150 terminal.integrated.
// enableKittyKeyboardProtocol, on by default; requested by TUIs such as Claude
// Code with CSI > 1 u): xterm.js handles EVERY key in keydown, Space and
// capitals included, and cancels it, so the textarea never changes and no
// report ever follows a native key (traced 2026-12-10, xterm.js 6.1). The
// echo proof above can never be made there. The silent proof: plain keys,
// a Space among them, went natively since the last report (or the last void)
// and no report came for kSilentUs after that Space. Any editor reports a
// typed Space within milliseconds. The caller checks it on the next key and
// only for a context that advertises SurroundingText and has reported before.
class TerminalProbe {
public:
    static constexpr uint64_t kSilentUs = 150000;
    void reset() {
        terminal_ = editor_ = false; base_.reset(); typed_.clear(); voided_ = false; verdictKeys_.clear();
        verdictAtWordStart_ = false; silentTyped_.clear(); silentSpaceUs_ = 0; silentAtWordStart_ = false;
    }
    bool terminal() const { return terminal_; }
    bool editor() const { return editor_; }
    bool known() const { return terminal_ || editor_; }
    // The plain keys that reached the PTY natively before the verdict, in order
    // (what the report proved): they are exactly the shell text the verdict may
    // still repair. verdictAtWordStart() is true only when the textarea held
    // nothing or ended in a space before them, so the first key starts a word.
    const std::u32string& verdictKeys() const { return verdictKeys_; }
    bool verdictAtWordStart() const { return verdictAtWordStart_; }
    // Baseline before any report in this focus session: the cache at the first key.
    void prime(const std::optional<Snapshot>& snapshot) {
        if (terminal_ || base_ || voided_ || !typed_.empty()) return;
        if (atEnd(snapshot)) {
            base_ = snapshot;
            if (silentTyped_.empty()) silentAtWordStart_ = startsWord(*snapshot);
        }
    }
    // A key the client received natively. `nowUs`: CLOCK_MONOTONIC, for the silent proof.
    void nativeKey(char32_t ch, uint64_t nowUs = 0) {
        if (terminal_) return;
        if (!plain(ch) || silentTyped_.size() >= 256) { invalidate(); return; }
        silentTyped_.push_back(ch);
        if (ch == U' ' && !silentSpaceUs_) silentSpaceUs_ = nowUs;
        if (voided_) return;
        if (typed_.size() >= 256) { invalidate(); return; }
        typed_.push_back(ch);
    }
    // A non-text key, a shortcut or an IM edit: the next report is not comparable.
    // The silent window restarts after it; Enter (`lineEnds`) starts a word.
    void invalidate(bool lineEnds = false) {
        if (terminal_) return;
        voided_ = true; typed_.clear();
        silentTyped_.clear(); silentSpaceUs_ = 0; silentAtWordStart_ = lineEnds;
    }
    // The silent proof (see the class comment). Caller: on a key, before handling it.
    bool silent(uint64_t nowUs) const {
        return !terminal_ && !editor_ && silentSpaceUs_ && nowUs >= silentSpaceUs_ + kSilentUs &&
            silentTyped_.size() >= 2;
    }
    // When silent() can first hold (0: no Space in the window yet).
    uint64_t silentDeadline() const { return silentSpaceUs_ ? silentSpaceUs_ + kSilentUs : 0; }
    // Records the silent verdict; verdictKeys() are the keys of the silent window.
    void declareSilentTerminal() {
        if (terminal_) return;
        terminal_ = true;
        verdictKeys_ = silentTyped_;
        verdictAtWordStart_ = silentAtWordStart_;
        typed_.clear(); silentTyped_.clear(); silentSpaceUs_ = 0;
    }
    // A surrounding-text report. Returns true when it establishes the verdict.
    bool observe(const std::optional<Snapshot>& snapshot) {
        if (terminal_) return false;
        const bool comparable = base_ && !voided_ && snapshot;
        terminal_ = !editor_ && comparable && matches(*base_, typed_, *snapshot);
        editor_ = editor_ || (comparable && echoed(*base_, typed_, *snapshot));
        if (terminal_) {
            verdictKeys_ = typed_;
            verdictAtWordStart_ = base_->text.empty() || base_->text.back() == U' ';
        }
        base_ = atEnd(snapshot) ? snapshot : std::nullopt;
        typed_.clear();
        voided_ = false;
        silentTyped_.clear(); silentSpaceUs_ = 0;
        silentAtWordStart_ = base_ && startsWord(*base_);
        return terminal_;
    }
    static bool matches(const Snapshot& base, const std::u32string& typed, const Snapshot& now) {
        std::u32string kept;
        bool swallowed = false, keptAfterSwallow = false;
        for (const auto ch : typed) {
            if (!plain(ch)) return false;
            if (echoes(ch)) { kept.push_back(ch); keptAfterSwallow = keptAfterSwallow || swallowed; }
            else swallowed = true;
        }
        return keptAfterSwallow && atEnd(base) && atEnd(now) &&
            now.text.size() == base.text.size() + kept.size() &&
            now.text.compare(0, base.text.size(), base.text) == 0 &&
            now.text.compare(base.text.size(), kept.size(), kept) == 0;
    }
    static bool echoed(const Snapshot& base, const std::u32string& typed, const Snapshot& now) {
        const bool proof = std::any_of(typed.begin(), typed.end(), [](char32_t ch) { return plain(ch) && !echoes(ch); });
        return proof && std::all_of(typed.begin(), typed.end(), plain) && atEnd(base) && atEnd(now) &&
            now.text == base.text + typed;
    }
private:
    static bool plain(char32_t ch) {
        return (ch >= U'a' && ch <= U'z') || (ch >= U'A' && ch <= U'Z') || (ch >= U'0' && ch <= U'9') || ch == U' ';
    }
    static bool echoes(char32_t ch) { return ch == U' ' || (ch >= U'A' && ch <= U'Z'); }
    static bool atEnd(const Snapshot& value) { return value.cursor == value.anchor && value.cursor == value.text.size(); }
    static bool startsWord(const Snapshot& value) { return value.text.empty() || value.text.back() == U' '; }
    static bool atEnd(const std::optional<Snapshot>& value) { return value && atEnd(*value); }
    bool terminal_ = false, editor_ = false, voided_ = false;
    std::optional<Snapshot> base_;
    std::u32string typed_, verdictKeys_;
    bool verdictAtWordStart_ = false;
    // Silent window: native plain keys since the last report or void.
    std::u32string silentTyped_;
    uint64_t silentSpaceUs_ = 0; // when its first Space went natively
    bool silentAtWordStart_ = false;
};

} // namespace openkey
