#pragma once
#include <algorithm>
#include <cctype>
#include <string>

namespace openkey {

// JetBrains IDEs, Android Studio included, on JetBrains Runtime. With the
// native Wayland toolkit (WLToolkit, Android Studio 2026.2 on GNOME 50) the
// editor speaks zwp_text_input_v3 without surrounding text (capabilities 18)
// so NativeDirect and Direct cannot change a letter already sent: words stay
// raw. CommitOnly (whole word on commit, no underline) and Preedit both work
// there (ydotool, 2026-12-14); the default is Preedit, and an application rule
// can choose CommitOnly instead. The caller also
// requires the missing SurroundingText capability, so a JBR that starts
// reporting it keeps the configured style.
//
// Matches desktop ids from the GNOME bridge or Fcitx program ids:
// - snap: android-studio_android-studio, intellij-idea-community_..., pycharm-...
// - JetBrains Toolbox / tarball launchers: jetbrains-studio, jetbrains-idea-<hash>
// - Flatpak: com.google.AndroidStudio, com.jetbrains.IntelliJ-IDEA-Community
inline bool jetbrainsApplication(std::string id) {
    const auto slash = id.find_last_of("/:");
    if (slash != std::string::npos) id.erase(0, slash + 1);
    std::transform(id.begin(), id.end(), id.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (id.ends_with(".desktop")) id.resize(id.size() - 8);
    if (id.starts_with("jetbrains-") || id.starts_with("com.jetbrains.") || id == "com.google.androidstudio")
        return true;
    const auto snap = id.substr(0, id.find('_'));
    for (const char* known : {"android-studio", "intellij-idea-community", "intellij-idea-ultimate",
                              "intellij-idea", "pycharm-community", "pycharm-professional", "pycharm",
                              "webstorm", "goland", "clion", "phpstorm", "rider", "rubymine",
                              "datagrip", "dataspell", "rustrover"})
        if (snap == known) return true;
    return false;
}

}
