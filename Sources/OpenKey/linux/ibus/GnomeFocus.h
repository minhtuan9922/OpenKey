#pragma once
#include "../ApplicationRules.h"
#include <functional>
#include <gio/gio.h>
#include <memory>
#include <string>

namespace openkey {

// GDBus client of the OpenKey GNOME extension: which application has focus.
// Asynchronous, never starts GNOME Shell and never delays a key.
class GnomeFocus {
public:
    using Callback = std::function<void(const std::string& key)>; // "gnome:<desktop id>" or empty
    explicit GnomeFocus(std::function<void()> changed) : changed_(std::move(changed)) {}
    ~GnomeFocus() {
        cancel();
        if (!bus_) return;
        g_dbus_connection_signal_unsubscribe(bus_, focusSignal_);
        g_dbus_connection_signal_unsubscribe(bus_, ownerSignal_);
        g_object_unref(bus_);
    }
    GnomeFocus(const GnomeFocus&) = delete;
    GnomeFocus& operator=(const GnomeFocus&) = delete;
    const std::string& status() const { return status_; }
    void connect(GDBusConnection* bus) {
        if (bus_ || !bus) return;
        bus_ = G_DBUS_CONNECTION(g_object_ref(bus));
        focusSignal_ = g_dbus_connection_signal_subscribe(bus_, shell, interface, "Changed", path, nullptr,
            G_DBUS_SIGNAL_FLAGS_NONE, invalidated, this, nullptr);
        ownerSignal_ = g_dbus_connection_signal_subscribe(bus_, "org.freedesktop.DBus", "org.freedesktop.DBus",
            "NameOwnerChanged", "/org/freedesktop/DBus", shell, G_DBUS_SIGNAL_FLAGS_NONE, invalidated, this, nullptr);
    }
    void cancel() {
        if (!pending_) return;
        g_cancellable_cancel(pending_);
        g_clear_object(&pending_);
    }
    // Asks twice and answers only if both agree, so a focus change in between
    // cannot attribute a choice to the wrong application.
    void resolve(Callback callback) {
        cancel();
        if (!bus_) { status_ = "unavailable"; callback({}); return; }
        status_ = "waiting";
        pending_ = g_cancellable_new();
        ask(new Request{this, std::move(callback), {}, false});
    }
private:
    static constexpr const char* shell = "org.gnome.Shell";
    static constexpr const char* path = "/org/openkey/FocusedApplication";
    static constexpr const char* interface = "org.openkey.FocusedApplication1";
    struct Request { GnomeFocus* self; Callback callback; std::string first; bool second; };

    static void invalidated(GDBusConnection*, const char*, const char*, const char*, const char*, GVariant*, gpointer data) {
        auto& self = *static_cast<GnomeFocus*>(data);
        self.cancel();
        self.status_ = "waiting";
        self.changed_();
    }
    void ask(Request* request) {
        g_dbus_connection_call(bus_, shell, path, interface, "GetFocus", nullptr, G_VARIANT_TYPE("(ssu)"),
            G_DBUS_CALL_FLAGS_NO_AUTO_START, 500, pending_, answered, request);
    }
    static bool validApplication(const std::string& app) {
        return app.size() > 8 && app.size() <= 120 && app.front() != '.' &&
            app.compare(app.size() - 8, 8, ".desktop") == 0 && app.find_first_of("/:") == std::string::npos &&
            ApplicationRules::identifiable(app);
    }
    static void answered(GObject* source, GAsyncResult* result, gpointer data) {
        std::unique_ptr<Request> request(static_cast<Request*>(data));
        GError* error = nullptr;
        GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), result, &error);
        // Cancelled, possibly after the reply arrived: self may be gone.
        if (g_cancellable_is_cancelled(g_task_get_cancellable(G_TASK(result)))) {
            g_clear_error(&error);
            if (reply) g_variant_unref(reply);
            return;
        }
        if (!reply) {
            g_error_free(error);
            request->self->finish(*request, "unavailable", {});
            return;
        }
        const char *app = nullptr, *session = nullptr;
        guint32 serial = 0;
        g_variant_get(reply, "(&s&su)", &app, &session, &serial);
        const std::string id = app, state = id + "\n" + session + "\n" + std::to_string(serial);
        const bool valid = serial && g_uuid_string_is_valid(session) && (id.empty() || validApplication(id));
        g_variant_unref(reply);
        auto& self = *request->self;
        if (!valid) { self.finish(*request, "unavailable", {}); return; }
        if (!request->second) {
            request->first = state;
            request->second = true;
            self.ask(request.release());
            return;
        }
        self.finish(*request, "connected", state == request->first && !id.empty() ? "gnome:" + id : std::string());
    }
    void finish(const Request& request, const char* status, const std::string& key) {
        g_clear_object(&pending_);
        status_ = status;
        request.callback(key);
    }
    std::function<void()> changed_;
    std::string status_ = "not-observed";
    GDBusConnection* bus_ = nullptr;
    GCancellable* pending_ = nullptr;
    guint focusSignal_ = 0, ownerSignal_ = 0;
};
}
