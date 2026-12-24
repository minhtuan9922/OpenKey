#pragma once
#include "Application.h"
#include <functional>
#include <gio/gio.h>

namespace openkey {
// Session-bus object used by OpenKey Settings and the tray. It answers the
// controller methods and configuration encoding they already use with Fcitx5.
class Controller {
public:
    // engage: make OpenKey the active IBus engine, then report success.
    using Engage = std::function<void(std::function<void(bool)>)>;
    Controller(Application& application, Engage engage);
    ~Controller();
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;
private:
    static void acquired(GDBusConnection* bus, const char* name, gpointer data);
    static void called(GDBusConnection*, const char*, const char*, const char*, const char* method,
        GVariant* parameters, GDBusMethodInvocation* invocation, gpointer data);
    void getConfig(const std::string& uri, GDBusMethodInvocation* invocation);
    bool setConfig(const std::string& uri, GVariant* value);
    Application& application_;
    Engage engage_;
    GDBusNodeInfo* node_;
    guint name_;
};
}
