#pragma once
#include <algorithm>
#include <initializer_list>
#include <string>

namespace openkey {

// Applications that Direct has to treat specially, by desktop id or client name.
inline bool knownApplication(std::string id, std::initializer_list<const char*> names) {
    const auto name = id.find_last_of("/:");
    if (name != std::string::npos) id.erase(0, name + 1);
    std::transform(id.begin(), id.end(), id.begin(), [](unsigned char ch) { return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch; });
    const std::string suffix = ".desktop";
    if (id.size() > suffix.size() && !id.compare(id.size() - suffix.size(), suffix.size(), suffix)) id.resize(id.size() - suffix.size());
    const auto snap = id.substr(0, id.find('_'));
    return std::any_of(names.begin(), names.end(), [&](const char* known) { return id == known || snap == known; });
}

// VS Code and its derivatives, whose terminal is xterm.js inside the same
// window as the editor.
inline bool codeApplication(const std::string& id) {
    return knownApplication(id, {"code", "code-insiders", "code-oss", "codium", "vscodium", "cursor", "windsurf", "antigravity",
        "com.microsoft.vscode", "com.microsoft.vscodeinsiders", "com.visualstudio.code", "com.vscodium.codium"});
}

// Firefox and the programs built from it.
inline bool firefoxApplication(const std::string& id) {
    return knownApplication(id, {"firefox", "firefox-esr", "firefox-developer-edition", "firefox-nightly", "org.mozilla.firefox",
        "thunderbird", "org.mozilla.thunderbird", "librewolf", "io.gitlab.librewolf-community", "waterfox", "net.waterfox.waterfox",
        "floorp", "one.ablaze.floorp", "zen", "zen-browser", "app.zen_browser.zen", "torbrowser"});
}

// Chrome and the browsers built from Chromium, with the web applications they install.
inline bool chromiumApplication(const std::string& id) {
    const auto name = id.substr(id.find_last_of("/:") + 1); // npos + 1 is 0
    for (const std::string prefix : {"chrome-", "msedge-", "brave-", "chromium-", "vivaldi-"})
        if (!name.compare(0, prefix.size(), prefix)) return true;
    return knownApplication(id, {"google-chrome", "google-chrome-beta", "google-chrome-unstable", "com.google.chrome",
        "chromium", "org.chromium.chromium", "brave", "com.brave.browser", "microsoft-edge", "com.microsoft.edge",
        "vivaldi", "com.vivaldi.vivaldi", "opera", "com.opera.opera"});
}

// Chromium programs offer their text only once a key was typed after a change of
// window. The engine learns which others do; these are right from the first word.
inline bool wakesLate(const std::string& id) {
    return chromiumApplication(id) || knownApplication(id, {"discord", "com.discordapp.discord", "vesktop", "dev.vencord.vesktop",
        "slack", "com.slack.slack", "com.anthropic.claude"});
}
}
