// Types through a real (private) ibus-daemon as an application would. The
// document model applies commits, native keys and IBus's own focus-out commit.
#include <algorithm>
#include <ibus.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}
template <typename Predicate> bool waitFor(Predicate predicate, int milliseconds = 3000) {
    const auto deadline = g_get_monotonic_time() + milliseconds * 1000;
    while (!predicate()) {
        if (g_get_monotonic_time() > deadline) return false;
        if (!g_main_context_iteration(nullptr, FALSE)) g_usleep(1000);
    }
    return true;
}
void settle(int milliseconds = 60) { waitFor([] { return false; }, milliseconds); }

class Client {
public:
    // An editor reports the text before its cursor; a terminal takes DEL.
    enum class Kind { Plain, Editor, Terminal, CodeTerminal };
    Client(IBusBus* bus, const char* name, Kind kind = Kind::Plain) : context_(ibus_bus_create_input_context(bus, name)), kind_(kind) {
        require(context_, "Cannot create an input context");
        offer(kind == Kind::Editor || kind == Kind::CodeTerminal);
        g_signal_connect(context_, "delete-surrounding-text", G_CALLBACK(+[](IBusInputContext*, gint offset, guint count, Client* self) {
            require(offset == -static_cast<gint>(count), "Only text before the cursor may be deleted");
            ++self->deletions;
            if (self->kind_ == Kind::CodeTerminal) return; // never reaches the shell
            if (self->repeatsReports && g_get_monotonic_time() - self->reportedAt_ < 4000) return; // measured with the old text: refused
            if (self->loseDeletions) { --self->loseDeletions; return; }
            for (guint i = 0; i < count; ++i) self->eraseLast();
            self->report();
        }), this);
        g_signal_connect(context_, "commit-text", G_CALLBACK(+[](IBusInputContext*, IBusText* text, Client* self) {
            const char* committed = ibus_text_get_text(text);
            if (self->frozen) { self->held_ += committed; return; }
            const auto now = g_get_monotonic_time();
            self->closest = std::min(self->closest, now - std::exchange(self->committedAt_, now));
            if (self->kind_ == Kind::CodeTerminal && g_utf8_strlen(committed, -1) > 1) require(!self->nativeDown_, "xterm.js drops this commit");
            const bool terminal = self->kind_ == Kind::Terminal || self->kind_ == Kind::CodeTerminal;
            for (const char* at = committed; *at; ++at) {
                if (terminal && *at == 127) self->eraseLast();
                else self->document += *at;
            }
            ++self->commits;
            self->moveCursor();
            self->report();
        }), this);
        g_signal_connect(context_, "update-preedit-text", G_CALLBACK(+[](IBusInputContext*, IBusText* text, guint cursor, gboolean visible, Client* self) {
            self->preedit = visible ? ibus_text_get_text(text) : "";
            self->cursor = cursor;
            const auto* attributes = ibus_text_get_attributes(text);
            const auto* first = attributes ? ibus_attr_list_get(const_cast<IBusAttrList*>(attributes), 0) : nullptr;
            self->underlined = first && ibus_attribute_get_attr_type(const_cast<IBusAttribute*>(first)) == IBUS_ATTR_TYPE_UNDERLINE;
        }), this);
        g_signal_connect(context_, "hide-preedit-text", G_CALLBACK(+[](IBusInputContext*, Client* self) { self->preedit.clear(); }), this);
    }
    ~Client() { if (repeating_) g_source_remove(repeating_); ibus_proxy_destroy(IBUS_PROXY(context_)); g_object_unref(context_); }
    void offer(bool surrounding) {
        offered_ = surrounding;
        ibus_input_context_set_capabilities(context_, IBUS_CAP_PREEDIT_TEXT | IBUS_CAP_FOCUS | (surrounding ? IBUS_CAP_SURROUNDING_TEXT : 0));
    }
    void focus() {
        if (wakesLate) offer(false);
        ibus_input_context_focus_in(context_);
        settle();
        report();
        settle();
    }
    // What the application says about the text before its cursor.
    void report() {
        if (!reporting || (kind_ != Kind::Editor && kind_ != Kind::CodeTerminal)) return;
        if (!offered_) {
            if (!typed_) return;
            offer(true);
        }
        const auto text = kind_ == Kind::Editor ? document : std::string();
        tell(text);
        const auto old = std::exchange(reported_, text);
        if (!repeatsReports || repeating_) return;
        reportedAt_ = g_get_monotonic_time();
        repeated_ = old;
        repeating_ = g_timeout_add(1, [](gpointer data) -> gboolean {
            auto& self = *static_cast<Client*>(data);
            self.repeating_ = 0;
            self.tell(self.repeated_);
            self.tell(self.document);
            return G_SOURCE_REMOVE;
        }, this);
    }
    void moveCursor() { ibus_input_context_set_cursor_location(context_, ++column_, 0, 0, 16); }
    // An application that hangs takes keys and text only afterwards. Deletions come after its reports.
    void thaw() {
        frozen = false;
        document += std::exchange(held_, {});
        moveCursor();
        typed_ = true;
        report();
        typed_ = false;
        settle();
    }
    void tell(const std::string& text) {
        const auto length = static_cast<guint>(g_utf8_strlen(text.c_str(), -1));
        ibus_input_context_set_surrounding_text(context_, ibus_text_new_from_string(text.c_str()), length, length);
    }
    void blur() { ibus_input_context_focus_out(context_); settle(); }
    void reset() { ibus_input_context_reset(context_); settle(); }
    void contentType(guint purpose, guint hints) { ibus_input_context_set_content_type(context_, purpose, hints); settle(); }
    bool press(guint keyval, guint state = 0) {
        const bool handled = ibus_input_context_process_key_event(context_, keyval, 0, state);
        settle(8);
        if (state & IBUS_RELEASE_MASK) nativeDown_ = false;
        else if (!handled) nativeDown_ = true;
        if (!handled && !(state & (IBUS_CONTROL_MASK | IBUS_MOD1_MASK | IBUS_RELEASE_MASK))) native(keyval);
        return handled;
    }
    bool key(guint keyval, guint state = 0) {
        const bool handled = press(keyval, state);
        press(keyval, state | IBUS_RELEASE_MASK);
        return handled;
    }
    // Keys that arrive together, as after a stall.
    void burst(const std::string& text) {
        for (const char ch : text) ibus_input_context_process_key_event_async(context_, static_cast<guint>(ch), 0, 0, -1, nullptr, nullptr, nullptr);
    }
    void type(const std::string& text) {
        for (const char ch : text) key(ch == '\n' ? guint{IBUS_KEY_Return} : static_cast<guint>(ch));
    }
    void expect(const std::string& doc, const std::string& underline, const std::string& what) {
        settle(20);
        require(document == doc && preedit == underline,
            what + ": document '" + document + "' preedit '" + preedit + "', expected '" + doc + "' '" + underline + "'");
    }
    void clear() { document.clear(); commits = 0; }
    std::string document, preedit;
    guint cursor = 0;
    int commits = 0, deletions = 0;
    bool underlined = false;
    bool reporting = true;
    bool frozen = false;
    int loseDeletions = 0; // the next ones never arrive
    bool wakesLate = false; // after focus, VS Code's editor reports only once a key arrived; its terminal does not
    bool repeatsReports = false; // new, old, new, like the editor of VS Code
    gint64 closest = G_MAXINT64; // microseconds between two commits
private:
    void eraseLast() {
        while (!document.empty() && (static_cast<unsigned char>(document.back()) & 0xC0) == 0x80) document.pop_back();
        if (!document.empty()) document.pop_back();
    }
    void native(guint keyval) {
        if (frozen) { held_ += static_cast<char>(keyval); return; }
        moveCursor();
        if (keyval == IBUS_KEY_BackSpace) {
            eraseLast();
        } else if (keyval == IBUS_KEY_Return) document += '\n';
        else if (keyval >= 32 && keyval < 127) document += static_cast<char>(keyval);
        typed_ = kind_ == Kind::Editor;
        report();
        typed_ = false;
    }
    IBusInputContext* context_;
    Kind kind_;
    bool nativeDown_ = false;
    bool offered_ = false, typed_ = false;
    gint64 committedAt_ = 0, reportedAt_ = 0;
    std::string reported_, repeated_;
    guint repeating_ = 0;
    std::string held_;
    int column_ = 0;
};

constexpr const char* addon = "openkey://config/addon";
constexpr const char* global = "openkey://config/global";
constexpr const char* memory = "openkey://config/application-memory";
class Settings {
public:
    Settings() : bus_(g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, nullptr)) {}
    GVariant* call(const char* method, GVariant* arguments = nullptr, bool mayFail = false) {
        GError* error = nullptr;
        auto* reply = g_dbus_connection_call_sync(bus_, "org.openkey.IBus", "/controller", "org.openkey.IBus.Controller1",
            method, arguments, nullptr, G_DBUS_CALL_FLAGS_NONE, 3000, nullptr, &error);
        const std::string message = error ? error->message : "";
        g_clear_error(&error);
        require(reply || mayFail, std::string(method) + ": " + message);
        settle();
        return reply;
    }
    bool set(const char* uri, const std::string& dictionary) {
        auto* value = g_variant_parse(G_VARIANT_TYPE_VARDICT, dictionary.c_str(), nullptr, nullptr, nullptr);
        require(value, "Bad test dictionary " + dictionary);
        return call("SetConfig", g_variant_new("(sv)", uri, value), true) != nullptr;
    }
    std::string get(const char* uri, const char* key) {
        GVariant* values = nullptr;
        g_variant_get_child(call("GetConfig", g_variant_new("(s)", uri)), 0, "v", &values);
        const char* value = nullptr;
        require(g_variant_lookup(values, key, "&s", &value), std::string("Missing option ") + key);
        return value;
    }
    void select(const char* method) { call("SetCurrentIM", g_variant_new("(s)", method)); }
    std::string method() { const char* v; g_variant_get(call("CurrentInputMethod"), "(&s)", &v); return v; }
    int state() { int v; g_variant_get(call("State"), "(i)", &v); return v; }
    GDBusConnection* bus() const { return bus_; }
private:
    GDBusConnection* bus_;
};

// Stand-in for the GNOME extension.
struct Shell {
    explicit Shell(GDBusConnection* bus) : bus(bus) {
        static const GDBusInterfaceVTable table{[](GDBusConnection*, const char*, const char*, const char*, const char*,
            GVariant*, GDBusMethodInvocation* invocation, gpointer data) {
                auto& self = *static_cast<Shell*>(data);
                if (self.slow) { self.waiting.push_back(invocation); return; }
                self.answer(invocation);
            }, nullptr, nullptr, {}};
        auto* node = g_dbus_node_info_new_for_xml("<node><interface name='org.openkey.FocusedApplication1'><method name='GetFocus'>"
            "<arg type='s' direction='out'/><arg type='s' direction='out'/><arg type='u' direction='out'/></method>"
            "<signal name='Changed'/></interface></node>", nullptr);
        require(g_dbus_connection_register_object(bus, "/org/openkey/FocusedApplication", node->interfaces[0], &table, this, nullptr, nullptr), "Shell object");
        g_bus_own_name_on_connection(bus, "org.gnome.Shell", G_BUS_NAME_OWNER_FLAGS_NONE, nullptr, nullptr, nullptr, nullptr);
        settle();
    }
    void move(const char* id) {
        app = id; ++serial;
        g_dbus_connection_emit_signal(bus, nullptr, "/org/openkey/FocusedApplication", "org.openkey.FocusedApplication1", "Changed", nullptr, nullptr);
    }
    void answer(GDBusMethodInvocation* invocation) {
        g_dbus_method_invocation_return_value(invocation, g_variant_new("(ssu)", app.c_str(),
            "01234567-89ab-cdef-0123-456789abcdef", serial));
    }
    void respond() {
        slow = false;
        for (auto* invocation : std::exchange(waiting, {})) answer(invocation);
    }
    GDBusConnection* bus;
    bool slow = false; // hold the answers until respond()
    std::vector<GDBusMethodInvocation*> waiting;
    std::string app;
    guint serial = 1;
};

void typing(IBusBus* bus, Settings& settings) {
    Client app(bus, "gtk4-im:editor");
    app.focus();
    app.type("tieengs");
    app.expect("", "tiếng", "Telex preedit");
    require(app.underlined && app.cursor == 5, "The word must be underlined with the caret after it");
    app.type(" vieejt");
    app.expect("tiếng ", "việt", "Space commits, then passes through");
    app.type("\n");
    app.expect("tiếng việt\n", "", "Enter commits before the native key");
    require(app.commits == 2, "Each word must be committed once");

    app.clear();
    app.type("chaof, banj.");
    app.expect("chào, bạn.", "", "Punctuation");

    app.clear();
    app.type("tieengs");
    app.key(IBUS_KEY_BackSpace);
    app.expect("", "tiến", "Backspace edits the word");
    for (int i = 0; i < 4; ++i) app.key(IBUS_KEY_BackSpace);
    app.expect("", "", "Backspace empties the word");
    app.type("a ");
    require(!app.key(IBUS_KEY_BackSpace) && app.document == "a", "Backspace is native without a word");

    app.clear();
    app.type("vieejt");
    require(app.key(IBUS_KEY_Escape), "Escape is consumed while typing");
    app.expect("", "", "Escape drops the word");
    require(!app.key(IBUS_KEY_Escape), "Escape is native without a word");

    app.type("vieejt");
    require(!app.key('a', IBUS_CONTROL_MASK), "Shortcuts are native");
    app.expect("việt", "", "A shortcut commits first");

    app.clear();
    app.press(IBUS_KEY_Shift_L);
    app.press('D', IBUS_SHIFT_MASK);
    app.press('D', IBUS_SHIFT_MASK | IBUS_RELEASE_MASK);
    app.press(IBUS_KEY_Shift_L, IBUS_SHIFT_MASK | IBUS_RELEASE_MASK);
    app.type("dax ");
    app.expect("Đã ", "", "Shift alone must not end the word");

    for (const guint modifier : {guint{IBUS_KEY_Super_L}, guint{IBUS_KEY_Alt_L}, guint{IBUS_KEY_Control_L}}) {
        app.clear();
        app.type("vieejt");
        require(!app.press(modifier), "A lone modifier stays native");
        app.expect("việt", "", "Super, Alt and Ctrl finish the word before the focus can move");
        app.press(modifier, IBUS_RELEASE_MASK);
    }

    // IBus commits the underlined word itself on focus-out and reset.
    app.clear();
    app.type("vieejt");
    app.blur();
    require(app.document == "việt" && app.commits == 1, "Focus-out must keep the word exactly once, got '" + app.document + "'");
    app.focus();
    app.clear();
    app.type("vieejt");
    app.reset();
    require(app.document == "việt" && app.commits == 1, "Reset must keep the word exactly once, got '" + app.document + "'");
    app.type("s");
    app.expect("việt", "s", "A reset starts a new word");
    app.key(IBUS_KEY_Escape);

    // Moving between two contexts never carries a word over.
    app.clear();
    {
        Client other(bus, "gtk4-im:other");
        app.type("vieejt");
        app.blur();
        other.focus();
        other.type("nam ");
        require(app.document == "việt" && other.document == "nam ", "Words must stay in their context");
        other.blur();
    }
    app.focus();
    require(settings.state() == 2, "Destroying another context must keep OpenKey active");

    app.clear();
    app.contentType(IBUS_INPUT_PURPOSE_PASSWORD, 0);
    app.type("tieengs ");
    app.expect("tieengs ", "", "Password fields are bypassed");
    app.contentType(IBUS_INPUT_PURPOSE_FREE_FORM, 0);
    app.type("tieengs ");
    app.expect("tieengs tiếng ", "", "Typing resumes after a password field");
    app.contentType(IBUS_INPUT_PURPOSE_FREE_FORM, IBUS_INPUT_HINT_PRIVATE);
    app.clear();
    app.type("tieengs ");
    app.expect("tieengs ", "", "Private fields are bypassed");
    app.contentType(IBUS_INPUT_PURPOSE_FREE_FORM, 0);
    app.blur();
}

void configuration(IBusBus* bus, Settings& settings) {
    Client app(bus, "gtk4-im:editor");
    app.focus();
    require(settings.set(addon, "{'InputType': <'VNI'>}") && settings.get(addon, "InputType") == "VNI", "VNI not applied");
    app.type("tie6ng1 vie6t5 ");
    app.expect("tiếng việt ", "", "VNI");

    app.clear();
    app.type("vie6t5");
    require(settings.set(addon, "{'InputType': <'Telex'>}"), "Telex not applied");
    app.expect("việt", "", "Changing the method commits the word");

    require(!settings.set(addon, "{'InputStyle': <'NativeDirect'>}") && settings.get(addon, "InputStyle") == "Preedit",
        "A style this engine lacks must be rejected");
    require(!settings.set(addon, "{'QuickTelex': <'True'>, 'CheckSpelling': <'maybe'>}") &&
        settings.get(addon, "QuickTelex") == "False", "A bad patch must change nothing");
    require(!settings.set(addon, "{'Unknown': <'True'>}"), "Unknown options must be rejected");

    // vn -> Việt Nam
    require(settings.set(addon, "{'MacrosEnabled': <'True'>, 'MacroTable': <'766e:5669e1bb8774204e616d;'>}"), "Macros not applied");
    app.clear();
    app.type("vn vn\n vn,");
    app.expect("Việt Nam Việt Nam\n vn,", "", "Macros expand at Space and Enter only");
    require(settings.set(addon, "{'MacrosEnabled': <'False'>}"), "Macros not disabled");
    app.clear();
    app.type("vn ");
    app.expect("vn ", "", "Disabled macros");

    require(settings.set(addon, "{'QuickTelex': <'True'>}"), "Quick Telex not applied");
    app.clear();
    app.type("cco ");
    app.expect("cho ", "", "Quick Telex");
    require(settings.set(addon, "{'QuickTelex': <'False'>, 'QuickEndConsonant': <'True'>}"), "Quick end consonant not applied");
    app.clear();
    app.type("tag ");
    app.expect("tang ", "", "Quick end consonant at Space");
    require(settings.set(addon, "{'QuickEndConsonant': <'False'>}"), "Reset quick end consonant");
    app.blur();
}

void direct(IBusBus* bus, Settings& settings) {
    using Kind = Client::Kind;
    require(settings.set(addon, "{'InputStyle': <'Direct'>}"), "Direct not applied");
    const char* sentence = "xin chaof, ddang gox tieengs vieejt\ntieengs ";
    const char* expected = "xin chào, đang gõ tiếng việt\ntiếng ";
    {
        Client app(bus, "gtk4-im:editor", Kind::Editor);
        app.focus();
        app.type("tiee");
        app.expect("tiê", "", "Letters appear at once, without a preedit");
        app.type("ngs");
        app.key(IBUS_KEY_BackSpace);
        app.expect("tiến", "", "Backspace inside a word");
        app.type("g ");
        app.document.clear();
        app.report();
        app.type(sentence);
        app.expect(expected, "", "Direct typing in an editor");

        // The report of an edit is late: no deletion may be based on older text.
        app.clear();
        app.report();
        settle();
        app.reporting = false;
        app.deletions = 0;
        app.type("tiee");
        app.expect("tie", "", "The deletion waits");
        require(app.deletions == 0, "Deleted before the application confirmed");
        app.reporting = true;
        app.report();
        settle();
        app.expect("tiê", "", "The deletion follows the report");
        app.type(" ");

        // An application that stops reporting is corrected after a moment.
        app.reporting = false;
        app.type("dd");
        settle(200);
        app.expect("tiê d", "", "A busy application gets time to report");
        settle(400);
        app.expect("tiê đ", "", "Correction without a report");
        app.type(" dd");
        settle(200);
        app.expect("tiê đ đ", "", "A silent application is not waited for as long");
        app.reporting = true;
        app.report();
        app.type(" ");

        app.document = "khong ";
        app.report();
        settle();
        // A lost deletion leaves the old text before the new one.
        app.loseDeletions = 1;
        app.type("ddang ");
        app.expect("khong đang ", "", "A lost deletion is repeated");
        app.loseDeletions = 1;
        app.type("tieen");
        app.type("gs ");
        app.expect("khong đang tiếng ", "", "A lost deletion inside a word");
        app.type("tieeng");
        app.loseDeletions = 1;
        app.burst("s ");
        settle(100);
        app.expect("khong đang tiếng tiếng ", "", "A lost deletion in a finished word");
        // The letter before the cursor belongs to the user, not to a lost deletion.
        app.document = "d";
        app.report();
        settle();
        app.type("dd ");
        app.expect("dđ ", "", "Text before the word was taken for a lost deletion");
        app.loseDeletions = 100;
        app.type("dd");
        settle(100);
        require(app.document.size() < 30, "Repairs must end: " + app.document);
        app.loseDeletions = 0;

        // GNOME keeps only the last text of a batch.
        app.document.clear();
        app.report();
        settle();
        app.reporting = false;
        app.closest = G_MAXINT64;
        app.burst("ban");
        settle(150);
        app.expect("ban", "", "Letters that arrive together");
        require(app.closest > 3000, "Two edits left together in an editor");
        app.reporting = true;
        app.report();
        app.type(" ");

        // The cursor moves mid-word: the old word must stay as it is.
        app.document = "khac\u00a0";
        app.report();
        app.type("vieejt ");
        app.expect("khac\u00a0việt ", "", "Rich text fields hold no-break spaces");
        app.type("tieen");
        app.document = "khac ";
        app.report();
        settle();
        app.type("s");
        app.expect("khac s", "", "A word left behind was changed");
        app.key('a', IBUS_CONTROL_MASK);
        app.blur();
    }
    {
        Client app(bus, "gtk4-im:plain");
        app.focus();
        app.type("tieengs");
        app.expect("", "tiếng", "A field without surrounding text falls back to the underline");
        app.type(" ");
        app.blur();
    }
    {
        Client app(bus, "gtk3-im:firefox", Kind::Editor);
        app.focus();
        app.type("tieengs");
        app.expect("", "tiếng", "Firefox reports too late for corrections: underlined");
        require(app.key(' '), "A native space may arrive out of order in Firefox");
        app.expect("tiếng ", "", "The space comes with the word");
        app.blur();
    }
    {
        Client app(bus, "gtk4-im:shell", Kind::Terminal);
        app.focus();
        app.contentType(IBUS_INPUT_PURPOSE_TERMINAL, 0);
        app.type(sentence);
        app.expect(expected, "", "Direct typing in a terminal");
        require(app.deletions == 0, "Terminals take DEL");
        app.clear();
        app.closest = G_MAXINT64;
        app.burst("tieengs");
        settle(150);
        app.expect("tiếng", "", "A burst in a terminal");
        require(app.closest > 3000, "Two edits left together in a terminal");
        app.type(" ");
        app.contentType(IBUS_INPUT_PURPOSE_FREE_FORM, 0);
        app.blur();
    }
    {
        Client terminal(bus, "gtk4-im:code", Kind::CodeTerminal);
        terminal.focus();
        terminal.type("tieengs");
        settle(200);
        terminal.expect("tiếng", "", "The first word in the terminal of VS Code");
        terminal.type(" vieejt\n");
        terminal.type(sentence);
        terminal.expect(std::string("tiếng việt\n") + expected, "", "The terminal of VS Code");
        require(terminal.deletions == 0, "A deletion never reaches the shell");
        terminal.blur();
        Client editor(bus, "gtk4-im:code", Kind::Editor);
        editor.focus();
        editor.type(sentence);
        editor.expect(expected, "", "The editor of VS Code");
        require(editor.deletions > 0, "The editor must not be taken for a terminal");
        editor.repeatsReports = true;
        editor.document.clear();
        editor.type("ti");
        editor.burst("ee");
        settle(150);
        editor.expect("tiê", "", "A deletion right before a repeated report");
        editor.type(" ");
        editor.blur();
    }
    {
        // gtk4-im:editor -> Preedit
        require(settings.set(addon, "{'ApplicationRules': <'67746b342d696d3a656469746f72:50726565646974;'>}"), "Rule not applied");
        Client app(bus, "gtk4-im:editor", Kind::Editor);
        app.focus();
        app.type("tieengs");
        app.expect("", "tiếng", "An application rule overrides the style");
        app.type(" ");
        app.blur();
    }
    require(settings.set(addon, "{'InputStyle': <'Preedit'>, 'ApplicationRules': <''>}"), "Preedit not restored");
}

void hotkeys(IBusBus* bus, Settings& settings) {
    Client app(bus, "gtk4-im:editor");
    app.focus();
    app.type("vieejt");
    require(app.key(IBUS_KEY_space, IBUS_CONTROL_MASK), "Control+space must be consumed");
    app.expect("việt", "", "Switching commits the word");
    require(settings.method() == "keyboard-us" && settings.state() == 1, "English not reported");
    app.clear();
    app.type("tieengs ");
    app.expect("tieengs ", "", "English is native");
    app.key(IBUS_KEY_space, IBUS_CONTROL_MASK);
    require(settings.method() == "openkey" && settings.state() == 2, "Vietnamese not reported");

    require(settings.set(global, "{'Hotkey': <{'AltTriggerKeys': <{'0': <'Shift_L'>}>, 'DeactivateKeys': <{'0': <'Alt+e'>}>}>}"), "Hotkeys not applied");
    app.press(IBUS_KEY_Shift_L);
    app.press(IBUS_KEY_Shift_L, IBUS_SHIFT_MASK | IBUS_RELEASE_MASK);
    require(settings.method() == "keyboard-us", "Shift alone must toggle");
    app.press(IBUS_KEY_Shift_L);
    app.key('A', IBUS_SHIFT_MASK);
    app.press(IBUS_KEY_Shift_L, IBUS_SHIFT_MASK | IBUS_RELEASE_MASK);
    require(settings.method() == "keyboard-us", "Shift with a letter must not toggle");
    settings.select("openkey");
    require(settings.method() == "openkey", "Selecting OpenKey");
    require(app.key('e', IBUS_MOD1_MASK) && settings.method() == "keyboard-us", "Deactivate key");
    require(!app.key('e', IBUS_MOD1_MASK), "Deactivate must pass through when already English");
    require(!settings.set(global, "{'Hotkey': <{'TriggerKeys': <{'0': <'Control+nosuchkey'>}>}>}"), "Unknown key names must be rejected");
    require(settings.set(global, "{'Hotkey': <{'AltTriggerKeys': <''>, 'DeactivateKeys': <''>}>}"), "Hotkeys not cleared");
    settings.select("openkey");
    app.blur();
}

void applicationMemory(IBusBus* bus, Settings& settings) {
    Client editor(bus, "gtk4-im:editor"), terminal(bus, "gtk4-im:terminal");
    require(settings.set(addon, "{'RememberInputMethodPerApplication': <'True'>}"), "Memory not enabled");
    editor.focus();
    require(settings.get(memory, "CurrentApplication") == "gtk4-im:editor", "Focused application not identified");
    editor.blur();
    terminal.focus();
    settings.select("keyboard-us");
    terminal.blur();
    editor.focus();
    require(settings.method() == "openkey", "The editor must return to Vietnamese");
    require(settings.set(addon, "{'InputType': <'VNI'>}"), "VNI for the editor");
    editor.blur();
    terminal.focus();
    require(settings.method() == "keyboard-us", "The terminal must return to English");
    terminal.blur();
    const auto entries = settings.get(memory, "Entries");
    require(!settings.set(memory, "{'Entries': <''>, 'ExpectedEntries': <'stale'>}") && settings.get(memory, "Entries") == entries,
        "A stale table must not be overwritten");
    require(settings.set(memory, "{'Entries': <''>, 'ExpectedEntries': <'" + entries + "'>}") && settings.get(memory, "Entries").empty(),
        "The table must be cleared");

    // GNOME reports every application as gnome-shell; the extension names it.
    require(settings.set(addon, "{'InputType': <'Telex'>, 'UseGnomeApplicationIdentity': <'True'>}"), "GNOME identity not enabled");
    Shell shell(settings.bus());
    Client gnome(bus, "gnome-shell");
    shell.move("firefox.desktop");
    gnome.focus();
    require(waitFor([&] { return settings.get(memory, "CurrentApplication") == "gnome:firefox.desktop"; }), "GNOME application not identified");
    require(settings.get(memory, "IdentityStatus") == "connected", "GNOME identity status");
    settings.select("openkey");
    gnome.blur();
    shell.move("terminal.desktop");
    gnome.focus();
    require(waitFor([&] { return settings.get(memory, "CurrentApplication") == "gnome:terminal.desktop"; }), "Second GNOME application");
    settings.select("keyboard-us");
    gnome.blur();
    shell.move("firefox.desktop");
    gnome.focus();
    require(waitFor([&] { return settings.method() == "openkey"; }), "Firefox must return to Vietnamese");
    gnome.type("tieengs ");
    gnome.expect("tiếng ", "", "Typing under GNOME");
    gnome.blur();

    const auto returnsTo = [&](const char* app, const char* type, const char* what) {
        shell.move(app);
        gnome.focus();
        require(waitFor([&] { return settings.get(memory, "CurrentApplication") == std::string("gnome:") + app; }) &&
            settings.method() == "openkey" && settings.get(addon, "InputType") == type, what);
        gnome.blur();
    };
    // A panel menu takes the focus: the choice belongs to the application left behind.
    require(settings.set(addon, "{'InputType': <'VNI'>}"), "Choice from a menu");
    returnsTo("firefox.desktop", "VNI", "A choice made while no text field has focus was lost");
    // The menu has closed, but GNOME has not named the application yet.
    shell.slow = true;
    gnome.focus();
    require(!shell.waiting.empty(), "The application must still be unknown");
    require(settings.set(addon, "{'InputType': <'SimpleTelex2'>}"), "Choice before identification");
    shell.respond();
    require(waitFor([&] { return settings.get(memory, "CurrentApplication") == "gnome:firefox.desktop"; }), "Late identification");
    require(settings.get(addon, "InputType") == "SimpleTelex2", "Late identification reverted the choice");
    gnome.blur();
    shell.move("terminal.desktop");
    gnome.focus();
    require(waitFor([&] { return settings.method() == "keyboard-us"; }), "The choice leaked to another application");
    settings.select("openkey");
    require(settings.set(addon, "{'InputType': <'Telex'>}"), "Telex for the terminal");
    gnome.blur();
    returnsTo("firefox.desktop", "SimpleTelex2", "A choice made before identification was not remembered");
    // An unidentified choice is dropped with the focus, never given to the next application.
    shell.slow = true;
    gnome.focus();
    require(settings.set(addon, "{'InputType': <'VNI'>}"), "Choice in an application that is never named");
    gnome.blur();
    shell.respond();
    returnsTo("terminal.desktop", "Telex", "A dropped choice reached the next application");
    // VS Code after a change of window: no underline, though it offers its text late.
    require(settings.set(addon, "{'InputStyle': <'Direct'>}"), "Direct for VS Code");
    settings.select("openkey");
    shell.move("code.desktop");
    for (const auto kind : {Client::Kind::Editor, Client::Kind::CodeTerminal}) {
        Client code(bus, "gnome-shell", kind);
        code.wakesLate = true;
        for (int turn = 0; turn < 2; ++turn) {
            code.clear();
            code.focus();
            require(waitFor([&] { return settings.get(memory, "CurrentApplication") == "gnome:code.desktop"; }), "VS Code not identified");
            code.type("dda");
            require(code.preedit.empty(), "The first word after a change of window is underlined");
            code.type("ng vieejt ");
            settle(300);
            code.expect("đang việt ", "", "The first words after a change of window");
            require(kind == Client::Kind::Editor || code.deletions == 0, "A deletion never reaches the shell");
            code.blur();
        }
    }
    {   // VS Code hangs. Its editor must not get the DEL characters of a terminal,
        // and loses them again if it took too long to answer.
        Client code(bus, "gnome-shell", Client::Kind::Editor);
        code.wakesLate = true;
        for (const int hang : {600, 1900}) {
            code.clear();
            code.focus();
            require(waitFor([&] { return settings.get(memory, "CurrentApplication") == "gnome:code.desktop"; }), "VS Code not identified");
            code.frozen = true;
            code.type("ddang vieejt ");
            settle(hang);
            code.thaw();
            code.type("nam ");
            settle(300);
            code.expect("đang việt nam ", "", "After VS Code hung for " + std::to_string(hang) + " ms");
            code.blur();
        }
    }
    // Discord does the same. Other applications are known once they showed typed text.
    for (const char* id : {"discord.desktop", "chat.desktop"}) {
        Client chat(bus, "gnome-shell", Client::Kind::Editor);
        chat.wakesLate = true;
        shell.move(id);
        for (int turn = 0; turn < 2; ++turn) {
            chat.clear();
            chat.focus();
            require(waitFor([&] { return settings.get(memory, "CurrentApplication") == std::string("gnome:") + id; }), "Chat not identified");
            settings.select("openkey");
            chat.type("dda");
            require(chat.preedit.empty() || (!turn && id[0] == 'c'), "The first word in a chat application is underlined");
            chat.type("ng vieejt ");
            settle(300);
            chat.expect("đang việt ", "", "The first words in a chat application");
            chat.blur();
        }
    }
    {   // A field that never reports goes back to the underline.
        Client silent(bus, "gnome-shell");
        shell.move("discord.desktop");
        silent.focus();
        require(waitFor([&] { return settings.get(memory, "CurrentApplication") == "gnome:discord.desktop"; }), "Discord not identified");
        silent.type("ddi");
        settle(400);
        silent.expect("đi", "", "The first word in a silent field");
        silent.type(" vieejt");
        silent.expect("đi ", "việt", "The next word in a silent field");
        silent.type(" ");
        silent.blur();
    }
    // Chrome: a selected cell of Google Sheets starts editing only at a key press.
    for (const char* id : {"google-chrome.desktop", "chrome-abcdefgh-Default.desktop"}) {
        Client chrome(bus, "gnome-shell", Client::Kind::Editor);
        shell.move(id);
        chrome.focus();
        require(waitFor([&] { return settings.get(memory, "CurrentApplication") == std::string("gnome:") + id; }), "Chrome not identified");
        settings.select("openkey");
        for (const char* word : {"ddang ", "tieengs "}) {
            require(!chrome.key(static_cast<guint>(word[0])), "The first letter of a word must reach Chrome as a key");
            require(chrome.key(static_cast<guint>(word[1])), "The other letters go through the input method");
            chrome.type(word + 2);
        }
        chrome.type("w");
        settle(300);
        chrome.expect("đang tiếng ư", "", "Typing in Chrome");
        chrome.blur();
    }
    require(settings.set(addon, "{'InputStyle': <'Preedit'>}"), "Back to Preedit");

    // GNOME's search field: named when the overview opens, focused only with its first key.
    const char* overview = "org.gnome.Shell.Overview.desktop";
    const auto modeOf = [&](const char* app) {
        const auto name = std::string("gnome:") + app;
        std::string hex;
        char digits[3];
        for (const unsigned char byte : name) { std::snprintf(digits, sizeof digits, "%02x", byte); hex += digits; }
        const auto entries = settings.get(memory, "Entries");
        const auto row = entries.find(hex + ":");
        if (row == std::string::npos) return std::string();
        const auto start = row + hex.size() + 1;
        std::string method;
        for (auto i = start; i < entries.size() && entries[i] != ';'; i += 2)
            method += static_cast<char>(std::stoi(entries.substr(i, 2), nullptr, 16));
        return method;
    };
    shell.move(overview);
    require(waitFor([&] { return modeOf(overview) == "openkey-telex"; }), "The search field must start with the current mode");
    settings.select("keyboard-us");
    require(modeOf(overview) == "keyboard-us" && modeOf("terminal.desktop") == "openkey-telex",
        "A choice before typing must belong to the search field");
    gnome.clear();
    gnome.focus();
    gnome.type("tieengs ");
    gnome.expect("tieengs ", "", "The first search must be English");
    gnome.blur();
    shell.move(""); // closing, or a panel menu
    returnsTo("terminal.desktop", "Telex", "The mode of the search field leaked to the application");
    shell.move(overview);
    require(waitFor([&] { return settings.method() == "keyboard-us"; }), "The search field must return to English before its first key");
    // The switching key in the empty search field comes from the extension.
    const auto searchKey = [&](guint keyval, guint state, bool release) {
        settings.call("SearchKey", g_variant_new("(uub)", keyval, state, release));
    };
    searchKey('a', IBUS_CONTROL_MASK, false);
    require(settings.method() == "keyboard-us", "Another shortcut must not switch");
    searchKey(IBUS_KEY_space, IBUS_CONTROL_MASK, false);
    searchKey(IBUS_KEY_space, IBUS_CONTROL_MASK, true);
    require(modeOf(overview) == "openkey-telex", "The switching key must turn the search field Vietnamese");
    searchKey(IBUS_KEY_space, IBUS_CONTROL_MASK, false);
    require(modeOf(overview) == "keyboard-us" && modeOf("terminal.desktop") == "openkey-telex",
        "The switching key must turn only the search field English");
    returnsTo("terminal.desktop", "Telex", "The switching key of the search field leaked to the application");
    // Pressed before the search field was identified.
    shell.slow = true;
    shell.move(overview);
    searchKey(IBUS_KEY_space, IBUS_CONTROL_MASK, false);
    shell.slow = false;
    shell.respond();
    settle();
    require(modeOf(overview) == "openkey-telex" && modeOf("terminal.desktop") == "openkey-telex",
        "An early switching key must start from the mode of the search field");
    settings.select("keyboard-us");
    require(modeOf(overview) == "keyboard-us", "The search field must be English again");
    // Closed over a window without a text field: a choice belongs to that window.
    shell.move("viewer.desktop");
    settle();
    settings.select("openkey");
    require(modeOf("viewer.desktop") == "openkey-telex" && modeOf(overview) == "keyboard-us",
        "The choice after closing went to the search field");
    returnsTo("terminal.desktop", "Telex", "The terminal must stay Vietnamese");
    require(settings.set(addon, "{'RememberInputMethodPerApplication': <'False'>, 'UseGnomeApplicationIdentity': <'False'>}"), "Memory not disabled");
}
}

int main() {
    try {
        ibus_init();
        IBusBus* bus = ibus_bus_new();
        require(waitFor([&] { return ibus_bus_is_connected(bus); }), "No private ibus-daemon");
        require(ibus_bus_set_global_engine(bus, "openkey"), "Cannot activate OpenKey");
        Settings settings;
        require(waitFor([&] {
            auto* reply = g_dbus_connection_call_sync(settings.bus(), "org.freedesktop.DBus", "/org/freedesktop/DBus",
                "org.freedesktop.DBus", "NameHasOwner", g_variant_new("(s)", "org.openkey.IBus"), nullptr,
                G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, nullptr);
            gboolean owned = FALSE;
            if (reply) g_variant_get(reply, "(b)", &owned);
            return owned;
        }), "The engine did not publish its settings interface");
        typing(bus, settings);
        std::cout << "typing PASS\n";
        configuration(bus, settings);
        std::cout << "configuration PASS\n";
        direct(bus, settings);
        std::cout << "direct PASS\n";
        hotkeys(bus, settings);
        std::cout << "hotkeys PASS\n";
        applicationMemory(bus, settings);
        std::cout << "application memory PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
