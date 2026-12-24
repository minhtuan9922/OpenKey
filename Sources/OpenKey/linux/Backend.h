#pragma once
#include <cstdlib>
#include <cstring>

namespace openkey {
// The input-method process the settings UI and tray talk to. Both answer the
// same controller methods with the same configuration encoding.
struct Backend {
    const char* framework;  // shown to the user
    const char* service;    // session bus name
    const char* interface;  // on object /controller
    const char* addonUri;
    const char* memoryUri;
    const char* globalUri;
    const char* configFile; // relative to XDG_CONFIG_HOME
};
inline const Backend& backend() {
    static constexpr Backend fcitx5{"Fcitx5", "org.fcitx.Fcitx5", "org.fcitx.Fcitx.Controller1",
        "fcitx://config/addon/openkey", "fcitx://config/addon/openkey/application-memory",
        "fcitx://config/global", "fcitx5/conf/openkey.conf"};
    static constexpr Backend ibus{"IBus", "org.openkey.IBus", "org.openkey.IBus.Controller1",
        "openkey://config/addon", "openkey://config/application-memory",
        "openkey://config/global", "openkey/ibus.conf"};
    // The build picks the default; the variable lets tests and developers override it.
    static const Backend& selected = []() -> const Backend& {
        const char* name = std::getenv("OPENKEY_BACKEND");
        if (name && !std::strcmp(name, "fcitx5")) return fcitx5;
        if (name && !std::strcmp(name, "ibus")) return ibus;
#ifdef OPENKEY_DEFAULT_BACKEND_IBUS
        return ibus;
#else
        return fcitx5;
#endif
    }();
    return selected;
}
}
