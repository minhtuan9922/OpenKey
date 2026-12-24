// OpenKey input method for IBus: underlined (Preedit) typing.
#include "Application.h"
#include "Controller.h"
#include "PreeditSession.h"
#include <glib-unix.h>
#include <cstdlib>
#include <iostream>
#include <memory>

namespace {
openkey::Application* application = nullptr;
constexpr const char* englishKey = "InputMethod/English";
constexpr const char* settingsKey = "OpenKeySettings";
constexpr guint hiddenText = 1 << 12; // IBUS_INPUT_HINT_HIDDEN_TEXT, named since IBus 1.5.34

// One IBus engine object. Its composition ends with the focus: IBus commits the
// underlined text itself then (preedit mode COMMIT), so it is never sent twice.
class Engine final : public openkey::EngineView {
public:
    explicit Engine(IBusEngine* engine) : engine_(engine) { session_.configure(application->settings()); }
    ~Engine() override {
        application->disabled(this);
        g_clear_object(&menu_);
    }
    void finishWord() override { send(session_.finish()); }
    void reconfigure() override { session_.configure(application->settings()); }
    bool typing() const override { return !session_.empty(); }
    bool sensitive() const override { return sensitive_; }
    std::string program() const override { return program_; }
    bool placeholder() const override { return program_ == "fake"; }

    void enable() { application->enabled(this); }
    void disable() {
        session_.clear();
        application->disabled(this);
    }
    void focusIn(const char* client) {
        program_ = client ? client : "";
        session_.clear();
        application->hotkeys().forget();
        application->enabled(this);
        application->focusIn(this);
        ibus_engine_register_properties(engine_, menu());
        refreshMenu();
    }
    void focusOut() {
        session_.clear();
        application->focusOut(this);
    }
    void reset() { session_.clear(); }
    void contentType(guint purpose, guint hints) {
        const bool sensitive = purpose == IBUS_INPUT_PURPOSE_PASSWORD || purpose == IBUS_INPUT_PURPOSE_PIN ||
            (hints & (IBUS_INPUT_HINT_PRIVATE | hiddenText));
        if (sensitive == sensitive_) return;
        sensitive_ = sensitive;
        if (application->settings().enabled("DirectDiagnostics"))
            g_message("OpenKey: %s", sensitive ? "bypass:sensitive-field" : "context-ready");
        // Same context, other field: nothing typed there belongs to this one.
        if (!session_.empty()) { session_.clear(); show(); }
        if (focused()) application->focusIn(this);
    }
    bool key(guint keyval, guint state) {
        if (sensitive_) return false;
        const bool release = state & IBUS_RELEASE_MASK;
        using Action = openkey::Hotkeys::Action;
        const auto action = application->hotkeys().event(keyval, state, release);
        const bool on = action == Action::Activate || (action == Action::Toggle && !application->vietnamese());
        if (action != Action::None && on != application->vietnamese()) {
            application->setVietnamese(on);
            return !release; // a lone modifier's release still reaches the application
        }
        // Super opens the overview and takes the focus, and GTK then drops the
        // underlined word. No Vietnamese word continues after these keys.
        if (!release && shortcutModifier(keyval)) finishWord();
        if (release || modifier(keyval)) return false;
        application->keyPressed(this);
        if (!application->vietnamese()) return false;
        const auto result = session_.press(typingKey(keyval, state), application->settings());
        send(result);
        return result.handled;
    }
    void activate(const std::string& name, guint state) {
        if (name == settingsKey) {
            const char* command[] = {"openkey-settings", nullptr};
            GError* error = nullptr;
            if (!g_spawn_async(nullptr, const_cast<char**>(command), nullptr, G_SPAWN_SEARCH_PATH,
                    nullptr, nullptr, nullptr, &error)) {
                g_warning("Cannot open OpenKey settings: %s", error->message);
                g_error_free(error);
            }
            return;
        }
        if (state != PROP_STATE_CHECKED) return;
        if (name == englishKey) { application->setVietnamese(false); return; }
        for (const auto& method : openkey::typingMethods()) {
            if (name != method.token) continue;
            application->patchSettings({{"InputType", method.value}});
            application->setVietnamese(true);
        }
    }
    void refreshMenu() override {
        if (!menu_) return;
        const auto& method = application->settings().method();
        const bool on = application->vietnamese();
        const auto update = [this](IBusProperty* property) { ibus_engine_update_property(engine_, property); };
        ibus_property_set_label(mode_, ibus_text_new_from_string(on ? method.name : "Tiếng Anh"));
        ibus_property_set_symbol(mode_, ibus_text_new_from_string(on ? method.symbol : "E"));
        update(mode_);
        for (std::size_t i = 0; i < choices_.size(); ++i) {
            const bool selected = i < openkey::typingMethods().size() ?
                on && &openkey::typingMethods()[i] == &method : !on;
            ibus_property_set_state(choices_[i], selected ? PROP_STATE_CHECKED : PROP_STATE_UNCHECKED);
            update(choices_[i]);
        }
    }
private:
    static bool modifier(guint keyval) {
        return (keyval >= IBUS_KEY_Shift_L && keyval <= IBUS_KEY_Hyper_R) ||
            (keyval >= IBUS_KEY_ISO_Lock && keyval <= IBUS_KEY_ISO_Level5_Lock) ||
            keyval == IBUS_KEY_Mode_switch || keyval == IBUS_KEY_Num_Lock;
    }
    static bool shortcutModifier(guint keyval) {
        return keyval == IBUS_KEY_Control_L || keyval == IBUS_KEY_Control_R ||
            (keyval >= IBUS_KEY_Meta_L && keyval <= IBUS_KEY_Hyper_R); // Meta, Alt, Super, Hyper
    }
    static openkey::TypingKey typingKey(guint keyval, guint state) {
        using Kind = openkey::TypingKey::Kind;
        openkey::TypingKey key;
        key.shortcut = state & (IBUS_CONTROL_MASK | IBUS_MOD1_MASK | IBUS_MOD4_MASK |
            IBUS_SUPER_MASK | IBUS_HYPER_MASK | IBUS_META_MASK);
        key.symbol = ibus_keyval_to_unicode(keyval);
        switch (keyval) {
        case IBUS_KEY_space: key.kind = Kind::Space; break;
        case IBUS_KEY_Return: case IBUS_KEY_KP_Enter: key.kind = Kind::Enter; break;
        case IBUS_KEY_Escape: key.kind = Kind::Escape; break;
        case IBUS_KEY_BackSpace: key.kind = Kind::BackSpace; break;
        default: if (key.symbol) key.kind = Kind::Text;
        }
        return key;
    }
    bool focused() const { return engine_->has_focus; }
    void send(const openkey::PreeditSession::Result& result) {
        if (result.changed || !result.commit.empty()) show(result.commit);
    }
    // The preedit goes first: clearing it after the commit would let a client
    // that commits its own preedit write the word twice.
    void show(const std::string& commit = {}) {
        const bool visible = !session_.empty();
        auto* text = ibus_text_new_from_string(session_.text().c_str());
        const guint length = ibus_text_get_length(text);
        if (visible) ibus_text_append_attribute(text, IBUS_ATTR_TYPE_UNDERLINE, IBUS_ATTR_UNDERLINE_SINGLE, 0, static_cast<gint>(length));
        if (!commit.empty()) {
            auto* none = ibus_text_new_from_string("");
            ibus_engine_update_preedit_text_with_mode(engine_, none, 0, FALSE, IBUS_ENGINE_PREEDIT_CLEAR);
            ibus_engine_commit_text(engine_, ibus_text_new_from_string(commit.c_str()));
            if (!visible) { g_object_ref_sink(text); g_object_unref(text); return; }
        }
        ibus_engine_update_preedit_text_with_mode(engine_, text, length, visible,
            visible ? IBUS_ENGINE_PREEDIT_COMMIT : IBUS_ENGINE_PREEDIT_CLEAR);
    }
    IBusPropList* menu() {
        if (menu_) return menu_;
        menu_ = ibus_prop_list_new();
        g_object_ref_sink(menu_);
        const auto label = [](const char* value) { return ibus_text_new_from_string(value); };
        auto* items = ibus_prop_list_new();
        const auto choice = [&](const char* key, const char* name) {
            auto* property = ibus_property_new(key, PROP_TYPE_RADIO, label(name), nullptr, nullptr,
                TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr);
            ibus_prop_list_append(items, property);
            choices_.push_back(property);
        };
        for (const auto& method : openkey::typingMethods()) choice(method.token, method.name);
        choice(englishKey, "Tiếng Anh (US)");
        // GNOME shows the symbol of "InputMode" in the top bar.
        mode_ = ibus_property_new("InputMode", PROP_TYPE_MENU, label("Telex"), nullptr,
            label("Kiểu gõ OpenKey"), TRUE, TRUE, PROP_STATE_UNCHECKED, items);
        ibus_prop_list_append(menu_, mode_);
        ibus_prop_list_append(menu_, ibus_property_new(settingsKey, PROP_TYPE_NORMAL, label("Cài đặt OpenKey…"),
            nullptr, nullptr, TRUE, TRUE, PROP_STATE_UNCHECKED, nullptr));
        return menu_;
    }
    IBusEngine* engine_;
    openkey::PreeditSession session_;
    std::string program_;
    bool sensitive_ = false;
    IBusPropList* menu_ = nullptr;
    IBusProperty* mode_ = nullptr;            // owned by menu_
    std::vector<IBusProperty*> choices_;      // owned by menu_
};
}

struct OpenkeyEngine { IBusEngine parent; Engine* self; };
struct OpenkeyEngineClass { IBusEngineClass parent; };
GType openkey_engine_get_type();
G_DEFINE_TYPE(OpenkeyEngine, openkey_engine, IBUS_TYPE_ENGINE)

static Engine& engineOf(IBusEngine* engine) { return *reinterpret_cast<OpenkeyEngine*>(engine)->self; }
static void openkey_engine_init(OpenkeyEngine* engine) { engine->self = new Engine(&engine->parent); }
static void openkey_engine_finalize(GObject* object) {
    delete reinterpret_cast<OpenkeyEngine*>(object)->self;
    G_OBJECT_CLASS(openkey_engine_parent_class)->finalize(object);
}
static void openkey_engine_class_init(OpenkeyEngineClass* type) {
    G_OBJECT_CLASS(type)->finalize = openkey_engine_finalize;
    auto* engine = IBUS_ENGINE_CLASS(type);
    engine->process_key_event = [](IBusEngine* e, guint keyval, guint, guint state) -> gboolean {
        try { return engineOf(e).key(keyval, state); }
        catch (const std::exception& error) {
            // Never let a C++ exception cross into GLib; drop the word, keep typing.
            g_warning("OpenKey engine error: %s", error.what());
            engineOf(e).reset();
            return FALSE;
        }
    };
    engine->enable = [](IBusEngine* e) { engineOf(e).enable(); };
    engine->disable = [](IBusEngine* e) { engineOf(e).disable(); };
    engine->reset = [](IBusEngine* e) { engineOf(e).reset(); };
    engine->focus_in = [](IBusEngine* e) { engineOf(e).focusIn(nullptr); };
    engine->focus_out = [](IBusEngine* e) { engineOf(e).focusOut(); };
    engine->focus_in_id = [](IBusEngine* e, const gchar*, const gchar* client) { engineOf(e).focusIn(client); };
    engine->focus_out_id = [](IBusEngine* e, const gchar*) { engineOf(e).focusOut(); };
    engine->set_content_type = [](IBusEngine* e, guint purpose, guint hints) { engineOf(e).contentType(purpose, hints); };
    engine->property_activate = [](IBusEngine* e, const gchar* name, guint state) { engineOf(e).activate(name, state); };
}

static IBusEngine* createEngine(IBusFactory* factory, const char* name, gpointer) {
    if (g_strcmp0(name, "openkey")) return nullptr;
    static guint id = 0;
    const auto path = "/org/freedesktop/IBus/Engine/OpenKey/" + std::to_string(++id);
    // has-focus-id: IBus then names the client of each focused context.
    return IBUS_ENGINE(g_object_new(openkey_engine_get_type(), "engine-name", name, "object-path", path.c_str(),
        "connection", ibus_service_get_connection(IBUS_SERVICE(factory)), "has-focus-id", TRUE, nullptr));
}

int main(int argc, char** argv) {
    if (argc != 2 || std::string(argv[1]) != "--ibus") {
        std::cerr << "ibus-engine-openkey --ibus\nStarted by ibus-daemon; choose OpenKey as an input source instead.\n";
        return 2;
    }
    ibus_init();
    IBusBus* bus = ibus_bus_new();
    g_object_ref_sink(bus);
    if (!ibus_bus_is_connected(bus)) { std::cerr << "Cannot connect to ibus-daemon\n"; return 1; }

    openkey::Application state(std::string(g_get_user_config_dir()) + "/openkey");
    application = &state;
    openkey::Controller controller(state, [bus](std::function<void(bool)> done) {
        ibus_bus_set_global_engine_async(bus, "openkey", 1200, nullptr,
            [](GObject* source, GAsyncResult* result, gpointer data) {
                std::unique_ptr<std::function<void(bool)>> callback(static_cast<std::function<void(bool)>*>(data));
                GError* error = nullptr;
                const bool engaged = ibus_bus_set_global_engine_async_finish(IBUS_BUS(source), result, &error);
                g_clear_error(&error);
                (*callback)(engaged);
            }, new std::function<void(bool)>(std::move(done)));
    });

    g_signal_connect(bus, "disconnected", G_CALLBACK(+[](IBusBus*, gpointer) { ibus_quit(); }), nullptr);
    for (int signal : {SIGTERM, SIGINT})
        g_unix_signal_add(signal, [](gpointer) -> gboolean { ibus_quit(); return G_SOURCE_REMOVE; }, nullptr);
    IBusFactory* factory = ibus_factory_new(ibus_bus_get_connection(bus));
    g_object_ref_sink(factory);
    g_signal_connect(factory, "create-engine", G_CALLBACK(createEngine), nullptr);
    if (!ibus_bus_request_name(bus, "org.freedesktop.IBus.OpenKey", 0)) { std::cerr << "Cannot own the IBus component name\n"; return 1; }
    ibus_main();
    // The process ends here; engine objects still alive must not outlive state.
    std::_Exit(0);
}
