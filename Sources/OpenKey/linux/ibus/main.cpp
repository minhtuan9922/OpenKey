// OpenKey input method for IBus: underlined (Preedit) and direct typing.
#include "Application.h"
#include "Controller.h"
#include "CodeApplications.h"
#include "DirectSession.h"
#include <glib-unix.h>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <set>

namespace {
openkey::Application* application = nullptr;
constexpr const char* englishKey = "InputMethod/English";
constexpr const char* settingsKey = "OpenKeySettings";
// Applications under GNOME that have shown the text typed into them.
std::set<std::string> reporting;
constexpr guint hiddenText = 1 << 12; // IBUS_INPUT_HINT_HIDDEN_TEXT, named since IBus 1.5.34

// One IBus engine object. Its composition ends with the focus: IBus commits the
// underlined text itself then (preedit mode COMMIT), so it is never sent twice.
class Engine final : public openkey::EngineView {
public:
    explicit Engine(IBusEngine* engine) : engine_(engine) { reconfigure(); }
    ~Engine() override {
        stopWaiting();
        application->disabled(this);
        g_clear_object(&menu_);
    }
    void finishWord() override {
        send(session_.finish());
        edit(true);
        drop();
    }
    void reconfigure() override {
        drop();
        session_.configure(application->settings());
        direct_.configure(application->settings());
    }
    bool typing() const override { return !session_.empty() || !direct_.empty(); }
    bool sensitive() const override { return sensitive_; }
    std::string program() const override { return program_; }
    bool placeholder() const override { return program_ == "fake"; }

    void enable() {
        application->enabled(this);
        requestSurrounding();
    }
    void disable() {
        drop();
        application->disabled(this);
    }
    void focusIn(const char* client) {
        program_ = client ? client : "";
        drop();
        field_ = Channel::Probe;
        blank_ = mute_ = false;
        raw_.clear();
        unread_ = false;
        native_ = 0;
        aliveAt_ = 0;
        nativeKeys_.clear();
        application->hotkeys().forget();
        application->enabled(this);
        application->focusIn(this);
        requestSurrounding();
        ibus_engine_register_properties(engine_, menu());
        refreshMenu();
    }
    void focusOut() {
        drop();
        application->focusOut(this);
    }
    void reset() { drop(); }
    void surrounding(IBusText* text, guint cursor, guint anchor) {
        const char* all = ibus_text_get_text(text);
        const auto length = static_cast<guint>(g_utf8_strlen(all, -1));
        const auto start = std::min({cursor, anchor, length});
        std::string before(all, static_cast<const char*>(g_utf8_offset_to_pointer(all, start)));
        // Rich text fields of browsers keep a typed space as a no-break space.
        for (std::size_t at = 0; (at = before.find("\u00a0", at)) != std::string::npos; ++at) before.replace(at, 2, " ");
        unread_ = false;
        if (!raw_.empty()) {
            // A terminal shows what was sent to it, but never the native first letter.
            if (before == raw_.substr(native_)) raw_.clear();
            else if (before.size() >= raw_.size() && !before.compare(before.size() - raw_.size(), raw_.size(), raw_)) {
                const bool known = direct_.replaceRaw(raw_);
                raw_.clear();
                channel_ = field_ = Channel::Surrounding;
                reportedAt_ = g_get_monotonic_time();
                if (known) edit(false);
                return;
            }
        }
        if (channel_ == Channel::CodeTerminal && typing()) {
            reportedAt_ = g_get_monotonic_time();
            silent_ = false;
            edit(false);
            return;
        }
        blank_ = before.empty();
        direct_.report(before, cursor != anchor);
        reportedAt_ = g_get_monotonic_time();
        silent_ = false;
        if (program_ == "gnome-shell" && direct_.confirmed() && !direct_.empty() && !application->identity().empty())
            reporting.insert(application->identity());
        if (channel_ == Channel::Probe) {
            if (!direct_.confirmed() || direct_.empty()) return;
            channel_ = field_ = Channel::Surrounding; // an editor shows what was typed
        }
        if (direct_.confirmed()) edit(false);
    }
    // Applications report the place of the cursor whenever it moves, terminals too.
    void cursorMoved() { aliveAt_ = g_get_monotonic_time(); }
    void contentType(guint purpose, guint hints) {
        terminal_ = purpose == IBUS_INPUT_PURPOSE_TERMINAL;
        const bool sensitive = purpose == IBUS_INPUT_PURPOSE_PASSWORD || purpose == IBUS_INPUT_PURPOSE_PIN ||
            (hints & (IBUS_INPUT_HINT_PRIVATE | hiddenText));
        if (sensitive == sensitive_) return;
        sensitive_ = sensitive;
        if (application->settings().enabled("DirectDiagnostics"))
            g_message("OpenKey: %s", sensitive ? "bypass:sensitive-field" : "context-ready");
        // Same context, other field: nothing typed there belongs to this one.
        if (!session_.empty()) { session_.clear(); show(); }
        drop();
        if (focused()) application->focusIn(this);
    }
    bool key(guint keyval, guint keycode, guint state) {
        const bool handled = key(keyval, state);
        if (state & IBUS_RELEASE_MASK) {
            nativeKeys_.erase(keycode);
            if (channel_ == Channel::CodeTerminal && nativeKeys_.empty() && !direct_.settled()) edit(false);
        } else if (!handled && !modifier(keyval)) nativeKeys_.insert(keycode);
        return handled;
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
        const auto pressed = typingKey(keyval, state);
        if (!typing()) channel_ = channel();
        if (channel_ != Channel::Preedit) return directKey(pressed);
        auto result = session_.press(pressed, application->settings());
        // A busy Firefox may put a native space after the next word.
        using Kind = openkey::TypingKey::Kind;
        if (!result.handled && !result.commit.empty() && !pressed.shortcut && pressed.symbol >= 32 && pressed.symbol != 127 &&
            (pressed.kind == Kind::Text || pressed.kind == Kind::Space) && openkey::firefoxApplication(application->identity())) {
            result.commit += wideStringToUtf8(std::wstring(1, static_cast<wchar_t>(pressed.symbol)));
            result.handled = true;
        }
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
    // How the word being typed reaches the application.
    enum class Channel { Preedit, Surrounding, Terminal, CodeTerminal, Probe };
    Channel channel() const {
        if (!application->direct()) return Channel::Preedit;
        // Terminals look like editors in some applications: know which it is first.
        if (program_ == "gnome-shell" && application->identity().empty()) return Channel::Preedit;
        if (terminal_) return Channel::Terminal;
        if (!reports()) {
            // After a change of window VS Code offers its text only once a key was
            // typed: its editor right after the first letter, its terminal not at all.
            const auto& id = application->identity();
            if (program_ != "gnome-shell" || openkey::firefoxApplication(id)) return Channel::Preedit;
            if (openkey::codeApplication(id)) return field_ != Channel::Surrounding ? field_ : Channel::Preedit;
            // Discord and other Chromium programs do the same, without such a terminal.
            return !mute_ && (openkey::wakesLate(id) || reporting.count(id)) ? Channel::Probe : Channel::Preedit;
        }
        // Firefox reports the text from before each edit, or nothing, and GNOME does not
        // forward it a Backspace: no deletion there is safe.
        if (openkey::firefoxApplication(application->identity())) return Channel::Preedit;
        if (!openkey::codeApplication(application->identity())) return Channel::Surrounding;
        // The terminal of VS Code reports like its editor, but the shell never sees
        // a deletion. The first letter tells them apart: sent as a key, only an
        // editor reports it. A terminal's field starts empty.
        return field_ == Channel::Probe && !blank_ ? Channel::Surrounding : field_;
    }
    bool reports() const { return engine_->client_capabilities & IBUS_CAP_SURROUNDING_TEXT; }
    bool directKey(const openkey::TypingKey& key) {
        if (key.shortcut || key.kind == openkey::TypingKey::Kind::Escape) edit(true);
        const bool starting = direct_.empty();
        const bool handled = direct_.press(key, application->settings());
        if (channel_ == Channel::Probe && handled) {
            if (!starting) return true; // waits for the verdict
            direct_.typedNatively(key.symbol);
            stopWaiting();
            native_ = utf8Length(key.symbol);
            editedAt_ = g_get_monotonic_time();
            awaitVerdict();
            return false;
        }
        if (channel_ == Channel::CodeTerminal && !handled && !raw_.empty()) {
            edit(true);
            if (!key.shortcut && key.symbol >= 32 && key.symbol != 127) append(raw_, key.symbol);
            else { // what an editor would hold now is unknown: ask again with the next word
                raw_.clear();
                field_ = Channel::Probe;
            }
            return false;
        }
        // Chrome turns a commit into text without a key press, and a selected cell
        // of Google Sheets starts editing only at a key press.
        if (handled && starting && channel_ == Channel::Surrounding && program_ == "gnome-shell" &&
            openkey::chromiumApplication(application->identity())) {
            direct_.typedNatively(key.symbol);
            editedAt_ = g_get_monotonic_time();
            edit(false); // the letter may already need a correction, such as w to ư
            return false;
        }
        edit(!handled); // a native key follows: everything before it must be there
        return handled;
    }
    // The field did not show the first letter in time. Either it never will, or the
    // application hangs: then it did not move the cursor either.
    void awaitVerdict() {
        // A window that just got the focus may be slower to answer.
        const gint64 timeout = reports() ? probeTimeout : wakingTimeout;
        const auto now = g_get_monotonic_time();
        const auto due = answered() ? std::max(editedAt_ + timeout * 1000, aliveAt_ + probeTimeout * 1000) : editedAt_ + frozenTimeout * 1000;
        if (now < due) {
            const auto left = static_cast<guint>((due - now) / 1000 + 1);
            stopWaiting();
            waiting_ = g_timeout_add(std::min(left, probeStep), [](gpointer data) -> gboolean {
                auto& self = *static_cast<Engine*>(data);
                self.waiting_ = 0;
                self.awaitVerdict();
                return G_SOURCE_REMOVE;
            }, this);
            return;
        }
        if (openkey::codeApplication(application->identity())) {
            channel_ = field_ = Channel::CodeTerminal;
            raw_ = direct_.shown(); // until a report proves that it is a terminal
            edit(false);
            return;
        }
        // This field keeps silent: finish the word blindly, then underline.
        channel_ = Channel::Surrounding;
        mute_ = true;
        reporting.erase(application->identity());
        edit(true);
    }
    // Whether the application did anything since the last edit.
    bool answered() const { return std::max(aliveAt_, reportedAt_) > editedAt_; }
    static void append(std::string& text, char32_t symbol) { text += wideStringToUtf8(std::wstring(1, static_cast<wchar_t>(symbol))); }
    static std::size_t utf8Length(char32_t symbol) { std::string text; append(text, symbol); return text.size(); }
    bool terminal() const { return channel_ == Channel::Terminal || channel_ == Channel::CodeTerminal; }
    void edit(bool force) {
        if (channel_ == Channel::Probe && !force) return;
        // xterm.js drops a commit while a key it saw itself is down.
        if (channel_ == Channel::CodeTerminal && !nativeKeys_.empty() && !force) return;
        if (terminal()) direct_.confirm();
        if (!force && !terminal() && direct_.blocked()) { awaitReport(); return; }
        if (const auto pause = force || direct_.settled() ? 0 : remainingPause()) { wait(pause); return; }
        const auto edit = direct_.next(force);
        if (edit) {
            editedAt_ = g_get_monotonic_time();
            if (terminal()) {
                // Terminals write a commit to the shell; DEL erases a character there.
                auto text = std::string(edit.erase, '\x7f') + edit.insert;
                // Chrome turns a single character into a key press without release,
                // after which xterm.js drops commits. Two more make it plain text.
                if (channel_ == Channel::CodeTerminal && g_utf8_strlen(text.c_str(), -1) == 1) text = " \x7f" + text;
                if (channel_ == Channel::CodeTerminal && !raw_.empty()) raw_ += text;
                unread_ = channel_ == Channel::CodeTerminal;
                ibus_engine_commit_text(engine_, ibus_text_new_from_string(text.c_str()));
            } else {
                const auto count = static_cast<gint>(edit.erase);
                if (count) ibus_engine_delete_surrounding_text(engine_, -count, static_cast<guint>(count));
                if (!edit.insert.empty()) ibus_engine_commit_text(engine_, ibus_text_new_from_string(edit.insert.c_str()));
            }
        }
        stopWaiting();
        if (!terminal() && edit && direct_.blocked()) awaitReport();
    }
    void awaitReport() {
        // Deleting too early damages the text of a busy application; one that
        // never answers should not keep the user waiting each time. One that did
        // nothing at all since the edit hangs, and gets more time.
        const guint timeout = silent_ ? silentTimeout : answered() ? confirmationTimeout : frozenTimeout;
        const auto passed = static_cast<guint>(std::min<gint64>((g_get_monotonic_time() - editedAt_) / 1000, timeout));
        if (passed >= timeout) { silent_ = true; edit(true); return; }
        wait(std::min(timeout - passed, probeStep));
    }
    // GNOME passes edits on in batches, and in one batch the last text replaces
    // the others: two edits must not leave together. A report proves that the
    // previous one arrived; otherwise time has to do.
    guint remainingPause() {
        const auto left = [](gint64 since, guint pause) {
            const auto passed = (g_get_monotonic_time() - since) / 1000;
            return passed < pause ? pause - static_cast<guint>(passed) : 0;
        };
        if (channel_ == Channel::CodeTerminal && unread_) {
            // xterm.js loses text when several commits reach it at once, as after a hang.
            const auto rest = left(editedAt_, silent_ ? silentTimeout : answered() ? confirmationTimeout : frozenTimeout);
            if (rest) return std::min(rest, probeStep);
            silent_ = true;
        }
        if (terminal()) return left(editedAt_, terminalGap);
        if (!direct_.confirmed()) return left(editedAt_, insertionGap);
        // VS Code repeats an old report right after the new one, and a deletion
        // measured with it is lost.
        if (direct_.deletes() && openkey::codeApplication(application->identity())) return left(reportedAt_, reportsSettle);
        return 0;
    }
    void wait(guint delay) {
        stopWaiting();
        waiting_ = g_timeout_add(delay, [](gpointer data) -> gboolean {
            auto& self = *static_cast<Engine*>(data);
            self.waiting_ = 0;
            self.edit(false);
            return G_SOURCE_REMOVE;
        }, this);
    }
    // Clients report the text around the cursor only when asked, each on its own.
    void requestSurrounding() { ibus_engine_get_surrounding_text(engine_, nullptr, nullptr, nullptr); }
    void stopWaiting() {
        if (waiting_) g_source_remove(waiting_);
        waiting_ = 0;
    }
    // The word is no longer ours to change; IBus keeps an underlined one.
    void drop() {
        stopWaiting();
        session_.clear();
        direct_.clear();
    }
    static constexpr guint confirmationTimeout = 500; // ms
    static constexpr guint frozenTimeout = 1500;
    static constexpr guint probeStep = 50;
    static constexpr guint silentTimeout = 100;
    static constexpr guint probeTimeout = 150;
    static constexpr guint wakingTimeout = 250;
    static constexpr guint insertionGap = 20;
    static constexpr guint terminalGap = 20;
    static constexpr guint reportsSettle = 4;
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
    openkey::DirectSession direct_;
    Channel channel_ = Channel::Preedit;
    Channel field_ = Channel::Probe; // VS Code: what the focused field turned out to be
    bool blank_ = false;             // the field reported no text before the cursor
    bool mute_ = false;              // it did not answer the first letter either
    std::set<guint> nativeKeys_;     // held keys the application received itself
    guint waiting_ = 0;
    bool silent_ = false; // the last wait for a report was in vain
    gint64 editedAt_ = 0;
    gint64 aliveAt_ = 0;     // the cursor moved
    bool unread_ = false;    // VS Code's terminal has not shown the last commit yet
    std::string raw_;        // all that went to a supposed terminal, while in doubt
    std::size_t native_ = 0; // bytes of the native letter in front of it
    gint64 reportedAt_ = 0;
    bool terminal_ = false;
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
    engine->process_key_event = [](IBusEngine* e, guint keyval, guint keycode, guint state) -> gboolean {
        try { return engineOf(e).key(keyval, keycode, state); }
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
    engine->set_surrounding_text = [](IBusEngine* e, IBusText* text, guint cursor, guint anchor) {
        IBUS_ENGINE_CLASS(openkey_engine_parent_class)->set_surrounding_text(e, text, cursor, anchor);
        engineOf(e).surrounding(text, cursor, anchor);
    };
    engine->set_cursor_location = [](IBusEngine* e, gint x, gint y, gint w, gint h) {
        IBUS_ENGINE_CLASS(openkey_engine_parent_class)->set_cursor_location(e, x, y, w, h);
        engineOf(e).cursorMoved();
    };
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
