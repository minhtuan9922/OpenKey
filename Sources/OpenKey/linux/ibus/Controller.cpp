#include "Controller.h"

namespace openkey {
namespace {
constexpr const char* introspection = R"xml(<node><interface name="org.openkey.IBus.Controller1">
<method name="GetConfig"><arg type="s" direction="in"/><arg type="v" direction="out"/><arg type="a(sa(sssva{sv}))" direction="out"/></method>
<method name="SetConfig"><arg type="s" direction="in"/><arg type="v" direction="in"/></method>
<method name="State"><arg type="i" direction="out"/></method>
<method name="CurrentInputMethod"><arg type="s" direction="out"/></method>
<method name="SearchKey"><arg type="u" direction="in"/><arg type="u" direction="in"/><arg type="b" direction="in"/></method>
<method name="SetCurrentIM"><arg type="s" direction="in"/></method>
<method name="CurrentInputMethodGroup"><arg type="s" direction="out"/></method>
<method name="InputMethodGroupInfo"><arg type="s" direction="in"/><arg type="s" direction="out"/><arg type="a(ss)" direction="out"/></method>
<method name="Configure"/>
</interface></node>)xml";
constexpr const char* group = "OpenKey";
constexpr const char* addonUri = "openkey://config/addon";
constexpr const char* memoryUri = "openkey://config/application-memory";
constexpr const char* globalUri = "openkey://config/global";

GVariant* text(const std::string& value) { return g_variant_new_string(value.c_str()); }
// {"0": first, "1": second, ...}, or "" when empty: how Fcitx encodes a list.
GVariant* list(const std::vector<std::string>& values) {
    if (values.empty()) return text("");
    GVariantBuilder items;
    g_variant_builder_init(&items, G_VARIANT_TYPE_VARDICT);
    for (std::size_t i = 0; i < values.size(); ++i)
        g_variant_builder_add(&items, "{sv}", std::to_string(i).c_str(), text(values[i]));
    return g_variant_builder_end(&items);
}
// One (name, options) entry of the schema.
class SchemaType {
public:
    explicit SchemaType(const char* name) : name_(name) { g_variant_builder_init(&options_, G_VARIANT_TYPE("a(sssva{sv})")); }
    void option(const char* key, const char* type, const char* description, GVariant* fallback,
                const std::vector<std::string>& values = {}) {
        GVariantBuilder extra;
        g_variant_builder_init(&extra, G_VARIANT_TYPE_VARDICT);
        if (!values.empty()) g_variant_builder_add(&extra, "{sv}", "Enum", list(values));
        g_variant_builder_add(&options_, "(sssva{sv})", key, type, description, fallback, &extra);
    }
    void addTo(GVariantBuilder* types) { g_variant_builder_add(types, "(sa(sssva{sv}))", name_, &options_); }
private:
    const char* name_;
    GVariantBuilder options_;
};
bool readTexts(GVariant* dictionary, KeyValues& out) {
    GVariantIter iter;
    const char* key;
    GVariant* value;
    bool valid = true;
    g_variant_iter_init(&iter, dictionary);
    while (g_variant_iter_next(&iter, "{&sv}", &key, &value)) {
        if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) out[key] = g_variant_get_string(value, nullptr);
        else valid = false;
        g_variant_unref(value);
    }
    return valid;
}
bool readKeys(GVariant* value, Hotkeys::Keys& keys) {
    if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) return !*g_variant_get_string(value, nullptr);
    KeyValues indexed;
    if (!g_variant_is_of_type(value, G_VARIANT_TYPE_VARDICT) || !readTexts(value, indexed)) return false;
    for (std::size_t i = 0; i < indexed.size(); ++i) {
        const auto item = indexed.find(std::to_string(i));
        if (item == indexed.end()) return false;
        keys.push_back(item->second);
    }
    return true;
}
bool gnomeDesktop() {
    const char* desktop = g_getenv("XDG_CURRENT_DESKTOP");
    return desktop && g_strrstr(desktop, "GNOME");
}
bool openIbusSettings() {
    const bool gnome = gnomeDesktop();
    const char* control[] = {"gnome-control-center", "keyboard", nullptr};
    const char* setup[] = {"ibus-setup", nullptr};
    return g_spawn_async(nullptr, const_cast<char**>(gnome ? control : setup), nullptr,
        G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
}
}

Controller::Controller(Application& application, Engage engage)
    : application_(application), engage_(std::move(engage)),
      node_(g_dbus_node_info_new_for_xml(introspection, nullptr)),
      // A new engine process (ibus restart) takes the name over from the old one.
      name_(g_bus_own_name(G_BUS_TYPE_SESSION, "org.openkey.IBus",
          static_cast<GBusNameOwnerFlags>(G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT | G_BUS_NAME_OWNER_FLAGS_REPLACE),
          acquired, nullptr, nullptr, this, nullptr)) {}
Controller::~Controller() {
    g_bus_unown_name(name_);
    g_dbus_node_info_unref(node_);
}
void Controller::acquired(GDBusConnection* bus, const char*, gpointer data) {
    auto& self = *static_cast<Controller*>(data);
    static const GDBusInterfaceVTable table{called, nullptr, nullptr, {}};
    GError* error = nullptr;
    if (!g_dbus_connection_register_object(bus, "/controller", self.node_->interfaces[0], &table, &self, nullptr, &error)) {
        g_warning("OpenKey settings interface unavailable: %s", error->message);
        g_error_free(error);
    }
    self.application_.gnome().connect(bus);
}

void Controller::getConfig(const std::string& uri, GDBusMethodInvocation* invocation) {
    GVariantBuilder values, types;
    g_variant_builder_init(&values, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_init(&types, G_VARIANT_TYPE("a(sa(sssva{sv}))"));
    if (uri == addonUri) {
        SchemaType schema("InputConfig");
        for (const auto& spec : InputSettings::specs()) {
            g_variant_builder_add(&values, "{sv}", spec.key, text(application_.settings().value(spec.key)));
            const char* type = spec.kind == OptionSpec::Kind::Boolean ? "Boolean" :
                spec.kind == OptionSpec::Kind::Enum ? "Enum" : "String";
            schema.option(spec.key, type, spec.description, text(spec.fallback), spec.values);
        }
        schema.addTo(&types);
    } else if (uri == memoryUri) {
        SchemaType schema("ApplicationMemoryView");
        const std::pair<const char*, std::string> fields[] = {
            {"Entries", application_.memoryEntries()}, {"ExpectedEntries", ""},
            {"CurrentApplication", application_.memoryApplication()}, {"IdentityStatus", application_.memoryStatus()}};
        for (const auto& [key, value] : fields) {
            g_variant_builder_add(&values, "{sv}", key, text(value));
            schema.option(key, "String", key, text(""));
        }
        schema.addTo(&types);
    } else if (uri == globalUri) {
        SchemaType root("GlobalConfig"), schema("Hotkey$HotkeyConfig");
        GVariantBuilder hotkeys, none;
        g_variant_builder_init(&hotkeys, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_init(&none, G_VARIANT_TYPE_VARDICT);
        const Hotkeys defaults;
        for (const auto& field : Hotkeys::fields()) {
            g_variant_builder_add(&hotkeys, "{sv}", field.c_str(), list(application_.hotkeys().keys(field)));
            schema.option(field.c_str(), "List|Key", field.c_str(), list(defaults.keys(field)));
        }
        root.option("Hotkey", "Hotkey$HotkeyConfig", "Hotkey", g_variant_builder_end(&none));
        g_variant_builder_add(&values, "{sv}", "Hotkey", g_variant_builder_end(&hotkeys));
        root.addTo(&types);
        schema.addTo(&types);
    } else {
        g_variant_builder_clear(&values);
        g_variant_builder_clear(&types);
        g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "Unknown configuration");
        return;
    }
    g_dbus_method_invocation_return_value(invocation,
        g_variant_new("(va(sa(sssva{sv})))", g_variant_builder_end(&values), &types));
}

bool Controller::setConfig(const std::string& uri, GVariant* value) {
    if (!g_variant_is_of_type(value, G_VARIANT_TYPE_VARDICT)) return false;
    if (uri == globalUri) {
        if (g_variant_n_children(value) != 1) return false;
        GVariant* hotkeys = g_variant_lookup_value(value, "Hotkey", G_VARIANT_TYPE_VARDICT);
        if (!hotkeys) return false;
        std::map<std::string, Hotkeys::Keys> changes;
        GVariantIter iter;
        const char* field;
        GVariant* keys;
        bool valid = true;
        g_variant_iter_init(&iter, hotkeys);
        while (g_variant_iter_next(&iter, "{&sv}", &field, &keys)) {
            valid = readKeys(keys, changes[field]) && valid;
            g_variant_unref(keys);
        }
        g_variant_unref(hotkeys);
        return valid && application_.setHotkeys(changes);
    }
    KeyValues changes;
    if (!readTexts(value, changes)) return false;
    if (uri == addonUri) return application_.patchSettings(changes);
    if (uri == memoryUri)
        return changes.size() == 2 && changes.count("Entries") && changes.count("ExpectedEntries") &&
            application_.replaceMemory(changes["ExpectedEntries"], changes["Entries"]);
    return false;
}

void Controller::called(GDBusConnection*, const char*, const char*, const char*, const char* name,
                        GVariant* parameters, GDBusMethodInvocation* invocation, gpointer data) {
    auto& self = *static_cast<Controller*>(data);
    auto& app = self.application_;
    const std::string method = name;
    const char* argument = nullptr;
    const auto invalid = [&](const char* message) {
        g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR, G_DBUS_ERROR_INVALID_ARGS, "%s", message);
    };
    if (method == "SearchKey") {
        guint32 keyval = 0, state = 0;
        gboolean release = FALSE;
        g_variant_get(parameters, "(uub)", &keyval, &state, &release);
        app.searchKey(keyval, state, release);
        g_dbus_method_invocation_return_value(invocation, nullptr);
        return;
    }
    if (g_variant_n_children(parameters)) g_variant_get_child(parameters, 0, "&s", &argument);
    if (method == "GetConfig") self.getConfig(argument, invocation);
    else if (method == "SetConfig") {
        GVariant* value = nullptr;
        g_variant_get_child(parameters, 1, "v", &value);
        const bool applied = self.setConfig(argument, value);
        g_variant_unref(value);
        if (applied) g_dbus_method_invocation_return_value(invocation, nullptr);
        else invalid("Configuration rejected");
    } else if (method == "State")
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(i)", app.engaged() && app.vietnamese() ? 2 : 1));
    else if (method == "CurrentInputMethod")
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(s)", app.vietnamese() ? "openkey" : "keyboard-us"));
    else if (method == "CurrentInputMethodGroup")
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(s)", group));
    else if (method == "InputMethodGroupInfo") {
        if (std::string(argument) != group) { invalid("Unknown group"); return; }
        GVariantBuilder items;
        g_variant_builder_init(&items, G_VARIANT_TYPE("a(ss)"));
        g_variant_builder_add(&items, "(ss)", "keyboard-us", "");
        g_variant_builder_add(&items, "(ss)", "openkey", "");
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(sa(ss))", "us", &items));
    } else if (method == "SetCurrentIM") {
        const std::string target = argument;
        if (target != "openkey" && target != "keyboard-us") { invalid("Unknown input method"); return; }
        app.setVietnamese(target == "openkey");
        // English needs no engine switch: it is a state of this one. GNOME owns the
        // input source and undoes a switch made here at the next focus change, so
        // there only OpenKey's own state changes; State keeps telling the truth.
        if (target == "keyboard-us" || app.engaged() || gnomeDesktop()) { g_dbus_method_invocation_return_value(invocation, nullptr); return; }
        self.engage_([invocation](bool engaged) {
            if (engaged) g_dbus_method_invocation_return_value(invocation, nullptr);
            else g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR, G_DBUS_ERROR_FAILED,
                "IBus did not activate OpenKey");
        });
    } else if (method == "Configure") {
        if (openIbusSettings()) g_dbus_method_invocation_return_value(invocation, nullptr);
        else g_dbus_method_invocation_return_error(invocation, G_DBUS_ERROR, G_DBUS_ERROR_FAILED, "No IBus settings program");
    }
}
}
